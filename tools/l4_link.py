"""Bind actual Darwin linker selection, including unsuccessful library searches."""
import os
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
    generated = {n for n in selected if Path(n).is_relative_to(temporary)}
    if any(Path(n).parent != temporary or Path(n).suffix != '.o' for n in generated):
        raise ValueError('unexpected driver intermediate')
    return {'selected': sorted(selected-generated), 'absent': sorted(absent)}


def link(command, stage):
    temporary = stage/'driver'; temporary.mkdir()
    env = dict(os.environ, TMPDIR=str(temporary.resolve()))
    candidate = Path(command[command.index('-o')+1])
    trace = stage/'link.trace'
    args = command+['-Wl,-dependency_info,'+str(trace)]
    first = subprocess.call(args, env=env)
    if first: return first, None
    before = selection(trace, candidate, temporary.resolve())
    identities = snapshot(before['selected'])
    if any(Path(n).exists() for n in before['absent']):
        raise ValueError('unsuccessful linker search changed')
    second = subprocess.call(args, env=env)
    if second: return second, None
    after = selection(trace, candidate, temporary.resolve())
    if before != after or identities != snapshot(after['selected']) or any(Path(n).exists() for n in after['absent']):
        raise ValueError('linker selection changed before publication')
    return 0, dict(selection=after, snapshot=identities)
