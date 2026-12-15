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
from pinned_surface_history import check_history, score_passes, confirm_scores, scheduled_origin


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


def check_schedule(source, pin):
    series = Observations(source, pin, digest)
    record = read_strict((source/'exposure.json').read_bytes())
    plan = read_strict((source/'plan.json').read_bytes())
    origins = [series.frame(i, rgb=True)[2] for i in range(len(plan['observations_ms']))]
    assert len(origins) == 8 and origins[1]['surface_history'] == origins[-1]['surface_history']
    assert origins[1]['seconds'] == origins[-1]['seconds'] == [1, 2]
    assert origins[1]['index'] != origins[-1]['index']
    for i, j in [(1, 2), (3, 4), (5, 6)]:
        assert origins[i]['surface_history']['draws'] == origins[j]['surface_history']['draws']
        assert origins[i]['surface_history']['channels_sha256'] != origins[j]['surface_history']['channels_sha256']
    r = series.report
    original = r['observations'][r['frames'][3]['observation']]

    def refuse(change, message):
        report, observation = deepcopy(r), deepcopy(original)
        change(report['origin'], observation['channels'])
        try:
            scheduled_origin(report, record, plan, 3, observation)
        except ValueError as exc:
            assert message in str(exc), exc
        else:
            raise AssertionError(message)

    refuse(lambda o,c: o['accepted_steps'].pop(), 'missing scheduled step')
    refuse(lambda o,c: o['accepted_steps'][1].update(events=[]), 'mismatched scheduled events')
    refuse(lambda o,c: o.update(library='0'*64), 'schedule origin')
    refuse(lambda o,c: c[0].update(sample_index=1), 'scheduled binding')
    refuse(lambda o,c: c[0].update(age_applied=False), 'scheduled state')
    refuse(lambda o,c: c[0].update(rate=[1, 1]), 'scheduled binding')
    refuse(lambda o,c: c.reverse(), 'scheduled binding')
    print('PASS scheduled repeats, exact milliseconds, event, age, rate, order and library controls')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--frames-pin', required=True)
    parser.add_argument('--cli', type=Path)
    parser.add_argument('--previous-cli', type=Path)
    parser.add_argument('--schedule', nargs=2, metavar=('RANGE','PIN'))
    args = parser.parse_args()
    if args.schedule:
        check_schedule(Path(args.schedule[0]).resolve(), args.schedule[1])
    check(args.source.resolve(), args.frames_pin, args.cli, args.previous_cli)
