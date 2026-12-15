"""Separate camera-cache correctness from the prism's convergence budget."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

FIX = Path(__file__).resolve().parents[1] / 'fixtures'


def qualify(cli, root):
    env = dict(os.environ, HOME=str(root), TMPDIR=str(root), RAY_TRACING_PROGRAM_ROOT=str(root),
               RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT=str(root / 'cache'))
    (root / 'config').mkdir()
    (root / 'config/animation_config.json').write_text('{}')
    q = json.loads((FIX / 'spectral_volume/request.json').read_text())
    q['scene']['runtime_scene_path'] = str(FIX / 'spectral_prism/scene_runtime.json')
    q['render'].update(width=24, height=16)
    q['spectral'].update(glass_id='prism', glass='schott_n_bk7')
    q['spectral']['surface_map']['photons_per_source'] = 1024
    camera = q['inspection']['camera_position']
    initial = camera['y']

    def run(name, cache=True, passes=16, valid=True):
        d = root / name
        d.mkdir()
        q['spectral']['participating_volume_v1'].update(
            reconstruction='adaptive', camera_spatial_cache=cache)
        q['spectral']['sampling'] = dict(mode='converge', max_passes=passes,
                                         visible_error=255, edge_error=255, energy_error=1)
        q['output'] = dict(root=str(d / 'output'), overwrite=False)
        q['progress'] = dict(progress_path=str(d / 'progress.json'))
        request = d / 'request.json'
        request.write_text(json.dumps(q))
        summary = d / 'summary.json'
        image = d / 'output/frames/frame_0000.bmp'
        snapshot = d / 'progress.json.spectral.json'
        if name == 'publication_failure':
            snapshot.mkdir()
        events, errors = [], []
        observed = False
        with subprocess.Popen([cli, '--request', request, '--render', '--summary', summary,
                               '--summary-file-only'], cwd=root, env=env, stdout=subprocess.DEVNULL,
                              stderr=subprocess.PIPE, text=True) as proc:
            for line in proc.stderr:
                if line.startswith('SPECTRAL_PROGRESS '):
                    events.append(json.loads(line.split(' ', 1)[1]))
                    if snapshot.is_file() and proc.poll() is None:
                        assert json.loads(snapshot.read_text())['run_id'] == q['run_id']
                        observed = True
                else:
                    errors.append(line)
            code = proc.wait()
        log = ''.join(errors)
        assert 'Sanitizer' not in log and 'runtime error:' not in log, log
        if not valid:
            assert code > 0 and not image.exists(), log
            if name == 'publication_failure':
                assert snapshot.is_dir() and not events
            else:
                assert 'spectral V3 requires' in log
            print(name, 'refused with exit', code)
            return
        assert code == 0, log
        s = json.loads(summary.read_text())
        assert observed and any(e['stage'] == 'preparing_map' for e in events)
        assert all(a['elapsed_seconds'] <= b['elapsed_seconds'] for a, b in zip(events, events[1:]))
        checks = [e['sampling'] for e in events if e['stage'] == 'checkpoint']
        assert checks[-1] == s['spectral_sampling'] == json.loads(snapshot.read_text())['sampling']
        assert [c['passes'] for c in checks] == list(range(8, checks[-1]['passes'] + 1, 8))
        stats = s['spectral_camera_cache']
        if cache:
            assert stats['hits'] > 0
        else:
            assert stats['bytes'] == 0
        return hashlib.sha256(image.read_bytes()).hexdigest(), checks

    baseline = run('capped')
    assert baseline == run('uncached', False)
    digest, capped = baseline
    assert len(capped) == 2 and capped[-1]['status'] == 'pass_limit'
    assert all(c['local_error'] > 2.5 and c['consecutive'] == 0 for c in capped)
    camera['y'] += .012
    moved = run('moved')
    assert moved[0] != digest and moved == run('moved-uncached', False)
    camera['y'] = initial
    assert baseline == run('replay')
    extended = run('extended', passes=128)
    assert extended == run('extended-replay', passes=128)
    checks = extended[1]
    assert [c['local_error'] for c in checks[:2]] == [c['local_error'] for c in capped]
    assert all(c['passes'] == c['full_passes'] == c['min_pixel_maps'] == 8 * c['full_checkpoints']
               for c in checks)
    assert [c['consecutive'] for c in checks] == [0, 0, 0, 1, 2]
    assert all(c['local_error'] <= 2.5 for c in checks[-2:]) and checks[-1]['status'] == 'converged'
    run('publication_failure', valid=False)
    run('invalid-cache-type', cache=1, valid=False)
    print('PASS camera parity, replay, publication, strict budget', digest,
          [c['local_error'] for c in checks])


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        qualify(args.cli.resolve(), Path(tmp).resolve())
