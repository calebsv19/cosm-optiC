"""More geometry than spectral descriptions, including late glass and graph readback bounds."""
import argparse
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO/'tools'))
from spectral_room_testbench import plane, scene_root, v


def qualify(root, cli):
    (root/'config').symlink_to(REPO/'config')
    asset = 'asset_sphere_64x32'
    mesh = REPO/'tests/fixtures/mesh_asset_runtime_spheres/assets/mesh_assets'/f'{asset}.runtime.json'
    strips = [plane(f'panel{i}', ((i-17.5)*.04,0,0), (1,0,0), (0,1,0), (0,0,1), .039, 3) for i in range(36)]
    objects = strips + [
        dict(object_id=name, object_type='mesh_asset_instance', space_mode_intent='3d',
             dimensional_mode='full_3d', geometry_ref=dict(kind='mesh_asset',id=asset,variant='runtime_default'),
             extensions=dict(line_drawing=dict(runtime_mesh_path=str(mesh))),
             transform=dict(position=v(x,0,.22),rotation=v(0,0,0),scale=v(.18,.18,.21)),
             flags=dict(visible=True,locked=False,selectable=True))
        for name,x in [('first',-.22),('second',.22)]]
    scene = scene_root(objects)
    scene['lights'] = [dict(light_id='key',kind='sphere',position=v(-.5,-.6,1.4),radius=.12,
                            intensity=1.4,falloff_distance=6,color=dict(r=1,g=1,b=1),enabled=True,moving=False)]
    rows = [dict(object_id=f'panel{i}',material_id=0,object_color=0x333333 if i%2 else 0xefefef,
                 roughness=.7,alpha=1) for i in range(36)]
    scene['extensions'] = dict(ray_tracing=dict(authoring=dict(object_materials=rows)))
    glasses = [dict(object_id=name,model='smooth_glass',glass='constant',ior=ior,absorption_per_m=sigma)
               for name,ior,sigma in [('first',1.41,.1), ('second',1.59,2)]]
    graph = dict(version=3,color_space='linear',required_capability='optic.surface_mask_ramp_v1',
                 nodes=[dict(id='paint',kind='color',value=[.5,.1,.1]),dict(id='coat',kind='scalar',value=.04)],
                 outputs=dict(base_color='paint',dielectric_f0='coat'))

    def run(case, *, workers=1, reverse=False, extra=(), graphs=0, error=None, preflight=False):
        doc = copy.deepcopy(scene)
        authored = doc['extensions']['ray_tracing']['authoring']['object_materials']
        if graphs:
            # Surface graphs require a width of at least 0.1 m.
            for i, obj in enumerate(doc['objects'][:36]):
                obj['primitive']['width'] = .11
                obj['primitive']['frame']['origin']['x'] = obj['transform']['position']['x'] = (i-17.5)*.12
        for row in authored[:graphs]:
            row['surface_graph'] = graph
        materials = glasses + list(extra)
        if reverse:
            doc['objects'].reverse()
            authored.reverse()
            materials.reverse()
        (root/'scene.json').write_text(json.dumps(doc))
        request = dict(schema_version='ray_tracing_agent_render_request_v2', run_id=case,
                       scene=dict(runtime_scene_path='scene.json'),resources=dict(max_workers=workers),
                       render=dict(integrator_3d='disney_v3_spectral',width=80,height=48),
                       inspection=dict(camera_position=v(0,-1.35,.81),camera_look_at=v(0,0,.2),camera_zoom=1.5),
                       output=dict(root=case,overwrite=False),spectral=dict(quality_profile='surface_path_v1',
                       surface_path_v1=dict(samples=8,max_depth=8,seed=19,materials=materials,caustics=dict(passes=0))))
        req = root/'request.json'
        req.write_text(json.dumps(request))
        for op in (['preflight'] if error or preflight else ['preflight','render']):
            summary = root/f'{case}-{op}.json'
            proc = subprocess.run([cli,'--request',req,'--'+op,'--summary',summary,'--summary-file-only'],
                                  cwd=root,capture_output=True,timeout=60)
            msg = proc.stderr.decode() + (summary.read_text() if summary.exists() else '')
            assert proc.returncode>=0 and 'AddressSanitizer' not in msg and 'runtime error:' not in msg, msg[-800:]
            if error:
                assert proc.returncode and error in msg and not list((root/case).rglob('*.bmp')), msg[-1000:]
                return
            assert proc.returncode==0, msg[-1000:]
            report = json.loads(summary.read_text())
        assert len(report['object_audit'])==38
        if preflight:
            return report['spectral_transport']
        assert report['spectral_execution']['film_threads']<=workers
        hits = {row['object_id']:row['primary_hit_pixels'] for row in report['object_audit']}
        assert hits['first'] and hits['second']
        return (root/case/'frames/frame_0000.bmp').read_bytes()

    result = run('serial')
    assert run('bands',workers=2)==result
    assert run('reverse',workers=2,reverse=True)==result
    black = dict(object_id='panel18',model='diffuse',reflectance=[[380,0],[780,0]])
    assert run('paint',extra=[black])!=result
    run('stale',extra=[dict(black,object_id='gone')],error='gone')
    run('duplicate',extra=[glasses[0]],error='spectral')
    run('limit',extra=[dict(black,object_id=f'panel{i}') for i in range(31)],error='spectral')
    metadata = run('graph',graphs=32,preflight=True)
    assert len(metadata['authored_graph_dielectric_f0'])==32
    run('excess',graphs=33,error='panel32')
    override = dict(object_id='panel32',model='opaque_dielectric',f0=.12)
    proof = run('override',graphs=33,extra=[override],preflight=True)
    assert len(proof['authored_graph_dielectric_f0'])==32 and proof['opaque_dielectric_f0']=={'panel32':.12}
    print('PASS late glass, ID order, worker replay, native reuse, distinct overrides, graph and profile limits')


if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli',type=Path,required=True)
    with tempfile.TemporaryDirectory() as tmp:
        qualify(Path(tmp),parser.parse_args().cli.resolve())
