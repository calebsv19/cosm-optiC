"""Native one-pose requests, source clocks and mode evidence for pinned RGB."""
import argparse
from fractions import Fraction
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools'))
from render_scene_frames import digest
from render_range_receipt import validated_range
from spectral_room_testbench import scene_root, plane, v


def write(path, data):
    path.write_text(json.dumps(data, sort_keys=True, separators=(',', ':')))
    return digest(path)


def check(tmp, cli):
    root = tmp / 'source'
    root.mkdir()
    timeline = dict(rate=[24000, 1001], frames=[])
    report = dict(files={}, frames=[], observations={}, presentation=timeline)
    for i in range(2):
        name = f'pose{i}.json'
        scene = scene_root([plane('panel', (0,0,i*.03), (1,0,0), (0,1,0), (0,0,1), 1, 1)])
        sha = write(root / name, scene)
        report['files'][name] = sha
        report['observations'][name] = dict(runtime=sha, seconds=[i,20], state=sha,
                                            objects=dict(panel=dict(revision=str(i))))
        camera = dict(camera_position=v(.1*i,-1,.8), camera_look_at=v(0,0,0), camera_zoom=1.2)
        request = f'view{i}.json'
        q = dict(schema_version='ray_tracing_agent_render_request_v1', scene=dict(runtime_scene_path=name),
                 inspection=dict(camera, ambient_strength=.25),
                 render=dict(integrator_3d='disney_v2'), resources=dict(max_workers=1))
        key = write(root / request, q)
        report['files'][request] = key
        view = json.dumps(camera, sort_keys=True, separators=(',', ':')).encode()
        report['frames'].append(dict(index=i, request=request, observation=name, request_sha256=key,
                                     camera=hashlib.sha256(view).hexdigest()))
        timeline['frames'].append(dict(frame=100+i, pts_s=[(100+i)*1001,24000], simulation_s=[i,20],
                                       camera_s=[240+i,12], camera_sample=240+i, shot=f'cut{i}'))
    pin = write(root / 'frames.json', report)
    rate = Fraction(24000,1001)
    for mode in ('direct_light','disney_v2'):
        out = tmp / mode
        args = [sys.executable, '-B', REPO/'tools/render_scene_frames.py', root, '--cli', cli,
                '--mode', mode, '--size','80','48','--count','2','--frames-pin',pin,'--render','--out',out]
        p = subprocess.run(args, capture_output=True, timeout=60)
        assert p.returncode == 0, (p.stdout, p.stderr)
        result = validated_range(out, rate)
        assert result['frames'][1]['pts'] == '1001/24000'
        assert len({f['sha256'] for f in result['frames']}) == 2
        for i, item in enumerate(result['requests'].values()):
            assert item['origin']['presentation'] == timeline['frames'][i]
            assert item['origin']['revisions'] == dict(panel=str(i))
            assert item['origin']['source_integrator'] == 'disney_v2'
            assert item['first_camera'] == item['last_camera']
        # Rehash a false native route all the way to the marker.
        path = out / 'render_1.json'
        proof = json.loads(path.read_text())
        proof['integrator_3d'] = 'disney_v2' if mode == 'direct_light' else 'direct_light'
        event_path = out / 'events.jsonl'
        events = [json.loads(s) for s in event_path.read_text().splitlines()]
        events[-2]['summary_sha256'] = write(path, proof)
        event_path.write_text(''.join(json.dumps(e)+'\n' for e in events))
        seal = out / 'range.json'
        write(seal, dict(json.loads(seal.read_text()), events_sha256=digest(event_path)))
        try:
            validated_range(out, rate)
        except ValueError as exc:
            assert 'mismatched native receipt' in str(exc)
        else:
            raise AssertionError('accepted substituted mode')
    (root/'pose1.json').write_text('{}')
    p = subprocess.run(args[:-1]+[tmp/'stale'], capture_output=True, timeout=60)
    assert p.returncode and b'stale frame input' in p.stderr and not (tmp/'stale').exists()
    print('PASS pinned RGB camera, clocks, resources, pose changes, mode substitution and stale input')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli', required=True, type=Path)
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp).resolve(), parser.parse_args().cli.resolve())
