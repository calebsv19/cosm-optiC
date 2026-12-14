"""Usage: python3 tests/integration/test_surface_finish_stack.py RENDERER"""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from surface_finish_stack import append_instance, CAPS, FORMAT


def check(graph,expected):
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/'graph.json'
        path.write_text(json.dumps(graph))
        result=subprocess.run([sys.argv[1],'--validate-surface-graph',path],capture_output=True)
        assert (result.returncode==0 if expected else result.returncode>0), result


base=dict(version=3,required_capability=CAPS[3],color_space='linear',
          nodes=[dict(id='base',kind='color',value=[.2,.3,.4])],outputs=dict(base_color='base'))
package=dict(slot='layer',format=FORMAT,controls={'amount':'Amount'},
             nodes=[dict(id='amount',kind='scalar',value=.5),dict(id='paint',kind='color',value=[.1,.2,.3])],
             outputs=dict(color='paint',coverage='amount'))
g=base
for i in range(4):
    g=append_instance(g,package,'shared','coat'+str(i),{'amount':{'value':.2*i}})
assert len(g['definitions'])==1 and len(base['nodes'])==1 and package['nodes'][0]['value']==.5
check(g,True)
g['instances'][1]['bindings']={'amount':'coat0_amount'}
check(g,True)
for edit in [dict(definition='missing'),dict(id='coat0'),dict(bindings={'amount':'base'}),
             dict(bindings={'paint':'base'}),dict(bindings={'amount':'unknown'})]:
    invalid=copy.deepcopy(g)
    invalid['instances'][1].update(edit)
    check(invalid,False)
g['instances'].append(dict(id='fifth',definition='shared',bindings={}))
check(g,False)
print('Finish stack validation passed')
weather=dict(id='rain',kind='weather_field',scale_m=.07,age=.3,erosion=.5,streak=.6,seed=37)
base['nodes'].append(weather)
base['outputs']['roughness']='rain'
check(base,True)
for key,bad in [('age',-1),('erosion',1.1),('streak',2),('seed',3.5),('scale_m',0)]:
    invalid=copy.deepcopy(base)
    invalid['nodes'][-1][key]=bad
    check(invalid,False)
print('Weather validation passed')
weather.update(buildup_m=.0045,pit_m=.0005)
base['refinement']=dict(min_edge_m=.003,max_edge_m=.016,tolerance_m=.00052,
                        triangle_budget=320000,max_levels=2,separate_sheets=True)
check(base,True)
for key,bad in [('buildup_m',-1),('pit_m',1.1),('pit_m','1'),('buildup_m',None),
                ('min_edge_m',.05),('triangle_budget',320000.5),('triangle_budget',1000001),
                ('max_levels',11),('tolerance_m',0),('separate_sheets',1)]:
    invalid=copy.deepcopy(base)
    target=invalid['nodes'][-1] if key in weather else invalid['refinement']
    target[key]=bad
    check(invalid,False)
print('Physical controls and refinement validation passed')
