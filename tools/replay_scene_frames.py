#!/usr/bin/env python3
"""Replay original sealed RGB requests with isolated defaults and optional Disney V2 shade probes."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

import pinned_render_context as contexts
from pinned_surface_history import confirm_scores, score_passes
from render_scene_frames import digest
from spectral_scene_inputs import Observations, check_camera, check_rgb, read_strict, require


def copy_inputs(source, out):
    require(not out.is_relative_to(source.root), 'choose a fresh output outside the source')
    if source.parent:
        require(not out.is_relative_to(source.parent.root), 'choose output outside the macro parent')
    out.mkdir(parents=True)
    for name in ['frames.json', *source.report['files']]:
        path = source.root/name
        require(path.resolve(strict=True) == path and path.relative_to(source.root).as_posix() == name,
                'expected canonical local files')
        dest = out/name
        dest.parent.mkdir(parents=True, exist_ok=True)
        with path.open('rb') as src, dest.open('xb') as dst:
            shutil.copyfileobj(src, dst)
    source.verify()


def request_settings(obs, i, points):
    scene, camera, origin = obs.frame(i, rgb=True)
    name = obs.report['frames'][i]['request']
    q = read_strict(obs.path(name).read_bytes())
    film = q['render']
    size = [film['width'], film['height']]
    require(all(type(n) is int and n > 0 for n in size) and
            (not obs.macro or size == obs.macro['resolution']), 'invalid replay dimensions')
    require(name == f'request_{i:06d}.json' and
            q['scene']['runtime_scene_path'] == scene.relative_to(obs.root).as_posix() and
            q['output'] == dict(root=f'output_{i:06d}', overwrite=False) and
            q['progress'] == dict(summary_path=f'summary_{i:06d}.json', progress_path=f'progress_{i:06d}.json'),
            f'expected original local request and output addresses at {i}')
    require(not points or film['integrator_3d'] == 'disney_v2', 'shade probes require disney_v2')
    require(all(0 <= x < size[0] and 0 <= y < size[1] for x,y in points), 'probe outside source film')
    return scene, camera, origin, name, q


def shade_records(messages, points):
    rows = {}
    for line in messages.splitlines():
        if not line.startswith(b'PIXEL_PROBE {"stage":"shade"'):
            continue
        row = read_strict(line[len(b'PIXEL_PROBE '):])
        point = row['x'], row['y']
        require(point in points and point not in rows and row['placement_id'],
                f'unexpected, ambiguous or unidentified shade at {point}')
        json.dumps(row, allow_nan=False)
        rows[point] = line.decode('utf8')
    for point in points:
        require(point in rows, f'no resolved native Disney V2 shade at {point}')
    return [rows[point] for point in points]


def replay(obs, i, cli, context, points):
    scene, camera, origin, name, q = request_settings(obs, i, points)
    root = obs.root
    film = q['render']
    doc = read_strict(scene.read_bytes())
    slots = contexts.additional_bindings(context, doc)
    scores = score_passes(doc)
    log_path = root/f'native{i}.log'
    paths = [root/f'pre{i}.json', root/f'native{i}.json']
    require(not any(p.exists() for p in [*paths, root/q['output']['root'], root/f'progress_{i:06d}.json',
                                         root/f'summary_{i:06d}.json']), 'output conflicts with sealed input')
    with log_path.open('x') as log:
        for op, path in zip(('preflight','render'), paths):
            rendering = op == 'render'
            with contexts.launch(context) as launch:
                if points and rendering:
                    launch['env']['RAY_TRACING_NATIVE_3D_PIXEL_PROBE'] = ';'.join(f'{x},{y}' for x,y in points)
                require(digest(root/name) == origin['request'], 'request changed before launch')
                result = subprocess.run([cli,'--request',root/name,'--'+op,'--summary',path,'--summary-file-only'],
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **launch)
                contexts.confirm_launch(context, result, log)
                require(result.returncode == 0, f'native {op} failed at {i}, see {path.name}')
                summary = read_strict(path.read_bytes())
                require(summary['run_id'] == q['run_id'] and summary['scene_applied'] and
                        Path(summary['runtime_scene_path']).resolve() == scene and
                        all(summary['render'][k] == film[k] for k in ('width','height')),
                        f'wrong native source or film at {i}')
                check_camera(summary, camera, obs.macro, obs.composition_shots)
                check_rgb(summary, film['integrator_3d'], camera, rendering, origin['resources'])
                contexts.confirm_bindings(slots, summary)
                confirm_scores(scores, summary)
                if rendering:
                    for line in shade_records(result.stdout, points):
                        print(line, file=log)
    bmp = root/q['output']['root']/'frames/frame_0000.bmp'
    return dict(index=i, run_id=q['run_id'], origin=origin, image_sha256=digest(bmp),
                preflight_sha256=digest(paths[0]), summary_sha256=digest(paths[1]), log_sha256=digest(log_path))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('source', type=Path)
    p.add_argument('--frames-pin', required=True)
    p.add_argument('--macro-parent', nargs=2, metavar=('DIRECTORY','PIN'))
    p.add_argument('--cli', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--indices', type=int, nargs='+', required=True)
    p.add_argument('--probe-pixel', type=int, nargs=2, action='append', default=[], metavar=('X','Y'),
                   help='require one resolved Disney V2 shade per requested pixel per frame, up to 64')
    contexts.arguments(p)
    args = p.parse_args()
    context = contexts.select(args)
    cli = args.cli.resolve(strict=True)
    exe = digest(cli)
    source = Observations(args.source.resolve(strict=True), args.frames_pin, digest, args.macro_parent)
    points = list(map(tuple, args.probe_pixel))
    require(len(set(points)) == len(points) <= 64, 'use at most 64 distinct native probes')
    require(len(set(args.indices)) == len(args.indices), 'duplicate replay index')
    for i in args.indices:
        require(0 <= i < len(source.report['frames']), 'invalid replay index')
        request_settings(source, i, points)
    root = args.out.resolve()
    copy_inputs(source, root)
    obs = Observations(root, args.frames_pin, digest, args.macro_parent)
    rows = []
    for i in args.indices:
        require(digest(cli) == exe, 'native executable changed')
        rows.append(replay(obs, i, cli, context, points))
        print(json.dumps(dict(index=i, image_sha256=rows[-1]['image_sha256'])), flush=True)
    obs.verify()
    source.verify()
    contexts.verify(context)
    require(digest(cli) == exe, 'native executable changed')
    receipt = dict(schema='optic_native_replay_v1', frames_pin=args.frames_pin, cli_sha256=exe,
                   render_context=context, probe_pixels=points, frames=rows)
    path = root/'replay.json'
    with path.open('x') as stream:
        json.dump(receipt, stream, indent=2, allow_nan=False)
    print(json.dumps(dict(replay_sha256=digest(path), context_sha256=context['digest'])))


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, OSError, TypeError, AttributeError, IndexError, ArithmeticError) as exc:
        sys.exit(f'replay refused: {exc}')
