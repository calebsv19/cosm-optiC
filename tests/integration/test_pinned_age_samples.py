"""Absolute exposure keys, time revisits and independently re-pinned contradictions."""
import argparse
from copy import deepcopy
from fractions import Fraction
import json
from pathlib import Path
import shutil
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'tools'))
from render_scene_frames import digest
from spectral_scene_inputs import Observations, read_strict


def check(source, pin):
    series = Observations(source, pin, digest)
    cfg = read_strict((source/'ages.json').read_bytes())
    times = read_strict((source/'plan.json').read_bytes())['observations_ms']
    seen, samples = {}, {}
    for i in reversed(range(len(times))):
        path, _, origin = series.frame(i, rgb=True)
        tick = times[i]
        assert Fraction(*origin['seconds']) == Fraction(tick, 1000)
        assert seen.setdefault(tick, path) == path
        age = next((v for ms,v in reversed(cfg['keys_ms']) if ms <= tick), None)
        sample = origin['surface_history']['age_sample']
        assert sample['age'] == age and sample['placement'] == cfg['placement']
        assert samples.setdefault(age, sample['response_sha256']) == sample['response_sha256']
    assert len(set(samples.values())) == len(samples)
    index = next(i for i,t in enumerate(times) if t >= cfg['keys_ms'][0][0])
    name = series.report['frames'][index]['observation']
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)/'copy'
        shutil.copytree(source, root)

        def refuse(change, message):
            report = deepcopy(series.report)
            channel, = (c for c in report['observations'][name]['channels']
                        if c['target'][0] == cfg['placement'])
            change(report, channel)
            manifest = root/'frames.json'
            manifest.write_text(json.dumps(report))
            try:
                Observations(root, digest(manifest), digest).frame(index, rgb=True)
            except ValueError as exc:
                assert message in str(exc), exc
            else:
                raise AssertionError(message)

        refuse(lambda r,c: c.update(age=-1), 'selected age')
        refuse(lambda r,c: c.update(age_applied=False), 'scheduled state')
        refuse(lambda r,c: c.update(response_sha256='0'*64), 'age response')
        refuse(lambda r,c: c.update(face_table='0'*64), 'age response')
        refuse(lambda r,c: r.update(parent='0'*64), 'age plan')
        refuse(lambda r,c: r['origin']['age_responses'].pop(), 'age response set')
        refuse(lambda r,c: r['origin']['age_responses'][0].update(totals=[]), 'face table')
        refuse(lambda r,c: r['origin']['accepted_steps'].pop(), 'scheduled step')
        refuse(lambda r,c: r['files'].pop('parent.json'), 'missing age')
    series.verify()
    print('PASS reversed observations, absolute age selection, repeated responses and stale controls')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('source', type=Path)
    p.add_argument('--frames-pin', required=True)
    args = p.parse_args()
    check(args.source.resolve(), args.frames_pin)
