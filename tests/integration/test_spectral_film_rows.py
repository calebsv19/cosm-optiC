"""Native row outputs must match the exact corresponding whole-film bytes."""
import ast
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

from test_headless_spectral_mesh_emitter import replace_plane
from test_headless_spectral_native import bench, save_profile
from test_headless_spectral_thermal_surface import fixture


def pixels(bmp, raw, w, h):
    assert bmp[:2] == b'BM'
    size, _, offset, _, width, height, planes, depth = struct.unpack_from('<IIIIiiHH', bmp, 2)
    assert (size, width, abs(height), planes) == (len(bmp), w, h, 1)
    assert depth in (24, 32)
    stride = ((depth*w+31)//32)*4
    assert size == offset + h*stride
    rows = [bmp[i:i+w*depth//8] for i in range(offset, size, stride)]
    if height > 0:
        rows.reverse()
    assert raw[:8] == b'\x93NUMPY\x01\x00'
    pos = 10 + int.from_bytes(raw[8:10], 'little')
    assert ast.literal_eval(raw[10:pos].decode()) == {
        'descr': '<f8', 'fortran_order': False, 'shape': (h, w, 11, 3)}
    assert len(raw) == pos + w*h*264
    return list(zip(rows, (raw[i:i+w*264] for i in range(pos, len(raw), w*264))))


def qualify(cli, root):
    width, height = 13, 17
    request, scene, profile = fixture()
    profile['surface_path_v1'].update(samples=16, linear_components=True,
                                      probes=[], path_trace=dict(x=5, y=9, sample=7))
    scene = save_profile(scene, profile)
    request['render'].update(width=width, height=height)
    request.update(scene={'runtime_scene_path': 'scene.json'},
                   output={'root': 'output', 'overwrite': False})
    for name in ('heater', 'receiver'):
        replace_plane(scene, name, root / 'assets/mesh_assets')
    shutil.copytree(bench.REPO / 'config', root / 'config')

    def run(flags, invalid=False):
        work = Path(tempfile.mkdtemp(dir=root))
        (work / 'scene.json').write_text(json.dumps(scene))
        (work / 'request.json').write_text(json.dumps(request))
        env = dict(os.environ, HOME=str(root), RAY_TRACING_PROGRAM_ROOT=str(root),
                   RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT=str(work / 'cache'),
                   RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT=str(work / 'cache'),
                   CODEWORK_RAY_TRACING_DEFAULT_MAX_WORKERS='1')
        p = subprocess.run([cli, '--request', 'request.json', '--render', *flags,
                            '--summary', 'summary.json', '--summary-file-only'],
                           cwd=work, env=env, capture_output=True, timeout=90)
        if invalid:
            assert p.returncode and not list(work.rglob('*.bmp')) and not list(work.rglob('*.npy'))
            return
        assert p.returncode == 0, p.stderr
        s = json.loads((work / 'summary.json').read_bytes())
        assert s['frames_rendered'] == 1 and s['diagnostics'] == 'ok'
        assert s['spectral_execution']['film_threads'] == 1
        if '--compact-geometry' in flags:
            assert s['compact_geometry'] == dict(policy='indexed_world_v1',
                verified_prepares=2, indexed_instances=2, world_faces=8)
        else:
            assert 'compact_geometry' not in s
        bmp = work / 'output/frames/frame_0000.bmp'
        raw = bmp.with_suffix('.bmp.components.npy').read_bytes()
        assert hashlib.sha256(raw).hexdigest() == s['spectral_transport']['linear_components']['sha256']
        return s, bmp.read_bytes(), raw

    base, image, raw = run([])
    assert 'film_rows' not in base
    reference = pixels(image, raw, width, height)
    for flags in ([], ['--compact-geometry']):
        for a, b in ((16, 17), (9, 16), (1, 9), (0, 1)):
            s, bmp, data = run(['--film-rows', str(a), str(b)] + flags)
            assert s['schema_version'] == 'optic_film_rows_v1'
            assert s['film_rows'] == dict(width=width, height=height, begin=a, end=b,
                                          origin='top_left', frame=0, samples='all')
            assert s['evaluated_camera'] == base['evaluated_camera']
            t = s['spectral_transport']
            for field in ('film', 'quality', 'sources'):
                assert t[field] == base['spectral_transport'][field]
            assert t['termination']['camera_paths'] == width*(b-a)*16
            if a <= 9 < b:
                assert t['path_trace'] == base['spectral_transport']['path_trace']
            assert pixels(bmp, data, width, b-a) == reference[a:b]
    for edges in (['1','1'], ['-1','3'], ['0','18'], ['0','1','--film-rows','2','3']):
        run(['--film-rows', *edges], invalid=True)
    request['resources'] = {'max_workers': 2}
    run(['--compact-geometry','--film-rows','0','1'], invalid=True)
    print('PASS dense and compact film rows, absolute trace, all XYZ channels and invalid inputs')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        qualify(Path(sys.argv[1]).resolve(), Path(folder))
