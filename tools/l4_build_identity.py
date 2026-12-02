#!/usr/bin/env python3
"""Invalidate consumer outputs when effective compiler, flags or rules change."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shlex
import shutil
import subprocess
import tempfile
import time


def compiler_identity(command):
    argv = shlex.split(command)
    if not argv:
        raise ValueError('empty compiler command')
    executable = shutil.which(argv[0])
    if executable is None:
        raise ValueError('compiler not found: ' + argv[0])
    path = Path(executable).resolve()
    selected_tools = {}
    if platform.system() == 'Darwin' and path.name in ('cc', 'clang', 'clang++'):
        for name in ('clang', 'ld', 'ar'):
            tool = Path(subprocess.check_output(['xcrun', '--find', name], text=True).strip()).resolve()
            selected_tools[name] = {'path': str(tool), 'sha256': hashlib.sha256(tool.read_bytes()).hexdigest()}
    return {'command': argv, 'path': str(path), 'selected_tools': selected_tools,
            'sha256': hashlib.sha256(path.read_bytes()).hexdigest(),
            'version': subprocess.check_output(argv + ['--version'], text=True)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--compiler', action='append', required=True)
    parser.add_argument('--value', action='append', default=[])
    parser.add_argument('--input', type=Path, action='append', default=[])
    parser.add_argument('--graph-root', type=Path)
    parser.add_argument('--newer-than', type=Path, action='append', default=[])
    args = parser.parse_args()
    previous = json.loads(args.output.read_text()) if args.output.is_file() else {}
    # Keep the last observed value of changed dependencies. A stale consumer graph
    # must trigger one invalidation, not invalidate unrelated targets forever.
    changes = previous.get('dependency_changes', {}).copy()
    current = {}
    if args.graph_root and args.graph_root.exists():
        for graph in args.graph_root.rglob('*.inputs.json'):
            data=json.loads(graph.read_text())
            if set(data['dependencies']) != set(data['snapshot']):
                raise ValueError('incomplete dependency content identity')
            for name, digest in data['snapshot'].items():
                if name not in current:
                    current[name] = hashlib.sha256(Path(name).read_bytes()).hexdigest()
                if current[name] != digest or name in changes:
                    changes[name] = current[name]
            link=data.get('link')
            if link:
                for name in link['selection']['absent']:
                    key = 'absent:'+name
                    if Path(name).exists() or key in changes:
                        changes[key] = Path(name).exists()
    # Compiler environment and archive/link tools participate in configuration identity.
    args.value += [k+'='+os.environ.get(k,'') for k in ('SDKROOT','CPATH','C_INCLUDE_PATH','LIBRARY_PATH','DEVELOPER_DIR','MACOSX_DEPLOYMENT_TARGET','ZERO_AR_DATE')]
    record = {'dependency_changes': changes, 'architecture': platform.machine(), 'compilers': [compiler_identity(c) for c in args.compiler],
              'values': args.value, 'inputs': {str(p.resolve()): hashlib.sha256(p.read_bytes()).hexdigest() for p in args.input}}
    data = (json.dumps(record, sort_keys=True, indent=2) + '\n').encode()
    if args.output.is_file() and args.output.read_bytes() == data:
        return
    # GNU Make 3.81 compares whole seconds on this host. A changed signature
    # must be strictly newer even when the preceding compilation just ended.
    latest = max((int(p.stat().st_mtime) for p in args.newer_than if p.exists()), default=0)
    delay = latest + 1 - time.time()
    if delay > 5:
        raise RuntimeError('Build outputs have future timestamps; use a fresh contained build')
    if delay > 0:
        time.sleep(delay + 0.01)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    fd, name = tempfile.mkstemp(prefix=args.output.name + '.', dir=args.output.parent)
    try:
        with os.fdopen(fd, 'wb') as stream:
            stream.write(data)
        os.replace(name, args.output)
    finally:
        if os.path.exists(name):
            os.unlink(name)


if __name__ == '__main__':
    main()
