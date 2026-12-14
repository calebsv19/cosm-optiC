"""Conforming edge subdivision for a closed, smooth scalar displacement surface."""
import numpy as np


def unit(v):
    lengths=np.linalg.norm(v,axis=1)
    if not np.all(lengths>1e-12):
        raise ValueError('Invalid or opposing smooth normals')
    return v/lengths[:,None]


def split(f,mid):
    """One midpoint ID per edge. Preserve winding for all eight split masks."""
    out=[]
    for face,ids in zip(f.tolist(),mid.tolist()):
        count=sum(i>=0 for i in ids)
        if count==0:
            out.append(face)
            continue
        if count==3:
            a,b,c=face
            x,y,z=ids
            out.extend(((a,x,z),(x,b,y),(z,y,c),(x,y,z)))
            continue
        k=next(i for i in range(3) if ids[i]>=0 and ids[i-1]<0)
        a,b,c=face[k:]+face[:k]
        x,y=ids[k],ids[(k+1)%3]
        out.append((a,x,c))
        if count==1:
            out.append((x,b,c))
        else:
            out.extend(((x,b,y),(x,y,c)))
    return np.asarray(out,dtype=np.int64)


def view_parameters(settings):
    if not any(key in settings for key in ('view_origin_m','view_target_m')):
        return None
    eye=np.asarray(settings.get('view_origin_m'),float)
    target=np.asarray(settings.get('view_target_m'),float)
    if eye.shape!=(3,) or target.shape!=(3,) or not np.isfinite([eye,target]).all():
        raise ValueError('Expected finite camera origin and target in meters')
    distance=np.linalg.norm(target-eye)
    if distance<1e-8:
        raise ValueError('Degenerate refinement camera')
    return eye,(target-eye)/distance,distance


def allocation_priority(points,faces,ids,mid,a,b,h,m,err,lengths,hi,tol,view):
    """Estimate benefit per edge. Face error still determines eligibility."""
    # A large residual at a face center need not implicate all three edges.
    residual=np.abs(m-.5*(h[a]+h[b]))
    variation=np.abs(h[a]-h[b])
    score=(.8*residual+.2*err+.12*variation)/tol + .2*lengths/hi
    xyz=points[faces]
    cross=np.cross(xyz[:,1]-xyz[:,0],xyz[:,2]-xyz[:,0])
    area=np.linalg.norm(cross,axis=1)
    weight=np.bincount(ids.ravel(),np.repeat(area,3),minlength=len(a))
    # Bound the area bias so fine features still compete on small triangles.
    scale=np.sqrt(np.clip(weight/max(np.mean(weight),1e-20),.36,3.24))
    if view is None:
        return score*scale
    eye,direction,distance=view
    ray=mid-eye
    depth=ray@direction
    lateral=np.linalg.norm(ray-depth[:,None]*direction,axis=1)
    focus=np.exp(-np.square(lateral/(distance*.12)))
    facing=np.sum(cross*(eye-xyz[:,0]),axis=1)>0
    visible_sides=np.bincount(ids.ravel(),np.repeat(facing.astype(float),3),minlength=len(a))
    # Adjacent faces of opposite facing indicate a potential silhouette.
    importance=np.where(visible_sides==1,1.65,np.where(visible_sides==2,1.,.34))
    near=np.clip(distance/np.maximum(depth,1e-8),.65,1.6)
    return score*scale*np.where(depth>0,importance*near*(1+1.7*focus),.15)


def refine(points,faces,normals,settings,sample):
    lo,hi,tol=[float(settings[k]) for k in ('min_edge_m','max_edge_m','tolerance_m')]
    budget,levels=settings['triangle_budget'],settings['max_levels']
    if not (0<lo<=hi and tol>0 and np.isfinite([lo,hi,tol]).all() and
            type(levels) is int and 0<=levels<=10 and type(budget) is int and
            len(faces)<=budget<=1000000):
        raise ValueError('Invalid edge lengths, tolerance, refinement limit or face budget')
    view=view_parameters(settings)
    normals=unit(normals)
    history=[]
    for level in range(levels+1):
        all_edges=np.stack((faces,np.roll(faces,-1,axis=1)),axis=2).reshape(-1,2)
        edges,ids,counts=np.unique(np.sort(all_edges,axis=1),axis=0,return_inverse=True,return_counts=True)
        if np.any(counts!=2):
            raise ValueError('Refinement requires closed two-sided edges')
        ids=ids.reshape(-1,3)
        a,b=edges.T
        delta=points[b]-points[a]
        lengths=np.linalg.norm(delta,axis=1)
        mid=(points[b]+points[a])*.5
        # Average the endpoint tangent corrections with the chord midpoint.
        # A flat region stays planar. Original vertices stay fixed.
        correction=np.sum(delta*normals[b],axis=1)[:,None]*normals[b]
        correction-=np.sum(delta*normals[a],axis=1)[:,None]*normals[a]
        if not settings.get('separate_sheets'):
            mid+=correction*.125
        centers=points[faces].mean(axis=1)
        h,m,c=np.split(sample(np.concatenate((points,mid,centers))),[len(points),len(points)+len(mid)])
        err=np.abs(m-(h[a]+h[b])*.5)
        center_error=np.abs(c-h[faces].mean(axis=1))
        np.maximum.at(err,ids.ravel(),np.repeat(center_error,3))
        need=(lengths>hi)|((lengths>lo)&(err>tol))
        # Keep triangles close to isotropic in active regions. Only edges
        # surrounding a marked face propagate to its unmarked neighbours.
        active=need[ids].any(axis=1)
        near=ids[active].ravel()
        need[near]|=lengths[near]>lo
        if settings.get('separate_sheets'):
            # Do not split just one copy of a coincident seam at budget cutoff.
            _,rev,counts=np.unique(points,axis=0,return_inverse=True,return_counts=True)
            contact=counts[rev.ravel()]>1
            need[contact[a]&contact[b]]=False
        marked=np.flatnonzero(need)
        history.append(dict(triangles=len(faces),requested_edges=len(marked),
                            peak_probe_error_m=float(err.max()),over_tolerance=int((err>tol).sum())))
        if not len(marked):
            reason='resolution_limit' if np.any(err>tol) else 'tolerance'
            break
        if level==levels:
            reason='level_limit'
            break
        # Every split edge contributes two new faces on a closed mesh.
        room=(budget-len(faces))//2
        if len(marked)>room:
            if not room:
                reason='triangle_budget'
                break
            priority=allocation_priority(points,faces,ids,mid,a,b,h,m,err,lengths,hi,tol,view)[marked]
            marked=marked[np.argsort(-priority,kind='stable')[:room]]
        mids=np.full(len(edges),-1,dtype=np.int64)
        mids[marked]=np.arange(len(marked))+len(points)
        points=np.concatenate((points,mid[marked]))
        if settings.get('separate_sheets'):
            # Linear subdivision does not use smooth tangent corrections.
            normals=np.concatenate((normals,normals[a[marked]]))
        else:
            normals=np.concatenate((normals,unit(normals[a[marked]]+normals[b[marked]])))
        faces=split(faces,mids[ids])
    return points,faces,normals,dict(stop=reason,passes=history,priority="view" if view else "surface")
