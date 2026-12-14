"""Depth transitions, contact limits and optional preview payload."""
from pathlib import Path
import sys
import tempfile
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from surface_weather_bake import graph_recipe,normals,sample_heights,vector
from surface_weather_stock import remove
from surface_weather_exposure import expose
from surface_weather_preview import write_mesh

settings=dict(track_stock=True,expose_layers=True,cut_width_m=.1,cut_depth_m=.02,
              triangle_budget=256,max_levels=1)
nodes=[dict(id=name,kind='weather_field',pit_m=0,buildup_m=height)
       for name,height in [('primer',.004),('paint',.002)]]
graph=dict(nodes=nodes,outputs=dict(layer_coverage='primer',top_coverage='paint'),refinement=settings)
recipe=graph_recipe(graph,'test')
state=dict(removed_m=np.array([0,.0019,.002,.0059,.006,.01]))
expose(state,recipe['layers'])
assert state['visible_slot'].tolist()==[2,2,1,1,0,0]
assert np.allclose(state['substrate_cut_m'],[0,0,0,0,0,.004])
assert np.allclose(state['removed_m'],.006-state['coat_0_remaining_m']-
                   state['coat_1_remaining_m']+state['substrate_cut_m'])
points=np.array([[1.,0,0],[0.,1,0],[-1.,0,0],[0,-1.,0],[0,0,.005],[0,0,-.005]])
faces=np.array([[i,(i+1)%4,4] for i in range(4)]+[[(i+1)%4,i,5] for i in range(4)])
before,n=normals(points,faces)
assert np.allclose(sample_heights(points,graph,np.zeros(3),recipe)[4:],-.018)
loss,_,state=remove(points,faces,n,before,graph,np.zeros(3),recipe)
assert np.allclose(loss[4:],.0035)
expose(state,recipe['layers'])
assert state['visible_slot'][4:].tolist()==[1,1]
asset=dict(mesh=dict(vertex_count=6,triangle_count=8,vertices=list(map(vector,points)),
           normals=list(map(vector,n)),triangles=[dict(zip('abc',f)) for f in faces]))
with tempfile.TemporaryDirectory() as folder:
    path=Path(folder)/'preview'
    write_mesh(asset,path,points)
    original=path.read_bytes()
    write_mesh(asset,path,points,dict(cut_m=loss,coat_depths_m=state['coat_depths_m']))
    assert path.read_bytes()==original+b'CUT1'+state['coat_depths_m'].tobytes()+loss.tobytes()
for bad in [dict(track_stock=False),dict(cut_width_m=0),dict(cut_depth_m=-1)]:
    try:
        graph_recipe(dict(graph,refinement=dict(settings,**bad)),'test')
    except ValueError:
        continue
    raise AssertionError(bad)
print('Exposure boundaries, retained stock, clipped thin wall, preview payload and invalid settings passed.')
