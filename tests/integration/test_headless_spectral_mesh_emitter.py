"""Compare an unevenly triangulated emitter to its analytic rectangle."""
import argparse
import copy
import json
from pathlib import Path

from test_headless_spectral_thermal_surface import fixture, max_relative_error, probe
from test_headless_spectral_native import bench, run, save_profile


def replace_plane(scene, object_id, assets, *, flame=False):
    plane = next(obj for obj in scene['objects'] if obj['object_id'] == object_id)
    prim = plane['primitive']
    frame = prim['frame']
    axes = 'xyz'
    # An off-centre interior vertex gives all four triangles different areas.
    points = [(-.5,-.5),(.5,-.5),(.5,.5),(-.5,.5),(.19,-.32)]
    if flame:
        points = [(-.35,-.5),(.38,-.47),(.5,-.1),(.16,.23),
                  (.2,.57),(-.16,.32),(-.5,-.05),(0,-.17)]
    vertices = [{k: u*prim['width']*frame['axis_u'][k] +
                    v*prim['height']*frame['axis_v'][k] for k in axes} for u,v in points]
    n = len(points)-1
    tris = [dict(a=i,b=(i+1)%n,c=n,surface_group_id='surface') for i in range(n)]
    mesh = dict(vertices=vertices, triangles=tris, vertex_count=len(vertices), triangle_count=n)
    bounds = {name:{k:func(v[k] for v in vertices) for k in axes}
              for name,func in [('min',min),('max',max)]}
    asset = dict(schema_family='codework_geometry',schema_variant='mesh_asset_runtime_v1',
                 schema_version=1,asset_id=object_id,source_asset_id=object_id,
                 asset_type='solid_mesh',local_bounds=bounds,
                 topology_flags=dict(closed_volume=False,manifold_expected=True),mesh=mesh,
                 surface_groups=[dict(group_id='surface',semantic='surface',
                                      triangle_span=dict(start=0,count=n))],extensions={})
    assets.mkdir(exist_ok=True,parents=True)
    path = (assets/(object_id+'.runtime.json')).resolve()
    path.write_text(json.dumps(asset))
    plane.pop('primitive')
    plane.pop('locked_plane',None)
    plane.update(object_type='mesh_asset_instance', dimensional_mode='full_3d', space_mode_intent='3d',
                 geometry_ref=dict(kind='mesh_asset',id=object_id,variant='runtime_default'),
                 extensions=dict(line_drawing=dict(runtime_mesh_path=str(path))))


def qualify(root, cli):
    root.mkdir(parents=True)
    request,scene,profile=fixture()
    saved=save_profile(scene,profile)
    mesh=copy.deepcopy(saved)
    replace_plane(mesh,'heater',root/'assets/mesh_assets')
    for name,look in [('receiver',0),('camera',1)]:
        request['inspection']['camera_look_at']=bench.v(look,0,0)
        ref,_=run(root,cli,'plane-'+name,request,saved)
        hit,_=run(root,cli,'mesh-'+name,request,mesh)
        assert max_relative_error(probe(ref),probe(hit))<.02,(probe(ref),probe(hit))
        source=next(s for s in hit['spectral_transport']['sources'] if s['id']=='heater')
        assert abs(source['area_m2']-.36)<1e-7
    request['inspection']['camera_position']=bench.v(1.3,0,0)
    dark,_=run(root,cli,'back-dark',request,mesh)
    assert probe(dark)==[0,0,0]
    mesh['extensions']['ray_tracing']['spectral_transport_v1']['surface_path_v1']['surface_emission_v1']['two_sided']=True
    lit,_=run(root,cli,'back-lit',request,mesh)
    assert max_relative_error(probe(ref),probe(lit))<.02
    # A diffuse hardware face is 50 nm from the entry face of a closed
    # dielectric. A fixed 100 nm offset skips the entry after the bounce.
    q,contact,prof=fixture()
    path=prof['surface_path_v1']
    path.update(samples=128,max_depth=10)
    cube=(Path(__file__).resolve().parents[1]/'fixtures/procedural_solid_graphs/source_cube.runtime.json')
    pane=copy.deepcopy(mesh['objects'][1])
    pane['object_id']='pane'
    pane['geometry_ref']['id']='psg10_source_cube'
    pane['extensions']['line_drawing']['runtime_mesh_path']=str(cube)
    pane['transform'].update(position=bench.v(.007+.00000005,0,0),scale=bench.v(.01,2,2))
    contact['objects'].append(pane)
    path['materials'].append(dict(object_id='pane',model='smooth_glass'))
    path['caustics']={'passes':0}
    report,_=run(root,cli,'contact',q,save_profile(contact,prof))
    assert report['spectral_transport']['smooth_glass']['camera_transmissions']>0
    path['caustics']['passes']=1
    run(root,cli,'mixed-map',q,save_profile(contact,prof),render=False,valid=False)
    why=json.loads((root/'mixed-map/summary.json').read_bytes())['diagnostics']
    assert 'pane' in why and 'heater' in why and 'passes=0' in why, why
    print('PASS 50 nm hardware clearance and explicit mixed-source caustic ownership')
    print('PASS equal-area plane/mesh receiver and camera XYZ, stable ID, backface and two-sided emission')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli',required=True,type=Path)
    parser.add_argument('--output',required=True,type=Path)
    args=parser.parse_args()
    qualify(args.output.resolve(),args.cli.resolve(strict=True))
