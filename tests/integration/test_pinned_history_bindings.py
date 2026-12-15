"""Cross-check a producer-sealed material event series, including metadata-only observations."""
from copy import deepcopy
import argparse
import json
from pathlib import Path
import shutil
import sys
import subprocess
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'tools'))
from render_scene_frames import digest
from spectral_scene_inputs import Observations, read_strict
from pinned_surface_history import check_history, score_passes, confirm_scores


def check(source, pin, cli, previous_cli):
    series = Observations(source, pin, digest)
    frames = series.report['frames']
    origins, images = [], []
    for i in range(len(frames)):
        path, _, origin = series.frame(i, rgb=True)
        origins.append(origin['surface_history'])
        images.append(digest(path))
    assert images[1] == images[2] and images[3] == images[4]
    assert len({o['channels_sha256'] for o in origins}) == 6
    assert len({o['state'] for o in origins}) == 4
    record = read_strict((source/'exposure.json').read_bytes())
    scene = read_strict(series.frame(3, rgb=True)[0].read_bytes())
    original = series.report['observations'][frames[3]['observation']]

    def refuse(change, reason):
        obs = deepcopy(original)
        change(obs['channels'])
        try:
            check_history(scene, obs, record)
        except ValueError as exc:
            assert reason in str(exc), exc
        else:
            raise AssertionError(reason)

    refuse(lambda rows: rows.pop(), 'incomplete')
    refuse(lambda rows: rows.append(rows[0]), 'target')
    refuse(lambda rows: rows[0].update(tick=2), 'clock')
    refuse(lambda rows: rows[0].update(sample_index=-1), 'clock')
    refuse(lambda rows: rows[0].update(sha256='0'*64), 'state')
    refuse(lambda rows: rows[0].update(support='0'*64), 'target')
    refuse(lambda rows: rows[0].update(active_graph='0'*64), 'active graph')
    refuse(lambda rows: rows[0].update(graph=rows[1]['graph']), 'authored graph')
    refuse(lambda rows: rows[0].update(sampling='0'*64), 'resources')
    refuse(lambda rows: rows[0].update(resources={}), 'resources')
    refuse(lambda rows: rows[0]['state']['events'].append('wet'), 'history')
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp).resolve()/'copy'
        shutil.copytree(source, root)
        manifest = root/'frames.json'
        report = read_strict(manifest.read_bytes())
        report['origin']['face_table'] = '0'*64
        manifest.write_text(json.dumps(report))
        try:
            Observations(root, digest(manifest), digest).frame(0, rgb=True)
        except ValueError as exc:
            assert 'stale exposure origin' in str(exc), exc
        else:
            raise AssertionError('accepted re-pinned stale face table')
        if cli:
            command = [sys.executable, '-B', Path(__file__).resolve().parents[2]/'tools/render_scene_frames.py',
                       source, '--frames-pin', pin, '--mode', 'disney_v2', '--start', '5', '--count', '1',
                       '--size', '256', '640']
            out = Path(temp)/'new'
            subprocess.run(command+['--cli', cli, '--out', out], check=True, timeout=90, capture_output=True)
            summary = read_strict((out/'preflight_5.json').read_bytes())
            expected = score_passes(read_strict(series.frame(5, rgb=True)[0].read_bytes()))
            assert len(expected) == 2
            confirm_scores(expected, summary)
            summary['prepared_score_v1'][0]['passes'] += 1
            try:
                confirm_scores(expected, summary)
            except ValueError as exc:
                assert 'pass count' in str(exc)
            else:
                raise AssertionError('accepted wrong prepared pass count')
            if previous_cli:
                stale = subprocess.run(command+['--cli', previous_cli, '--out', Path(temp)/'old'],
                                       timeout=90, capture_output=True)
                assert stale.returncode and b'prepared score readback' in stale.stderr, stale.stderr
    series.verify()
    print('PASS six distinct observations, four visible states and stale event/resource controls')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--frames-pin', required=True)
    parser.add_argument('--cli', type=Path)
    parser.add_argument('--previous-cli', type=Path)
    args = parser.parse_args()
    check(args.source.resolve(), args.frames_pin, args.cli, args.previous_cli)
