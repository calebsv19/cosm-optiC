"""Substrate history on the refined rest mesh. Distances are in meters."""
import numpy as np
from surface_weather_bake import coverage_node, mask, ray_distances, require


def requested_loss(points,graph,origin,recipe):
    loss=np.zeros(len(points))
    for layer in recipe['layers']:
        require('pit_m' in layer and 'buildup_m' in layer,
                'Tracked weather requires separate pit and buildup distances')
        require(0<=layer['buildup_m']<=1,'Invalid deposit height')
        pit=layer['pit_m']
        require(np.isfinite(pit) and 0<=pit<=1,'Invalid pit depth')
        if pit:
            loss+=pit*mask(points+origin,coverage_node(graph,layer['port']))
    if recipe.get('adaptive',{}).get('expose_layers'):
        from surface_weather_exposure import scratch
        loss+=scratch(points,recipe['adaptive'])
    return loss


def protect(points,recipe,amount):
    _,ids,counts=np.unique(points,axis=0,return_inverse=True,return_counts=True)
    contacts=counts[ids.ravel()]>1
    amount[contacts]=0
    if 'floor_z_m' in recipe:
        amount[points[:,2]<=recipe['floor_z_m']+amount.max()]=0
    return int(contacts.sum())


def avoid_folds(points,faces,direction,before,amount):
    original=amount.copy()
    for _ in range(24):
        moved=points+direction*amount[:,None]
        a,b,c=moved[faces].transpose(1,0,2)
        bad=np.sum(before*np.cross(b-a,c-a),axis=1)<=0
        if not bad.any():
            return moved,int((amount!=original).sum())
        amount[np.unique(faces[bad])]*=.5
    raise ValueError('Cannot preserve orientation. Reduce weather depth.')


def remove(points,faces,normal,before,graph,origin,recipe):
    target=requested_loss(points,graph,origin,recipe)
    pinned=protect(points+origin,recipe,target)
    initial=ray_distances(points,faces,normal,target,thickness=True)
    # Missing intersections on sharp, concave features never grant unlimited travel.
    loss=np.minimum(target,np.where(np.isfinite(initial),.35*initial,0))
    limited=int((loss!=target).sum())
    steel,folds=avoid_folds(points,faces,-normal,before,loss)
    # Remeasure with both sides moved, along the same reference directions.
    remaining=ray_distances(steel,faces,normal,loss,thickness=True)
    state=dict(initial_m=initial,removed_m=loss,remaining_m=remaining)
    return loss,(limited,pinned,folds),state


def requested_deposit(points,graph,origin,recipe,loss):
    """Bounded cavity preference. More of the same dose sticks in deeper cuts."""
    depth=sum(layer['pit_m'] for layer in recipe['layers'])
    capture=.30+.70*np.clip(loss/depth,0,1) if depth else 1.
    dose=np.zeros(len(points))
    for layer in recipe['layers']:
        height=layer['buildup_m']
        if height:
            dose+=height*mask(points+origin,coverage_node(graph,layer['port']))
    return dose*capture


def growth_limit(steel,faces,normal,before):
    """Fixed per-vertex ceiling independent of requested deposition.

    Project the oriented double area onto the original face normal. For
    independent outward travels in [0,t], negative linear and pair terms
    bound the loss of projected area by B*t+C*t*t. Stay below its first
    positive root on every incident triangle. This prevents a larger dose
    from triggering an abrupt one-ring reduction.
    """
    def projected(a,b):
        return np.einsum('ij,ij->i',before,np.cross(a,b))
    a,b,c=steel[faces].transpose(1,0,2)
    u,v,w=normal[faces].transpose(1,0,2)
    area=projected(b-a,c-a)
    require(np.all(area>0),'Invalid remaining substrate orientation')
    linear=sum(np.maximum(0,-x) for x in
               (projected(u,b-c),projected(v,c-a),projected(w,a-b)))
    pair=sum(np.maximum(0,-x) for x in
             (projected(u,v),projected(v,w),projected(w,u)))
    denominator=linear+np.sqrt(linear*linear+4*pair*area)
    limit=np.divide(1.96*area,denominator,out=np.full(len(area),np.inf),where=denominator>0)
    ceiling=np.full(len(steel),np.inf)
    for ids in faces.T:
        np.minimum.at(ceiling,ids,limit)
    return ceiling


def fill(points,faces,normal,before,graph,origin,recipe,stock):
    from surface_weather_bake import safe_offsets
    loss=stock['removed_m']
    steel=points-normal*loss[:,None]
    dose=requested_deposit(points,graph,origin,recipe,loss)
    # A larger dose must never erase an earlier deposit by widening
    # a global floor exclusion band. Keep the substrate band fixed, then
    # clip the local outward travel to the remaining distance to the plane.
    protect(points+origin,{},dose)
    if 'floor_z_m' in recipe:
        floor=recipe['floor_z_m']
        dose[points[:,2]+origin[2]<=floor+sum(l['pit_m'] for l in recipe['layers'])]=0
        down=normal[:,2]<0
        permitted=np.maximum(0,steel[down,2]+origin[2]-floor)/(-normal[down,2])
        dose[down]=np.minimum(dose[down],permitted)
    # Limit the new outer surface against the actual eroded wall. Do not
    # rescale steel loss when a deposit would collide or invert a face.
    amount=dose.copy()
    folds=limited=0
    if dose.any():
        amount=safe_offsets(steel,faces,normal,dose).copy()
        limited=int((amount!=dose).sum())
        ceiling=growth_limit(steel,faces,normal,before)
        folds=int((amount>ceiling).sum())
        np.minimum(amount,ceiling,out=amount)
    filled=np.minimum(loss,amount)
    excess=amount-filled
    open_depth=loss-filled
    stock.update(deposited_m=amount,filled_m=filled,above_m=excess,open_m=open_depth)
    return excess-open_depth,dict(deposited_vertices=int((amount>0).sum()),
        partial_fill_vertices=int(((filled>0)&(open_depth>0)).sum()),
        full_pits=int(((loss>0)&(open_depth==0)).sum()),
        raised_vertices=int((excess>0).sum()),max_above_m=float(excess.max()),
        max_fill_m=float(filled.max()),max_deposit_m=float(amount.max()),
        clearance_limited=limited,
        fold_limited=folds)
