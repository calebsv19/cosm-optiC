"""Native one-pose requests, source clocks and mode evidence for pinned RGB."""
import argparse
from fractions import Fraction
import hashlib
import json
import os
import shutil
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


def check_context(tmp, cli, root, pin):
    rate = Fraction(24000,1001)
    dirs = [tmp/'east', tmp/'west']
    for cwd, decay in zip(dirs, (50,8000)):
        config = cwd/'config'
        (cwd/'data/runtime').mkdir(parents=True)
        shutil.copytree(REPO/'config/materials', config/'materials')
        for lane in (config, cwd/'data/runtime'):
            write(lane/'scene_config.json', {})
            write(lane/'animation_config.json', dict(forwardDecay=decay, note='private-canary'))
    common = [root, '--cli',cli,'--frames-pin',pin,'--size','80','48']
    env = os.environ.copy()
    env.pop('RAY_TRACING_PROGRAM_ROOT', None)

    def call(script, args, cwd, valid=True, **overrides):
        command = [sys.executable,'-B',REPO/'tools'/script,*common,*args]
        p = subprocess.run(command, cwd=cwd, env=dict(env, **overrides),
                           capture_output=True, timeout=60)
        assert (p.returncode == 0) == valid, (p.stdout, p.stderr)
        return p

    def render(name, cwd, *flags, valid=True, **overrides):
        out = tmp/name
        call('render_scene_frames.py', ['--out',out,'--render','--mode','direct_light',*flags],
             cwd, valid=valid, **overrides)
        if valid:
            return validated_range(out, rate)
        assert not (out/'range.json').exists()

    probe = tmp/'probe'
    call('preflight_scene_modes.py', ['--modes','direct_light','--out',probe], dirs[0])
    context = json.loads((probe/'modes.json').read_text())['render_context']
    for i, cwd in enumerate(dirs):
        result = render(f'stable{i}',cwd,'--context-pin',context['digest'])
        assert result['inputs']['render_context'] == context
        if i == 0:
            first = result['frames']
        else:
            assert first == result['frames']
    custom = dirs[0]/'config'
    selected = render('selected',dirs[1],'--defaults-dir',custom)
    saved = selected['inputs']['render_context']
    assert saved['digest'] != context['digest'] and 'private-canary' not in json.dumps(selected)
    assert not any(b'private-canary' in f.read_bytes() for f in (tmp/'selected').glob('*.log'))
    forced = render('forced', dirs[0], RAY_TRACING_PROGRAM_ROOT=str(dirs[1]))
    assert len(forced['inputs']['render_context']['selected_runtime']) == 2
    assert forced['inputs']['render_context']['digest'] != saved['digest']
    render('conflict',dirs[0],'--defaults-dir',custom,valid=False,RAY_TRACING_PROGRAM_ROOT=str(dirs[0]))
    render('tampered',dirs[0],'--defaults-dir',custom,'--context-pin',context['digest'],valid=False)
    render('untracked',dirs[0],valid=False,RAY_TRACING_MESH_SHADING_MODE='flat')
    for name in ('animation_config.json','materials/default.json'):
        path = custom/name
        raw = path.read_bytes()
        path.write_bytes(raw+b' ')
        try:
            validated_range(tmp/'selected',rate)
        except ValueError as exc:
            assert 'defaults changed' in str(exc)
        else:
            raise AssertionError(name)
        path.unlink()
        render('missing'+path.stem,dirs[1],'--defaults-dir',custom,valid=False)
        path.write_bytes(raw)
    folder = tmp/'selected'
    events = folder/'events.jsonl'
    lines = [json.loads(row) for row in events.read_text().splitlines()]
    lines[-2]['context_sha256'] = context['digest']
    events.write_text(''.join(json.dumps(row)+'\n' for row in lines))
    marker = folder/'range.json'
    write(marker,dict(json.loads(marker.read_text()),events_sha256=digest(events)))
    try:
        validated_range(folder,rate)
    except ValueError as exc:
        assert 'mixed render context' in str(exc)
    else:
        raise AssertionError('accepted mixed startup context')
    print('PASS isolated launches, discovery, explicit and forced defaults, stale and mixed refusals')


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
                 inspection=dict(camera, ambient_strength=.25, forward_decay=125),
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
    check_context(tmp, cli, root, pin)
    (root/'pose1.json').write_text('{}')
    p = subprocess.run(args[:-1]+[tmp/'stale'], capture_output=True, timeout=60)
    assert p.returncode and b'stale frame input' in p.stderr and not (tmp/'stale').exists()
    print('PASS pinned RGB camera, clocks, resources, pose changes, mode substitution and stale input')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli', required=True, type=Path)
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp).resolve(), parser.parse_args().cli.resolve())
