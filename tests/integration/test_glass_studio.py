"""Bounded RGB preview, negative admission and Direct Light isolation."""
import argparse
import copy
import json
from pathlib import Path
import struct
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
    def run(case,*,preset=True,valid=True,render=None,change=None,settings=None,preflight=False,workers=None):
        doc=copy.deepcopy(scene)
        if change: change(doc,doc['extensions']['ray_tracing']['authoring']['object_materials'])
        (root/'scene.json').write_text(json.dumps(doc))
        q=dict(schema_version='ray_tracing_agent_render_request_v1',scene=dict(runtime_scene_path='scene.json'),
               render=dict(width=96,height=64,integrator_3d='direct_light'),run_id=case,
               inspection=dict(camera_position=v(0,-1.35,.81),camera_look_at=v(0,0,.2),camera_zoom=1.5),
               output=dict(root=case,overwrite=False))
        if workers:q['resources']=dict(max_workers=workers)
        if preset:q['inspection']['preset']='glass_studio'
        q['inspection'].update(settings or {})
        q['render'].update(render or {})
        req=root/'request.json'
        req.write_text(json.dumps(q))
        for op in (['preflight','render'] if valid and not preflight else ['preflight']):
            summary=root/f'{case}-{op}.json'
            proc=subprocess.run([cli,'--request',req,'--'+op,'--summary',summary,'--summary-file-only'],
                                cwd=root,capture_output=True,timeout=60)
            assert (proc.returncode==0)==valid and proc.returncode>=0, (case,proc.stderr)
            assert b'runtime error:' not in proc.stderr and b'AddressSanitizer' not in proc.stderr, proc.stderr
            if not valid:
                if case in ('touch','too_close','intersect','inside'):
                    reason=proc.stderr.decode()+(summary.read_text() if summary.exists() else '')
                    assert 'amber' in reason and ('blue' in reason or case=='inside'),reason
                assert not list((root/case).rglob('*.bmp'))
                return
            j=json.loads(summary.read_text())
            assert ('glass_studio' in j['inspection'])==preset
        if preflight:
            return j
        if preset:
            if case=='many':
                assert len(j['object_audit'])==39
                assert all(obj['primary_hit_pixels'] for obj in j['object_audit'][-2:])
            for key,value in (settings or {}).items():
                if key=='camera_look_at':
                    assert j['inspection'][key]==value
                elif key=='studio_shadow_mode':
                    assert j['inspection'][key]==value and j['inspection']['studio_shadow_model']
                    ledger=j['render_trace_cost_ledger']
                    if ledger['enabled']:
                        policy=ledger['direct_light_visibility_policy']
                        samples=4 if (render or {}).get('temporal_frames',1)>1 else 8
                        assert policy['evaluated_samples']==samples*policy['source_evaluations']>0,policy
                        assert ledger['ray_class_counts']['direct_light_visibility']<=24*policy['evaluated_samples']
                elif key=='render_trace_cost_ledger_enabled':
                    assert j['render_trace_cost_ledger']['enabled']==value
                elif key=='studio_environment':
                    assert j['inspection'][key]==value and j['inspection']['studio_environment_model']
                elif key=='studio_spheres':
                    assert j['inspection'][key]==value
                    stats=j['scene_acceleration_trace_summary']
                    assert stats['studio_sphere_tests']>=stats['studio_sphere_hits']>0
                    assert (stats['blas_calls']>0)==(len(value)==1)
                else:
                    assert j['inspection']['glass_studio'][key]==value
            assert 0<j['render_stats']['secondary_rays']<=96*64*20
        pixels=(root/case/'frames/frame_0000.bmp').read_bytes()
        if workers:
            assert j['render_stats']['temporal_tile_scheduler_actual_workers']<=workers
            return pixels,j['scene_acceleration_trace_summary'],j['render_trace_cost_ledger']['ray_class_counts']
        return pixels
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
    assert run('defaults',settings=dict(studio_exposure_ev=0,studio_card_gain=1))==image
    assert run('bright',settings=dict(studio_exposure_ev=2))!=image
    assert run('no_cards',settings=dict(studio_card_gain=0))!=image
    for i,bad in enumerate([dict(studio_exposure_ev=7),dict(studio_card_gain=-1),
                            dict(studio_pixel_budget=2.5),dict(studio_card_gain='1')]):
        run('invalid'+str(i),valid=False,settings=bad)
    run('wrong_mode',valid=False,preset=False,settings=dict(studio_exposure_ev=1))
    env=json.loads((REPO/'tests/fixtures/studio_environment/cove.json').read_text())
    def lit(name,profile,**opts):
        return run(name,settings=dict(studio_environment=profile),**opts)
    def floating(doc, rows):
        del doc['objects'][0], rows[0]
    # Empty temporal tiles need the same directional sky as tiles with geometry.
    sky=lit('floating',env,change=floating,render=dict(width=192,height=96,temporal_frames=4))
    offset=struct.unpack_from('<I',sky,10)[0]
    for y in range(96):
        for x in (0,191):
            at=offset+4*(192*y+x)
            assert all(sky[at:at+3]), (x,y,sky[at:at+4])
    cove=lit('cove',env)
    assert cove==lit('zero',dict(env,receivers={'base':0},rotation_degrees=0))
    for i,bad in enumerate([{'amber':.5},{'unknown':1},{'base':False},{'base':1.01},{'base':-.1},{}]):
        lit('receiver_bad'+str(i),dict(env,receivers=bad),valid=False)
    for i,bad in enumerate([True,[],None,-360001,'20']):
        lit('angle_bad'+str(i),dict(env,rotation_degrees=bad),valid=False)

    def tilted(doc,rows):
        doc['objects'][0]=plane('base',(.12,.05,-.08),(1,0,0),(0,.96,.28),(0,-.28,.96),3,3)
        doc['objects'].append(plane('matte',(.7,.3,.4),(1,0,0),(0,0,1),(0,-1,0),.5,.8))
        rows.append(dict(rows[0],object_id='matte'))
    mirror=dict(env,receivers={'base':.55})
    a=lit('tilted',mirror,change=tilted)
    b=lit('tilted_matte',env,change=tilted)
    assert a!=b and a==lit('turn',dict(mirror,rotation_degrees=360),change=tilted)
    assert lit('visible_cards',dict(mirror,receiver_cards=1),change=tilted)!=a
    lit('excess',dict(mirror,receiver_cards=1.1),valid=False)
    lit('orphan',dict(env,receiver_cards=.1),valid=False)
    angle=23
    spun=lit('spun',dict(mirror,rotation_degrees=angle),change=tilted)
    assert a!=spun and spun==lit('manual',dict(mirror,cards=[
        dict(card,azimuth=card['azimuth']+angle) for card in env['cards']]),change=tilted)
    assert a==lit('seek',mirror,change=tilted)
    # Glass silhouettes from an independent receiver-free view. A black receiver
    # isolates the reflected contribution from changes in direct lighting.
    dark=dict(env,receiver=[0,0,0])
    plain=lit('matte_black',dark)
    bounce=lit('mirror_black',dict(dark,receivers={'base':1}))
    clear=lit('mask',dict(env,lower=[0,0,0],upper=[0,0,0]),change=floating)
    offset=struct.unpack_from('<I',plain,10)[0]
    def pixel(data,x,y):
        k=offset+4*(96*y+x)
        return data[k:k+3]
    through=direct=0
    for y in range(64):
        for x in range(96):
            if pixel(plain,x,y)==pixel(bounce,x,y): continue
            if pixel(clear,x,y)!=pixel(clear,0,y): through+=1
            else: direct+=1
    assert through>10 and direct>100,(through,direct)
    print('PASS receiver changes through glass and directly',through,direct)
    assert cove!=image and cove==lit('replay',env)
    assert cove!=lit('no_reflections',dict(env,reflection=0))
    assert cove!=lit('no_transmissions',dict(env,transmission=0))
    assert cove!=lit('black_receiver',dict(env,receiver=[0,0,0]))
    assert cove!=lit('sky',dict(env,cards=[]))
    assert cove!=lit('tilt',dict(env,cards=[dict(c,roll=90) for c in env['cards']]))
    lit('non_studio',env,preset=False,valid=False)
    for i,bad in enumerate([None,{},dict(env,unknown=True),dict(env,reflection=True),
                            dict(env,receiver=[0,5,0]),dict(env,upper=[0,1]),
                            dict(env,transmission=-1),dict(env,cards=env['cards']*3)]):
        lit('invalid_env'+str(i),bad,valid=False)
    for i,change in enumerate([dict(shape='disk'),dict(roll=361),dict(width=0),dict(height=161),
                               dict(intensity=65),dict(feather=0),dict(color=[0,0,'1']),
                               dict(elevation=-92),dict(extra=1)]):
        lit('invalid_card'+str(i),dict(env,cards=[dict(env['cards'][0],**change)]),valid=False)
    print('PASS deterministic studio environment, sky, receiver, both glass paths, tilt and invalid controls')
    sphere=dict(studio_spheres={'amber':1})
    def uniform(doc,rows):
        doc['objects'][1]['transform'].update(scale=v(.18,.18,.18))
    def rotated(doc,rows):
        uniform(doc,rows)
        doc['objects'][1]['transform'].update(rotation=v(.3,.5,.7))
    proxy=run('sphere',change=uniform,settings=sphere)
    assert proxy==run('turned',change=rotated,settings=sphere)
    assert proxy!=run('facets',change=rotated)
    run('anisotropic',valid=False,settings=sphere)
    run('other_preset',preset=False,valid=False,settings=sphere,change=uniform)
    for i,bad in enumerate([{},None,{'missing':1},{'base':1},{'amber':0},{'amber':.98},{'amber':'1'}]):
        run('bad_proxy'+str(i),valid=False,settings=dict(studio_spheres=bad),change=uniform)
    def opaque(doc,rows):
        uniform(doc,rows)
        rows[1]=dict(rows[0],object_id='amber')
    run('opaque_proxy',valid=False,settings=sphere,change=opaque)
    def coarse(doc,rows):
        uniform(doc,rows)
        obj=doc['objects'][1]
        obj['geometry_ref']['id']='asset_sphere_8x4'
        obj['extensions']['line_drawing']['runtime_mesh_path']=str(mesh).replace('64x32','8x4')
    run('coarse_mesh',change=coarse,preflight=True)
    run('coarse_proxy',valid=False,settings=sphere,change=coarse)
    def block(doc,rows):
        uniform(doc,rows)
        obj=doc['objects'][1]
        obj['geometry_ref']['id']='psg10_source_cube'
        obj['extensions']['line_drawing']['runtime_mesh_path']=str(
            REPO/'tests/fixtures/procedural_solid_graphs/source_cube.runtime.json')
    run('block_mesh',change=block)
    run('block_proxy',valid=False,settings=sphere,change=block)
    stable=dict(studio_shadow_mode='stable_disk',render_trace_cost_ledger_enabled=True)
    chord=dict(stable,studio_shadow_mode='stable_chord')
    def tiled(workers):
        return run(f'workers{workers}',change=uniform,settings=dict(chord,**sphere),
                   render=dict(temporal_frames=4),workers=workers)
    one=tiled(1)
    four=tiled(4)
    assert one==four,(one[1:],four[1:])
    print('PASS temporal tile reduction, route work and image parity across worker limits')
    run('bad_shadow',valid=False,settings=dict(studio_shadow_mode='unknown'))
    run('wrong_shadow',valid=False,preset=False,settings=stable)
    for count in range(1,5):
        run(f'disk{count}',settings=stable,render=dict(temporal_frames=count))
    assert run('chord',settings=chord)!=run('disk_again',settings=stable)
    assert run('chord_replay',settings=chord)==run('chord_plain',settings=dict(studio_shadow_mode='stable_chord'))

    # The central floor patch sees a point lamp through a slab. Doubling
    # thickness and absorption length together must preserve the image there.
    def slab(case,setting,thickness,length,second=None):
        def place(doc,rows):
            block(doc,rows)
            doc['objects'].pop()
            rows.pop()
            rows[1].update(glass_absorption_distance=length)
            doc['objects'][1]['transform'].update(position=v(0,.5,.5),scale=v(.5,thickness/1.1,.35))
            if second:
                extra=copy.deepcopy(doc['objects'][1])
                extra.update(object_id='far')
                extra['transform'].update(position=v(0,.76,.76))
                doc['objects'].append(extra)
                rows.append(dict(rows[1] if second=='glass' else rows[0],object_id='far'))
            doc['lights'][0].update(kind='point',radius=0,position=v(0,1,1))
        bmp=run(case,settings=dict(studio_shadow_mode=setting,camera_look_at=v(0,0,0)),change=place)
        offset=struct.unpack_from('<I',bmp,10)[0]
        step=struct.unpack_from('<H',bmp,28)[0]//8
        return [bmp[offset+(y*96+x)*step+k] for y in range(30,34) for x in range(46,50) for k in range(3)]
    a=slab('short','stable_chord',.1,.3)
    b=slab('long','stable_chord',.2,.6)
    c=slab('strong','stable_chord',.2,.3)
    assert max(abs(x-y) for x,y in zip(a,b))<=1 and sum(a)>sum(c)+50,(a,b,c)
    two=slab('split','stable_chord',.1,.3,'glass')
    blocked=slab('blocked','stable_chord',.1,.3,'opaque')
    assert max(abs(x-y) for x,y in zip(c,two))<=1 and sum(two)>sum(blocked)+50,(c,two,blocked)
    assert slab('floor_short','stable_disk',.1,.3)==slab('floor_long','stable_disk',.2,.3)
    print('PASS bounded fixed disk, independent replay and matched Beer ratios through sub-metre glass')
    def close_pair(doc,rows,x=.14):
        for obj in doc['objects'][1:]:
            obj['transform'].update(scale=v(.18,.18,.18),rotation=v(0,0,.04))
        doc['objects'][2]['transform']['position']['x']=x
    both=dict(studio_spheres={'amber':1,'blue':1})
    run('facet_gap',change=close_pair,preflight=True)
    run('proxy_touch',change=close_pair,settings=both,valid=False)
    run('proxy_gap',change=lambda d,r:close_pair(d,r,.140002),settings=both)
    print('PASS explicit analytic glass, rotation, partial selection, cube, coarse shell, gap and tangent')
    hd=dict(width=2560,height=1440)
    run('cost',valid=False,render=hd)
    budget=dict(studio_pixel_budget=3686400)
    j=run('larger',preflight=True,render=hd,settings=budget)
    assert j['inspection']['glass_studio']['secondary_ray_ceiling']==73728000
    run('work',valid=False,render=dict(hd,temporal_frames=3),settings=budget)
    def pair(doc,rows):
        # Anisotropic ellipsoids. Boxes and center-line projections overlap.
        for obj,sign in zip(doc['objects'][1:],(-1,1)):
            obj['transform'].update(scale=v(.4,.08,.21),position=v(.235*sign,.07*sign,.22))
    run('offset',change=pair)
    # Eye inside the AABB corner but clear of the mesh, then at its center.
    run('corner',settings=dict(camera_position=v(-.07,-.15,.22)),preflight=True)
    run('inside',valid=False,settings=dict(camera_position=v(-.22,0,.22)))
    for case,x in [('touch',.14),('too_close',.1400005),('intersect',.139)]:
        run(case,valid=False,change=lambda d,r:d['objects'][2]['transform']['position'].update(x=x))
    run('gap',change=lambda d,r:d['objects'][2]['transform']['position'].update(x=.140002))
    def striped(doc,rows):
        for i in range(36):
            key=f'strip{i}'
            doc['objects'].insert(1,plane(key,((i-18)*.04,0,.001),(1,0,0),(0,1,0),(0,0,1),.039,2))
            rows.append(dict(rows[0],object_id=key,object_color=0x222222 if i%2 else 0xdddddd))
    assert run('many',change=striped)!=image
    camera=root/'camera.json'
    camera.write_text(json.dumps(dict(camera_position=v(0,-1.35,.81),camera_look_at=v(0,0,.2),camera_zoom=1.5)))
    helper=[sys.executable,'-B',REPO/'tools/render_scene_frames.py',root/'scene.json','--cli',cli,
            '--size','96','64','--inspection',camera,'--studio-exposure-ev','1.5','--studio-card-gain','0',
            '--studio-pixel-budget','6144','--mode','glass_studio','--render','--out']
    subprocess.run(helper+[root/'helper'],capture_output=True,check=True,timeout=60)
    proof=json.loads((root/'helper/render_0.json').read_text())['inspection']['glass_studio']
    assert proof['studio_exposure_ev']==1.5 and proof['studio_card_gain']==0 and proof['studio_pixel_budget']==6144
    camera.write_text('{"studio_card_gain":1}')
    assert subprocess.run(helper+[root/'conflict'],capture_output=True,timeout=60).returncode>0
    assert not list((root/'conflict').rglob('*.bmp'))
    print('PASS 39 objects, offsets, contact margin, explicit film budget, exposure and cards')
    print('PASS glass_studio replay, bounded rays, tint, four passes, overlap and unsupported request refusal')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--cli',type=Path,required=True)
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp),parser.parse_args().cli.resolve())
