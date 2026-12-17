"""Offline named-field parity on two pinned, preflighted studio ranges."""
from pathlib import Path
import argparse
import shutil
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'tools'))
from studio_still_batch import pack, read, run, sha, validate, verify, write


def refused(call, label):
    try:
        call()
    except (ValueError, FileNotFoundError) as exc:
        print('REFUSED', label, str(exc)[:140])
        return
    raise AssertionError(label)


def qualify(pre, out, pin, cli, worker, indices, poses):
    out.mkdir()
    stage = out/'stage'
    seal = pack(pre, indices, stage, pin, poses=poses)
    root = out/'relocated'/'bundle'
    root.parent.mkdir()
    stage.rename(root)
    receipt = run(root, seal, cli, worker=worker)
    doc = verify(root, seal, receipt)
    batch = read(root/'batch.json')
    images = [name for name in batch['files'] if name.startswith('assets/surface_fields/')]
    assert len(images) >= 3 and [r['index'] for r in doc['rows']] == indices
    for item in doc['rows']:
        i = item['index']
        request = pre/f'request_{i}.json'
        control = out/f'single-{i}'
        control.mkdir()
        request = Path(shutil.copyfile(request, control/request.name))
        subprocess.run([cli,'--request',request,'--render','--summary','result.json',
                        '--summary-file-only'],cwd=control,check=True,timeout=90,stdout=subprocess.DEVNULL)
        original = read(control/'result.json')
        actual = read(root/f'render_{i}.json')
        assert original['object_audit'] == actual['object_audit']
        assert original['prepared_score_v1'] == actual['prepared_score_v1']
        assert actual['render_stats']['temporal_tile_scheduler_actual_workers'] == 1
        assert sha(control/item['path']) == item['bmp']
        print('MATCH', i, item['bmp'], actual['prepared_score_v1'])
    print('PINS', seal, receipt, 'images', len(images))
    return root, doc['rows'][0]['bmp']


def damage(root, out):
    # Work only on a scratch copy. Recompute local file pins to exercise semantic joins.
    shutil.copytree(root, out)
    manifest = out/'batch.json'
    batch = read(manifest)
    seal = sha(manifest)
    p = out/next(name for name in batch['files'] if name.endswith('.png'))
    saved = p.read_bytes()
    p.unlink()
    refused(lambda: validate(out,seal), 'missing field')
    p.write_bytes(saved+b'x')
    refused(lambda: validate(out,seal), 'changed field')
    p.write_bytes(saved)
    scene = out/'scene_0.json'
    def changed(doc, label):
        write(scene,doc)
        batch['rows'][0]['origin']['runtime'] = batch['files'][scene.name] = sha(scene)
        write(manifest,batch)
        refused(lambda: validate(out,sha(manifest)),label)
    doc = read(root/scene.name)
    a,b = [o['extensions']['ray_tracing']['surface_sampling']['channels'] for o in doc['objects']]
    a['base_color'],b['base_color'] = b['base_color'],a['base_color']
    changed(doc,'cross-wired channel including valid digest')
    doc = read(root/scene.name)
    doc['objects'][0]['extensions']['line_drawing']['surface_field_source']['path'] = '../support.json'
    changed(doc,'escaped support')
    doc = read(root/scene.name)
    doc['extensions']['ray_tracing']['authoring']['object_materials'][0]['roughness'] = 0.1234
    changed(doc,'rebound material')
    bindings = batch['rows'][0]['field_objects']
    a,b = bindings.keys()
    bindings[a],bindings[b] = bindings[b],bindings[a]
    changed(read(root/scene.name),'swapped draw observations')


def main(args):
    args.out.mkdir()
    for label, pre, pin, pair, poses in [
        ('mixed',args.mixed,args.mixed_pin,[2,3],False),
        ('panels',args.panels,args.panels_pin,[1,2],True)]:
        root,_ = qualify(pre,args.out/label,pin,args.cli,args.worker,[0,7],poses)
        if not poses:
            qualify(pre,args.out/'address-zero',pin,args.cli,args.worker,[0],False)
        if poses:
            damage(root,args.out/'damaged')
        refused(lambda:pack(pre,pair,args.out/(label+'-split'),pin,poses=True),'material change')
        frames = [qualify(pre,args.out/f'{label}-{i}',pin,args.cli,args.worker,[i],False)[1]
                  for i in pair]
        assert frames[0] != frames[1], label
        print('FIELD RESPONSE', label, 'PASS')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('mixed','panels','out','cli','worker'):
        parser.add_argument('--'+name,type=lambda p:Path(p).resolve(),required=True)
    for name in ('mixed-pin','panels-pin'):
        parser.add_argument('--'+name,required=True)
    main(parser.parse_args())
