"""Re-pin controlled variants of one sealed SR13 brush pose, never the producer files."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

TOOLS = Path(__file__).resolve().parents[2]/'tools'
sys.path.insert(0, str(TOOLS))
from pinned_render_context import launch
from render_scene_frames import digest
from spectral_scene_inputs import Observations, check_rgb, read_strict


def encoded(value):
    return json.dumps(value, allow_nan=False, sort_keys=True, separators=(',', ':')).encode()


def render(root, cli, pin, out, mode):
    subprocess.run([sys.executable, '-B', TOOLS/'render_scene_frames.py', root, '--frames-pin', pin,
                    '--cli', cli, '--size', '192', '108', '--count', '1', '--mode', mode,
                    '--out', out, '--render'], check=True, stdout=subprocess.DEVNULL, timeout=90)
    context = read_strict((out/'inputs.json').read_bytes())['render_context']
    with launch(context) as config:
        # Isolate the instrumented repeat and confirm the actual film is unchanged.
        config['env']['RAY_TRACING_NATIVE_3D_PIXEL_PROBE'] = '72,55;118,55'
        req = config['cwd']/'request.json'
        shutil.copyfile(out/'request_0.json', req)
        proc = subprocess.run([cli, '--request', req, '--render', '--summary', 'probe.json',
                               '--summary-file-only'], capture_output=True, check=True, timeout=90, **config)
        image = Path('output_0/frames/frame_0000.bmp')
        assert digest(out/image) == digest(config['cwd']/image)
        hits = [json.loads(line[12:]) for line in proc.stderr.splitlines()
                if line.startswith(b'PIXEL_PROBE {"stage":"shade"')]
        assert len(hits) == 2
        return digest(out/image), {h['placement_id']: (h['triangle'], h['barycentric'], h['albedo']) for h in hits}


def check(source, pin, cli, folder):
    Observations(source, pin, digest).frame(0, rgb=True)
    root = folder/'copy'
    shutil.copytree(source, root)
    manifest = root/'frames.json'
    report = read_strict(manifest.read_bytes())
    first = report['frames'][0]
    obs = report['observations'][first['observation']]
    name = read_strict((root/first['request']).read_bytes())['scene']['runtime_scene_path']
    scene = read_strict((root/name).read_bytes())
    rows = {r['object_id']: r for r in scene['extensions']['ray_tracing']['authoring']['object_materials']}
    left, right = 'left_body', 'right_body'
    obj = next(o for o in scene['objects'] if o['object_id'] == left)
    ext = obj['extensions']['ray_tracing']
    state = obs['objects'][left]
    original = state['material']

    def publish():
        (root/name).write_bytes(encoded(scene))
        obs['runtime'] = report['files'][name] = digest(root/name)
        manifest.write_bytes(encoded(report))
        return digest(manifest)

    def refused(reason):
        try:
            Observations(root, publish(), digest).frame(0, rgb=True)
        except ValueError as exc:
            assert reason in str(exc), exc
        else:
            raise AssertionError(reason)

    request = root/first['request']
    template = read_strict(request.read_bytes())
    template['inspection']['trace_route'] = 'tlas_blas'
    request.write_bytes(encoded(template))
    first['request_sha256'] = report['files'][first['request']] = digest(request)
    before = render(root, cli, publish(), folder/'before', 'disney_v2')
    summary = read_strict((folder/'before/render_0.json').read_bytes())
    summary['prepared_acceleration']['route_flattened_fallback_calls'] = 1
    try:
        check_rgb(summary, 'disney_v2', template['inspection'], True, template['resources'])
    except ValueError as exc:
        assert 'trace route' in str(exc)
    else:
        raise AssertionError('accepted fallback')
    species = next(n for n in rows[left]['surface_graph']['nodes'] if n['id'] == 'species')
    old = species['value']
    species['value'] = 1
    refused('material binding')
    slot = next(m for m in scene['materials'] if m['material_id'] == obj['material_ref']['id'])
    state['material'] = hashlib.sha256(encoded([slot, rows[left], ext])).hexdigest()
    assert state['material'] != original
    peer = obs['objects'][right]
    peer['material'], state['material'] = state['material'], peer['material']
    refused('material binding')
    peer['material'], state['material'] = state['material'], peer['material']
    for key, message in [('support', 'source member'), ('evaluated', 'evaluated geometry')]:
        old_value, state[key] = state[key], '0'*64
        refused(message)
        state[key] = old_value
    channel = ext['surface_sampling']['channels']['base_color']
    assets = scene['extensions']['shared_objects']['assets']
    assets[channel['path']] = '0'*64
    refused('field index')
    assets[channel['path']] = channel['sha256']
    file = (root/name).parent/channel['path']
    content = file.read_bytes()
    file.write_bytes(content[:-1] + bytes([content[-1] ^ 1]))
    report['files'][file.relative_to(root).as_posix()] = digest(file)
    refused('stale pose asset')
    file.write_bytes(content)
    report['files'][file.relative_to(root).as_posix()] = digest(file)
    after = render(root, cli, publish(), folder/'after', 'disney_v2')
    assert before[0] != after[0] and before[1][right] == after[1][right]
    assert before[1][left][:2] == after[1][left][:2] and before[1][left][2] != after[1][left][2]
    species['value'], state['material'] = old, original
    assert render(root, cli, publish(), folder/'repeat', 'disney_v2') == before
    assert digest(source/'frames.json') == pin
    print('PASS graph edit, independent sibling, stable hits, warm replay, stale controls', before, after)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('brush', type=Path)
    parser.add_argument('--frames-pin', required=True)
    parser.add_argument('--cli', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(args.brush.resolve(), args.frames_pin, args.cli.resolve(), Path(tmp).resolve())
