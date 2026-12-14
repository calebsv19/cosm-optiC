"""Sheet separation preserves balanced geometry and rejects a missing side."""
import sys
from pathlib import Path
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from surface_weather_repair import repair

points=np.array([[0.,0,0],[1,0,0],[0,1,0],[0,0,1],[-1,0,0],[0,-1,0],[0,0,-1]])
first=np.array([[0,2,1],[0,1,3],[1,2,3],[2,0,3]])
other=np.array([0,4,6,5])[first]
faces=np.concatenate((first,other,first[:1],first[:1,::-1]))
v,f,stats=repair(points,faces)
assert len(v)==len(f)==8 and stats['extra_fans']==stats['cancelled_pairs']==1
assert np.allclose(np.unique(v,axis=0),np.unique(points,axis=0))
for invalid in (first[:-1],np.concatenate([first[:-1],first[-1:,::-1]])):
    try:
        repair(points,invalid)
    except ValueError:
        continue
    raise AssertionError('unbalanced edge accepted')
print('Opposing pairs, separated contact and refusal of open/wrong winding passed')
