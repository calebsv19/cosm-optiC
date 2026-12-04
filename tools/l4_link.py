"""Bind actual native linker selection, including unsuccessful library searches."""
import os
import sys
from pathlib import Path
import subprocess
from l4_inputs import snapshot


def selection(path, output, temporary):
    data = path.read_bytes()
    if len(data) > 1024 * 1024:
        raise ValueError('link trace exceeds bound')
    selected = set(); absent = set(); outputs = set(); offset = 0; count = 0
    while offset < len(data):
        op = data[offset]; end = data.find(b'\0', offset+1)
        if end < 0 or end-offset > 4097 or count >= 10000:
            raise ValueError('malformed link trace')
        value = data[offset+1:end].decode(); offset = end+1; count += 1
        if op == 0 and count == 1:
            continue
        if op not in (0x10, 0x11, 0x40) or not value:
            raise ValueError('unknown link trace record')
        name = str(Path(os.path.abspath(value)))
        if op == 0x40: outputs.add(name)
        elif op == 0x10: selected.add(name)
        else: absent.add(name)
    if outputs != {str(output.absolute())} or not selected or selected & absent:
        raise ValueError('incomplete linker selection')
    return stable_selection(selected, absent, temporary)


def stable_selection(selected, absent, temporary):
    generated = {n for n in selected if Path(n).is_relative_to(temporary)}
    if any(Path(n).parent != temporary or Path(n).suffix != '.o' for n in generated):
        raise ValueError('unexpected driver intermediate')
    return {'selected': sorted(selected-generated), 'absent': sorted(absent)}


def gnu_selection(depfile, verbose, output, temporary):
    # GNU BFD emits one literal path per continuation and repeats each as a
    # phony target. Check both halves before accepting the ordered trace.
    if depfile.stat().st_size > 1024 * 1024 or verbose.stat().st_size > 4 * 1024 * 1024:
        raise ValueError('GNU link evidence exceeds bound')
    rule, separator, phony = depfile.read_text().partition('\n\n')
    target, *inputs = rule.split(' \\\n  ')
    if (target != str(output) + ':' or not separator or not inputs or len(inputs) > 10000
            or any(not name or '\n' in name or len(name) > 4096 for name in inputs)
            or phony != '\n\n'.join(name + ':' for name in inputs) + '\n'):
        raise ValueError('invalid GNU linker dependency rule')
    selected = {str(Path(name).absolute()) for name in inputs}
    absent = set()
    opened = set()
    lines = verbose.read_text().splitlines()
    if not any(line.startswith('GNU ld ') for line in lines):
        raise ValueError('missing GNU BFD verbose evidence')
    for line in lines:
        if line.startswith('attempt to open '):
            name, _, result = line[len('attempt to open '):].rpartition(' ')
            if not name or result not in ('failed', 'succeeded'):
                raise ValueError('invalid GNU linker search record')
            paths = absent if result == 'failed' else opened
        elif line.startswith('cannot find script file '):
            name, paths = line[len('cannot find script file '):], absent
        elif line.startswith('opened script file '):
            name, paths = line[len('opened script file '):], opened
        else:
            continue
        if not name or len(name) > 4096 or len(absent) + len(opened) >= 10000:
            raise ValueError('invalid GNU linker search evidence')
        paths.add(str(Path(name).absolute()))
    if not opened or opened - selected or absent & selected or not output.is_file():
        raise ValueError('incomplete GNU linker selection')
    return stable_selection(selected, absent, temporary)


def traced_link(command, env, stage, candidate, temporary):
    trace = stage/'link.trace'
    trace.unlink(missing_ok=True)
    if sys.platform.startswith('linux'):
        verbose = stage/'link.verbose'
        args = command + ['-Xlinker', '--dependency-file=' + str(trace), '-Xlinker', '--verbose']
        with verbose.open('wb') as stream:
            result = subprocess.call(args, env=dict(env, LC_ALL='C'), stdout=stream)
        return (result, None) if result else (0, gnu_selection(trace, verbose, candidate, temporary))
    result = subprocess.call(command + ['-Wl,-dependency_info,' + str(trace)], env=env)
    return (result, None) if result else (0, selection(trace, candidate, temporary))


def link(command, stage):
    temporary = stage/'driver'; temporary.mkdir()
    env = dict(os.environ, TMPDIR=str(temporary.resolve()))
    candidate = Path(command[command.index('-o')+1])
    first, before = traced_link(command, env, stage, candidate, temporary.resolve())
    if first: return first, None
    identities = snapshot(before['selected'])
    if any(Path(n).exists() for n in before['absent']):
        raise ValueError('unsuccessful linker search changed')
    second, after = traced_link(command, env, stage, candidate, temporary.resolve())
    if second: return second, None
    if before != after or identities != snapshot(after['selected']) or any(Path(n).exists() for n in after['absent']):
        raise ValueError('linker selection changed before publication')
    return 0, dict(selection=after, snapshot=identities)
