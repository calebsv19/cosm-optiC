"""Plan or assemble one immutable optiC input bundle from verified local peers.

No remote operations. Cache reporting is deliberately non-destructive. Bundles
must be trusted local snapshots. A content hash is not an authentication scheme.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import tempfile

from scene_asset_storage import copy_asset
from scene_workflow_bundle import contained, read, sha, verify

MANIFEST = 'bundle_manifest.json'


def inventory(root):
    root = root.resolve()
    manifest = contained(root, MANIFEST)
    proof = verify(root)
    rows = read(manifest)['files']
    if proof['manifest_sha256'] != sha(manifest):
        raise ValueError('manifest changed during inventory')
    return rows + [dict(path=MANIFEST, bytes=manifest.stat().st_size,
                        sha256=proof['manifest_sha256'])]


def assemble(source, peers=(), output=None):
    """Charge the first missing SHA once, including manifest and render inputs."""
    files = inventory(source)
    available = {}
    for peer in peers:
        for row in inventory(peer):
            available.setdefault(row['sha256'], contained(peer, row['path']))
    totals = Counter()
    copies = []
    for row in files:
        rel, key, size = row['path'], row['sha256'], row['bytes']
        path = contained(source, rel)
        mesh = rel.startswith('assets/mesh_assets/')
        action = 'reused' if key in available else 'new'
        totals['logical_bytes'] += size
        totals[action + '_bytes'] += size
        totals[action + '_mesh_bytes'] += size if mesh else 0
        copies.append((available.setdefault(key, path), rel))
    if output is not None:
        if output.exists() or output.is_symlink():
            raise ValueError('use a fresh output path')
        if any(output.resolve().is_relative_to(p.resolve()) for p in [source, *peers]):
            raise ValueError('output must be outside input snapshots')
        with tempfile.TemporaryDirectory(dir=output.parent, prefix='.assemble-') as tmp:
            stage = Path(tmp) / 'bundle'
            for path, rel in copies:
                dest = contained(stage, rel)
                dest.parent.mkdir(parents=True, exist_ok=True)
                copy_asset(path, dest)
            if verify(stage)['manifest_sha256'] != files[-1]['sha256']:
                raise ValueError('assembled manifest differs from requested snapshot')
            stage.rename(output)
    return {k: totals[k] for k in ('logical_bytes', 'reused_bytes', 'new_bytes',
                                   'reused_mesh_bytes', 'new_mesh_bytes')}


def cache_report(root, bundles):
    """Recognize only new cache names. Never infer liveness or deletability."""
    sources = {}
    for bundle in bundles:
        for row in inventory(bundle):
            if row['path'].startswith('assets/mesh_assets/'):
                sources.setdefault(row['sha256'], []).append([str(bundle), row['path']])
    records = []
    for dirname, pattern in (
        ('ray_tracing_runtime_mesh_asset_accel_cache',
         r'blas-v3-core[0-9]+-b[0-9]+-t[0-9]+-h[0-9]+-p[0-9]+-a[0-9]+-abi[0-9]+-([0-9a-f]{64})\.rtmaccel'),
        ('ray_tracing_runtime_mesh_asset_pack_cache',
         r'content-v5-core[0-9]+-abi[0-9]+-([0-9a-f]{64})\.rtmeshpack')):
        folder = contained(root, dirname)
        if not folder.is_dir():
            continue
        for path in sorted(folder.iterdir()):
            if path.is_symlink() or not path.is_file():
                records.append(dict(path=str(path), state='unknown'))
                continue
            match = re.fullmatch(pattern, path.name)
            refs = sources.get(match[1], []) if match else []
            st = path.stat()
            records.append(dict(path=str(path), logical_bytes=st.st_size,
                                allocated_bytes=st.st_blocks*512, sources=refs,
                                state='verified_source' if refs else 'unknown'))
    return dict(policy='retain_all', live_consumers='unchecked',
                recovery='source availability only; requires compatible optiC and offline render proof',
                records=records)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--have', action='append', type=Path, default=[])
    parser.add_argument('--output', type=Path)
    parser.add_argument('--cache', type=Path)
    args = parser.parse_args()
    report = assemble(args.source, args.have, args.output)
    if args.cache:
        report['cache'] = cache_report(args.cache, [args.source, *args.have])
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
