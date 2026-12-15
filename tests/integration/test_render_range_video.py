"""Real local range encode, replay and closed failure cases."""
import argparse
from fractions import Fraction
import json
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(REPO/'tools'))
from render_range_receipt import validated_range
from render_range_video import deliver
from render_range_crop import review
from render_scene_frames import digest
from spectral_room_testbench import scene_root, plane, v


def refuse(fn):
    try:
        fn()
    except (ValueError, OSError):
        return
    raise AssertionError('unexpected range admission')


def check_crop(movie, rate):
    out = movie.with_suffix('.crop')
    seal = digest(movie.with_suffix(movie.suffix+'.json'))
    window = [3, 5, 61, 37]
    pin = review(movie, seal, window, out)
    assert review(movie, seal, window, out, True) == pin
    data = json.loads((out/'review.json').read_bytes())
    frames = data['frames']
    assert [Fraction(f['pts']) for f in frames] == [i/rate for i in range(3)]
    assert all(f['seconds'] is None for f in frames)
    assert frames[1]['sha256'] == frames[2]['sha256']
    refuse(lambda: review(movie, '0'*64, window, out, True))
    refuse(lambda: review(movie, seal, window, out))
    refuse(lambda: review(movie, seal, [0,0,81,1], out.parent/'outside'))
    refuse(lambda: review(movie, seal, [4,5,61,37], out, True))
    image = out/frames[2]['path']
    image.write_bytes(image.read_bytes()+b'changed')
    refuse(lambda: review(movie, seal, window, out, True))
    print('PASS lossless odd pixel crop, hold, PTS, changed window, pin, bounds and byte checks')


def pairs(root, cli, source, encoder):
    a,b = root/'a.json',root/'b.json'
    for i,path in enumerate((a,b)):
        path.write_text(json.dumps(dict(camera_position=v(i*.4,-2,1),
                                        camera_look_at=v(0,0,0),camera_zoom=1.3)))
    args = [sys.executable,'-B',REPO/'tools/render_scene_frames.py','--cli',cli,
            '--mode','direct_light','--size','80','48','--render',
            '--pose',source,a,'--pose',source,b,'--pose',source,b]
    dst = root/'pairs'
    p = subprocess.run(args+['--out',dst],capture_output=True,timeout=60)
    assert not p.returncode,(p.stdout,p.stderr)
    movie = root/'pairs.mp4'
    rate = Fraction(12)
    proof = deliver(dst,movie,rate,digest(dst/'range.json'),encoder)
    assert proof['all_pts_exact'] and proof['frame_count']==3
    assert proof['source']['inputs']['frames_pin'] is None
    requests = list(proof['source']['requests'].values())
    assert all(r['origin']['kind']=='authored_still' and 'seconds' not in r['origin'] for r in requests)
    assert requests[0]['first_camera'] != requests[1]['first_camera'] == requests[2]['first_camera']
    assert [f['pts'] for f in proof['source']['frames']]==['0','1/12','1/6']
    check_crop(movie, rate)
    rgb = root/'lossless.mov'
    pin = digest(dst/'range.json')
    cadence = Fraction(24000,1001)
    proof = deliver(dst,rgb,cadence,pin,'png')
    verify = lambda: deliver(dst,rgb,cadence,pin,'png',verify=True)
    assert proof == verify()
    first, second, held = proof['rgb24_sha256']
    assert first != second == held
    check_crop(rgb, cadence)
    refuse(lambda:deliver(dst,root/'wrong.mp4',cadence,pin,'png'))
    receipt = rgb.with_suffix('.mov.json')
    receipt.write_text(json.dumps(dict(proof,rgb24_sha256=[second]*3)))
    refuse(verify)
    # Replace the film with a valid same-format, same-timing horizontally flipped copy.
    other = root/'flipped.mov'
    subprocess.run(['ffmpeg','-v','error','-i',rgb,'-vf','hflip','-c:v','png',
                    '-pix_fmt','rgb24','-movie_timescale','24000','-video_track_timescale','24000',other],
                   check=True)
    other.replace(rgb)
    receipt.write_text(json.dumps(dict(proof,video_sha256=digest(rgb))))
    try:
        verify()
    except ValueError as exc:
        assert 'decoded RGB differs' in str(exc),exc
    else:
        raise AssertionError('accepted substituted film')
    print('PASS PNG MOV fractional cadence, hold, RGB digest and rehashed film substitution')
    for file in (source,a,b):
        raw = file.read_bytes()
        file.write_bytes(raw+b' ')
        refuse(lambda:validated_range(dst,rate))
        file.write_bytes(raw)
    for extra in (['--count','1'],['--frames-pin','0'*64],['--inspection',a]):
        p = subprocess.run(args+extra+['--out',root/'invalid'],capture_output=True)
        assert p.returncode and not (root/'invalid').exists()
    a.write_text('{}')
    p = subprocess.run(args+['--out',root/'invalid'],capture_output=True)
    assert p.returncode and b'camera_position' in p.stderr and not (root/'invalid').exists()
    print('PASS authored pairs, explicit hold, exact PTS, source and camera tamper, mixed input refusal')


def check(root, cli, encoder):
    source = root/'source.json'
    doc = scene_root([plane('floor',(0,0,0),(1,0,0),(0,1,0),(0,0,1),3,3)])
    source.write_text(json.dumps(doc))
    pairs(root,cli,source,encoder)
    folder = root/'ordered'
    helper = [sys.executable,'-B',REPO/'tools/render_scene_frames.py',source,'--cli',cli,
              '--mode','direct_light','--size','80','48','--start','2','--count','3','--out']
    subprocess.run(helper+[root/'only'],capture_output=True,check=True)
    refuse(lambda:validated_range(root/'only',Fraction(24)))
    for dst in [folder,root/'other']:
        subprocess.run(helper+[dst,'--render'],capture_output=True,check=True)
    seal = folder/'range.json'
    pin = digest(seal)
    original = json.loads(seal.read_text())
    initial = validated_range(folder,Fraction(24),pin)
    assert [row['frame'] for row in initial['frames']]==[2,3,4]
    assert len({row['sha256'] for row in initial['frames']})==1
    assert initial['requests']['2']['origin'] is None
    for rate in [Fraction(24),Fraction(24000,1001)]:
        path = root/f'clip-{rate.numerator}.mp4'
        proof = deliver(folder,path,rate,pin,encoder)
        assert proof['all_pts_exact'] and proof['decoded'] and Fraction(proof['duration'])==3/rate
        assert proof==deliver(folder,path,rate,pin,encoder,verify=True)
        if rate.denominator != 1:
            check_crop(path, rate)
        refuse(lambda:deliver(folder,path,rate,pin,encoder))
        path.write_bytes(path.read_bytes()+b'changed')
        refuse(lambda:deliver(folder,path,rate,pin,encoder,verify=True))
    refuse(lambda:validated_range(folder,Fraction(24),'0'*64))
    refuse(lambda:deliver(folder,root/'zero.mp4',0,pin,encoder))
    events = folder/'events.jsonl'
    original_events = events.read_bytes()
    lines = original_events.decode().splitlines()
    for bad in [lines[:-1],lines[:2]+[lines[3],lines[2],lines[4]],lines+[lines[-1]],
                lines[:3]+[lines[2],lines[4]],lines[:1]+(root/'other/events.jsonl').read_text().splitlines()[1:]]:
        events.write_text('\n'.join(bad)+'\n')
        # Check structural rejection even if the edited event file is rehashed.
        seal.write_text(json.dumps(dict(original,events_sha256=digest(events))))
        refuse(lambda:validated_range(folder,Fraction(24)))
    events.write_bytes(original_events)
    seal.write_text(json.dumps(original,indent=2)+'\n')
    assert digest(seal)==pin
    frame = folder/initial['frames'][0]['path']
    extra = frame.with_suffix('.bmp.sequence.json')
    extra.write_text('{}')
    refuse(lambda:validated_range(folder,Fraction(24)))
    extra.unlink()
    for path in [frame,folder/'render_2.json',folder/'request_2.json',folder/'inputs.json',events,source]:
        old = path.read_bytes()
        path.write_bytes(old+b' ')
        refuse(lambda:validated_range(folder,Fraction(24)))
        path.write_bytes(old)
    assert validated_range(folder,Fraction(24),pin)==initial
    frame.unlink()
    refuse(lambda:deliver(folder,root/'missing.mp4',24,pin,encoder))
    assert not (root/'missing.mp4').exists()
    print('PASS exact 24 and 24000/1001, repeated pixels, tamper, mixed runs, order, missing and duplicate refusal')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--cli',type=Path,required=True)
    p.add_argument('--encoder',choices=['mpeg4','libx264'],default='libx264')
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp),args.cli.resolve(),args.encoder)
