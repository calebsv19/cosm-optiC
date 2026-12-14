"""Publish, load, duplicate and edit a portable overlay through the CLI."""
from pathlib import Path
import argparse
import json
import subprocess
import sys
import tempfile

TOOL = Path(__file__).resolve().parents[2]/'tools/surface_node_group.py'


def run(root, cli):
    source = dict(version=1, required_capability='optic.surface_graph_v1', color_space='linear',
                  nodes=[dict(id='paint',kind='color',value=[.1,.3,.2]),
                         dict(id='load',kind='scalar',value=.6),
                         dict(id='up',kind='surface_up'),
                         dict(id='area',kind='multiply',inputs=['up','load'])],
                  outputs=dict(base_color='paint',layer_coverage='area',layer_color='paint',
                               layer_detail_strength='load'))
    (root/'source').write_text(json.dumps(source))

    def call(graph, target, *args, fail=False):
        result = subprocess.run([sys.executable, TOOL,'--renderer',cli,'--graph',graph,
                                 '--out',target,*args],cwd=root,capture_output=True,text=True)
        assert bool(result.returncode)==fail, result.stderr
        if not fail:
            return json.loads((root/target).read_text())
        assert not (root/target).exists()

    group=call('source','group','publish','--slot','layer','--name','Dust',
               '--controls','{"load":"Dust amount"}')
    assert len(group['nodes'])==4
    args=['insert','group','--slot','top','--prefix','fresh']
    a=call('source','copy',*args,'--edits','{"load":{"value":0.2}}')
    assert a['nodes'][:4]==source['nodes']
    assert a['outputs']['top_detail_strength']=='fresh_load'
    assert a['node_groups'][0]['controls']=={'fresh_load':'Dust amount'}
    assert next(n for n in a['nodes'] if n['id']=='fresh_load')['value']==.2
    assert json.loads((root/'group').read_text())==group
    call('copy','occupied',*args,fail=True)
    call('source','private',*args,'--edits','{"paint":{"value":[1,1,1]}}',fail=True)
    call('source','bad',*args,'--edits','{"load":{"value":2}}',fail=True)
    call('source','rewire',*args,'--edits','{"load":{"id":"bad"}}',fail=True)
    rows=[dict(object_id=k,material_id=2) for k in ['a','b']]
    scene=dict(objects=[dict(object_id=k) for k in ['a','b']],
               extensions=dict(ray_tracing=dict(authoring=dict(object_materials=rows))))
    (root/'scene.json').write_text(json.dumps(scene))
    applied=call('copy','edited.json','apply','scene.json','--object-id','a')
    assert applied['extensions']['ray_tracing']['authoring']['object_materials']==[
        dict(rows[0],surface_graph=a),rows[1]]
    assert json.loads((root/'scene.json').read_text())==scene
    call('copy','nowhere','apply','scene.json','--object-id','missing',fail=True)
    print('Group export, independent insertion, overrides and refusal cases passed')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli',type=Path,required=True)
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp),parser.parse_args().cli.resolve())
