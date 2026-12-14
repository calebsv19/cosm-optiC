"""Physical finish stack. The source mesh is the intact outer envelope."""
import numpy as np
from surface_weather_bake import require


def validate(graph,recipe):
    settings=recipe['adaptive']
    layers=recipe['layers']
    require(settings.get('track_stock') is True,'Expose coats requires Track substrate loss')
    ports=['layer','top']+[item['id'] for item in graph.get('instances',[])]
    active=[k for k in ports if k not in ('layer','top') or k+'_coverage' in graph['outputs']]
    require(active==[item['port'] for item in layers] and len(ports)<=6 and
            all(item['buildup_m']>0 for item in layers),
            'Every coating needs a direct weather coverage input with positive thickness')
    for item in layers:
        item['slot']=ports.index(item['port'])
    depth=settings.get('cut_depth_m',0)
    width=settings.get('cut_width_m',0)
    require(0<=depth<=1 and width>=0 and (not depth or width>0),
            'A scratch needs a positive width and depth up to 1 m')
    require(all(np.isfinite(settings.get(k,0)) for k in ('cut_width_m','cut_offset_m','cut_angle_deg')),
            'Invalid scratch placement')


def scratch(points,settings):
    """V groove in local XZ, offset along its unit normal. Pits add to its depth."""
    depth=settings.get('cut_depth_m',0)
    if not depth:
        return 0.
    angle=np.deg2rad(settings.get('cut_angle_deg',0))
    distance=points[:,2]*np.cos(angle)-points[:,0]*np.sin(angle)-settings.get('cut_offset_m',0)
    return depth*np.maximum(0,1-2*np.abs(distance)/settings['cut_width_m'])


def expose(state,layers):
    # Consume outermost first. Only actual travel after contact and fold
    # protection can uncover a lower coat or remove the underlying material.
    loss=state['removed_m']
    remaining=loss.copy()
    thresholds=np.zeros(6)
    visible=np.zeros(len(loss),dtype=np.uint8)
    depth=0.
    for item in reversed(layers):
        slot=item['slot']
        thickness=item['buildup_m']
        depth+=thickness
        thresholds[slot]=depth
        consumed=np.minimum(remaining,thickness)
        state[f'coat_{slot}_remaining_m']=thickness-consumed
        remaining-=consumed
        visible[(visible==0)&(loss<depth)]=slot+1
    state.update(coat_depths_m=thresholds,substrate_cut_m=remaining,visible_slot=visible)
    counts={item['port']:int((visible==item['slot']+1).sum()) for item in layers}
    counts['base']=int((visible==0).sum())
    return dict(visible_vertices=counts,max_substrate_cut_m=float(remaining.max()),
                coat_depths_m=thresholds.tolist())
