"""Offline worker parity and receipt checks on three tiny, moving, pinned poses."""
import argparse
import os
import shutil
from unittest.mock import patch
from pathlib import Path
import subprocess
import sys

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(REPO/'tools'))
from studio_still_batch import pack, read, run, sha, validate, verify, write


def reject(action):
    try:
        action()
    except (ValueError, FileNotFoundError):
        return
    raise AssertionError('unexpected acceptance')


def check(out, source, frames_pin, environment, spheres, cli, worker):
    out.mkdir()
    pre = out/'pre'
    subprocess.run([sys.executable,'-B',REPO/'tools/render_scene_frames.py',source,
                    '--frames-pin',frames_pin,'--cli',cli,'--out',pre,'--mode','glass_studio',
                    '--studio-environment',environment,'--studio-spheres',spheres,'--size','80','46',
                    '--start','0','--count','3','--studio-passes','1'],check=True)
    indices = [0,1,2]
    reject(lambda:pack(pre,indices,out/'refused',frames_pin))
    root = out/'worker'
    pin = pack(pre,indices,root,frames_pin,poses=True)
    manifest = read(root/'batch.json')
    assert len({row['origin']['runtime'] for row in manifest['rows']})==3
    assert len(list((root/'assets').rglob('*.json')))==1
    command = [worker,'studio-local','--message','batch.json','--pin','0'*64,'--render-cli',cli]
    assert subprocess.run(command,cwd=root).returncode==2
    assert not (root/'receipt.json').exists() and not list(root.rglob('*.bmp'))
    digest = read(pre/'inputs.json')['render_context']['digest']
    assert manifest['context_sha256'] == digest == sha(root/'config/identity.json')
    contrary = out/'contrary'
    (contrary/'config').mkdir(parents=True)
    (contrary/'data/runtime').mkdir(parents=True)
    for key in ('animation_config.json', 'scene_config.json'):
        (contrary/'data/runtime'/key).write_text('{}')
    direct = out/'direct'
    shutil.copytree(root,direct)
    native = [cli,'--studio-poses','--preflight','0']
    for name in ('config/scene_config.json','config/materials/default.json','config/identity.json',
                 'config/materials/extra.json','data/runtime/animation_config.json'):
        damaged = out/('bad-'+Path(name).name)
        shutil.copytree(root,damaged)
        path = damaged/name
        path.parent.mkdir(exist_ok=True,parents=True)
        path.write_text('{}')
        reject(lambda:validate(damaged,pin))
        for args in (native, [*command[:5],pin,*command[6:]]):
            assert subprocess.run(args,cwd=damaged,capture_output=True).returncode==2
        assert not (damaged/'preflight_0.json').exists()
    with patch.dict(os.environ,RAY_TRACING_PROGRAM_ROOT=str(contrary.resolve()),
                    RAY_TRACING_PINNED_MATERIAL_COUNT='8'):
        receipt = run(root,pin,cli,worker=worker)
        direct_doc = verify(direct,pin,run(direct,pin,cli))
    assert [r['bmp'] for r in direct_doc['rows']] == [r['bmp'] for r in read(root/'receipt.json')['rows']]
    assert direct_doc['context_sha256'] == digest
    doc = verify(root,pin,receipt)
    assert doc['context_sha256'] == digest
    for i in indices:
        for op in ('preflight','render'):
            assert read(root/f'{op}_{i}.json')['context_sha256'] == digest
    default = root/'config/animation_config.json'
    saved_default = default.read_bytes()
    default.write_bytes(saved_default+b' ')
    reject(lambda:verify(root,pin,receipt))
    default.write_bytes(saved_default)
    assert doc['worker']==sha(worker) and doc['cli']==sha(cli)
    assert [r['index'] for r in doc['rows']]==indices
    assert len({r['bmp'] for r in doc['rows']})==3
    # Use original absolute scene paths, independent launches, no batch invocation.
    for row in doc['rows']:
        i = row['index']
        subprocess.run([cli,'--request',pre/f'request_{i}.json','--render',
                        '--summary',pre/f'render_{i}.json','--summary-file-only'],
                       check=True,cwd=pre,stdout=subprocess.DEVNULL,timeout=60)
        assert sha(pre/row['path'])==row['bmp']
        print(i,row['bmp'])
    a,b = (root/r['path'] for r in doc['rows'][:2])
    original = a.read_bytes()
    a.write_bytes(b.read_bytes())
    reject(lambda:verify(root,pin,receipt))
    a.unlink()
    reject(lambda:verify(root,pin,receipt))
    a.write_bytes(original)
    proof = root/'receipt.json'
    saved = proof.read_bytes()
    write(proof,dict(doc,context_sha256='0'*64))
    reject(lambda:verify(root,pin,sha(proof)))
    write(proof,dict(doc,rows=doc['rows'][::-1]))
    reject(lambda:verify(root,pin,sha(proof)))
    proof.write_bytes(saved)
    extra = root/'render_777.json'
    extra.write_text('{}')
    reject(lambda:verify(root,pin,receipt))
    extra.unlink()
    wrong = out/'wrong-camera'
    pack(pre,indices,wrong,frames_pin,poses=True)
    path = wrong/'request_1.json'
    q = read(path)
    q['inspection']['camera_zoom'] *= 0.98
    write(path,q)
    changed = read(wrong/'batch.json')
    changed['files'][path.name] = sha(path)
    write(wrong/'batch.json',changed)
    reject(lambda:validate(wrong,sha(wrong/'batch.json')))
    bad = out/'material-change'
    pack(pre,indices,bad,frames_pin,poses=True)
    path = bad/'scene_1.json'
    scene = read(path)
    scene['extensions']['ray_tracing']['authoring']['object_materials'][0]['object_color'] ^= 1
    write(path,scene)
    manifest['files'][path.name] = manifest['rows'][1]['origin']['runtime'] = sha(path)
    write(bad/'batch.json',manifest)
    reject(lambda:validate(bad,sha(bad/'batch.json')))
    assert verify(root,pin,receipt)==doc
    print('PASS independent poses, one mesh, native producer binding, wrong pin, swapped/missing BMP, reordered rows, material change')
    print('batch',pin,'receipt',receipt)


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('out','source','environment','spheres','cli','worker'):
        parser.add_argument('--'+name,type=lambda p:Path(p).resolve(),required=True)
    parser.add_argument('--frames-pin',required=True)
    check(**vars(parser.parse_args()))
