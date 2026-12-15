"""Validate native editor event production against the existing MCP acceptance scenes."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import subprocess
import sys

CASES = {
    'camera': {'camera.set_pose','scene.undo','scene.redo'},
    'lighting': {'lighting.set_primary','lighting.set_environment'},
    'object': {'object.create','object.set_transform','object.rename'},
    'material': {'material.assign'},
    'render': {'render.started','render.verified','render.failed','render.canceled'},
}


def check(directory,case):
    rows = [json.loads(path.read_bytes()) for path in directory.glob('optic-*.json')]
    methods = Counter(row['method'] for row in rows)
    assert CASES[case]<=methods.keys(),(case,methods)
    for row in rows:
        assert row['schema']=='optic_capture_v1' and row['session_id']==case
        assert row['at_us']>0 and row['revision']>=0
        assert not row['method'].endswith(('.read','.list','.results','.status'))
        assert not set(row['parameters']).intersection(('name','path','scene_path','graph','source'))
    if case=='camera':
        # The native acceptance scene also submits rejected poses and stale revisions.
        assert methods['camera.set_pose']==2,methods
    if case=='render':
        for job,result in [('mcp-direct','verified'),('mcp-disney','verified'),
                           ('mcp-failed','failed'),('mcp-cancel','canceled')]:
            sequence = sorted((row for row in rows if row.get('run_id')==job),key=lambda row:row['at_us'])
            assert [row['method'] for row in sequence]==['render.started','render.'+result],sequence
            assert sequence[0]['revision']==sequence[1]['revision']
    return methods


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--binary',type=Path,required=True)
    parser.add_argument('--output-root',type=Path,required=True)
    parser.add_argument('--cases',nargs='+',choices=CASES,default=list(CASES))
    args = parser.parse_args()
    root = args.output_root.resolve()
    root.mkdir(parents=True,exist_ok=False)
    for case in args.cases:
        directory = root/case
        directory.mkdir(mode=0o700)
        test = 'test_material_authoring_t1.py' if case=='material' else f'test_{case}_mcp.py'
        cmd = [sys.executable,'-B',str(Path(__file__).with_name(test)),
               '--binary',str(args.binary.resolve()),'--output-root',str(root/(case+'-fixture'))]
        if case=='material':
            cmd.append('--mcp')
        subprocess.run(cmd,env=dict(os.environ,OPTIC_CAPTURE_DIR=str(directory)),check=True)
        methods = check(directory,case)
        (root/(case+'.json')).write_text(json.dumps(methods,indent=2))
        print(case,methods,flush=True)


if __name__=='__main__':
    main()
