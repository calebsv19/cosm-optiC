"""Conservative sheet separation for orientation-balanced, closed triangle soups."""
import itertools
import numpy as np


def repair(points,faces):
    """Cancel opposing pairs. Pair remaining sides by minimum normal turn.
    Connected corner fans become independent vertices at point contacts.
    No new caps or position welding. Reject open or inconsistent input.
    """
    source=len(faces)
    if np.any(np.diff(np.sort(faces,axis=1),axis=1)==0):
        raise ValueError('Repeated vertex in input triangle')
    a=np.argsort(faces,axis=1)
    parity=np.where((a[:,1]-a[:,0])%3==1,1,-1)
    u,inv=np.unique(np.sort(faces,axis=1),axis=0,return_inverse=True)
    sign=np.bincount(inv.ravel(),weights=parity).astype(int)
    u[sign<0]=u[sign<0,::-1]
    f=np.repeat(u,np.abs(sign),axis=0)
    if not len(f):
        raise ValueError('No oriented surface remains')
    face_count=len(f)
    a,b,c=points[f].transpose(1,0,2)
    n=np.cross(b-a,c-a)
    lengths=np.linalg.norm(n,axis=1)
    if not np.all(lengths>0):
        raise ValueError('Collapsed source triangle')
    n/=lengths[:,None]
    start=f.ravel()
    end=np.roll(f,-1,axis=1).ravel()
    keys=np.minimum(start,end)*np.int64(len(points))+np.maximum(start,end)
    def ordered(ids):
        return ids[np.argsort(keys[ids],kind='stable')]
    left=ordered(np.flatnonzero(start<end))
    right=ordered(np.flatnonzero(start>end))
    if not np.array_equal(keys[left],keys[right]):
        raise ValueError('Open edge or inconsistent winding. Cannot separate sheets.')
    _,indices,counts=np.unique(keys[left],return_index=True,return_counts=True)
    for i,count in zip(indices[counts>1],counts[counts>1]):
        if count>6:
            raise ValueError('Too many coincident edge sheets')
        candidates=right[i:i+count].copy()
        score=n[left[i:i+count]//3]@n[candidates//3].T
        order=max(itertools.permutations(range(count)),key=lambda p:sum(score[j,k] for j,k in enumerate(p)))
        right[i:i+count]=candidates[list(order)]
    # Each vertex link is a cycle of corners. Propagate the lowest ID along
    # both ends of every paired edge until each fan has its own stable ID.
    def next_corner(k):
        return k-k%3+(k+1)%3
    links=np.empty(len(start),dtype=np.int64)
    links[left]=next_corner(right)
    links[right]=next_corner(left)
    labels=np.arange(len(start))
    for _ in range(len(start).bit_length()+1):
        labels=np.minimum(labels,labels[links])
        links=links[links]
    roots,remap=np.unique(labels,return_inverse=True)
    ids=start[roots]
    v=points[ids]
    f=remap.reshape(-1,3)
    # Two distinct paired edges can share both endpoint IDs. Give each
    # sheet a unique midpoint so an indexed mesh retains the pairing.
    pairs=np.sort(np.stack([f.ravel()[left],f.ravel()[right]],axis=1),axis=1)
    _,rev,num=np.unique(pairs,axis=0,return_inverse=True,return_counts=True)
    multi=num[rev.ravel()]>1
    if multi.any():
        from surface_weather_refine import split
        mid=np.full(len(start),-1,dtype=np.int64)
        mid[left[multi]]=mid[right[multi]]=len(v)+np.arange(multi.sum())
        v=np.concatenate([v,v[pairs[multi]].mean(axis=1)])
        f=split(f,mid.reshape(-1,3))
    stats=dict(source_faces=source,cancelled_pairs=(source-face_count)//2,
               paired_junctions=int((counts>1).sum()),extra_fans=int(len(ids)-len(np.unique(ids))),
               split_parallel_edges=int(multi.sum()),repaired_triangles=len(f))
    return v,f,stats
