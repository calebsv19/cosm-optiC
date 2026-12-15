"""Exercise native BLAS persistence across separate optiC processes."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import struct
from test_mesh_normal_integrators import face_corners

FIX = Path.cwd() / 'tests/fixtures'
NAME = 'asset_sphere_16x8'
MESH = Path('assets/mesh_assets') / (NAME + '.runtime.json')


def setup(root, mode):
    scene = json.loads((FIX/'ppm_charcoal_lens_acceptance/scene_runtime.json').read_bytes())
    obj = next(o for o in scene['objects'] if o['object_id'] == 'glass_sphere')
    obj['geometry_ref']['id'] = NAME
    obj['extensions']['line_drawing']['runtime_mesh_path'] = str(MESH)
    rows = scene['extensions']['ray_tracing']['authoring']['object_materials']
    mat = next(m for m in rows if m['object_id'] == 'glass_sphere')
    mat.clear()
    mat.update(object_id='glass_sphere', material_id=2, object_color=0xbababa,
               roughness=.18, reflectivity=.85)
    (root/MESH).parent.mkdir(parents=True)
    (root/'scene_runtime.json').write_text(json.dumps(scene))
    doc = json.loads((FIX/'mesh_asset_runtime_spheres'/MESH).read_bytes())
    m = doc['mesh']
    if mode == 'uv':
        m['surface_attributes'] = face_corners(m)
    elif mode == 'crease':
        # Split all edges and assign a distinct normal per face.
        corners = face_corners(m)['corners']
        m['vertices'] = [m['vertices'][tri[k]] for tri in m['triangles'] for k in 'abc']
        for i, tri in enumerate(m['triangles']):
            tri.update(a=3*i, b=3*i+1, c=3*i+2)
        m.update(vertex_count=len(corners), normal_count=len(corners),
                 normals=[c['normal'] for c in corners], normal_provenance='generated_crease_aware')
    elif mode != 'flat':
        m.update(normal_count=m['vertex_count'], normals=m['vertices'],
                 normal_provenance='generated_smooth')
    (root/MESH).write_text(json.dumps(doc))
    return scene


def render(cli, folder, cache, label, mode='read_write', req=None):
    out = cache.parent/label
    out.mkdir()
    if req is None:
        req = json.loads((FIX/'agent_render_mesh_asset_spheres_request.json').read_bytes())
        req['inspection'].update(camera_position=dict(x=.2,y=-3,z=1.25),
            camera_look_at=dict(x=0,y=0,z=1.15), camera_zoom=2, trace_route='tlas_blas',
            secondary_diffuse_samples_3d=1, transmission_samples_3d=1)
        req['render'].update(integrator_3d='disney_v2', width=64, height=48, denoise_enabled=False)
    req['scene']['runtime_scene_path'] = str(folder/'scene_runtime.json')
    req['output']['root'] = str(out)
    req['progress'] = dict(summary_path=str(out/'summary.json'), progress_path=str(out/'progress.json'))
    (out/'request.json').write_text(json.dumps(req))
    env = dict(os.environ, RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT=str(cache),
               RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT=str(cache),
               RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_MODE=mode,
               RAY_TRACING_NATIVE_3D_PIXEL_PROBE='32,24;28,21;35,25;30,23')
    start = time.monotonic()
    with (out/'log').open('w') as log:
        child = subprocess.Popen([str(cli),'--request',str(out/'request.json'),'--render','--summary',str(out/'summary.json')],
                       env=env,stdout=log,stderr=log)
        _, status, usage = os.wait4(child.pid, 0)
        child.returncode = os.waitstatus_to_exitcode(status)
        assert child.returncode == 0, out
    elapsed = time.monotonic()-start
    data = json.loads((out/'summary.json').read_bytes())
    a = data['prepared_acceleration']
    loader = data['timing_breakdown']['mesh_asset_loader']
    pixels = sorted(line for line in (out/'log').read_text().splitlines() if line.startswith('PIXEL_PROBE {"stage":"shade"'))
    rss = usage.ru_maxrss
    row = dict(rss=rss, cpu_seconds=round(usage.ru_utime + usage.ru_stime, 4), label=label, time=round(elapsed,4), frame=hashlib.sha256((out/'frames/frame_0000.bmp').read_bytes()).hexdigest(),
               pixels=hashlib.sha256(json.dumps(pixels).encode()).hexdigest(), samples=len(pixels),
               **{k:v for k,v in loader.items() if k.startswith('asset_persistent_cache_') and isinstance(v, int)},
               **{k:v for k,v in a.items() if k in ('blas_full_rebuilds','blas_persistent_cache_hits','blas_persistent_cache_writes','blas_persistent_cache_invalidations','blas_persistent_cache_misses')})
    print(json.dumps(row), flush=True)
    return row



def equal(base, other):
    assert base['samples'] == other['samples'] == 4
    assert base['pixels'] == other['pixels'] and base['frame'] == other['frame'], other


def check(cli, root, mode):
    d = root/mode
    first, second, cache = d/'one', d/'two', d/'cache'
    scene = setup(first, mode)
    shutil.copytree(first, second)
    cold = render(cli, first, cache, 'cold')
    assert cold['blas_full_rebuilds'] == cold['blas_persistent_cache_writes'] == 1
    for label, path in [('warm', first), ('moved', second)]:
        hit = render(cli, path, cache, label)
        equal(cold, hit)
        assert hit['blas_persistent_cache_hits'] == 1 and hit['blas_full_rebuilds'] == 0
        assert hit['blas_persistent_cache_writes'] == 0
        assert hit['asset_persistent_cache_hits'] == 1
        assert hit['asset_persistent_cache_invalidations'] == hit['asset_persistent_cache_writes'] == 0
    disabled = render(cli, second, cache, 'disabled', 'disabled')
    equal(cold, disabled)
    assert disabled['blas_full_rebuilds'] == 1 and disabled['blas_persistent_cache_writes'] == 0
    record, = cache.rglob('*.rtmaccel')
    original = record.read_bytes()
    assert original[-64:] == hashlib.sha256(original[:-64]).hexdigest().encode()
    # Private v3 header, source path, stamps, policy fields and triangle counts.
    pos = 16 + 4096 + 32 + 11*4 + 8
    assert struct.unpack_from('<I', original, pos+104)[0] == (mode == 'uv')
    if mode in ('smooth', 'crease'):
        mesh = json.loads((first/MESH).read_bytes())['mesh']
        for tri in mesh['triangles']:
            assert struct.unpack_from('<I', original, pos+108)[0] == 1
            expected = [mesh['normals'][tri[k]][axis] for k in 'abc' for axis in 'xyz']
            assert list(struct.unpack_from('<9d', original, pos+112)) == expected
            pos += 184
    if mode == 'uv':
        pack, = cache.rglob('*.rtmeshpack')
        sealed = pack.read_bytes()
        assert sealed[-64:] == hashlib.sha256(sealed[:-64]).hexdigest().encode()
        # Even an otherwise valid checksum must not mask extra or missing UV bytes.
        for label, payload in [('extra', sealed[:-64] + b'x'), ('short', sealed[:-65])]:
            pack.write_bytes(payload + hashlib.sha256(payload).hexdigest().encode())
            repaired = render(cli, second, cache, label)
            equal(cold, repaired)
            assert repaired['asset_persistent_cache_invalidations'] == 1
            assert repaired['asset_persistent_cache_writes'] == 1
            assert pack.read_bytes() == sealed
    if mode != 'smooth':
        return cold
    # Damaged bytes, truncated records and valid seals with obsolete compatibility fields.
    for label, offset in [('format', 8), ('builder', 16+4096+32+4*4), ('damage', -85), ('truncated', 0)]:
        buf = bytearray(original)
        buf[offset] ^= 1
        if offset > 0:
            buf[-64:] = hashlib.sha256(buf[:-64]).hexdigest().encode()
        record.write_bytes(buf if offset else buf[:256])
        result = render(cli, first, cache, label)
        equal(cold, result)
        assert result['blas_persistent_cache_invalidations'] == result['blas_full_rebuilds'] == 1
    record.rename(record.with_suffix('.rtmaccel.tmp.partial'))
    pack, = cache.rglob('*.rtmeshpack')
    pack.write_bytes(pack.read_bytes()[:-1])
    rebuilt = render(cli, first, cache, 'recovered')
    equal(cold, rebuilt)
    assert rebuilt['blas_full_rebuilds'] == 1
    assert record.read_bytes() == original
    rows = scene['extensions']['ray_tracing']['authoring']['object_materials']
    next(m for m in rows if m['object_id'] == 'glass_sphere')['object_color'] = 0xaa1010
    (second/'scene_runtime.json').write_text(json.dumps(scene))
    paint = render(cli, second, cache, 'paint')
    assert paint['blas_persistent_cache_hits'] == 1 and paint['frame'] != cold['frame']
    equal(paint, render(cli, second, cache, 'paint-control', 'disabled'))
    path = first/MESH
    stamp = path.stat()
    obj = json.loads(path.read_bytes())
    obj['mesh']['normals'].reverse()
    path.write_text(json.dumps(obj))
    os.utime(path, ns=(stamp.st_atime_ns,stamp.st_mtime_ns))
    assert path.stat().st_size == stamp.st_size and path.stat().st_mtime_ns == stamp.st_mtime_ns
    changed = render(cli, first, cache, 'same-stamp')
    assert changed['blas_full_rebuilds'] == 1 and changed['frame'] != cold['frame']
    equal(changed, render(cli, first, cache, 'changed-control', 'disabled'))
    assert len(list(cache.rglob('*.rtmaccel'))) == 2
    return cold


if __name__ == '__main__':
    cli, root = (Path(value).resolve() for value in sys.argv[1:])
    root.mkdir(parents=True, exist_ok=False)
    rows = [check(cli, root, mode) for mode in ('smooth', 'flat', 'crease', 'uv')]
    assert rows[0]['frame'] != rows[1]['frame']
