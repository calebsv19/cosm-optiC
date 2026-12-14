"""Exercise the smooth mesh weather adapter with a positively wound octahedron."""
from pathlib import Path
import sys
import copy

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from surface_weather_bake import bake, vector

verts=list(map(vector,[(1,0,0),(0,1,0),(-1,0,0),(0,-1,0),(0,0,1),(0,0,-1)]))
faces=[dict(a=i,b=(i+1)%4,c=4) for i in range(4)]+[dict(a=(i+1)%4,b=i,c=5) for i in range(4)]
asset=dict(mesh=dict(normal_provenance='generated_smooth',vertices=verts,normals=verts,triangles=faces,
                     vertex_count=6,normal_count=6,triangle_count=8))
graph=dict(nodes=[dict(kind='weather_field',id='rain',seed=17,scale_m=1.,streak=.5,erosion=0.,age=.85)],
           outputs=dict(layer_coverage='rain'))
recipe=dict(layers=[dict(port='layer',height_m=.04)])
a,b=copy.deepcopy(asset),copy.deepcopy(asset)
report=bake(a,graph,[0,0,0],recipe)
assert report['raised'] and report['edges']==12 and report['min_m']>=0 and a!=asset
assert bake(b,graph,[0,0,0],recipe)==report and a==b
recipe['layers'][0]['height_m']=-.04
assert bake(copy.deepcopy(asset),graph,[0,0,0],recipe)['recessed']==report['raised']
for operation in ('open','winding','collapse'):
    c=copy.deepcopy(asset)
    if operation=='open':
        c['mesh']['triangles'].pop()
        c['mesh']['triangle_count']-=1
    elif operation=='winding':
        c['mesh']['triangles'][0].update(a=1,b=0)
    else:
        c['mesh']['vertices'][0]=c['mesh']['vertices'][1]
    try:
        bake(c,graph,[0,0,0],recipe)
    except ValueError:
        continue
    raise AssertionError(operation)
print('Repeatable signed displacement and mesh refusal tests passed')

from surface_weather_bake import graph_recipe
rain=graph['nodes'][0]
rain.update(pit_m=.01,buildup_m=.003)
deposit=dict(rain,id='deposit',pit_m=0,buildup_m=.012)
graph['nodes'].append(deposit)
graph['outputs']['top_coverage']='deposit'
r=graph_recipe(graph,'sample')
assert [l['port'] for l in r['layers']]==['layer','top']
assert r['layers'][0]['height_m']==-.007 and r['layers'][1]['height_m']==.012
deposit['buildup_m']=.04
other=graph_recipe(graph,'sample')
assert other['layers'][0]==r['layers'][0] and other['layers'][1]['height_m']==.04
del graph['outputs']['top_coverage']
try:
    graph_recipe(graph,'sample')
except ValueError:
    pass
else:
    raise AssertionError('Disconnected deposit silently accepted')
print('Independent physical coverage controls passed')
