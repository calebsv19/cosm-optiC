"""Re-pin negative controls against the simultaneous two-draw named history fixture."""
import argparse
from copy import deepcopy
from fractions import Fraction
from pathlib import Path
import shutil
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from render_scene_frames import digest
from spectral_scene_inputs import Observations
from test_pinned_graph_history import write


def read_all(root,pin):
    reader = Observations(root,pin,digest)
    rows = []
    for i in range(len(reader.report['frames'])):
        origin = reader.frame(i,True)[2]
        record = origin['surface_history']['named_tracks']
        assert record['recording']==reader.report['recording']
        for channel in record['channels']:
            assert Fraction(channel['tick_ms'],1000)==Fraction(*origin['seconds'])
        rows.append(record['channels'])
    return reader,rows


def check(root,pin,tmp):
    reader,rows = read_all(root,pin)
    assert rows[0]==rows[7] and rows[2]==rows[6]
    assert rows[1][0]['sampling']==rows[2][0]['sampling']
    assert rows[2][1]['sampling']==rows[3][1]['sampling']
    assert all(a['sampling']!=b['sampling'] for a,b in zip(rows[3],rows[4]))
    assert rows[4]!=rows[5] and all(a['sampling']==b['sampling'] for a,b in zip(rows[4],rows[5]))
    shutil.copytree(root,tmp)
    def refused(change, reason, i=3):
        report = deepcopy(reader.report)
        plan = deepcopy(reader.graph_history[0])
        obs = report['observations']
        item = obs[report['frames'][i]['observation']]
        change(plan,plan['tracks'],item['channels'],item,report['frames'])
        sha = write(tmp/'graph_keys.json',plan)
        report['revision']=report['recording']=report['files']['graph_keys.json']=sha
        try:
            Observations(tmp,write(tmp/'frames.json',report),digest).frame(i,True)
        except ValueError as exc:
            assert reason in str(exc),exc
        else:
            raise AssertionError(reason)
    refused(lambda p,t,*_:t.reverse(),'unordered')
    refused(lambda p,t,*_:t.insert(0,t[0]),'duplicate')
    refused(lambda p,t,*_:t[1].update(path=t[0]['path']),'duplicate control path')
    refused(lambda p,t,*_:t[0].update(graph=t[2]['graph']),'assignment')
    refused(lambda p,t,*_:t[0]['keys_ms'][0].__setitem__(0,1),'missing initial')
    for bad in (False,0.,-1):
        refused(lambda p,*_:p['observations_ms'].__setitem__(0,bad),'observation times')
        refused(lambda p,t,*_:t[0]['keys_ms'][0].__setitem__(0,bad),'key order')
    refused(lambda p,t,c,*_:c[0]['controls'].reverse(),'key or target')
    refused(lambda p,t,c,*_:c[0]['controls'][0].update(key_index=0),'key or target')
    refused(lambda p,t,c,*_:c[0]['controls'][0].update(value=.95),'key or target')
    refused(lambda p,t,c,*_:c[0].update(tick_ms=1200.),'key or target')
    refused(lambda p,t,c,*_:c[0].update(target=c[1]['target']),'key or target')
    refused(lambda p,t,c,*_:c.pop(),'channel count')
    refused(lambda p,t,c,*_:c.reverse(),'held controls')
    refused(lambda p,t,c,*_:c[0].update(active_graph=rows[2][0]['active_graph']),'active graph')
    refused(lambda p,t,c,*_:c[1].update(sampling=rows[0][1]['sampling']),'held controls')
    refused(lambda p,t,c,o,*_:o.update(runtime='0'*64),'history response',5)
    refused(lambda p,t,c,o,f:f[3].update(observation=f[2]['observation']),'address')
    print('PASS draw and scene holds, reverse, simultaneous edits, ordering, stale swaps and clocks')


def limits(large, exact):
    _,rows=read_all(large,digest(large/'frames.json'))
    assert len(rows)==257 and max(r[0]['controls'][0]['key_index'] for r in rows)==32
    _,rows=read_all(exact,digest(exact/'frames.json'))
    assert [r[0]['tick_ms'] for r in rows]==[2**53,2**53+1,2**53+1,2**53]
    assert [r[0]['controls'][0]['key_index'] for r in rows]==[0,1,1,0]
    print('PASS 257 requests, 33 keys, adjacent integer milliseconds above float precision')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('source',type=Path)
    p.add_argument('--frames-pin',required=True)
    p.add_argument('--limits',type=Path,nargs=2,metavar=('LARGE','EXACT'))
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        check(args.source.resolve(),args.frames_pin,Path(folder)/'negative')
    if args.limits:
        limits(*(a.resolve() for a in args.limits))
