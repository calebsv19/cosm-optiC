"""Exercise persisted material versions through every shipped 3D renderer."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile

from test_opaque_material_viewport import prepare, v, bmp_rgba

MODES = ('direct_light', 'diffuse_bounce', 'material', 'emission_transparency',
         'disney', 'disney_v2', 'disney_v3_spectral')


def render(root, cli, scene, mode, name, inspection=None, *, saved_profile=False):
    folder = root / name / mode
    folder.mkdir(parents=True)
    (folder / 'config').symlink_to(root / 'config')
    (folder / 'scene.json').write_text(json.dumps(scene))
    request = dict(schema_version='ray_tracing_agent_render_request_v1',
                   scene=dict(runtime_scene_path='scene.json'),
                   render=dict(integrator_3d=mode, width=64, height=48),
                   inspection=inspection or dict(camera_position=v(.3, 0, 2), camera_look_at=v(0, 0, 0),
                                   camera_zoom=1.5),
                   output=dict(root='output', overwrite=False))
    if mode == 'disney_v3_spectral':
        request['schema_version'] = 'ray_tracing_agent_render_request_v2'
        if not saved_profile:
            request['spectral'] = dict(surface_path_v1=dict(samples=16, max_depth=2, seed=19))
    (folder / 'request.json').write_text(json.dumps(request))
    result = subprocess.run([cli, '--request', 'request.json', '--render', '--summary',
                             'summary.json', '--summary-file-only'], cwd=folder,
                            env=dict(os.environ, RAY_TRACING_PROGRAM_ROOT=str(folder)),
                            capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, (name, mode, result.stderr[-1200:], result.stdout[-400:])
    summary = json.loads((folder / 'summary.json').read_text())
    assert summary['integrator_3d'] == mode, (mode, summary.get('integrator_3d'))
    w, h, pixels = bmp_rgba(folder / 'output/frames/frame_0000.bmp')
    assert (w, h) == (64, 48) and any(pixels[1::4]), (name, mode)
    return hashlib.sha256(pixels).hexdigest()


def center_rgb(folder):
    w, h, pixels = bmp_rgba(folder / 'output/frames/frame_0000.bmp')
    start = 4 * ((h // 2) * w + w // 2)
    return tuple(pixels[start:start + 3])


def check_detail(root, cli):
    from test_surface_mapping_m1 import MAPPING
    from test_surface_mapping_m5 import png, channel
    from test_surface_composition_t3 import graph

    scene = json.loads((root / 'scene.json').read_text())
    scene['objects'] = scene['objects'][:1]
    scene['lights'] = [dict(light_id='key', kind='point', position=v(-.5, .2, 2),
                            color=dict(r=1, g=1, b=1), intensity=4, falloff_distance=2, enabled=True)]
    rows = scene['extensions']['ray_tracing']['authoring']['object_materials']
    del rows[1:]
    finish = graph()
    finish['nodes'].append(dict(id='coat', kind='scalar', value=.04))
    finish['outputs']['dielectric_f0'] = 'coat'
    rows[0]['surface_graph'] = finish
    images = {}
    for name, pixel in [('base_color', lambda x, y: (64, 128, 192, 255)),
                        ('roughness', lambda x, y: (153, 0, 0, 255)),
                        ('normal', lambda x, y: (192, 160, 238, 255)),
                        ('height', lambda x, y: (round(127.5 + 127.5 * math.sin(math.tau * x / 64)), 0, 0, 255))]:
        image = root / (name + '.png')
        png(image, 64, 64, pixel)
        images[name] = channel(image, 'linear' if name == 'base_color' else 'data')
    frames = {}
    for name, kind, strength in [('smooth', None, 0), ('normal_off', 'normal', 0),
                                 ('normal_on', 'normal', 1), ('height_off', 'height', 0),
                                 ('height_on', 'height', .05)]:
        channels = {k: images[k] for k in ('base_color', 'roughness')}
        if kind:
            channels[kind] = images[kind]
        sampling = dict(version=1, required_capability='optic.surface_sampling_v1',
                        filter='trilinear', address='repeat', color_space='linear',
                        period_tiles=[1, 1], channels=channels, normal_strength=0, height_m=0)
        sampling['height_m' if kind == 'height' else 'normal_strength'] = strength
        scene['objects'][0]['extensions'] = dict(ray_tracing=dict(surface_mapping=MAPPING,
                                                                  surface_sampling=sampling))
        frames[name] = render(root, cli, scene, MODES[-1], name)
    assert frames['smooth'] == frames['normal_off'] == frames['height_off'], frames
    assert len({frames['smooth'], frames['normal_on'], frames['height_on']}) == 3, frames
    return frames


def check_previews(root, renderer, editor, swatch):
    from test_opaque_material_viewport import compare, swatch_sample
    import csv

    for meshes in (False, True):
        folder = root / ('meshes' if meshes else 'planes')
        prepare(folder, meshes)
        subprocess.run([editor, folder, folder / 'scene.json', '--opaque-preview'],
                       cwd=folder, check=True, timeout=90)
        if not meshes:
            compare(folder, renderer, swatch)
            continue
        assert (folder / 'viewport.csv').read_bytes() == (root / 'planes/viewport.csv').read_bytes()
        for row in csv.DictReader((folder / 'viewport.csv').read_text().splitlines()):
            rgb = swatch_sample(folder, swatch, int(row['object']), int(row['angle']))
            assert rgb == [int(row[k]) for k in 'rgb'], row


def saved_materials(root, cli):
    fixtures = Path(__file__).resolve().parents[1] / 'fixtures/disney_v2_visual_matrix'
    results = {}
    for label, fixture in [('glass', 'primitive_glass_corridor/request_material.json'),
                           ('mirror', 'mirror_surface_unification/request_prism_denoise_off_1.json')]:
        path = fixtures / fixture
        request = json.loads(path.read_text())
        scene = json.loads((path.parent / request['scene']['runtime_scene_path']).read_text())
        results[label] = {mode: render(root, cli, scene, mode, label, request['inspection'])
                          for mode in MODES[:-1]}
    return results


def matrix(root, cli):
    prepare(root, False)
    scene = json.loads((root / 'scene.json').read_text())
    scene['objects'] = scene['objects'][:1]
    scene['lights'] = [dict(light_id='key', kind='point', position=v(-.5, .2, 2),
                            color=dict(r=1, g=1, b=1), intensity=4, falloff_distance=2, enabled=True)]
    rows = scene['extensions']['ray_tracing']['authoring']['object_materials']
    del rows[1:]
    graph = rows[0]['surface_graph']
    results = {}
    for name, f0 in [('coated', .09), ('zero', 0), ('unconnected', None), ('legacy', None)]:
        if name == 'legacy':
            del scene['extensions']
        elif f0 is None:
            del graph['outputs']['dielectric_f0']
            graph['nodes'].pop()
        else:
            graph['nodes'][-1]['value'] = f0
        results[name] = {mode: render(root, cli, scene, mode, name) for mode in MODES}
    # A white source over green paint should brighten all three channels.
    # This catches accidentally multiplying the reflection by the pigment.
    highlight = center_rgb(root / 'coated/disney_v2')
    matte = center_rgb(root / 'zero/disney_v2')
    assert matte[1] > matte[0] and min(highlight) > max(matte), (matte, highlight)
    assert max(highlight) - min(highlight) < 12, highlight
    results.update(saved_materials(root, cli))
    results['detail'] = check_detail(root, cli)
    for mode in MODES:
        changed = results['coated'][mode] != results['zero'][mode]
        assert changed == (mode not in ('direct_light', 'diffuse_bounce')), mode
    return results


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--baseline', type=Path)
    parser.add_argument('--save', type=Path)
    parser.add_argument('--editor', type=Path)
    parser.add_argument('--swatch-cli', type=Path)
    args = parser.parse_args()
    if bool(args.editor) != bool(args.swatch_cli):
        parser.error('supply both --editor and --swatch-cli')
    with tempfile.TemporaryDirectory(prefix='optic-matrix-') as scratch:
        results = matrix(Path(scratch), args.cli.resolve())
        if args.editor:
            check_previews(Path(scratch), args.cli.resolve(), args.editor.resolve(), args.swatch_cli.resolve())
    if args.save:
        args.save.write_text(json.dumps(results, indent=2))
    if args.baseline:
        previous = json.loads(args.baseline.read_text())
        for case in ('legacy', 'unconnected', 'glass', 'mirror'):
            for mode in results[case]:
                assert results[case][mode] == previous[case][mode], (case, mode)
    print('45 frames checked. Coating response:', [m for m in MODES if results['coated'][m] != results['zero'][m]])
