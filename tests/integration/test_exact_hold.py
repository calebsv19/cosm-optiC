"""Opt-in same-run copies on an eight-address, two-writer Disney V2 composition."""
import argparse
from copy import deepcopy
from fractions import Fraction
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(REPO/'tools'))
from pinned_exact_reuse import address_key, native_state
from render_range_receipt import validated_range
from render_scene_frames import digest
from spectral_scene_inputs import Observations
from test_pinned_graph_history import write
from test_spectral_scene_inputs import refuse


def read(path):
    return json.loads(path.read_bytes())


def check_keys(root,proof):
    inputs = proof['inputs']
    obs = Observations(Path(inputs['scene']),inputs['frames_pin'],digest)
    def make(i):
        _,_,origin,doc,_ = obs.frame_data(i,True)
        return [inputs,read(root/f'request_{i}.json'),doc,origin,read(root/f'preflight_{i}.json')]

    def key(args):
        config,q,doc,origin,summary = args
        sha = hashlib.sha256(json.dumps(q,indent=2).encode()).hexdigest()
        return address_key(config,q,sha,doc,origin,native_state(summary))

    template = make(0)
    expected = key(template)
    assert key(make(7))==expected and key(make(1))!=expected
    for path,value in (
        ((0,'cli_sha256'),'f'*64),((0,'render_context','digest'),'a'*64),
        ((1,'scene','runtime_scene_path'),'another.json'),((1,'inspection','light_intensity'),2),
        ((1,'inspection','camera_zoom'),.99),
        ((3,'runtime'),'b'*64),((3,'seconds'),[17,25]),
        ((4,'object_audit',0,'texture_seed'),127),((4,'evaluated_light','intensity'),7),
        ((4,'environment_lighting','background_brightness'),.23)):
        trial = deepcopy(template)
        obj = trial
        for name in path[:-1]:
            obj = obj[name]
        obj[path[-1]] = value
        assert key(trial)!=expected,path
    trial = deepcopy(template)
    trial[4].pop('prepared_score_v1',None)
    trial[3].pop('surface_history')
    refuse(lambda:key(trial),'omit --reuse-exact')
    for field,bad in (('start_frame',1),('normalized_t',-0.0),('denoise_enabled',0)):
        trial = deepcopy(template)
        trial[1]['render'][field] = bad
        refuse(lambda:key(trial),'native frame zero')
    for bad in (True,2):
        trial = deepcopy(template)
        trial[1]['resources']['max_workers'] = bad
        refuse(lambda:key(trial),'max_workers')
    trial = deepcopy(template)
    trial[1]['resources']['cpu_percent'] -= 1
    refuse(lambda:key(trial),'source mode or resources')
    trial = deepcopy(template)
    trial[4]['render']['camera_pixel_sampler'] = 'jittered'
    refuse(lambda:key(trial),'sampling')


def check(root,pin,tmp):
    proof = validated_range(root,Fraction(12),pin)
    assert proof['marker']['schema']=='optic_render_range_v3'
    check_keys(root,proof)
    refs = {5:4,6:1,7:0}
    for i,f in enumerate(proof['frames']):
        assert f['request_index']==i and Fraction(f['pts'])==Fraction(i,12)
        r = proof['requests'][str(i)]
        if i in refs:
            j = refs[i]
            assert r['reuse']==dict(source_index=j,source_image_sha256=f['sha256'],
                                    source_render_sha256=proof['requests'][str(j)]['render_sha256'])
            assert 'preflight_sha256' in r and not {'last_camera','render_sha256','render_diagnostics'} & r.keys()
            assert not (root/f'render_{i}.json').exists()
            assert not (root/f['path']).samefile(root/proof['frames'][j]['path'])
        else:
            assert 'render_sha256' in r and 'reuse' not in r

    def negative(change,reason):
        with tempfile.TemporaryDirectory(dir=tmp) as temp:
            out = Path(temp)/'range'
            shutil.copytree(root,out)
            path = out/'events.jsonl'
            rows = [json.loads(line) for line in path.read_text().splitlines()]
            marker = read(out/'range.json')
            event = next(r for r in rows if r.get('operation')=='reuse' and r['start']==6)
            change(out,event,rows,marker)
            path.write_text(''.join(json.dumps(r)+'\n' for r in rows))
            marker['events_sha256'] = digest(path)
            seal = write(out/'range.json',marker)
            refuse(lambda:validated_range(out,Fraction(12),seal),reason)

    for value in (True,1.,0,5,6,7):
        negative(lambda p,e,*_:e.update(source_index=value),'wrong exact reuse')
    for field in ('source_image_sha256','request_sha256','source_render_sha256','seconds','summary'):
        negative(lambda p,e,*_:e.update({field:'0'*64}),'wrong exact reuse')
    negative(lambda p,e,*_:e.update(context_sha256='f'*64),'mixed render context')
    negative(lambda p,e,r,m:m.update(schema='optic_render_range_v2'),'v3 marker')
    negative(lambda p,*_:shutil.copyfile(p/'render_1.json',p/'render_6.json'),'unexpected render evidence')
    def change_preflight(out,e,rows,marker):
        path = out/'preflight_6.json'
        summary = read(path)
        summary['object_audit'][0]['texture_seed'] += 1
        next(r for r in rows if r.get('summary')==path.name)['summary_sha256'] = write(path,summary)
    negative(change_preflight,'invalid render')
    def alter_bmp(out,mode):
        a,b = [out/proof['frames'][i]['path'] for i in (1,6)]
        b.unlink()
        if mode=='link':
            b.hardlink_to(a)
        elif mode=='alias':
            b.symlink_to(a)
        else:
            b.write_bytes(b'changed')
    for mode in ('link','alias','bytes'):
        negative(lambda p,*_:alter_bmp(p,mode),'changed image' if mode=='bytes' else 'independent')
    print('PASS direct-only references, seed, camera, light, runtime, build, controls, scope, aliases, PTS and event tamper')


if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('source',type=Path)
    parser.add_argument('--frames-pin',required=True)
    parser.add_argument('--cli',required=True,type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        tmp = Path(temp)
        common = [sys.executable,'-B',REPO/'tools/deliver_scene_frames.py',args.source.resolve(),
                  '--frames-pin',args.frames_pin,'--cli',args.cli.resolve(),'--render']
        for label,flags in [('full',[]),('held',['--reuse-exact'])]:
            result = subprocess.run([*common,'--out',tmp/label,*flags],cwd=tmp,text=True,capture_output=True,timeout=120)
            assert result.returncode==0,result.stderr
        assert digest(tmp/'full/movie.mov')==digest(tmp/'held/movie.mov')
        info = json.loads(result.stdout)
        assert info['launches']==dict(preflights=8,distinct=5,renders=5,copies=3)
        check(tmp/'held/range',info['range_pin'],tmp)
