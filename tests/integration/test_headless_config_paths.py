"""Exercise native startup path priority and lifetime in an isolated workspace."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

REPO = Path(__file__).resolve().parents[2]


def check(cli, root):
    # Relative runtime, stable runtime, relative config, stable config, legacy.
    cases = {
        'override': (True, ['stable-default']),
        'stable-runtime': (True, ['stable-runtime', 'local-default', 'stable-default']),
        'local-runtime': (True, ['local-runtime', 'stable-runtime', 'local-default']),
        'local-default': (True, ['local-default', 'stable-default']),
        'relative': (False, ['local-default']),
        'legacy': (False, ['legacy']),
        'missing': (False, []),
        'invalid': (True, ['stable-default']),
    }
    hashes = set()
    for case, (force, order) in cases.items():
        folder = root / case
        cwd = folder / 'launch'
        stable = folder / 'program'
        home = folder / 'home'
        for d in (cwd, stable / 'config', home):
            d.mkdir(parents=True)
        paths = {'stable-default': stable / 'config', 'stable-runtime': stable / 'data/runtime',
                 'local-default': Path('config'), 'local-runtime': Path('data/runtime'),
                 'legacy': Path('Configs')}
        for key in order:
            base = cwd / paths[key]
            base.mkdir(parents=True, exist_ok=True)
            for kind in ('scene', 'animation'):
                data = {} if kind == 'animation' else dict(
                    window=dict(width=640, height=360), objects=[],
                    camera=dict(x=0, y=0, zoom=1, rotation=0),
                    path=dict(mode='BEZIER_CUBIC', points=[dict(x=0,y=0), dict(x=1,y=1)]),
                    cameraPath=dict(mode='BEZIER_CUBIC', points=[dict(x=0,y=0)]))
                (base / f'{kind}_config.json').write_text('{' if case == 'invalid' else json.dumps(data))
        env = dict(os.environ, HOME=str(home), TMPDIR=str(home),
                   RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT=str(home / 'mesh-cache'))
        env.pop('RAY_TRACING_PROGRAM_ROOT', None)
        if force:
            env['RAY_TRACING_PROGRAM_ROOT'] = str(stable)
        q = json.loads((REPO / 'tests/fixtures/agent_render_image_export_request.json').read_text())
        q.pop('progress')
        q['output'] = dict(root='output', overwrite=False)
        q['scene']['runtime_scene_path'] = str(REPO / 'config/samples/ps4d_runtime_scene_visual_test.json')
        q['render'].update(width=64, height=48, frame_count=1)
        request = cwd / 'request.json'
        request.write_text(json.dumps(q))
        p = subprocess.run([cli, '--request', request, '--render', '--summary', cwd/'summary.json',
                            '--summary-file-only'], cwd=cwd, env=env, capture_output=True,
                           text=True, timeout=60)
        log = p.stdout + p.stderr
        assert p.returncode == 0 and 'AddressSanitizer' not in log and 'runtime error:' not in log, log
        for kind in ('scene', 'animation'):
            lines = [s for s in log.splitlines() if s.startswith(f'INFO: Loaded {kind} config from:')]
            if order:
                selected = paths[order[0]] / f'{kind}_config.json'
                assert lines == [f'INFO: Loaded {kind} config from: {selected}'], log
            else:
                assert not lines and f'{kind.title()} config file not found' in log, log
            assert (f'Failed to parse {kind} config JSON' in log) == (case == 'invalid'), log
        digest = hashlib.sha256((cwd/'output/frames/frame_0000.bmp').read_bytes()).hexdigest()
        if case not in ('missing', 'invalid'):
            hashes.add(digest)
        print(case, digest)
    assert len(hashes) == 1, hashes
    print('PASS isolated config selection, malformed and missing file diagnostics, image parity')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        check(args.cli.resolve(), Path(tmp).resolve())
