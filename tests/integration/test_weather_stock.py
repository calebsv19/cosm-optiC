"""Physical loss and retained wall along source-normal rays."""
from pathlib import Path
import sys
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from surface_weather_bake import graph_recipe,normals
from surface_weather_stock import remove

p=np.array([[1.,0,0],[0.,1,0],[-1.,0,0],[0,-1.,0],[0,0,.005],[0,0,-.005]])
f=np.array([[i,(i+1)%4,4] for i in range(4)]+[[(i+1)%4,i,5] for i in range(4)])
before,n=normals(p,f)
field=dict(id='loss',kind='weather_field',age=1.,seed=13,scale_m=1.,streak=0.,erosion=0.,pit_m=.1)
graph=dict(nodes=[field],outputs=dict(layer_coverage='loss'))
recipe=graph_recipe(graph,'sample')
loss,limits,stock=remove(p,f,n,before,graph,np.zeros(3),recipe)
assert np.allclose(stock['initial_m'][4:],.01)
assert np.allclose(loss[4:],.0035) and limits[0]>=2
assert np.allclose(stock['remaining_m'][4:],.003)
field['age']=0
loss,_,clean=remove(p,f,n,before,graph,np.zeros(3),recipe)
assert not loss.any() and np.array_equal(clean['remaining_m'],clean['initial_m'])
print('Opposing pits limited to 3.5 mm each, 3 mm remaining from 10 mm. Zero age preserves stock.')

from surface_weather_stock import fill,requested_deposit
field['age']=1.
coat=dict(field,id='oxide',pit_m=0.,buildup_m=.001)
graph['nodes'].append(coat)
graph['outputs']['top_coverage']='oxide'
recipe=graph_recipe(graph,'test')
recipe['layers'][0]['pit_m']=.002
loss,_,state=remove(p,f,n,before,graph,np.zeros(3),recipe)
saved={k:v.copy() for k,v in state.items()}
initial=state['initial_m'].copy()
for thickness in [.001,.002,.004]:
    recipe['layers'][1]['buildup_m']=thickness
    height,report=fill(p,f,n,before,graph,np.zeros(3),recipe,state)
    assert all(np.array_equal(state[k],v) for k,v in saved.items())
    assert np.allclose(height,state['deposited_m']-loss)
    assert np.allclose(state['filled_m']+state['open_m'],loss)
    assert np.allclose(state['filled_m']+state['above_m'],state['deposited_m'])
    assert np.allclose(height[4:],thickness-.002)
    assert np.allclose(state['remaining_m'][4:],.006)
dose=requested_deposit(p,graph,np.zeros(3),recipe,np.array([0,0,0,0,.002,.002]))
assert dose[-1]>dose[0]>0
recipe['floor_z_m']=-.005
height,_=fill(p,f,n,before,graph,np.zeros(3),recipe,state)
assert height[-1]<=0
print('Fill, flush, raised oxide, retained steel, cavity preference and floor protection passed')

from surface_weather_stock import growth_limit
# Inclined outward directions on a very narrow face can flip its winding.
# Exercise all corners of the independent displacement box.
import itertools
verts=np.array([[0.,0.,0.],[.001,0.,0.],[0.,.01,0.]])
tri=np.array([[0,1,2]])
directions=np.array([[.8,0,.6],[-.8,0,.6],[0,-.8,.6]])
projection=np.array([[0.,0.,1.]])
cap=growth_limit(verts,tri,directions,projection)
assert np.all((cap>0)&(cap<.001))
for bits in itertools.product((0,1),repeat=3):
    a,b,c=verts+directions*(cap*np.array(bits))[:,None]
    assert np.cross(b-a,c-a)[2]>0
print('Independent growth bounds preserve winding in all eight corner cases')

# An independent coating can cover an intact substrate. With loss tracking
# disabled, the established signed-target interpolation remains unchanged.
from surface_weather_bake import sample_heights,mask
recipe.pop('floor_z_m')
recipe['adaptive']['track_stock']=True
recipe['layers'][0]['pit_m']=0
loss,_,untouched=remove(p,f,n,before,graph,np.zeros(3),recipe)
height,_=fill(p,f,n,before,graph,np.zeros(3),recipe,untouched)
assert not loss.any() and np.allclose(height,mask(p,coat)*.004)
assert not untouched['filled_m'].any()
recipe['adaptive'].pop('track_stock')
a=mask(p,field)
b=mask(p,coat)
expected=recipe['layers'][0]['height_m']*a*(1-b)+recipe['layers'][1]['height_m']*b
assert np.allclose(sample_heights(p,graph,np.zeros(3),recipe),expected)
print('Intact substrate and legacy blending passed')
