"""Run with the native headless executable as the sole argument."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from test_headless_spectral_mesh_emitter import replace_plane
from test_headless_spectral_native import bench, save_profile
from test_headless_spectral_thermal_surface import fixture


def qualify(cli, root):
    request, scene, profile = fixture()
    profile['surface_path_v1'].update(samples=64, linear_components=True)
    scene = save_profile(scene, profile)
    request.update(scene={'runtime_scene_path': 'scene.json'},
                   output={'root': 'output', 'overwrite': False})
    for name in ('heater', 'receiver'):
        replace_plane(scene, name, root / 'assets/mesh_assets')
    shutil.copytree(bench.REPO / 'config', root / 'config')
    results = []
    for mode in ('dense', 'compact', 'duplicate'):
        work = root / mode
        work.mkdir()
        (work / 'scene.json').write_text(json.dumps(scene))
        (work / 'request.json').write_text(json.dumps(request))
        flags = ['--compact-geometry'] * {'dense': 0, 'compact': 1, 'duplicate': 2}[mode]
        env = dict(os.environ, HOME=str(root), RAY_TRACING_PROGRAM_ROOT=str(root),
                   RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT=str(work / 'cache'),
                   RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT=str(work / 'cache'),
                   OPTIC_INDEXED_BLAS=str(int(mode == 'dense')),
                   OPTIC_COMPACT_WORLD=str(int(mode == 'dense')))
        p = subprocess.run([cli, '--request', 'request.json', '--render', *flags,
                            '--summary', 'summary.json', '--summary-file-only'],
                           cwd=work, env=env, capture_output=True, timeout=90)
        if mode == 'duplicate':
            assert p.returncode == 2 and not (work / 'output').exists()
            continue
        assert p.returncode == 0, p.stderr
        summary = json.loads((work / 'summary.json').read_bytes())
        assert summary['frames_rendered'] == 1 and summary['diagnostics'] == 'ok'
        if mode == 'dense':
            assert 'compact_geometry' not in summary
        else:
            assert summary['compact_geometry'] == dict(
                policy='indexed_world_v1', verified_prepares=2,
                indexed_instances=2, world_faces=8)
        frame = work / 'output/frames/frame_0000.bmp'
        results.append((frame.read_bytes(), frame.with_suffix('.bmp.components.npy').read_bytes(),
                        summary['spectral_transport']['sources'],
                        summary['scene_acceleration_trace_summary']))
    assert results[0] == results[1]


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        qualify(Path(sys.argv[1]).resolve(), Path(directory))
