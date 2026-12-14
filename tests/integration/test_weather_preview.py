"""Editor cache and transient mesh protocol guards, independent of GUI support."""
import tempfile
from pathlib import Path
import sys
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from surface_weather_preview import prepared, write_mesh
from surface_weather_bake import vector

v=np.array([[1.,0,0],[0,1,0],[0,0,1],[0,0,0]])
f=np.array([[0,1,2],[1,0,3],[2,1,3],[0,2,3]])
with tempfile.TemporaryDirectory() as tmp:
    cache=Path(tmp)/'item.npz'
    assert not prepared(v,f,v,False,cache)[-1]
    assert prepared(v,f,v,False,cache)[-1]
    assert not prepared(v+.01,f,v,False,cache)[-1]
    assert not prepared(v,f,v,True,cache)[-1]
    a,b,_,stats,hit=prepared(v,f,v,True,cache)
    assert hit and stats['repaired_triangles']==4
    path=Path(tmp)/'mesh.bin'
    write_mesh(dict(mesh=dict(vertices=list(map(vector,a)),normals=list(map(vector,v)),
        vertex_count=4,triangle_count=4,triangles=[dict(zip('abc',t)) for t in b])),path,a)
    assert path.stat().st_size==8+72*4+12*4
    assert np.array_equal(np.fromfile(path,np.uint32,offset=8+72*4),b.ravel())
print('Prepared cache reuse, mesh and sheet invalidation, binary viewport data passed')
