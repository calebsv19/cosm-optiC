"""Conformity, budget and local wall clearance regression for adaptive weather."""
import sys
from pathlib import Path
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from surface_weather_bake import safe_offsets
from surface_weather_refine import refine,split

# All edge combinations preserve area and orientation in a planar triangle.
v=np.array([[0.,0.],[1.,0.],[0.,1.],[.5,0.],[.5,.5],[0.,.5]])
for flags in range(8):
    ids=np.array([[3+i if flags&(1<<i) else -1 for i in range(3)]])
    sub=split(np.array([[0,1,2]]),ids)
    a,b,c=v[sub].transpose(1,0,2)
    area=np.linalg.det(np.stack([b-a,c-a],axis=1))
    assert np.all(area>0) and area.sum()==1

# Opposite sides of a thin closed octahedron, each moving toward the other.
p=np.array([[1,0,0],[0,1,0],[-1,0,0],[0,-1,0],[0,0,.005],[0,0,-.005]])
f=np.array([[i,(i+1)%4,4] for i in range(4)]+[[(i+1)%4,i,5] for i in range(4)])
n=p/np.linalg.norm(p,axis=1)[:,None]
limits=safe_offsets(p,f,n,np.array([0.,0.,0.,0.,-.1,-.1]))
assert np.allclose(limits[-2:],-.0035)
assert np.allclose(safe_offsets(p,f,n,np.full(6,.01)),.01)
print('10 mm wall retained 3 mm, outward motion unchanged')

settings=dict(max_edge_m=.6,min_edge_m=.15,tolerance_m=.005,triangle_budget=42,max_levels=5)
def sample(x):return np.maximum(x[:,0],0)**3
a,b,c,stats=refine(n,f,n,settings,sample)
assert len(b)==42 and stats['stop']=='triangle_budget'
edges=np.stack((b,np.roll(b,-1,axis=1)),axis=2).reshape(-1,2)
assert np.all(np.unique(np.sort(edges,axis=1),axis=0,return_counts=True)[1]==2)
assert len(np.unique(edges,axis=0))==len(edges)
assert np.array_equal(b,refine(n,f,n,settings,sample)[1])
try:
    refine(n,f[:-1],n,settings,sample)
except ValueError:
    pass
else:
    raise AssertionError('Open input accepted')
print('Split winding, watertight edges, deterministic face budget and open mesh refusal passed')

# With one split available and equal lengths, the view can steer a uniform
# field toward either hemisphere. The budget and winding remain unchanged.
one=dict(settings,triangle_budget=10,max_levels=1)
def choose(camera):
    cfg=dict(one,view_origin_m=camera,view_target_m=[0,0,0])
    pts,tri,_,receipt=refine(n,f,n,cfg,lambda x: np.zeros(len(x)))
    assert len(tri)==10 and receipt['priority']=='view'
    return pts[-1]
# Axial views share an equatorial silhouette. Aim at the upper and lower
# diagonal edges to test the independent focus term.
assert choose([0,0,4])[2]==0
assert choose([3,0,3])[2]>0 and choose([3,0,-3])[2]<0
for bad in ([0,0,0],[1,2],[np.inf,0,1]):
    try:
        choose(bad)
    except ValueError:
        continue
    raise AssertionError('Invalid camera accepted')
# At equal area and length, a genuinely curved edge beats a linear ramp.
from surface_weather_refine import allocation_priority
ids=np.array([[0,1,2]])
score=allocation_priority(n,f[:1],ids,np.zeros((3,3)),np.array([0,1,4]),
    np.array([1,4,0]),np.array([0.,1.,0.,0.,0.,0.]),np.array([.5,.5,-1.]),
    np.ones(3),np.ones(3),1.,.2,None)
assert score[2]>score[0]==score[1]
print('View reversal, camera validation and signed residual priority passed')
