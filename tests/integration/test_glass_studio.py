"""Bounded RGB preview, negative admission and Direct Light isolation."""
import argparse
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

REPO=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(REPO/'tools'))
from spectral_room_testbench import plane, scene_root, v


def check(root, cli):
    (root/'config').symlink_to(REPO/'config')
    asset='asset_sphere_64x32'
    mesh=REPO/'tests/fixtures/mesh_asset_runtime_spheres/assets/mesh_assets'/f'{asset}.runtime.json'
    def body(key,x):
        return dict(object_id=key,object_type='mesh_asset_instance',space_mode_intent='3d',
                    dimensional_mode='full_3d',geometry_ref=dict(kind='mesh_asset',id=asset,variant='runtime_default'),
                    extensions=dict(line_drawing=dict(runtime_mesh_path=str(mesh))),
                    transform=dict(position=v(x,0,.22),rotation=v(0,0,0),scale=v(.18,.18,.21)),
                    flags=dict(visible=True,locked=False,selectable=True))
    scene=scene_root([plane('base',(0,0,0),(1,0,0),(0,1,0),(0,0,1),3,3),
                      body('amber',-.22),body('blue',.22)])
    scene['lights']=[dict(light_id='key',kind='sphere',position=v(-.5,-.6,1.4),radius=.12,
                          intensity=1.4,falloff_distance=6,color=dict(r=1,g=1,b=1),enabled=True,moving=False)]
    glass=dict(material_id=5,glass_transport_override=True,glass_ior=1.5,glass_thin_walled=False,
               glass_transmission=1,roughness=0,glass_absorption_distance=.4,alpha=.2)
    rows=[dict(object_id='base',material_id=0,object_color=0x888888,alpha=1),
          dict(glass,object_id='amber',object_color=0xffaa44),dict(glass,object_id='blue',object_color=0x2299ff)]
    scene['extensions']=dict(ray_tracing=dict(authoring=dict(object_materials=rows)))
    def run(case,*,preset=True,valid=True,render=None,change=None):
        doc=copy.deepcopy(scene)
        if change: change(doc,doc['extensions']['ray_tracing']['authoring']['object_materials'])
        (root/'scene.json').write_text(json.dumps(doc))
        q=dict(schema_version='ray_tracing_agent_render_request_v1',scene=dict(runtime_scene_path='scene.json'),
               render=dict(width=96,height=64,integrator_3d='direct_light'),run_id=case,
               inspection=dict(camera_position=v(0,-1.35,.81),camera_look_at=v(0,0,.2),camera_zoom=1.5),
               output=dict(root=case,overwrite=False))
        if preset:q['inspection']['preset']='glass_studio'
        q['render'].update(render or {})
        req=root/'request.json'
        req.write_text(json.dumps(q))
        for op in (['preflight','render'] if valid else ['preflight']):
            summary=root/f'{case}-{op}.json'
            proc=subprocess.run([cli,'--request',req,'--'+op,'--summary',summary,'--summary-file-only'],
                                cwd=root,capture_output=True,timeout=60)
            assert (proc.returncode==0)==valid and proc.returncode>=0, (case,proc.stderr)
            if not valid:
                assert not list((root/case).rglob('*.bmp'))
                return
            j=json.loads(summary.read_text())
            assert ('glass_studio' in j['inspection'])==preset
        if preset:
            assert 0<j['render_stats']['secondary_rays']<=96*64*20
        return (root/case/'frames/frame_0000.bmp').read_bytes()
    image=run('first')
    assert run('second')==image and run('unchanged',preset=False)!=image
    assert run('tint',change=lambda d,r:r[1].update(object_color=0xffffff))!=image
    run('four',render=dict(temporal_frames=4))
    for k,value in [('roughness',.25),('glass_transmission',.5),('glass_thin_walled',True)]:
        run(k,valid=False,change=lambda d,r:r[1].update({k:value}))
    run('overlap',valid=False,change=lambda d,r:d['objects'][2]['transform']['position'].update(x=0))
    for i,bad in enumerate([dict(temporal_frames=5),dict(integrator_3d='disney_v2'),
                            dict(frame_count=2),dict(denoise_enabled=True),dict(width=3000,height=2000)]):
        run('bad'+str(i),valid=False,render=bad)
    print('PASS glass_studio replay, bounded rays, tint, four passes, overlap and unsupported request refusal')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--cli',type=Path,required=True)
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp),parser.parse_args().cli.resolve())
