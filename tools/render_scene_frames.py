#!/usr/bin/env python3
"""Preflight an authored scene or render an ordered range with the native local CLI."""
from spectral_scene_inputs import PINNED_RGB, Observations, check_rgb, check_camera, project, read_strict
import argparse
import studio_rotation
from authored_poses import AuthoredPoses
import pinned_render_context as contexts
import pinned_exact_reuse as holds
from pinned_glass_delivery import check_source
from pinned_surface_history import confirm_scores, score_passes
import hashlib
import json
from pathlib import Path
import secrets
import subprocess
import time


def digest(path):
    with path.open('rb') as stream:
        h = hashlib.sha256()
        for block in iter(lambda: stream.read(1 << 20), b''):
            h.update(block)
        return h.hexdigest()


def mesh_pins(scene):
    """Pin the ordinary loader's explicitly referenced runtime mesh files."""
    files = {}
    for obj in json.loads(scene.read_text()).get('objects', []):
        path = obj.get('extensions', {}).get('line_drawing', {}).get('runtime_mesh_path')
        if path:
            file = (scene.parent/path).resolve(strict=True)
            if str(file) not in files:
                files[str(file)] = digest(file)
    return files


def projection_arguments(parser):
    parser.add_argument('--studio-passes', type=int, choices=(1,2,3,4))
    parser.add_argument('--studio-shadow-mode', choices=('stable_disk','stable_chord'),
                        help='fixed sphere lamp samples, optional measured glass chords for straight shadows')
    parser.add_argument('--studio-environment', type=Path, help='glass_studio gradient, receivers, rotation_degrees scalar or source-indexed array and distant cards')
    parser.add_argument('--studio-spheres', type=Path, help='JSON map of exact object IDs to local preview radii')
    parser.add_argument('--studio-exposure-ev', type=float, help='whole image exposure in stops (-6 to 6)')
    parser.add_argument('--studio-card-gain', type=float, help='glass card multiplier (0 to 8)')
    parser.add_argument('--studio-pixel-budget', type=int, help='explicit film limit, up to 8294400 pixels')
    parser.add_argument('--workers', type=int, help='V3 worker limit, 1 through 64')
    parser.add_argument('--derive-glass', action='store_true')
    parser.add_argument('--rgb-anchors', action='store_true')
    parser.add_argument('--replace-native-lights', action='store_true')
    parser.add_argument('--profile', type=Path, help='explicit surface_path_v1 profile JSON')


def main(argv=None, *, native_check=None, projection=None, reuse=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scene', type=Path, nargs='?')
    parser.add_argument('--pose', nargs=2, action='append', type=Path, metavar=('SCENE','CAMERA'),
                        help='repeat in playback order instead of a single scene or sealed sequence')
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True, help='new directory')
    parser.add_argument('--mode', required=True, help='native integrator label')
    parser.add_argument('--size', nargs=2, type=int, default=None, metavar=('WIDTH', 'HEIGHT'))
    parser.add_argument('--start', type=int, default=0)
    parser.add_argument('--count', type=int)
    parser.add_argument('--inspection', type=Path, help='JSON inspection object, passed unchanged')
    parser.add_argument('--render', action='store_true', help='render only after successful preflight')
    projection_arguments(parser)
    parser.add_argument('--frames-pin', help='SHA-256 of frames.json in the input directory')
    parser.add_argument('--macro-parent', nargs=2, metavar=('DIRECTORY', 'PIN'),
                        help='sealed original range and its independent frames.json SHA-256 for a camera derivative')
    contexts.arguments(parser)
    args = parser.parse_args(argv)
    if args.macro_parent and not args.frames_pin:
        parser.error('--macro-parent requires --frames-pin')
    if args.size is None and not args.frames_pin:
        args.size = [320,180]
    if args.pose:
        if args.scene or args.frames_pin is not None or args.inspection or args.start or args.count is not None:
            parser.error('--pose selects every listed pair and replaces scene, --frames-pin, --inspection, --start and --count')
        if args.mode not in PINNED_RGB and args.mode != 'glass_studio' and not args.derive_glass:
            parser.error('use direct_light, disney_v2, glass_studio or projected V3 with --pose')
        args.scene = args.pose[0][0]
        args.count = len(args.pose)
    elif args.scene is None:
        parser.error('provide a scene or ordered --pose SCENE CAMERA pairs')
    elif args.count is None:
        args.count = 1
    if args.frames_pin is not None and not args.frames_pin:
        parser.error('an independent frames.json digest is required')
    studio = args.mode == 'glass_studio'
    studio_options = {k: value for k, value in vars(args).items()
                      if k in ('studio_exposure_ev', 'studio_card_gain', 'studio_pixel_budget') and value is not None}
    if args.studio_shadow_mode:
        studio_options['studio_shadow_mode'] = args.studio_shadow_mode
    if args.studio_environment:
        studio_options['studio_environment'] = read_strict(args.studio_environment.read_text())
    studio_rotation.validate(studio_options)
    studio_rotation.evaluate(studio_options, args.start + args.count - 1)
    if args.studio_spheres:
        studio_options['studio_spheres'] = read_strict(args.studio_spheres.read_text())
    if (args.studio_passes or studio_options) and not studio:
        parser.error('studio options require --mode glass_studio')
    for key, (low, high) in dict(studio_exposure_ev=(-6, 6), studio_card_gain=(0, 8),
                                 studio_pixel_budget=(1, 8294400)).items():
        if key in studio_options and not low <= studio_options[key] <= high:
            parser.error(f'{key} must be in [{low}, {high}]')
    if args.frames_pin and args.render and not (studio or args.mode in PINNED_RGB or args.derive_glass):
        parser.error('pinned renders support direct_light, disney_v2, glass_studio or disney_v3_spectral with --derive-glass')
    if (args.profile or args.rgb_anchors or args.replace_native_lights) and not args.derive_glass:
        parser.error('glass projection options require --derive-glass')
    if args.workers is not None and (args.mode != 'disney_v3_spectral' or not 1 <= args.workers <= 64):
        parser.error('--workers requires V3 and a value from 1 through 64')
    if args.derive_glass and args.mode != 'disney_v3_spectral':
        parser.error('--derive-glass requires disney_v3_spectral')
    if args.frames_pin and args.inspection:
        parser.error('pinned observations own their camera')
    if args.start < 0 or args.count < 1 or args.start + args.count > 2147483647:
        parser.error('expected a positive count and a nonnegative 32-bit frame range')
    scene = args.scene.resolve(strict=True)
    cli = args.cli.resolve(strict=True)
    inspection = read_strict(args.inspection.read_text()) if args.inspection else None
    if args.inspection and not isinstance(inspection, dict):
        parser.error('--inspection must contain a JSON object')
    out = args.out.resolve()
    observations = Observations(scene, args.frames_pin, digest, args.macro_parent) if args.frames_pin else None
    if observations:
        args.size = observations.dimensions(args.size, out)
    if observations and (out.is_relative_to(scene) or args.start + args.count > len(observations.report['frames'])):
        parser.error('use an external output directory and an existing observation range')
    if args.pose:
        observations = AuthoredPoses(args.pose, digest)
    profile = args.profile.read_text() if args.profile else None
    if profile is not None and not isinstance(read_strict(profile), dict):
        parser.error('--profile must contain an object')
    context = contexts.select(args)
    out.mkdir(parents=True)
    spectral = args.mode == 'disney_v3_spectral'
    # Only an unpinned RGB scene owns a persistent frame loop. Each
    # observation has a distinct source and a native frame-zero address.
    rgb = observations is not None and args.mode in PINNED_RGB
    count = 1 if observations or spectral or studio else args.count
    end = args.start + args.count
    source = observations.pin if observations else digest(scene)
    batch = secrets.token_hex(8)
    report = dict(range_id=batch, scene=str(scene), input_sha256=source, frames_pin=args.frames_pin, cli_sha256=digest(cli),
                  mode=args.mode, start=args.start, count=args.count,
                  workers=args.workers, size=args.size, derive_glass=args.derive_glass,
                  rgb_anchors=args.rgb_anchors, replace_native_lights=args.replace_native_lights,
                  profile_sha256=hashlib.sha256(profile.encode()).hexdigest() if profile else None)
    if 'studio_environment' in studio_options:
        report['studio_environment'] = studio_options['studio_environment']
    if projection is not None:
        report["delivery_projection"] = projection
    if args.macro_parent:
        report['macro_parent'] = [str(observations.parent.root), observations.parent.pin]
    if rgb:
        report['score_readback'] = True
    if args.pose:
        report['authored_poses'] = observations.rows
    if context:
        report['render_context'] = context
    if reuse is not None:
        report['reuse_exact'] = True
        holds.scope(report)
    if args.render and not observations:
        report['mesh_sha256'] = mesh_pins(scene)
    (out/'inputs.json').write_text(json.dumps(report, indent=2))
    inputs_hash = digest(out/'inputs.json')
    admitted = {}
    rgb_controls = None
    with (out/'events.jsonl').open('x') as events:
        for op in (['preflight', 'render'] if args.render else ['preflight']):
            if digest(cli) != report['cli_sha256']:
                raise SystemExit('native executable changed after admission')
            if observations and op == 'render':
                observations.verify()
            for start in range(args.start, end, count):
                if observations:
                    scene, inspection, origin, document, _ = observations.frame_data(start,rgb=rgb)
                    expected_slots = contexts.additional_bindings(context, document)
                    if rgb:
                        expected_scores = score_passes(document)
                elif digest(scene) != source:
                    raise SystemExit('scene changed after admission')
                target = out/f'output_{start}'
                request = out/f'request_{start}.json'
                summary = out/f'{op}_{start}.json'
                if op == 'preflight':
                    payload = dict(schema_version='ray_tracing_agent_render_request_v2' if spectral
                                   else 'ray_tracing_agent_render_request_v1',
                                   run_id=f'r{batch}_{start}', scene=dict(runtime_scene_path=str(scene)),
                                   render=dict(integrator_3d=args.mode, start_frame=0 if observations else start,
                                               frame_count=count, width=args.size[0], height=args.size[1]),
                                   output=dict(root=target.name, overwrite=False))
                    if studio:
                        payload['render'].update(integrator_3d='direct_light', temporal_frames=args.studio_passes or 1,
                                                 denoise_enabled=False)
                        if inspection and 'preset' in inspection:
                            parser.error('glass_studio owns the inspection preset')
                        payload['inspection'] = dict(inspection or {}, preset='glass_studio')
                        if studio_options.keys() & payload['inspection'].keys():
                            parser.error('specify each studio setting once')
                        payload['inspection'].update(studio_rotation.evaluate(studio_options, start))
                        if observations:
                            print(json.dumps(dict(start=start, origin=origin, lighting='native',
                                                  preset='glass_studio')), file=events, flush=True)
                    if observations and not studio and not args.derive_glass:
                        if rgb:
                            controls = ({k:v for k,v in inspection.items() if not k.startswith('camera_')},
                                        origin['resources'])
                            if rgb_controls is not None and controls != rgb_controls:
                                raise SystemExit(f'mixed RGB inspection or resource controls at {start}')
                            rgb_controls = controls
                            if origin['resources'] is not None:
                                payload['resources'] = origin['resources']
                            payload['render'].update(normalized_t=0, temporal_frames=1, denoise_enabled=False)
                        print(json.dumps(dict(start=start, origin=origin, lighting='native')),
                              file=events, flush=True)
                    if projection is not None:
                        check_source(document,origin,projection)
                        if projection['resources'] is not None:
                            payload['resources'] = projection['resources']
                    elif args.workers is not None:
                        payload['resources'] = dict(max_workers=args.workers)
                    if inspection is not None and not studio:
                        payload['inspection'] = inspection
                    if args.derive_glass:
                        settings, bindings = project(document if observations else read_strict(scene.read_text()),
                                                     args.rgb_anchors,
                                                     read_strict(profile) if profile is not None else None,
                                                     args.replace_native_lights)
                        payload['spectral'] = settings
                        print(json.dumps(dict(start=start, bindings=bindings,
                                              origin=origin if observations else None,
                                              lighting='explicit' if 'light' in settings['surface_path_v1'] else 'native')),
                              file=events, flush=True)
                    request.write_text(json.dumps(payload, indent=2, allow_nan=False))
                    admitted[start] = digest(request)
                if digest(request) != admitted[start]:
                    raise SystemExit('request changed after admission')
                if reuse is not None and digest(cli)!=report['cli_sha256']:
                    raise SystemExit('renderer changed during exact reuse range')
                if reuse is not None and op=='render' and start in reuse.references:
                    contexts.verify(context)
                    event = reuse.copy(out,start,admitted[start],context,digest)
                    print(json.dumps(event),file=events,flush=True)
                    print(json.dumps(event),flush=True)
                    frame = holds.bmp(out,start)
                    print(json.dumps(dict(frame=start,path=str(frame.relative_to(out)),
                                          sha256=event['source_image_sha256'])),file=events,flush=True)
                    continue
                before = time.monotonic()
                log_path = out/f'{op}_{start}.log'
                with contexts.launch(context) as launch, log_path.open('x') as log:
                    result = subprocess.run([cli, '--request', request, '--'+op,
                                             '--summary', summary, '--summary-file-only'],
                                            stdout=subprocess.PIPE if context else log,
                                            stderr=subprocess.STDOUT, **launch)
                    if context:
                        contexts.confirm_launch(context, result, log)
                event = dict(operation=op, start=start, count=count, exit=result.returncode,
                             request_sha256=admitted[start],
                             seconds=time.monotonic()-before, log=log_path.name)
                if context:
                    event['context_sha256'] = context['digest']
                if summary.is_file():
                    event['summary'] = summary.name
                    event['summary_sha256'] = digest(summary)
                    receipt = json.loads(summary.read_text())
                    event['diagnostics'] = receipt.get('diagnostics')
                    if studio and not result.returncode:
                        budget = receipt.get('inspection', {}).get('glass_studio')
                        if not budget:
                            raise SystemExit('native CLI did not confirm glass_studio; refusing plain Direct Light')
                        requested = json.loads(request.read_text())['inspection']
                        if ('studio_shadow_mode' in requested and
                                (not receipt['inspection'].get('studio_shadow_model') or
                                 receipt['inspection'].get('studio_shadow_mode') != requested['studio_shadow_mode'])):
                            raise SystemExit('native CLI did not confirm the studio shadow mode')
                        if ('studio_environment' in requested and
                                (not receipt['inspection'].get('studio_environment_model') or
                                 receipt['inspection'].get('studio_environment') != requested['studio_environment'])):
                            raise SystemExit('native CLI did not confirm the studio environment')
                        if (requested.get('studio_environment', {}).get('receivers') and
                                not receipt['inspection'].get('studio_receiver_model')):
                            raise SystemExit('native CLI did not confirm receiver reflections')
                        if ('studio_spheres' in requested and
                                receipt['inspection'].get('studio_spheres') != requested['studio_spheres']):
                            raise SystemExit('native CLI did not confirm analytic preview geometry')
                        for key in ('studio_exposure_ev', 'studio_card_gain', 'studio_pixel_budget'):
                            if key in requested and budget.get(key) != requested[key]:
                                raise SystemExit(f'native CLI did not confirm {key}')
                    if observations and not result.returncode:
                        contexts.confirm_bindings(expected_slots, receipt)
                        if rgb:
                            confirm_scores(expected_scores, receipt)
                        check_camera(receipt, inspection, origin.get('macro'), origin.get('composition_shots'))
                        if rgb:
                            check_rgb(receipt, args.mode, inspection, op == 'render', origin['resources'])
                        if rgb or projection is not None:
                            film = receipt['render']
                            if (receipt['run_id'] != f'r{batch}_{start}' or receipt['runtime_scene_path'] != str(scene)
                                    or [film['width'], film['height']] != args.size):
                                raise SystemExit(f'wrong native receipt at {start}')
                            if native_check is not None:
                                native_check(receipt, op, start, read_strict(request.read_bytes()))
                    if reuse is not None and not result.returncode and op=='preflight':
                        reuse.preflight(start,report,payload,document,origin,receipt,event)
                if result.returncode and not event.get('diagnostics'):
                    with log_path.open('rb') as log:
                        log.seek(max(0, log_path.stat().st_size-1024))
                        event['diagnostics'] = log.read().decode(errors='replace').strip()
                print(json.dumps(event), file=events, flush=True)
                print(json.dumps(event), flush=True)
                if result.returncode:
                    raise SystemExit(result.returncode)
                if (observations or studio) and not summary.is_file():
                    raise SystemExit('missing native camera receipt')
                if op == 'render':
                    for index in range(start, start+count):
                        frame = target/'frames'/f'frame_{0 if observations else index:04}.bmp'
                        sha = digest(frame)
                        if reuse is not None:
                            holds.independent(frame)
                            reuse.rendered(index,receipt,event['summary_sha256'],sha)
                        print(json.dumps(dict(frame=index, path=str(frame.relative_to(out)),
                                              sha256=sha)), file=events, flush=True)

    if args.render:
        if observations:
            observations.verify()
        elif digest(scene) != source or mesh_pins(scene) != report['mesh_sha256']:
            raise SystemExit('scene or mesh changed during render')
        if digest(cli) != report['cli_sha256'] or digest(out/'inputs.json') != inputs_hash:
            raise SystemExit('renderer or input report changed during render')
        completion = dict(schema='optic_render_range_v1', range_id=batch,
                          inputs_sha256=inputs_hash, events_sha256=digest(out/'events.jsonl'))
        if context:
            contexts.verify(context)
            completion.update(schema=holds.SCHEMA if reuse is not None else 'optic_render_range_v2',
                              context_sha256=context['digest'])
        with (out/'range.json').open('x') as marker:
            marker.write(json.dumps(completion, indent=2)+'\n')
        pin = digest(out/'range.json')
        print(json.dumps(dict(range_sha256=pin)), flush=True)
        return pin


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, OSError, TypeError, AttributeError, IndexError, ArithmeticError) as exc:
        raise SystemExit(f'input refused: {exc}') from exc
