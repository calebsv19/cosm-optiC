"""Exercise the offline planner against a local sampled scene and trajectory."""
import json
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from workshop_camera_detail import CameraDetail,MIB


def reject(fn):
    try:
        fn()
    except (ValueError,MemoryError):
        return
    raise AssertionError('Expected rejection')


def exercise(source, path):
    scene=json.loads(source.read_bytes())
    original=json.dumps(scene)
    route=json.loads(path.read_bytes())
    planner=CameraDetail(scene,source.parent)
    requests=[dict(inspection=f['camera'],render=dict(width=route['width'],height=route['height']))
              for f in route['frames']]
    previous=None
    for i,req in enumerate(requests):
        r=planner.frame(req,previous,requests[i+1:i+3])
        union=(previous or {}).get('resources',{})|r['resources']
        assert r['stage_bytes']==sum(union.values())<=128*MIB
        assert len(union)<=2048 and r['bytes']<=98*MIB
        assert r['levels']==route['frames'][i]['levels']
        previous=r
    assert original==json.dumps(scene)
    reject(lambda: CameraDetail(scene,source.parent,4096,0).frame(requests[0]))
    reject(lambda: planner.frame(requests[0],dict(previous,resources={})))
    requests[0]['inspection']['camera_zoom']=0
    reject(lambda: planner.frame(requests[0]))
    print('PASS camera demand, union accounting, immutable input and fallback',len(requests))


if __name__=='__main__':
    exercise(*map(Path,sys.argv[1:]))
