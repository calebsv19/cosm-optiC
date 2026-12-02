#!/usr/bin/env python3
"""Publish native fisiCs output only with each source's actual include graph."""
import json,os,shlex,subprocess,sys,tempfile
from pathlib import Path
from l4_shared_compile import escape
from l4_inputs import snapshot, check_dependencies
from l4_link import link

def main():
    command=sys.argv[1:]
    if command[:1]==['--']:command=command[1:]
    # Keep preprocessing semantics; drop host-only driver flags in direct-source recipes.
    clean=[];skip=False
    for x in command:
        if skip:skip=False;continue
        if x in ('-arch','-MF','-MT','-MQ'):skip=True;continue
        if x in ('-g','-MMD','-MD','-MP') or (x.startswith('-W') and not x.startswith('-Wl,')):continue
        clean.append(x)
    # Generic recipes append -std after CC. Honor the explicitly selected
    # fisiCs compatibility mode after those standard flags (last option wins).
    modes=[];ordered=[];i=0
    while i<len(clean):
        x=clean[i];i+=1
        if x=='--compat':
            modes.append('--compat='+clean[i]);i+=1
        elif x.startswith('--compat='):modes.append(x)
        else:ordered.append(x)
    command=[];seen=set()
    for x in ordered+modes:
        if x.endswith('.c'):
            name=str(Path(x).resolve())
            if name in seen:continue
            seen.add(name)
        command.append(x)
    sources=list(dict.fromkeys(x for x in command if x.endswith('.c')))
    if '-o' not in command:return subprocess.call(command)
    output=Path(command[command.index('-o')+1]);output.parent.mkdir(parents=True,exist_ok=True)
    compile_args=[];skip=False
    for x in command:
        if skip:skip=False;continue
        if x in ('-o','-framework','-Xlinker'):skip=True;continue
        if x in sources or x=='-c' or x.endswith(('.o','.a')) or x.startswith(('-L','-l','-Wl,')):continue
        compile_args.append(x)
    with tempfile.TemporaryDirectory(prefix='.fisics-native-',dir=output.parent) as directory:
        stage=Path(directory);objects=[];deps=set();graphs=[]
        for i,source in enumerate(sources):
            obj=stage/(str(i)+'.o');graph=stage/(str(i)+'.json')
            result=subprocess.call(compile_args+['-c',source,'-o',str(obj),'--emit-deps-json',str(graph)])
            if result:return result
            if not graph.is_file() or graph.is_symlink() or graph.stat().st_size>1024*1024:raise ValueError('missing or excessive compiler graph')
            data=json.loads(graph.read_text())
            if not isinstance(data.get('edges'),list) or len(data['edges'])>10000:raise ValueError('missing compiler include edges')
            paths={source}
            for edge in data['edges']:
                paths.update((edge['from'],edge['to']))
            for name in paths:
                escape(name)
                if not Path(name).is_file():raise ValueError('unavailable compiler dependency: '+name)
                deps.add(str(Path(name).resolve()))
            graphs.append({'source':source,'edges':data['edges']});objects.append(str(obj))
        check_dependencies(deps)
        candidate=stage/'output'
        link_record=None
        if '-c' in command:
            if len(objects)!=1:raise ValueError('object compile requires one source')
            os.replace(objects[0],candidate)
        else:
            # fisiCs owns every C object. Its driver does not expose Darwin's
            # dependency-info switch, so bind the ordinary host linker explicitly.
            args=shlex.split(os.environ.get('OPTIC_L4_LINK_CC','cc'))
            i=1
            while i<len(command):
                x=command[i];i+=1
                if x in sources:continue
                if x in ('-o','-framework','-Xlinker'):
                    value=command[i];i+=1
                    args.extend((x,str(candidate) if x=='-o' else value));continue
                if x in ('-I','-D','-include','-isystem','--overlay','--compat'):
                    i+=1;continue
                if x.startswith(('-I','-D','-std=','--overlay=','--compat=')):continue
                if x.endswith(('.o','.a','.dylib','.so')) or x.startswith(('-L','-l','-Wl,')):
                    args.append(x);continue
                raise ValueError('unsupported alternate linker input: '+x)
            result,link_record=link(args+objects,stage)
            if link_record:link_record['driver']=args[:len(shlex.split(os.environ.get('OPTIC_L4_LINK_CC','cc')))]
            if result:return result
            generated=set(str(Path(n).absolute()) for n in objects)
            link_record['generated_objects']={n:h for n,h in link_record['snapshot'].items() if n in generated}
            link_record['selection']['selected']=[n for n in link_record['selection']['selected'] if n not in generated]
            link_record['snapshot']={n:h for n,h in link_record['snapshot'].items() if n not in generated}
            deps.update(link_record['selection']['selected'])
        dep=stage/'output.d';dep.write_text(escape(output)+': '+' '.join(escape(p) for p in sorted(deps))+'\n'+''.join(escape(p)+':\n' for p in sorted(deps)))
        record=stage/'inputs.json';record.write_text(json.dumps({'command':command,'sources':sources,'dependencies':sorted(deps),'compiler_graphs':graphs,'link':link_record,'snapshot':snapshot(deps)},indent=2)+'\n')
        os.replace(dep,output.with_suffix('.d') if '-c' in command else Path(str(output)+'.d'))
        os.replace(record,Path(str(output)+'.inputs.json'));os.replace(candidate,output)
    return 0
if __name__=='__main__':
    try:raise SystemExit(main())
    except (OSError,ValueError,KeyError,TypeError,IndexError) as e:
        print('fisiCs native dependency publication failed: '+str(e),file=sys.stderr);raise SystemExit(1)
