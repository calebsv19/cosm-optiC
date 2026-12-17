"""Compare a pinned, held-geometry studio range with ordinary single-address invocations."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from studio_still_batch import pack, run, verify, read, write, sha


def reject(call):
    try:
        call()
    except (ValueError,FileNotFoundError):
        return
    raise AssertionError('invalid batch accepted')


def check(root, source, pin, indices, cli, control):
    def prepare(name):
        folder = root/name
        seal = pack(source,indices,folder,pin,[96,54])
        return folder,seal

    target,seal = prepare('portable')
    bundle = root/'relocated'
    target.rename(bundle)
    start = time.monotonic()
    receipt = run(bundle,seal,cli)
    elapsed = time.monotonic()-start
    rows = verify(bundle,seal,receipt)['rows']
    assert [row['index'] for row in rows] == indices
    print('batch',seal,'receipt',receipt,'seconds',round(elapsed,3))
    print('payload bytes',sum((bundle/f).stat().st_size for f in read(bundle/'batch.json')['files'])
          +(bundle/'batch.json').stat().st_size)
    single,_ = prepare('single')
    start = time.monotonic()
    for row in rows:
        i = row['index']
        for op in ('preflight','render'):
            subprocess.run([control,'--request',f'request_{i}.json','--'+op,'--summary',
                            f'{op}_{i}.json','--summary-file-only'],cwd=single,check=True,
                           stdout=subprocess.DEVNULL,timeout=60)
        assert sha(single/row['path']) == row['bmp']
        print(i,row['bmp'])
    print('serial control seconds',round(time.monotonic()-start,3))
    reject(lambda: run(bundle,seal,cli))
    reject(lambda: verify(bundle,seal,'0'*64))
    (bundle/rows[-1]['path']).unlink()
    reject(lambda: verify(bundle,seal,receipt))
    first,second,last = indices[0],indices[1],indices[-1]

    def native(folder, addresses, ok):
        proc = subprocess.run([cli,'--studio-batch','--render',*map(str,addresses)],cwd=folder,
                              capture_output=True,timeout=60)
        assert proc.returncode>=0 and (proc.returncode==0)==ok,proc.stderr
        if not ok:
            assert not list(folder.rglob('*.bmp'))

    # Only camera differs at the middle address. Seek back with a new ID.
    camera,_ = prepare('camera')
    base = read(camera/f'request_{first}.json')
    for i in (second,last):
        path = camera/f'request_{i}.json'
        q = read(path)
        q['inspection'] = dict(base['inspection'])
        if i == second:
            q['inspection']['camera_zoom'] *= .9
        write(path,q)
    native(camera,[first,second,last],True)
    a,b,c = [sha(camera/f'output_{i}/frames/frame_0000.bmp') for i in (first,second,last)]
    assert a == c == rows[0]['bmp'] and b != a
    lighting,_ = prepare('lighting')
    for i in (second,last):
        path = lighting/f'request_{i}.json'
        q = read(path)
        q['inspection'] = dict(base['inspection'])
        if i == second:
            env = q['inspection']['studio_environment']
            q['inspection']['studio_environment'] = dict(env,rotation_degrees=env.get('rotation_degrees',0)+31)
        write(path,q)
    native(lighting,[first,second,last],True)
    a,b,c = [sha(lighting/f'output_{i}/frames/frame_0000.bmp') for i in (first,second,last)]
    assert a == c == rows[0]['bmp'] and b != a
    invalid,_ = prepare('invalid')
    native(invalid,[first,first],False)
    native(invalid,indices[::-1],False)
    native(invalid,list(range(17)),False)
    path = invalid/f'request_{last}.json'
    q = read(path)
    q['inspection']['studio_environment']['rotation_degrees'] = 'bad'
    write(path,q)
    native(invalid,indices,False)
    damaged,seal = prepare('damaged')
    (damaged/'scene.json').write_text('{}')
    reject(lambda: run(damaged,seal,cli))
    print('PASS native parity, camera and card A/B/A, relocation, altered scene, missing frame, order, bounds, invalid last')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('--frames-pin',required=True)
    parser.add_argument('--indices',nargs='+',type=int,required=True)
    parser.add_argument('--cli',type=Path,required=True)
    parser.add_argument('--control',type=Path)
    args = parser.parse_args()
    assert len(args.indices)>=3
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp),args.source,args.frames_pin,args.indices,args.cli.resolve(),(args.control or args.cli).resolve())
