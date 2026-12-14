"""Twelve actual frames with two transform keys per axis and a single static mesh."""
import hashlib
import json
from pathlib import Path
import sys

from test_mesh_cache_relocation import FIX, MESH, render, setup


def frames(folder):
    return [hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted((folder/'frames').glob('*.bmp'))]


def check(cli, root):
    source = root/'one'
    scene = setup(source, 'smooth')
    timeline = json.loads((FIX/'motion_orientation_mcp/scene_runtime.json').read_bytes())[
        'extensions']['ray_tracing']['authoring']['scene_timeline']
    timeline['range']['frame_count'] = 12
    template = timeline['tracks'][0]
    timeline['tracks'] = []
    for axis, start, end in zip('xyz', (-.45, 0, 1.15), (.45, 0, 1.15)):
        keys = [dict(template['keys'][0], frame=i, value=v) for i, v in ((0, start), (11, end))]
        timeline['tracks'].append(dict(template, id='move-'+axis, target_id='object/glass_sphere',
                                      property_id='object/transform/position_'+axis,
                                      unit='world_distance', keys=keys))
    scene['extensions']['ray_tracing']['authoring']['scene_timeline'] = timeline
    (source/'scene_runtime.json').write_text(json.dumps(scene))
    request = json.loads((FIX/'agent_render_mesh_asset_spheres_request.json').read_bytes())
    request['inspection'].update(camera_position=dict(x=.2,y=-3,z=1.25),
                                 camera_look_at=dict(x=0,y=0,z=1.15), camera_zoom=2,
                                 trace_route='tlas_blas')
    request['render'].update(width=64, height=48, frame_count=12,
                             integrator_3d='direct_light', denoise_enabled=False)
    request['render'].pop('normalized_t', None)
    mesh_hash = hashlib.sha256((source/MESH).read_bytes()).hexdigest()
    for label, mode in [('cold','read_write'), ('warm','read_write'), ('offline','disabled')]:
        result = render(cli, source, root/'cache', label, mode, request)
        summary = json.loads((root/label/'summary.json').read_bytes())
        assert summary['frames_rendered'] == 12 and len(set(frames(root/label))) == 12
        assert frames(root/label) == frames(root/'cold')
        assert result['blas_full_rebuilds'] == (0 if label == 'warm' else 1)
        assert result['blas_persistent_cache_writes'] == (1 if label == 'cold' else 0)
        assert summary['prepared_acceleration']['blas_cache_hits'] >= 11
        assert summary['evaluated_objects'][0]['position'] == [.45,0,1.15]
        assert list(root.rglob('*.runtime.json')) == [source/MESH]
        assert hashlib.sha256((source/MESH).read_bytes()).hexdigest() == mesh_hash
        assert len(list(root.rglob('*.rtmaccel'))) == len(list(root.rglob('*.rtmeshpack'))) == 1


if __name__ == '__main__':
    check(*(Path(p).resolve() for p in sys.argv[1:]))
