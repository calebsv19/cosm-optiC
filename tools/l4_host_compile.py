#!/usr/bin/env python3
"""Capture all native source dependencies and preserve the previous output on failure."""
import json, os, shlex, subprocess, sys, tempfile
from pathlib import Path
from l4_shared_compile import escape
from l4_inputs import snapshot, check_dependencies
from l4_link import link

def main():
    command=sys.argv[1:]
    if command[:1]==['--']:command=command[1:]
    seen=set();unique=[]
    for x in command:
        if x.endswith(('.c','.m','.cpp','.cc')):
            key=str(Path(x).resolve())
            if key in seen:continue
            seen.add(key)
        unique.append(x)
    command=unique
    sources=[x for x in command if x.endswith(('.c','.m','.cpp','.cc'))]
    if '-o' not in command:return subprocess.call(command)
    output=Path(command[command.index('-o')+1]);output.parent.mkdir(parents=True,exist_ok=True)
    filtered=[];skip=False
    for x in command:
        if skip:skip=False;continue
        if x in ('-MF','-MT','-MQ'):skip=True;continue
        if x in ('-MD','-MMD','-MP'):continue
        filtered.append(x)
    # Link inputs never enter dependency preprocessing. All preprocessing/semantic
    # options retain their original order and source spelling.
    pre=[];skip=False
    for x in filtered:
        if skip:skip=False;continue
        if x in ('-o','-framework','-Xlinker'):skip=True;continue
        if x=='-c' or x.endswith(('.o','.a')) or x.startswith(('-L','-l','-Wl,')):continue
        pre.append(x)
    graph=subprocess.run(pre+['-M','-MT','L4INPUT'],capture_output=True,text=True) if sources else subprocess.CompletedProcess([],0,'','')
    if graph.returncode:sys.stderr.write(graph.stderr);return graph.returncode
    deps=set()
    for line in graph.stdout.replace(chr(92)+chr(10),' ').splitlines():
        if not line.strip():continue
        if not line.startswith('L4INPUT:'):raise ValueError('unexpected dependency rule')
        deps.update(str(Path(n).resolve()) for n in shlex.split(line.split(':',1)[1]))
    if sources and (not deps or not all(Path(n).is_file() for n in deps)):raise ValueError('invalid compiler dependency graph')
    check_dependencies(deps);before=snapshot(deps)
    with tempfile.TemporaryDirectory(prefix='.native-',dir=output.parent) as directory:
        stage=Path(directory);candidate=stage/'output';args=list(filtered);args[args.index('-o')+1]=str(candidate)
        result,link_record=(subprocess.call(args),None) if '-c' in filtered else link(args,stage)
        if result:return result
        if before!=snapshot(deps):raise ValueError('compiler inputs changed during compilation')
        if link_record:deps.update(link_record['selection']['selected'])
        dep=stage/'output.d';dep.write_text(escape(output)+': '+' '.join(escape(n) for n in sorted(deps))+'\n'+''.join(escape(n)+':\n' for n in sorted(deps)))
        record=stage/'inputs.json';record.write_text(json.dumps({'command':filtered,'sources':sources,'dependencies':sorted(deps),'snapshot':snapshot(deps),'link':link_record},indent=2)+'\n')
        os.replace(dep,output.with_suffix('.d') if '-c' in filtered else Path(str(output)+'.d'))
        os.replace(record,Path(str(output)+'.inputs.json'));os.replace(candidate,output)
    return 0

if __name__=='__main__':
    try:raise SystemExit(main())
    except (ValueError,OSError,IndexError) as error:
        print('native dependency publication failed: '+str(error),file=sys.stderr);raise SystemExit(1)
