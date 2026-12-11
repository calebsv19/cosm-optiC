"""Render one closed mesh with authored normals and face normals in each Disney integrator."""
import argparse
import json
import math
import tempfile
from pathlib import Path

from test_headless_spectral_native import bench, run
from optical_comparison_artifacts import bmp_rgba


def sharp_block(fixtures, asset_id):
    block = json.loads((fixtures/'procedural_solid_graphs/source_cube.runtime.json').read_bytes())
    block['asset_id'] = asset_id
    return block


def face_corners(mesh):
    corners = []
    for tri in mesh['triangles']:
        a,b,c = [[mesh['vertices'][tri[i]][axis] for axis in 'xyz'] for i in 'abc']
        u,v = [q-p for p,q in zip(a,b)], [q-p for p,q in zip(a,c)]
        n = [u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
        normal = dict(zip('xyz',[x/math.hypot(*n) for x in n]))
        corners.extend([dict(normal=normal,uv=[0,0],tangent=bench.v(0,0,0),
                             handedness=0,tangent_valid=False)] * 3)
    return dict(version=1,uv_set_id='block',corners=corners)


def qualify(root, cli):
    fixtures = bench.REPO / 'tests/fixtures'
    scene = json.loads((fixtures/'ppm_charcoal_lens_acceptance/scene_runtime.json').read_text())
    lens = next(o for o in scene['objects'] if o['object_id'] == 'glass_sphere')
    asset_id = 'asset_sphere_16x8'
    source = fixtures/'mesh_asset_runtime_spheres/assets/mesh_assets'/(asset_id+'.runtime.json')
    document = json.loads(source.read_text())
    mesh = document['mesh']
    lens['geometry_ref']['id'] = asset_id
    request = {'schema_version':'ray_tracing_agent_render_request_v2',
               'inspection':{'camera_position':bench.v(.2,-3,1.25),
                             'camera_look_at':bench.v(0,0,1.15),'camera_zoom':2,'secondary_diffuse_samples_3d':1,'transmission_samples_3d':1}}
    authored = scene['extensions']['ray_tracing']['authoring']['object_materials']
    idx = next(i for i,m in enumerate(authored) if m['object_id'] == 'glass_sphere')
    glass = authored[idx]
    metal = dict(object_id='glass_sphere',material_id=2,object_color=0xbababa,
                 roughness=.18,reflectivity=.85)
    for integrator, material in [('disney',metal),('disney',glass),('disney_v2',metal),
                                 ('disney_v2',glass),('disney_v3_spectral',metal),('disney_v3_spectral',glass)]:
        authored[idx] = material
        label = 'metal' if material is metal else 'glass'
        spectral = integrator == 'disney_v3_spectral'
        request['schema_version'] = 'ray_tracing_agent_render_request_v2' if spectral else 'ray_tracing_agent_render_request_v1'
        request['run_id'] = 'mesh-normals'
        request['render'] = dict(integrator_3d=integrator,width=20,height=16,start_frame=0,
                                 frame_count=1,temporal_frames=1,normalized_t=0,denoise_enabled=False)
        if spectral:
            request['inspection'].pop('transmission_samples_3d',None)
            request['inspection'].pop('secondary_diffuse_samples_3d',None)
            request['render'] = dict(integrator_3d=integrator, width=20, height=16)
            planes = [o for o in scene['objects'] if o['object_id'] in ('backdrop','receiver_floor')]
            scene = bench.scene_root(planes+[lens])
            scene['extensions'] = {'ray_tracing':{'spectral_transport_v1':{
                'quality_profile':'surface_path_v1','surface_path_v1':{
                    'samples':16,'max_depth':6,'seed':19,'linear_components':False,
                    'caustics':{'passes':0,'camera_fresnel':'split_first'},
                    'materials':[bench.material(o['object_id'],.5) for o in planes]+[
                        {'object_id':'glass_sphere','model':'smooth_glass'}],
                    'light':{'type':'area','origin_m':[-.3,-1.3,2.1],'axis_u':[1,0,0],
                             'axis_v':[0,1,0],'width_m':.55,'height_m':.3,
                             'spectrum':{'lines':[[450,1],[550,1],[650,1]]}}}}}}
            if material is metal:
                path = scene['extensions']['ray_tracing']['spectral_transport_v1']['surface_path_v1']
                path.pop('caustics')
                path['materials'][-1] = bench.material('glass_sphere',.85,'ggx',.18)
        images = []
        for mode in ('flat','smooth'):
            for key in ('normal_count','normals','normal_provenance'):
                mesh.pop(key,None)
            if mode == 'smooth':
                mesh.update(normal_count=mesh['vertex_count'], normals=mesh['vertices'],
                            normal_provenance='source')
            asset = root/f'sphere-{mode}.runtime.json'
            lens['extensions']['line_drawing']['runtime_mesh_path'] = str(asset)
            asset.write_text(json.dumps(document))
            name = f'{integrator}-{label}-{mode}'
            report, _ = run(root, cli, name, request, scene)
            assert report['integrator_3d']==integrator and report['diagnostics']=='ok'
            images.append(bmp_rgba(root/name/'output/frames/frame_0000.bmp')[2])
        assert images[0] != images[1], integrator+' ignored the sphere normals'
        print('PASS',integrator,label,'responds to authored normals')
        if material is metal:
            block = sharp_block(fixtures,asset_id)
            images = []
            for mode in ('flat','hard'):
                if mode == 'hard':
                    block['mesh']['surface_attributes'] = face_corners(block['mesh'])
                asset = root/f'block-{mode}.runtime.json'
                lens['extensions']['line_drawing']['runtime_mesh_path'] = str(asset)
                asset.write_text(json.dumps(block))
                name = f'{integrator}-block-{mode}'
                report, _ = run(root,cli,name,request,scene)
                assert report['diagnostics']=='ok'
                images.append(bmp_rgba(root/name/'output/frames/frame_0000.bmp')[2])
            assert images[0] == images[1], integrator+' rounded an authored hard edge'
            print('PASS',integrator,'hard block matches flat control pixel-for-pixel')



if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli',type=Path,required=True)
    parser.add_argument('--out', type=Path, help='Keep input scenes, native frames and receipts')
    args=parser.parse_args()
    if args.out:
        args.out.mkdir(parents=True,exist_ok=False)
        qualify(args.out.resolve(),args.cli.resolve())
        raise SystemExit(0)
    with tempfile.TemporaryDirectory(prefix='optic-integrator-normals-') as tmp:
        qualify(Path(tmp),args.cli.resolve())
