"""Deterministic admission tests with a private UV3 scene and its request."""
import json,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from workshop_residency import plan,MIB


def check(path,request):
    scene=json.loads(path.read_bytes())
    view=json.loads(request.read_bytes())
    args=scene,path.parent,view
    out,receipt=plan(*args,128*MIB)
    assert scene==json.loads(path.read_bytes())
    assert plan(*args,128*MIB)==(out,receipt)
    scene['objects'].reverse()
    assert plan(*args,128*MIB)[1]==receipt
    _,warm=plan(*args,receipt['bytes'],active=receipt)
    assert warm['stage_bytes']==receipt['bytes']
    assert warm['levels']==receipt['levels']
    try:
        plan(*args,receipt['bytes']-1,active=receipt)
    except MemoryError:
        pass
    else:
        raise AssertionError('active data cannot be evicted')
    print('PASS unchanged sources, order independence, exact warm budget and refusal')


if __name__=='__main__':
    check(*map(Path,sys.argv[1:]))
