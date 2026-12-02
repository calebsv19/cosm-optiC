#!/usr/bin/env python3
"""Real editor lifecycle, durable V3 routing and lit headless/native parity.

Requires an available native window server. No installed application is changed.
"""
import argparse
import json
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
import spectral_room_testbench as bench
from spectral_components import verify
from optical_comparison_artifacts import bmp_rgba, png_bytes


def close(a, b):
    if isinstance(a, dict):
        assert a.keys() == b.keys()
        for k in a:
            close(a[k], b[k])
    elif isinstance(a, list):
        assert len(a) == len(b)
        for x, y in zip(a, b):
            close(x, y)
    elif isinstance(a, float):
        # Camera direction -> look-at -> direction incurs floating roundoff.
        assert math.isclose(a, b, rel_tol=1e-12, abs_tol=1e-12), (a, b)
    else:
        assert a == b, (a, b)


def qualify(root, cli, harness, *, thermal=False, thermal_snapshots=None, thermal_volume=None):
    root.mkdir(parents=True)
    shutil.copytree(bench.REPO / 'config', root / 'config')
    (root / 'shaders').symlink_to(bench.REPO /
        'third_party/codework_shared/vk_renderer/shaders', target_is_directory=True)
    q, scene = bench.room()
    scene['objects'] = scene['objects'][:6]
    profile = q['spectral']
    profile['quality_profile'] = 'surface_path_v1'
    p = profile['surface_path_v1']
    p.update(samples=16, max_depth=4, probes=[], path_trace={'x': 16, 'y': 12, 'sample': 0})
    p['materials'] = p['materials'][:6]
    if thermal:
        p['max_depth'] = 2
        p.pop('light')
        p['surface_emission_v1'] = {'object_id': 'ceiling', 'temperature_k': 1800, 'emissivity': .22}
    if thermal_snapshots:
        p.update(max_depth=2)
        p.pop('light')
        for path in thermal_snapshots:
            p.update(json.loads(path.read_text()))
        grid = p['growth_surface_v1']
        width = (grid['width'] - 1) * grid['cell_size_m']
        height = (grid['height'] - 1) * grid['cell_size_m']
        x, y, z = grid['origin_m']
        scene['objects'].append(bench.plane(grid['object_id'], (x+width/2, y+height/2, z),
            (1, 0, 0), (0, 1, 0), (0, 0, 1), width, height))
        p['materials'].append(bench.material(grid['object_id'], .5))
    if thermal_volume:
        p.update(json.loads(thermal_volume.read_text()))
        p.pop('light',None)
        p['max_depth']=2
    scene['extensions'] = {'ray_tracing': {'spectral_transport_v1': profile,
        'editor_render_integrator_v1': 'disney_v3_spectral'}}
    (root / 'scene.json').write_text(json.dumps(scene, indent=2))
    for mode in ('--v3-integrated', '--v3-integrated-reopen'):
        with (root / (mode[2:] + '.log')).open('w') as log:
            subprocess.run([str(harness), str(root), str(root / 'scene.json'), mode],
                cwd=bench.REPO, env=dict(os.environ, OPTIC_V3_MCP_TEST=str(
                    bench.REPO / 'tests/integration/check_v3_transport_mcp.py')),
                stdout=log, stderr=subprocess.STDOUT, check=True, timeout=120)
    job = json.loads((root / 'v3-expected.json').read_text())['v3-final']
    report = json.loads(Path(job['spectral_transport_path']).read_text())
    # Read the exact camera from ordinary File Save; re-encoding a look-at
    # vector would introduce a tiny direction round-trip before raw comparison.
    request = {'schema_version': 'ray_tracing_agent_render_request_v2',
        'scene': {'runtime_scene_path': str(root / 'scene.json')},
        'render': {'integrator_3d': 'disney_v3_spectral', 'width': 32, 'height': 24},
        'output': {'root': 'headless-output', 'overwrite': False}}
    (root / 'request.json').write_text(json.dumps(request, indent=2))
    with (root / 'headless.log').open('w') as log:
        subprocess.run([str(cli), '--request', 'request.json', '--render', '--summary',
            'summary.json', '--summary-file-only'], cwd=root, stdout=log,
            stderr=subprocess.STDOUT, check=True, timeout=90)
    summary = json.loads((root / 'summary.json').read_text())
    a, b = bmp_rgba(Path(job['image_path'])), bmp_rgba(root / 'headless-output/frames/frame_0000.bmp')
    assert a == b
    assert report['film_components_xyz']['surface_indirect'][1] > 0
    if thermal:
        assert job['enabled_lights'] == 1
        assert [source['id'] for source in report['sources']] == ['ceiling']
        assert report['sources'][0]['representation'] == 'gray_diffuse_thermal_surface'
        saved = json.loads((root/'scene.json').read_text())
        assert (saved['extensions']['ray_tracing']['spectral_transport_v1']['surface_path_v1']
                ['surface_emission_v1']) == p['surface_emission_v1']
    if thermal_snapshots:
        types=['growth_grid_thermal_surface', 'resolved_thermal_sphere']
        if thermal_volume and report['thermal_volume']['emitting_cells']:
            types.append('emissive_grid_angular_integral')
        assert job['enabled_lights'] == len(types)
        assert [s['representation'] for s in report['sources']] == types
        saved = json.loads((root/'scene.json').read_text())
        saved_path = saved['extensions']['ray_tracing']['spectral_transport_v1']['surface_path_v1']
        for key in ('growth_surface_v1', 'ember_sphere_v1'):
            assert saved_path[key] == p[key]
    if thermal_volume:
        assert job['volume_attached'] and report['thermal_volume']['light_contributions']>0
        saved=json.loads((root/'scene.json').read_text())
        saved_path=saved['extensions']['ray_tracing']['spectral_transport_v1']['surface_path_v1']
        assert saved_path['thermal_volume_v1']==p['thermal_volume_v1']
    verify(report, Path(job['image_path']))
    verify(summary['spectral_transport'], root/'headless-output/frames/frame_0000.bmp')
    native_export = report['linear_components']
    headless_export = summary['spectral_transport']['linear_components']
    assert native_export['sha256'] == headless_export['sha256']
    # Distinct job owners choose their existing image basename; payload is identical.
    report['linear_components']['file'] = headless_export['file']
    close(report, summary['spectral_transport'])
    canceled = json.loads((root/'v3-expected.json').read_text())['v3-cancel']
    assert not Path(canceled['image_path']+'.components.npy').exists()
    assert not list(Path(canceled['image_path']).parent.glob('*.components.npy.tmp.*'))
    (root / 'native.png').write_bytes(png_bytes(*a))
    (root / 'result.json').write_text(json.dumps({'exact_rgba': True,
        'report_tolerance': 1e-12, 'profile_save_reopen': True,
        'native_ui_and_job_lifecycle': True, 'actual_stdio_mcp': True,
        'in_flight_cancel_no_final_image': True}, indent=2))
    print('PASS lit native/headless RGBA identity, report parity, profile Save/reopen, UI and cancellation')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli', required=True, type=Path)
    parser.add_argument('--harness', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--thermal', action='store_true')
    modes.add_argument('--thermal-snapshots', nargs=2, type=Path, metavar=('GROWTH_JSON', 'EMBER_JSON'))
    parser.add_argument('--thermal-volume', type=Path)
    args = parser.parse_args()
    qualify(args.output.resolve(), args.cli.resolve(), args.harness.resolve(),
            thermal=args.thermal, thermal_snapshots=args.thermal_snapshots, thermal_volume=args.thermal_volume)
