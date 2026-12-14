"""Progressive local V3 stills with independent pilot-based tile allocation."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

import numpy as np


def allocation(first, second):
    """Rank 16x16 film regions by pilot disagreement in linear XYZ."""
    h, w = first.shape[:2]
    ids = (np.arange(h)[:, None]*16//h)*16 + np.arange(w)*16//w
    error = ((first-second)**2).sum(axis=2)
    counts = np.bincount(ids.ravel(), minlength=256)
    rms2 = np.bincount(ids.ravel(), error.ravel(), minlength=256)/np.maximum(1, counts)
    # Maintain a half-rate floor even if a rare light path misses both pilots.
    threshold = np.median(rms2[counts > 0])
    return ''.join('1' if v >= threshold else '0' for v in rms2)


def campaign(cli, base, output, passes, spp, seconds, adaptive):
    cli, base, output = (Path(p).resolve() for p in (cli, base, output))
    if not (1 <= passes <= 1024 and 1 <= spp <= 8192 and 0 < seconds <= 86400):
        raise ValueError('Invalid pass, sample or time limit')
    request = json.loads((base/'request.json').read_bytes())
    scene = json.loads((base/'scene.json').read_bytes())
    if request.get('scene') != {'runtime_scene_path': 'scene.json'} or 'spectral' in request:
        raise ValueError('Requires a saved scene.json profile without request overrides')
    profile = scene['extensions']['ray_tracing']['spectral_transport_v1']['surface_path_v1']
    if any(k in profile for k in ('path_trace', 'sample_audit', 'probes', 'sample_grid')):
        raise ValueError('Render a plain film without diagnostics or a preset grid')
    if any(m.get('model') == 'smooth_glass' for m in profile.get('materials', [])):
        if profile.get('caustics', {}).get('passes') != 0:
            raise ValueError('Use zero photon passes for independent camera batches')
    request['output'] = {'root': 'out', 'overwrite': False}
    output.mkdir(parents=True, exist_ok=False)
    seed = profile.get('seed', 19)
    start = time.monotonic()
    records = []
    pilots = 2 if adaptive else 0
    mean = None
    for index in range(-pilots, passes):
        n = min(4, spp) if index < 0 else spp
        profile.update(seed=(seed+10007*index) % (2**31), samples=n, linear_components=True)
        with tempfile.TemporaryDirectory(dir=output) as temp:
            work = Path(temp)
            for name in ('assets', 'config', 'data'):
                if (base/name).is_dir():
                    (work/name).symlink_to((base/name).resolve(), target_is_directory=True)
            (work/'scene.json').write_text(json.dumps(scene))
            (work/'request.json').write_text(json.dumps(request))
            remaining = seconds-(time.monotonic()-start)
            if remaining <= 0:
                break
            try:
                subprocess.run([cli, '--request', 'request.json', '--render', '--summary',
                                'summary.json', '--summary-file-only'], cwd=work, check=True,
                               env=dict(os.environ, RAY_TRACING_PROGRAM_ROOT=str(work),
                                        RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT=str(output/'cache')),
                               timeout=remaining)
            except subprocess.TimeoutExpired:
                break
            summary = json.loads((work/'summary.json').read_bytes())
            if summary['diagnostics'] != 'ok':
                raise ValueError('Incomplete render')
            film, = (work/'out/frames').glob('*.components.npy')
            xyz = np.load(film, mmap_mode='r')[:, :, 0, :].copy()
            if not np.isfinite(xyz).all():
                raise ValueError('Nonfinite film')
            records.append(dict(seed=profile['seed'], pilot=index < 0, max_spp=n,
                                elapsed=time.monotonic()-start))
            if index == -2:
                first = xyz
            elif index == -1:
                profile['sample_grid'] = allocation(first, xyz)
            else:
                # Identical fixed per-pixel counts across all production passes.
                mean = xyz if index == 0 else mean+(xyz-mean)/(index+1)
                np.save(work/'mean.npy', mean)
                os.replace(work/'mean.npy', output/'XYZ.npy')
                (work/'progress.json').write_text(json.dumps(dict(
                    passes=index+1, sample_grid=profile.get('sample_grid'), records=records), indent=2))
                os.replace(work/'progress.json', output/'progress.json')
    if mean is None:
        raise TimeoutError('No production pass completed within the budget')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('cli', 'base', 'output'):
        parser.add_argument('--'+key, required=True)
    parser.add_argument('--passes', type=int, default=8)
    parser.add_argument('--spp', type=int, default=8)
    parser.add_argument('--seconds', type=float, default=120)
    parser.add_argument('--adaptive', action='store_true')
    campaign(**vars(parser.parse_args()))
