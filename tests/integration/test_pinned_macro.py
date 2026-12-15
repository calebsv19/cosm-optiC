"""Exercise a real fixed-view derivative, its independent parent and native audit."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO/'tools'))
from render_scene_frames import digest
from spectral_scene_inputs import Observations
from spectral_room_testbench import scene_root, plane, v


def refuse(action, fragment):
    try:
        action()
    except ValueError as exc:
        assert fragment in str(exc), exc
        return
    raise AssertionError('accepted invalid derivative')


def check(args, temp):
    parent, child = temp/'original', temp/'view'
    shutil.copytree(args.parent, parent)
    shutil.copytree(args.child, child)
    pair = (parent, args.parent_pin)
    report = child/'frames.json'
    data = report.read_bytes()
    obs = Observations(child, args.pin, digest, pair)
    size = obs.dimensions(None, temp)
    obs.frame(0, rgb=True)
    refuse(lambda: obs.dimensions([size[0]+1,size[1]], temp), 'sealed macro dimensions')
    refuse(lambda: obs.dimensions(None, parent), 'outside macro parent')
    refuse(lambda: Observations(child,args.pin,digest), '--macro-parent')
    refuse(lambda: Observations(child,args.pin,digest,(parent,'0'*64)), 'wrong frame report')
    refuse(lambda: Observations(parent,args.parent_pin,digest,pair), '--macro-parent')

    for change, reason in [('near','near plane'), ('camera','changed parent'),
                           ('binding','macro target'), ('source_pin','source pin'),
                           ('observation','changed parent')]:
        doc = json.loads(data)
        macro = doc['origin']['macro']
        if change == 'near':
            macro['eye_from_aim_m'] = [0,0.01,0.02]
        elif change == 'camera':
            macro['aim_offset_m'][0] += 0.001
        elif change == 'observation':
            doc['frames'][0]['camera'] = '0'*64
        else:
            macro[change] = '0'*64
        report.write_text(json.dumps(doc))
        refuse(lambda: Observations(child,digest(report),digest,pair), reason)
    report.write_bytes(data)
    request = parent/obs.report['frames'][0]['request']
    request.write_bytes(request.read_bytes()+b' ')
    refuse(obs.verify, 'stale frame input')
    print('PASS independent parent, dimensions, binding, rehashed camera, clipped aim, stale dependency')


def audit(cli, temp):
    source = temp/'planes.json'
    source.write_text(json.dumps(scene_root([
        plane(name,(0,0,z),(1,0,0),(0,1,0),(0,0,1),2,2)
        for name,z in [('clipped',.15),('visible',0)]])))
    camera = temp/'camera.json'
    camera.write_text(json.dumps(dict(camera_position=v(0,-.01,.2),
                                      camera_look_at=v(0,0,0),camera_zoom=1)))
    out = temp/'planes'
    subprocess.run([sys.executable,'-B',REPO/'tools/render_scene_frames.py','--cli',cli,
                    '--mode','direct_light','--size','64','48','--render','--pose',source,camera,
                    '--out',out],check=True,timeout=60,capture_output=True)
    for stage in ('preflight','render'):
        rows = json.loads((out/f'{stage}_0.json').read_bytes())['object_audit']
        counts = {a['object_id']:a['primary_hit_pixels'] for a in rows}
        assert counts['clipped'] == 0 and counts['visible'] == 64*48, counts
    print('PASS ordinary authored camera admits both planes and counts only unclipped primary hits')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('child', type=Path)
    parser.add_argument('pin')
    parser.add_argument('parent', type=Path)
    parser.add_argument('parent_pin')
    parser.add_argument('--cli', required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as root:
        check(args, Path(root))
        audit(args.cli.resolve(), Path(root))
