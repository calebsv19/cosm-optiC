"""Exercise dependency failure publication and real host direct-source linkage."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def main():
    parser=argparse.ArgumentParser();parser.add_argument('--work-root',type=Path,required=True);parser.add_argument('--fisics',type=Path);args=parser.parse_args()
    root=Path(__file__).resolve().parents[1]
    args.work_root.mkdir(parents=True,exist_ok=False)
    source=args.work_root/'probe.c';source.write_text('int main(void) { return 0; }\n')
    output=args.work_root/'probe.o';output.write_bytes(b'previous verified object')
    fake=args.work_root/'graph_producer.py'
    fake.write_text('''import json,os,sys
from pathlib import Path
a=sys.argv[1:];Path(a[a.index('-o')+1]).write_bytes(b'candidate object')
p=Path(a[a.index('--emit-deps-json')+1]);mode=os.environ['L4_FIXTURE_MODE']
if mode=='malformed':p.write_text('{')
if mode=='missing-edge':p.write_text(json.dumps({'edges':[{'from':'missing.c','to':'missing.h'}]}))
if mode=='corrected':p.write_text(json.dumps({'edges':[]}))
''')
    env=dict(os.environ,OPTIC_L4_SHARED_ROOT=str(root/'third_party/codework_shared'))
    command=[sys.executable,'-B',str(root/'tools/l4_fisics_compile.py'),'--',sys.executable,str(fake),'-c',str(source),'-o',str(output)]
    results=[]
    for mode in ['missing','malformed','missing-edge']:
        p=subprocess.run(command,env=dict(env,L4_FIXTURE_MODE=mode),capture_output=True,text=True)
        assert p.returncode!=0 and output.read_bytes()==b'previous verified object'
        assert not Path(str(output)+'.inputs.json').exists()
        results.append({'case':mode,'rejected':True,'previous_output_preserved':True})
    p=subprocess.run(command,env=dict(env,L4_FIXTURE_MODE='corrected'),capture_output=True,text=True)
    assert p.returncode==0,p.stderr
    assert output.read_bytes()==b'candidate object'
    graph=json.loads(Path(str(output)+'.inputs.json').read_text());assert str(source.resolve()) in graph['dependencies']
    results.append({'case':'corrected graph retry','published':True})
    header=args.work_root/'value.h';header.write_text('#define VALUE 7\n')
    one=args.work_root/'one.c';one.write_text('#include "value.h"\nint value(void) { return VALUE; }\n')
    two=args.work_root/'two.c';two.write_text('int value(void); int main(void) { return value()!=7; }\n')
    binary=args.work_root/'real-link'
    command=[sys.executable,'-B',str(root/'tools/l4_host_compile.py'),'--','cc',str(one),str(two),'-o',str(binary)]
    subprocess.run(command,env=env,check=True);subprocess.run([str(binary)],check=True)
    graph=json.loads(Path(str(binary)+'.inputs.json').read_text())
    assert {str(p.resolve()) for p in [one,two,header]}.issubset(graph['dependencies'])
    assert graph['link']['selection']['selected']
    results.append({'case':'real Clang multi-source and linker provenance','passed':True})
    foreign=args.work_root/'foreign/core_sim/include';foreign.mkdir(parents=True)
    (foreign/'foreign.h').write_text('#define FOREIGN_VALUE 0\n')
    foreign_source=args.work_root/'foreign.c';foreign_source.write_text('#include "foreign.h"\nint main(void) { return FOREIGN_VALUE; }\n')
    old=binary.read_bytes()
    bad=[sys.executable,'-B',str(root/'tools/l4_host_compile.py'),'--','cc','-I'+str(foreign),str(foreign_source),'-o',str(binary)]
    refused=subprocess.run(bad,env=env,capture_output=True,text=True)
    assert refused.returncode and 'unreviewed shared provider' in refused.stderr and binary.read_bytes()==old
    refused=subprocess.run(['make','-n','all','CORE_SIM_DIR='+str(foreign.parent),'SHARED_ROOT='+str(root/'third_party/codework_shared')],cwd=root,env=env,capture_output=True,text=True)
    assert refused.returncode and 'selected shared provider escapes' in refused.stderr
    results.append({'case':'unreviewed Make and compiler-observed shared providers','rejected':True})
    if args.fisics:
        binary=args.work_root/'alternate-real-link'
        command=[sys.executable,'-B',str(root/'tools/l4_fisics_compile.py'),'--',str(args.fisics),'--compat=gnu','-std=c11',str(one),str(two),'-o',str(binary)]
        subprocess.run(command,env=env,check=True);subprocess.run([str(binary)],check=True)
        graph=json.loads(Path(str(binary)+'.inputs.json').read_text())
        assert {str(p.resolve()) for p in [one,two,header]}.issubset(graph['dependencies'])
        assert len(graph['compiler_graphs'])==2 and graph['link']['selection']['selected']
        assert all(Path(p).is_file() for p in graph['dependencies'])
        old=binary.read_bytes();previous=one.read_bytes()
        try:
            one.write_text('#error intentional_dependency_publication_failure\n')
            result=subprocess.run(command,env=env,capture_output=True,text=True)
            assert result.returncode!=0 and binary.read_bytes()==old
        finally:one.write_bytes(previous)
        subprocess.run(command,env=env,check=True);subprocess.run([str(binary)],check=True)
        results.append({'case':'real fisiCs two-source graphs, host link, failure preservation and corrected retry','passed':True})
        compat=args.work_root/'compat.c'
        compat.write_text('enum { mask = 0xffffffffu, wide = ~1ull };\nint main(void) { return (unsigned)mask != 0xffffffffu || (unsigned long long)wide != ~1ull; }\n')
        binary=args.work_root/'compat-link'
        for mode in [['--compat=gnu'],['--compat','gnu']]:
            command=[sys.executable,'-B',str(root/'tools/l4_fisics_compile.py'),'--',str(args.fisics),*mode,'-std=c11',str(compat),'-o',str(binary)]
            subprocess.run(command,env=env,check=True);subprocess.run([str(binary)],check=True)
            graph=json.loads(Path(str(binary)+'.inputs.json').read_text())
            assert graph['command'][-1]=='--compat=gnu'
        results.append({'case':'explicit compatibility survives generic recipe standard flags','passed':True})
    (args.work_root/'result.json').write_text(json.dumps(results,indent=2));print(json.dumps(results))

if __name__=='__main__':main()
