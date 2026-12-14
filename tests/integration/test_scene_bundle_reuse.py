"""Fresh snapshots, local incremental assembly and cold offline optiC playback."""
import json
import os
from pathlib import Path
import subprocess
import sys
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'tools'))
import scene_workflow as workflow
from scene_bundle_reuse import assemble, cache_report
from test_mesh_cache_relocation import FIX, MESH, setup


def check(renderer, root):
    root.mkdir(parents=True, exist_ok=False)
    src, project = root/'seed', root/'project'
    scene = setup(src, 'smooth')
    request = workflow.read(FIX/'agent_render_mesh_asset_spheres_request.json')
    request['scene']['runtime_scene_path'] = 'scene_runtime.json'
    request['render'].update(width=64, height=48, frame_count=1, integrator_3d='disney_v2')
    request['inspection'].update(camera_position=dict(x=.2,y=-3,z=1.25),
                                 camera_look_at=dict(x=0,y=0,z=1.15), camera_zoom=2)
    workflow.write(src/'render_request.json', request)
    workflow.init(project, src/'scene_runtime.json', src/'render_request.json', 'Revision test')
    workflow.capture(project, 'initial', renderer)
    request['inspection']['camera_position']['x'] = .45
    workflow.write(project/'render_request.json', request)
    workflow.capture(project, 'camera', renderer)
    rows = scene['extensions']['ray_tracing']['authoring']['object_materials']
    next(m for m in rows if m['object_id'] == 'glass_sphere')['object_color'] = 0xaa1010
    workflow.write(project/'scene_runtime.json', scene)
    workflow.capture(project, 'paint', renderer)
    revisions = project/'revisions'
    mesh = workflow.read(project/MESH)
    mesh['mesh']['normals'].reverse()
    (project/MESH).write_text(json.dumps(mesh))
    workflow.capture(project, 'edit', renderer)
    for previous, new in [('initial','camera'), ('camera','paint'), ('paint','edit')]:
        delta = assemble(revisions/new, [revisions/previous], root/new)
        print(new, json.dumps(delta), flush=True)
        assert (delta['new_mesh_bytes'] > 0) == (new == 'edit')
        assert (root/new/MESH).read_bytes() == (revisions/new/MESH).read_bytes()
        assert not (root/new/MESH).samefile(revisions/new/MESH)
    def records_on_disk():
        return {p: (workflow.sha(p), p.stat().st_mtime_ns)
                for p in project.rglob('*') if p.suffix in ('.rtmeshpack', '.rtmaccel')}

    with patch.dict(os.environ, RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_MODE='read_write'):
        for name in ('CACHE_ROOT', 'PACK_CACHE_ROOT'):
            os.environ.pop('RAY_TRACING_RUNTIME_MESH_ASSET_' + name, None)
        workflow.preview(project, 'camera', 'before', renderer, 'sampled', 1, 64, 48)
        records = records_on_disk()
        assert len(records) == 2 and all(project/'.mesh_cache' in p.parents for p in records)
        workflow.preview(project, 'paint', 'still', renderer, 'sampled', 1, 64, 48)
        assert records_on_disk() == records
        stats = workflow.read(project/'previews/still/0000_render_summary.json')['prepared_acceleration']
        assert stats['blas_persistent_cache_hits'] == 1 and stats['blas_full_rebuilds'] == 0
        previews = workflow.load(project)['previews']
        assert previews['before']['artifacts'][0]['sha256'] != previews['still']['artifacts'][0]['sha256']
        print('paint preview changed pixels and reused both records without rewriting')
    workflow.export(project, 'paint', root/'export', 'diagnostic')
    (root/'camera'/MESH).write_bytes(b'damaged')
    try:
        assemble(revisions/'paint', [root/'camera'], root/'bad')
    except ValueError as err:
        assert 'digest mismatch' in str(err)
    else:
        raise AssertionError('corrupt peer accepted')
    assert not (root/'bad').exists()
    for rev in ('initial', 'camera', 'paint', 'edit'):
        workflow.revision_root(project, workflow.load(project), rev)
    offline = root/'moved'
    (root/'paint').rename(offline)
    for folder, mode in [(offline, 'disabled'), (root/'export', 'read_write')]:
        env = dict(os.environ, RAY_TRACING_PROGRAM_ROOT=str(folder),
                   RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_MODE=mode,
                   RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT=str(root/'derived'),
                   RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT=str(root/'derived'))
        with (root/(mode+'.log')).open('w') as log:
            subprocess.run([str(renderer), '--request', str(folder/'render_request.json'),
                            '--render', '--summary', str(root/(mode+'.json')), '--summary-file-only'],
                           cwd=folder, env=env, check=True, stdout=log, stderr=log)
        workflow.verify(folder)
    assert (offline/'results/frames/frame_0000.bmp').read_bytes() == (
        root/'export/results/frames/frame_0000.bmp').read_bytes()
    records = cache_report(root/'derived', [offline])['records']
    assert len(records) == 2 and all(r['state'] == 'verified_source' for r in records)
    assert all(r['state'] == 'unknown' for r in cache_report(root/'derived', [root/'edit'])['records'])
    print('verified snapshots, independent normals, damaged peer rejection, relocated offline parity')


if __name__ == '__main__':
    check(*(Path(p).resolve() for p in sys.argv[1:]))
