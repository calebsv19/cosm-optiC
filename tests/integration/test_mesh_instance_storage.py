"""Independent and shared material slots for a mirrored mesh pair."""
import copy
import json
import os
from pathlib import Path
import subprocess
import sys

from test_mesh_cache_relocation import render, setup


def samples(root, label):
    rows = {}
    for line in (root/label/'log').read_text().splitlines():
        if line.startswith('PIXEL_PROBE {"stage":"shade"'):
            row = json.loads(line.split(' ', 1)[1])
            rows[row['x'], row['y']] = row
    return rows


def check(cli, root):
    source = root/'one'
    scene = setup(source, 'smooth')
    path = source/'scene_runtime.json'
    materials = scene['extensions']['ray_tracing']['authoring']['object_materials']
    left = next(o for o in scene['objects'] if o['object_id'] == 'glass_sphere')
    right = copy.deepcopy(left)
    right['object_id'] = 'mirror'
    left['transform']['position']['x'] = -.52
    right['transform']['position']['x'] = .52
    right['transform']['scale']['x'] *= -1
    right['transform']['rotation']['z'] = 27
    scene['objects'].append(right)
    paint = next(m for m in materials if m['object_id'] == 'glass_sphere')
    alternate = dict(paint, object_id='mirror')
    materials.append(alternate)

    def run(label, mode='read_write'):
        path.write_text(json.dumps(scene))
        return render(cli, source, root/'cache', label, mode)

    independent = run('independent', 'disabled')
    right['extensions']['ray_tracing'] = {'instance_material_owner': 'glass_sphere'}
    shared = run('shared')
    assert independent['frame'] == shared['frame']
    a, b = samples(root, 'independent'), samples(root, 'shared')
    assert set(a) == set(b) and {'glass_sphere', 'mirror'} <= {r['placement_id'] for r in b.values()}
    for xy, row in b.items():
        for key in ('placement_id', 'local_triangle', 'normal', 'boundary_entering', 'albedo'):
            assert row[key] == a[xy][key], (xy, key)
    alternate['object_color'] = 0x1144CC
    path.write_text(json.dumps(scene))
    req = root/'shared/request.json'
    env = dict(os.environ, RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_MODE='disabled')
    bad = subprocess.run([str(cli), '--request', str(req), '--summary', str(root/'rejected.json')],
                         capture_output=True, env=env)
    assert bad.returncode and 'Invalid shared instance material' in (root/'rejected.json').read_text()
    del right['extensions']['ray_tracing']
    changed = run('changed')
    assert changed['frame'] != shared['frame'] and changed['blas_persistent_cache_hits'] == 1
    assert changed['frame'] == run('changed-control', 'disabled')['frame']


if __name__ == '__main__':
    check(*(Path(p).resolve() for p in sys.argv[1:]))
