"""Re-pin variants of the sealed two-coupon named_history/v1 fixture in isolation."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import shutil
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from pinned_graph_history import sample
from pinned_surface_history import identity
from render_scene_frames import digest
from spectral_scene_inputs import Observations, read_strict


def write(path, value):
    path.write_bytes(json.dumps(value,sort_keys=True,separators=(',',':'),allow_nan=False).encode())
    return digest(path)


def rebind(scene, obs, draw):
    obj = next(o for o in scene['objects'] if o['object_id']==draw)
    mat = next(m for m in scene['materials'] if m['material_id']==obj['material_ref']['id'])
    rows = scene['extensions']['ray_tracing']['authoring']['object_materials']
    row = next(m for m in rows if m['object_id']==draw)
    obs['objects'][draw]['material'] = identity([mat,row,obj['extensions']['ray_tracing']])
    obs['state'] = identity(obs['objects'])
    channel, = obs['channels']
    if draw==channel['target'][2]:
        channel['sampling'] = identity(sample(scene,draw))


def check(source, pin, root):
    original = Observations(source,pin,digest)
    samples = [original.frame(i,True)[2]['surface_history']['named_control'] for i in range(6)]
    assert [c['value'] for c in samples]==[.1,.5,.5,1.,.5,.1]
    assert samples[0]==samples[5] and samples[1]==samples[4] and samples[2]['tick_ms']==800
    assert len({s['active_graph'] for s in samples})==3

    def trial(change, reason, index=3):
        shutil.copytree(source,root,dirs_exist_ok=True)
        report = deepcopy(original.report)
        plan,base = deepcopy(original.graph_history)
        items = report['observations']
        scenes = {name:read_strict((root/'scenes'/name).read_bytes()) for name in items}
        name = report['frames'][index]['observation']
        change(report,plan,base,scenes,items[name],scenes[name])
        files = report['files']
        for key,scene in scenes.items():
            files['scenes/'+key] = items[key]['runtime'] = write(root/'scenes'/key,scene)
        files['scenes/source.json'] = report['source'] = report['parent'] = plan['source'] = write(root/'scenes/source.json',base)
        files['graph_keys.json'] = report['revision'] = report['recording'] = write(root/'graph_keys.json',plan)
        new_pin = write(root/'frames.json',report)
        try:
            view = Observations(root,new_pin,digest)
            view.frame(index,True)
        except ValueError as exc:
            assert reason and reason in str(exc),exc
        else:
            assert not reason,reason
            for i in range(6):
                view.frame(i,True)

    for key,val in dict(graph='Clay',control='patina',path='enamel.age',value=.75,
                        key_index=1,tick_ms=500,target=['tileB','mesh','tileB'],
                        active_graph='0'*64,authored_graph='0'*64,support='0'*64,
                        resources={},sampling='0'*64).items():
        reason = ('resources' if key in ('resources','sampling') else
                  'material target' if key=='support' else 'active graph' if key.endswith('_graph') else 'key or target')
        trial(lambda r,p,b,s,o,a:o['channels'][0].update({key:val}),reason)
    trial(lambda r,p,*_:p.update(graph='Clay'),'graph assignment')
    trial(lambda r,p,*_:p.update(path='enamel.age'),'disconnected')
    trial(lambda r,p,*_:p['keys_ms'][1].__setitem__(0,0),'invalid graph key')
    trial(lambda r,p,*_:p['keys_ms'][1].__setitem__(1,True),'invalid graph key')
    trial(lambda r,p,*_:p['observations_ms'].__setitem__(3,500),'observation set')
    trial(lambda r,p,b,s,o,a:o.update(seconds=[5,1]),'history time')
    trial(lambda r,p,b,s,o,a:o.update(channels=[]),'channel')
    trial(lambda r,p,b,s,o,a:a['extensions']['line_drawing']['layout_snapshot']
          ['namedGraphs']['Lake']['controls'][0].update(value=.4),'changed graph')
    def peer(r,p,b,s,o,a):
        sample(a,'tileB')['height_m'] = .02
        rebind(a,o,'tileB')
    trial(peer,'peer')

    def share(scene):
        left = sample(scene,'tileA')['channels']['height']
        right = sample(scene,'tileB')['channels']['height']
        assert left['sha256']==right['sha256'] and left['path']!=right['path']
        del scene['extensions']['shared_objects']['assets'][left['path']]
        left['path']=right['path']

    def swap(r,p,b,s,o,a):
        share(a)
        rebind(a,o,'tileA')
    trial(swap,'reassigned unchanged field')

    def shared(r,p,b,s,o,a):
        share(b)
        for name,scene in s.items():
            share(scene)
            rebind(scene,r['observations'][name],'tileA')
    trial(shared,None)
    print('PASS named graph identity, clock, key, value, support, peer and resource refusals')
    print('PASS equal-byte reassignment refused and explicitly shared source paths admitted')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('source',type=Path)
    parser.add_argument('--frames-pin',required=True)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(args.source.resolve(),args.frames_pin,Path(tmp)/'variant')
