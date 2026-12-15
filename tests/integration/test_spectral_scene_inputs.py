"""Standalone glass projection regression with a saved profile and two distinct solids."""
import argparse
import copy
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO/'tools'))
from spectral_room_testbench import material, plane, scene_root, v
from spectral_scene_inputs import Observations, project, read_strict


def refuse(call, text):
    try:
        call()
    except ValueError as exc:
        assert text in str(exc), exc
    else:
        raise AssertionError(text)


def check(root, cli):
    asset = 'asset_sphere_64x32'
    mesh = REPO/'tests/fixtures/mesh_asset_runtime_spheres/assets/mesh_assets'/f'{asset}.runtime.json'
    def body(name, x):
        return dict(object_id=name, object_type='mesh_asset_instance', dimensional_mode='full_3d',
                    space_mode_intent='3d', transform=dict(position=v(x,0,.25), rotation=v(0,0,0),
                    scale=v(.16,.16,.22)), geometry_ref=dict(kind='mesh_asset',id=asset,variant='runtime_default'),
                    extensions=dict(line_drawing=dict(runtime_mesh_path=str(mesh))),
                    flags=dict(visible=True,locked=False,selectable=True))
    scene = scene_root([plane('paper',(0,.55,.48),(1,0,0),(0,0,1),(0,-1,0),2,1),
                        body('violet',-.22), body('honey',.22)])
    native = dict(object_id='honey', material_id=5, glass_transport_override=True,
                  glass_thin_walled=False, glass_transmission=1, roughness=0, glass_ior=1.39,
                  glass_absorption_distance=2, object_color=0xff8800, glass_absorption_color=0xffaa33)
    settings = dict(samples=8, max_depth=8, seed=21, linear_components=False,
                    materials=[material('paper',.68), dict(object_id='violet',model='smooth_glass',
                               glass='constant',ior=1.44,absorption_per_m=.2)],
                    light=dict(type='area',origin_m=[0,-.2,.9],axis_u=[1,0,0],axis_v=[0,-1,0],
                               width_m=.7,height_m=.45,spectrum=dict(continuum=[[380,.01],[780,.01]])))
    scene['extensions'] = dict(ray_tracing=dict(authoring=dict(object_materials=[
        dict(native,object_id='violet',glass_ior=2),native]),
        spectral_transport_v1=dict(quality_profile='surface_path_v1',surface_path_v1=settings)))
    def derive(anchors=True):
        return project(copy.deepcopy(scene),anchors,None,False)
    profile, sources = derive()
    assert sources == dict(violet='explicit',honey='rgb_anchors',paper='explicit')
    rows = profile['surface_path_v1']['materials']
    assert rows[1]['ior']==1.44 and rows[2]['ior']==1.39
    assert math.isclose(rows[2]['absorption_450_550_650_per_m'][0], -math.log(.2)/2)
    refuse(lambda:derive(False),'honey')
    for field, invalid in [('glass_thin_walled',True),('glass_ior',4),('roughness',.1),
                           ('glass_transmission',.7),('glass_transport_override',False),
                           ('glass_absorption_distance',0),('glass_absorption_color',True)]:
        before=native[field]
        native[field]=invalid
        refuse(derive,'honey')
        native[field]=before
    native['glass_interface_tint']=0xff0000
    refuse(derive,'glass_interface_tint')
    del native['glass_interface_tint']
    native['glass_absorption_color']=0xeeeeee
    assert derive(False)[1]['honey']=='native_scalar'
    native['glass_absorption_color']=0xffaa33
    refuse(lambda:read_strict('{"id":0,"id":1}'),'duplicate')
    scene_path=root/'editable.json'
    scene_path.write_text(json.dumps(scene))
    view=root/'camera.json'
    view.write_text(json.dumps(dict(camera_position=v(0,-1.3,.39),camera_look_at=v(0,0,.24),camera_zoom=1.6)))
    out=root/'proof'
    subprocess.run([sys.executable,'-B',REPO/'tools/render_scene_frames.py',scene_path,'--mode',
                    'disney_v3_spectral','--cli',cli,'--out',out,'--derive-glass','--rgb-anchors',
                    '--size','96','64','--inspection',view,'--render'],check=True)
    g=json.loads((out/'render_0.json').read_text())['spectral_transport']['smooth_glass']
    assert g['camera_transmissions']>0 and [r['object_id'] for r in g['objects']]==['violet','honey']
    assert json.loads(scene_path.read_text())==scene
    def sha(path):
        return hashlib.sha256(path.read_bytes()).hexdigest()
    report=root/'frames.json'
    report.write_text(json.dumps(dict(files={'editable.json':sha(scene_path)})))
    refuse(lambda:Observations(root,'0'*64,sha),'wrong frame report pin')
    scene_path.write_text('{}')
    refuse(lambda:Observations(root,sha(report),sha),'stale frame input')
    print('PASS mixed authoring, explicit precedence, Beer coefficients, stale input and refusals')


if __name__ == '__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--cli',type=Path,required=True)
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp),parser.parse_args().cli.resolve())
