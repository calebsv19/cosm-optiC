"""Native RGB delivery, trusted receipt and independent frame-pin controls."""
import argparse
from fractions import Fraction
import json
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(REPO/'tools'))
from pinned_surface_history import identity
from render_scene_frames import digest
from spectral_room_testbench import plane, scene_root, v
from test_pinned_rgb_range import write


def fixture(root):
    root.mkdir()
    report = dict(files={},frames=[],observations={})
    for i in range(2):
        name = f'pose{i}.json'
        scene = scene_root([plane('panel',(0,0,.04*i),(1,0,0),(0,1,0),(0,0,1),1,1)])
        sha = report['files'][name] = write(root/name,scene)
        report['observations'][name] = dict(runtime=sha,seconds=[i,20],state=sha,
                                             objects=dict(panel=dict(revision=str(i))))
        camera = dict(camera_position=v(.1*i,-1,.8),camera_look_at=v(0,0,0),camera_zoom=1.2)
        request = f'view{i}.json'
        q = dict(schema_version='ray_tracing_agent_render_request_v1',scene=dict(runtime_scene_path=name),
                 inspection=dict(camera,ambient_strength=.25,forward_decay=125),
                 render=dict(integrator_3d='direct_light',width=80,height=48),resources=dict(max_workers=1))
        key = report['files'][request] = write(root/request,q)
        report['frames'].append(dict(index=i,request=request,observation=name,request_sha256=key,camera=identity(camera)))
    return report


def check(tmp,cli):
    package = tmp/'bake'
    package.mkdir()
    root = package/'range'
    report = fixture(root)
    receipt = package/'receipt.json'
    plan = write(package/'plan.json',dict(label='test only'))
    pin = write(root/'frames.json',report)
    bake = dict(schema='scene_sequence_bake/v1',frames_pin=pin,plan_pin=plan)
    seal = write(receipt,bake)
    job = tmp/'runs'
    job.mkdir()

    def call(src,*flags,fail=None,out=None):
        out = out or job/str(len(list(job.iterdir())))
        cmd = [sys.executable,'-B',REPO/'tools/deliver_scene_frames.py',src,'--cli',cli,'--out',out,*flags]
        p = subprocess.run(cmd,cwd=job,text=True,capture_output=True,timeout=90)
        if fail is None:
            assert p.returncode==0,(p.stderr,p.stdout)
            return out,json.loads(p.stdout)
        assert p.returncode and fail in p.stderr,(p.stderr,p.stdout)
        return out

    call(root,fail='--frames-pin')
    call(root,'--frames-pin',pin,fail='--rate')
    call(root,'--frames-pin','0'*64,fail='wrong frame report pin')
    call(receipt,'--rate','24',fail='outside',out=package/'out')
    call(receipt,'--rate','24','--receipt-pin','0'*64,fail='wrong bake receipt')
    call(receipt,'--rate','24','--plan-pin','0'*64,fail='wrong bake plan')
    call(receipt,'--rate','24','--frames-pin','0'*64,fail='conflicting frames')
    write(package/'plan.json',dict(changed=True))
    call(receipt,'--rate','24',fail='wrong bake plan')
    write(package/'plan.json',dict(label='test only'))
    call(root,'--frames-pin',pin,'--rate','24','--context-pin','0'*64,fail='wrong render context')
    dry,info = call(root/'frames.json','--frames-pin',pin,'--rate','24')
    assert info['count']==2 and info['primary_pixels']==7680 and info['mode']=='direct_light'
    assert info['preflight'] and not info['movies'] and not list(dry.rglob('*.bmp'))
    assert not (dry/'range/range.json').exists()
    dest,result = call(receipt,'--receipt-pin',seal,'--plan-pin',plan,'--frames-pin',pin,'--rate','24','--render','--mp4')
    assert result['receipt_sha256']==seal and result['plan_pin']==plan
    assert result['range_pin']==digest(dest/'range/range.json')
    assert set(result['movies'])=={'movie.mov','movie.mp4'}
    for name,proof in result['movies'].items():
        assert digest(dest/name)==proof['sha256']
        movie = json.loads((dest/(name+'.json')).read_bytes())
        assert movie['all_pts_exact'] and movie['decoded'] and movie['duration']=='1/12'
        assert Fraction(movie['source']['frames'][1]['pts'])==Fraction(1,24)
    before = digest(dest/'delivery.json')
    call(root,'--frames-pin',pin,'--rate','24','--render',fail='File exists',out=dest)
    assert digest(dest/'delivery.json')==before and digest(receipt)==seal
    write(receipt,dict(bake,camera=dict(rate=[25,1])))
    call(receipt,'--rate','24',fail='stale bake rate')
    write(receipt,bake)
    scene = root/'pose1.json'
    old = scene.read_bytes()
    old_pin = digest(scene)
    report['files'][scene.name] = report['observations'][scene.name]['runtime'] = write(
        scene,dict(json.loads(old),schema_version=-1))
    call(root,'--frames-pin',write(root/'frames.json',report),'--rate','24',fail='schema version')
    scene.write_bytes(old)
    report['files'][scene.name] = report['observations'][scene.name]['runtime'] = old_pin
    # Force a native request error after planning. Keep earlier evidence and refuse completion.
    view = root/'view1.json'
    original = json.loads(view.read_bytes())
    invalid = dict(original,inspection=dict(original['inspection'],camera_zoom=-1))
    report['frames'][1]['camera'] = identity({k:v for k,v in invalid['inspection'].items() if k.startswith('camera_')})
    report['files'][view.name] = report['frames'][1]['request_sha256'] = write(view,invalid)
    failed = call(root,'--frames-pin',write(root/'frames.json',report),'--rate','24','--render',fail='native range failed')
    assert (failed/'range/preflight_0.json').exists() and not (failed/'delivery.json').exists()
    assert not list(failed.rglob('*.bmp')) and not (failed/'range/range.json').exists()
    report['frames'][1]['camera'] = identity({k:v for k,v in original['inspection'].items() if k.startswith('camera_')})
    for field,value,reason in [('width',82,'mixed'),('integrator_3d','disney_v2','mixed'),
                               ('integrator_3d','glass_studio','unsupported source mode')]:
        q = dict(original,render=dict(original['render'],**{field:value}))
        report['files'][view.name] = report['frames'][1]['request_sha256'] = write(view,q)
        call(root,'--frames-pin',write(root/'frames.json',report),'--rate','24',fail=reason)
    write(view,original)
    call(root,'--frames-pin',digest(root/'frames.json'),'--rate','24',fail='stale frame input')
    print('PASS source mode, actual preflight, explicit rate, exact RGB and H.264, stale input, output collision')


if __name__=='__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cli',type=Path,required=True)
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp),p.parse_args().cli.resolve())
