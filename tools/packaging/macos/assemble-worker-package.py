#!/usr/bin/env python3
"""Assemble a deterministic Intel macOS headless Ray worker package."""

import argparse
import gzip
import hashlib
import io
import json
from pathlib import Path
import re
import stat
import subprocess
import sys
import tarfile


SLUG = 'ray_tracing_headless_worker'
INTEL_SLUG = 'ray_tracing_intel_macos_worker'
PLATFORM = 'darwin-x86_64'
TARGET = '13.0'
LAUNCHER = 'bin/run_worker.sh'
DIRECT_LAUNCHER = b'''#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
: "${CODEWORK_RAY_TRACING_DEFAULT_CPU_PERCENT:=50}"
export CODEWORK_RAY_TRACING_DEFAULT_CPU_PERCENT
exec "$SCRIPT_DIR/ray_tracing_render_headless" "$@"
'''
ENTRYPOINTS = {
    'headless_cli': 'bin/ray_tracing_render_headless',
    'job_runner': 'bin/ray_tracing_job_runner',
    'worker_runtime': 'bin/ray_tracing_worker_runtime',
}


def encoded(value):
    return (json.dumps(value, indent=2, sort_keys=True) + '\n').encode()


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def physical_file(root, name):
    path = root / name
    if path.resolve(strict=True) != path or not stat.S_ISREG(path.lstat().st_mode):
        raise ValueError(f'unsafe worker input {name}')
    return path.read_bytes()


def runtime_files(runtime, provenance):
    verifier = Path(__file__).with_name('validate-worker-runtime.py')
    observed = subprocess.run(
        [sys.executable, '-B', str(verifier), '--root', str(runtime), '--deployment-target', TARGET],
        check=True, capture_output=True, text=True, timeout=150,
    )
    closure = json.loads(observed.stdout)
    if digest(encoded(closure)) != provenance['runtime_closure_sha256']:
        raise ValueError('compiled runtime differs from the selected Ventura closure')
    files = {}
    for row in closure['files']:
        name = row['path']
        raw = physical_file(runtime, name)
        if digest(raw) != row['sha256']:
            raise ValueError(f'worker input changed during assembly: {name}')
        files[name] = (raw, 0o755 if name in ENTRYPOINTS.values() else 0o644)
    launcher = physical_file(runtime, LAUNCHER)
    if digest(launcher) != provenance['launcher_sha256']:
        raise ValueError('worker launcher differs from qualified input')
    files[LAUNCHER] = (DIRECT_LAUNCHER, 0o755)
    files['runtime-closure.json'] = (encoded(closure), 0o644)
    return files


def package_metadata(files, provenance, slug):
    common = {
        'program': 'ray_tracing', 'worker_slug': slug, 'platform': PLATFORM,
        'version': provenance['worker_version'], 'source_commit': provenance['source_commit'],
        'source_program_version': provenance['source_program_version'], 'minimum_macos': TARGET,
        'capabilities': ['trio-headless-v1', 'ray-tracing-worker-protocol-v1', 'platform-darwin-x86_64-v1'],
        'compatibility': {'worker_protocol_min': 1, 'worker_protocol_max': 1,
                          'checkpoint_schema_min': 2, 'checkpoint_schema_max': 2},
    }
    runtime = dict(common, schema_version='codework-worker-package/v1', entrypoint=LAUNCHER,
                   job_types=['trio_headless_stage'], default_args=[])
    files['manifest.json'] = (encoded(runtime), 0o644)
    package = dict(common, schema_version='codework_worker_package_manifest_v1',
                   package_role='headless-worker', entrypoints=ENTRYPOINTS,
                   self_test={'type': 'command', 'argv': [ENTRYPOINTS['job_runner'], '--help']},
                   files={name: {'sha256': digest(raw), 'bytes': len(raw), 'mode': mode}
                          for name, (raw, mode) in files.items()})
    files['package_manifest.json'] = (encoded(package), 0o644)


def assemble(runtime, provenance, output, slug=SLUG):
    if slug not in (SLUG, INTEL_SLUG):
        raise ValueError('unsupported Intel Ray package component')
    for key in ('worker_version', 'source_program_version'):
        if not re.fullmatch(r'\d+\.\d+\.\d+', provenance[key]):
            raise ValueError(f'invalid {key}')
    if not re.fullmatch(r'[0-9a-f]{40}', provenance['source_commit']):
        raise ValueError('source_commit must identify the exact build source')
    if provenance['platform'] != PLATFORM or provenance['minimum_macos'] != TARGET:
        raise ValueError('unsupported build platform or deployment target')
    files = runtime_files(runtime, provenance)
    package_metadata(files, provenance, slug)
    root = f"{slug}-{provenance['worker_version']}-{PLATFORM}"
    output.mkdir()
    artifact = output / f'{root}.tar.gz'
    with artifact.open('xb') as handle, gzip.GzipFile(filename='', mode='wb', fileobj=handle, mtime=0) as zipped:
        with tarfile.open(mode='w', fileobj=zipped, format=tarfile.USTAR_FORMAT) as archive:
            for name, (raw, mode) in sorted(files.items()):
                info = tarfile.TarInfo(f'{root}/{name}')
                info.mode, info.size = mode, len(raw)
                archive.addfile(info, io.BytesIO(raw))
    sha256 = digest(artifact.read_bytes())
    (output / f'{artifact.name}.sha256').write_text(f'{sha256}  {artifact.name}\n')
    lines = [f'# manifest {root}', *(f'{digest(raw)}  {root}/{name}'
             for name, (raw, _) in sorted(files.items()))]
    (output / f'{artifact.name}.manifest.txt').write_text('\n'.join(lines) + '\n')
    return {'artifact': artifact.name, 'sha256': sha256, 'files': len(files), 'platform': PLATFORM}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runtime', type=Path, required=True)
    parser.add_argument('--provenance', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--worker-slug', choices=(SLUG, INTEL_SLUG), default=SLUG)
    args = parser.parse_args()
    result = assemble(args.runtime, json.loads(args.provenance.read_bytes()), args.output, args.worker_slug)
    print(json.dumps(result, sort_keys=True))


if __name__ == '__main__':
    main()
