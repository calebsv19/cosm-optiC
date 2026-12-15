"""Exercise explicit preview and spectral delivery from the same two sealed RGB views."""
import argparse
from fractions import Fraction
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from test_deliver_scene_frames import REPO, fixture, write, digest
from test_spectral_scene_inputs import glass_fixture, refuse
from render_range_receipt import validated_range


def check(tmp,cli):
    root = tmp/'source'
    report = fixture(root)
    doc,native = glass_fixture()
    for obj in doc['objects'][1:]:
        line = obj['extensions']['line_drawing']
        mesh = Path(line['runtime_mesh_path'])
        shutil.copyfile(mesh,root/mesh.name)
        report['files'][mesh.name] = digest(root/mesh.name)
        line['runtime_mesh_path'] = mesh.name

    def seal():
        for name,obs in report['observations'].items():
            obs['state'] = obs['runtime'] = report['files'][name] = write(root/name,doc)
        return write(root/'frames.json',report)

    pin = seal()
    studio = ['--mode','glass_studio','--studio-exposure-ev','1','--studio-passes','2']
    v3 = ['--mode','disney_v3_spectral','--derive-glass']
    flags = ['--replace-inspection','--rgb-anchors']

    def run(*args,fail=None):
        out = tmp/str(len(list(tmp.iterdir())))
        cmd = [sys.executable,'-B',REPO/'tools/deliver_scene_frames.py',root,'--frames-pin',pin,
               '--cli',cli,'--out',out,'--rate','24000/1001',*args]
        p = subprocess.run(cmd,cwd=tmp,capture_output=True,text=True,timeout=90)
        if fail:
            assert p.returncode and fail in p.stderr and not (out/'delivery.json').exists(),p.stderr
            return
        assert p.returncode==0,p.stderr
        return out,json.loads(p.stdout)

    run('--size','48','32',fail='explicit --mode')
    run(*studio,fail='--replace-inspection')
    run(*v3,'--replace-inspection',fail='honey:')
    run(*v3,*flags,'--count','3',fail='invalid derivative')
    run(*studio,'--replace-inspection','--derive-glass',fail='requires disney_v3_spectral')
    out,proof = run(*studio,'--replace-inspection','--render')
    assert proof['native_projection']['1']['glass_studio']['camera_samples']==80*48*2
    profile = tmp/'cards.json'
    env = json.loads((REPO/'tests/fixtures/studio_environment/cove.json').read_bytes())
    write(profile,dict(env,receivers={'paper':.32},rotation_degrees=[-12,17]))
    moved,_ = run(*studio,'--replace-inspection','--studio-environment',profile,'--render')
    for index,angle in enumerate([-12,17]):
        receipt = json.loads((moved/'range'/f'render_{index}.json').read_bytes())['inspection']
        assert receipt['studio_environment']['rotation_degrees']==angle and receipt['studio_receiver_model']
    folder = moved/'range'
    source = validated_range(folder,Fraction(24000,1001))
    source['inputs']['studio_environment']['rotation_degrees'][1] = 18
    source['marker']['inputs_sha256'] = write(folder/'inputs.json',source['inputs'])
    altered = write(folder/'range.json',source['marker'])
    refuse(lambda:validated_range(folder,Fraction(24000,1001),altered),'wrong authored environment')
    out,proof = run(*v3,*flags,'--start','1','--workers','2','--size','64','36','--render')
    assert proof['count']==1 and proof['resources']==dict(max_workers=2)
    assert proof['native_projection']['1']['glass_ids']==['violet','honey']
    assert proof['projection']['source']['resources']==dict(max_workers=1)
    assert digest(root/'frames.json')==pin
    folder = out/'range'
    source = validated_range(folder,Fraction(24000,1001),proof['range_pin'])
    assert source['requests']['1']['bindings']['violet']=='explicit'
    inputs = source['inputs']
    inputs['delivery_projection']['options']['workers'] = 3
    marker = source['marker']
    marker['inputs_sha256'] = write(folder/'inputs.json',inputs)
    changed = write(folder/'range.json',marker)
    refuse(lambda:validated_range(folder,Fraction(24000,1001),changed),'CPU budget')
    native['roughness'] = .2
    pin = seal()
    run(*v3,*flags,fail='honey:')
    print('PASS glass studio, V3, explicit overrides, held source, rehashed budget and refused rough glass')


if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli',type=Path,required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        check(Path(folder),args.cli.resolve(strict=True))
