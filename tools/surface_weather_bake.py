"""Bake signed weather coverage into an independent meter-scale runtime mesh scene.

Requires numpy and cc. Supports a translated smooth closed mesh and direct
weather_field masks. Bake from source again after changing graph parameters.
"""
import argparse
from functools import lru_cache
import json
from pathlib import Path
import subprocess
import tempfile

import numpy as np


def require(condition, message):
    if not condition:
        raise ValueError(message)


def xyz(v):
    return [v[k] for k in 'xyz']


def vector(v):
    return dict(zip('xyz', map(float,v)))


@lru_cache(maxsize=1)
def _weather_sampler():
    """Compile once per worker, even with multiple masks and probe levels."""
    include=Path(__file__).resolve().parents[1]/'include'
    # Use the renderer function itself. No user strings enter the compiler.
    program=r"""
#include <stdio.h>
#include "render/runtime_weather_field.h"
int main(void) {
    double p[3],params[5];
    if(fread(params,sizeof(double),5,stdin)!=5) return 1;
    while(fread(p,sizeof(double),3,stdin)==3) {
        double h=optic_weather(p,params[0],params[1],params[2],params[3],(uint32_t)params[4]);
        if(fwrite(&h,sizeof(h),1,stdout)!=1) return 1;
    }
    return ferror(stdin) || ferror(stdout);
}
"""
    tmp=tempfile.TemporaryDirectory()
    exe=Path(tmp.name)/'weather'
    subprocess.run(['cc','-O2','-std=c11','-I',include,'-x','c','-','-lm','-o',exe],
                   input=program,text=True,check=True)
    return tmp,exe


def mask(points,node):
    require(node['kind']=='weather_field','Connect weather_field directly to coverage')
    tmp,exe=_weather_sampler()
    params=np.asarray([node[k] for k in ('scale_m','streak','age','erosion','seed')],dtype=np.float64)
    require(np.all(np.isfinite(params)) and 0<=params[-1]<=4294967295 and params[-1].is_integer(),
            'Invalid weather parameters')
    data=params.tobytes()+np.asarray(points,dtype=np.float64).tobytes()
    out=subprocess.run([exe],input=data,stdout=subprocess.PIPE,check=True)
    result=np.frombuffer(out.stdout,dtype=np.float64)
    require(result.shape==(len(points),),'Incomplete weather samples')
    return result


def coverage_node(graph,port):
    nodes={n['id']:n for n in graph['nodes']}
    if port in ('layer','top'):
        return nodes[graph['outputs'][port+'_coverage']]
    instance=next(i for i in graph['instances'] if i['id']==port)
    definition=graph['definitions'][instance['definition']]
    key=definition['outputs']['layer_coverage']
    if key in instance['bindings']:
        return nodes[instance['bindings'][key]]
    return next(n for n in definition['nodes'] if n['id']==key)


def normals(points,faces):
    a,b,c=points[faces].transpose(1,0,2)
    crosses=np.cross(b-a,c-a)
    acc=np.zeros_like(points)
    for column in faces.T:
        np.add.at(acc,column,crosses)
    length=np.linalg.norm(acc,axis=1)
    require(np.all(length>0),'Isolated vertex or singular normal')
    return crosses,acc/length[:,None]


def sample_heights(points,graph,origin,recipe):
    if recipe.get('adaptive',{}).get('track_stock'):
        from surface_weather_stock import requested_loss, requested_deposit
        loss=requested_loss(points,graph,origin,recipe)
        # Keep pit topology and wall measurements fixed across oxide edits.
        if recipe['adaptive'].get('expose_layers') or any(layer['pit_m'] for layer in recipe['layers']):
            return -loss
        return requested_deposit(points,graph,origin,recipe,loss)
    heights=np.zeros(len(points))
    for layer in recipe['layers']:
        node=coverage_node(graph,layer['port'])
        amount=mask(points+origin,node)
        heights=heights*(1-amount)+float(layer['height_m'])*amount
    return heights


def adaptive_mesh(asset,graph,origin,recipe,cache=None,preview=False):
    from surface_weather_refine import refine
    mesh=asset['mesh']
    require(len(asset['surface_groups'])==1 and mesh.get('normal_provenance')=='generated_smooth'
            and not set(mesh)-{'vertices','normals','normal_count','normal_provenance',
                                'vertex_count','triangle_count','triangles'},
            'Adaptive mode needs a single smooth group without corner attributes')
    points=np.array([xyz(p) for p in mesh['vertices']],dtype=float)
    smooth=np.array([xyz(p) for p in mesh['normals']],dtype=float)
    faces=np.array([[t[k] for k in 'abc'] for t in mesh['triangles']])
    require(len(points)==mesh['vertex_count']==len(smooth)==mesh['normal_count'] and
            faces.dtype.kind in 'iu' and len(faces)==mesh['triangle_count'] and
            faces.min()>=0 and faces.max()<len(points),'Invalid source mesh')
    settings=dict(recipe['adaptive'])
    for key in ('view_origin_m','view_target_m'):
        if key in settings:
            settings[key]=np.asarray(settings[key],float)-origin
    repair_stats=None
    if cache is not None:
        from surface_weather_preview import prepared
        points,faces,smooth,repair_stats,hit=prepared(points,faces,smooth,settings.get('separate_sheets'),cache)
    elif settings.get('separate_sheets',False):
        from surface_weather_repair import repair
        points,faces,repair_stats=repair(points,faces)
        _,smooth=normals(points,faces)
    if preview:
        settings=dict(settings, max_levels=min(1,settings['max_levels']),
                      triangle_budget=min(settings['triangle_budget'],len(faces)+24000))
    points,faces,smooth,stats=refine(points,faces,smooth,settings,
        lambda query:sample_heights(query,graph,origin,recipe))
    if cache is not None:
        stats['prepared_cache_hit']=hit
    if repair_stats is not None:
        stats['sheet_repair']=repair_stats
    group=asset['surface_groups'][0]
    group['triangle_span']=dict(start=0,count=len(faces))
    mesh.update(vertices=list(map(vector,points)),normals=list(map(vector,smooth)),
        vertex_count=len(points),normal_count=len(points),triangle_count=len(faces),
        triangles=[dict(a=a,b=b,c=c,surface_group_id=group['group_id']) for a,b,c in faces.tolist()])
    return stats


@lru_cache(maxsize=1)
def _clearance_helper():
    tmp=tempfile.TemporaryDirectory()
    exe=Path(tmp.name)/'clearance'
    source=Path(__file__).with_name('surface_weather_clearance.cpp')
    subprocess.run(['c++','-std=c++17','-O2',source,'-o',exe],check=True)
    return tmp,exe


def ray_distances(points,faces,normal,heights,*,thickness=False):
    tmp,exe=_clearance_helper()
    data=b''.join(np.asarray(a,dtype=d).tobytes() for a,d in (
        ([len(points),len(faces)],np.int64),(points,np.float64),(faces,np.int64),
        (normal,np.float64),(heights,np.float64)))
    args=[exe,'--thickness'] if thickness else [exe]
    result=subprocess.run(args,input=data,stdout=subprocess.PIPE,check=True)
    values=np.frombuffer(result.stdout,dtype=np.float64)
    require(values.shape==heights.shape,'Incomplete clearance result')
    return values


def safe_offsets(points,faces,normal,heights):
    limited=ray_distances(points,faces,normal,heights)
    require(np.all(np.abs(limited)<=np.abs(heights)),'Invalid clearance result')
    return limited


def bake(asset,graph,origin,recipe,*,stock=None):
    mesh=asset['mesh']
    points=np.array([xyz(p) for p in mesh['vertices']],dtype=float)
    faces=np.array([[t[k] for k in 'abc'] for t in mesh['triangles']])
    require(len(points)==mesh['vertex_count']==mesh['normal_count'] and
            len(faces)==mesh['triangle_count'] and len(faces)>0 and np.isfinite(points).all(),
            'Invalid mesh counts or positions')
    require(recipe['layers'] and all(np.isfinite(float(l['height_m'])) for l in recipe['layers']),
            'Supply finite signed heights')
    require(mesh.get('normal_provenance')=='generated_smooth' and
            len(mesh['normals'])==len(points),'Expected generated smooth vertex normals')
    require(faces.dtype.kind in 'iu' and faces.min()>=0 and faces.max()<len(points),'Invalid triangle')
    edges=np.concatenate([faces[:,[i,(i+1)%3]] for i in range(3)])
    pairs,counts=np.unique(np.sort(edges,axis=1),axis=0,return_counts=True)
    require(np.all(counts==2) and len(np.unique(edges,axis=0))==len(edges),
            'Open edge, duplicate winding or non-manifold edge')
    before,normal=normals(points,faces)
    require(np.sum(before*points[faces[:,0]])>0,'Expected outward winding')
    physical={}
    if recipe.get('adaptive',{}).get('track_stock'):
        from surface_weather_stock import remove,fill
        loss,limits,state=remove(points,faces,normal,before,graph,origin,recipe)
        if recipe['adaptive'].get('expose_layers'):
            from surface_weather_exposure import expose
            physical['exposure']=expose(state,recipe['layers'])
            heights=-loss
            deposit=None
        else:
            heights,deposit=fill(points,faces,normal,before,graph,origin,recipe,state)
        limited_count,pinned,backoff=limits
        if stock is not None:
            stock.update(state)
        physical.update(deposit=deposit,substrate=dict(removed_vertices=int((loss>0).sum()),
            max_loss_m=float(loss.max()),unresolved_rays=int((~np.isfinite(state['initial_m'])).sum())))
    else:
        heights=sample_heights(points,graph,origin,recipe)
        if 'floor_z_m' in recipe:
            heights[(points[:,2]+origin[2])<=recipe['floor_z_m']+np.max(np.abs(heights))]=0
        limited_count=0
        if 'adaptive' in recipe:
            safe=safe_offsets(points,faces,normal,heights)
            limited_count=int((safe!=heights).sum())
            heights=safe
        pinned=backoff=0
        if recipe.get('adaptive',{}).get('separate_sheets'):
            # Distinct surface fans can touch at the same coordinate. Keep
            # contact vertices fixed, including shared-edge subdivisions.
            _,ids,duplicates=np.unique(points,axis=0,return_inverse=True,return_counts=True)
            lock=duplicates[ids.ravel()]>1
            heights=heights.copy()
            heights[lock]=0
            pinned=int(lock.sum())
            # Thin slivers can fold even with clear rays. Reduce only the
            # affected one-ring and still require the final orientation gate.
            original=heights.copy()
            for iteration in range(16):
                moved=points+normal*heights[:,None]
                a,b,c=moved[faces].transpose(1,0,2)
                bad=np.sum(before*np.cross(b-a,c-a),axis=1)<=0
                if not bad.any():
                    break
                heights[np.unique(faces[bad])]*=.5
            backoff=int((original!=heights).sum())
    displaced=points+normal*heights[:,None]
    after,smoothed=normals(displaced,faces)
    require(np.all(np.sum(before*after,axis=1)>0),'Inverted or degenerate face, reduce height')
    mesh.update(vertices=list(map(vector,displaced)),normals=list(map(vector,smoothed)))
    asset['local_bounds']=dict(min=vector(displaced.min(axis=0)),max=vector(displaced.max(axis=0)))
    return dict(**physical,pinned_contacts=pinned,fold_limited=backoff,clearance_limited=limited_count,edges=len(pairs),triangles=len(faces),open_edges=0,flipped=0,
                raised=int((heights>0).sum()),recessed=int((heights<0).sum()),
                min_m=float(heights.min()),max_m=float(heights.max()))


def attach_rest(obj,asset):
    mesh=asset['mesh']
    ray=obj['extensions'].setdefault('ray_tracing',{})
    require('rest_surface_v1' not in ray,'Rebake from the undisplaced source')
    fingerprint=2166136261
    for triangle in mesh['triangles']:
        for key in 'abc':
            fingerprint=((fingerprint ^ triangle[key])*16777619)&0xffffffff
    ray['rest_surface_v1']=dict(origin_m=xyz(obj['transform']['position']),
                                positions=[xyz(p) for p in mesh['vertices']], topology=fingerprint)


def graph_recipe(graph,object_id,floor_z_m=None):
    """Resolve the same bottom-to-top coverage inputs as the finish stack."""
    settings=dict(graph.get('refinement',dict(min_edge_m=.004,max_edge_m=.016,
                  tolerance_m=.00052,triangle_budget=320000,max_levels=2,separate_sheets=False)))
    for key in ('triangle_budget','max_levels'):
        require(float(settings[key]).is_integer(),'Expected integer mesh settings')
        settings[key]=int(settings[key])
    ports=[k for k in ('layer','top') if k+'_coverage' in graph['outputs']]
    instances=graph.get('instances',[])
    require(all(i['id'] not in ('layer','top') for i in instances),'Reserved instance name')
    ports.extend(i['id'] for i in instances)
    layers=[]
    connected=set()
    for port in ports:
        node=coverage_node(graph,port)
        if node['kind']!='weather_field':
            continue
        connected.add(id(node))
        if 'buildup_m' not in node and 'pit_m' not in node:
            continue
        require(node.get('space')!='world','Live world projection cannot drive attached geometry')
        buildup=node.get('buildup_m',0)
        pit=node.get('pit_m',0)
        require(0<=buildup<=1 and 0<=pit<=1,'Invalid physical weather amount')
        layers.append(dict(port=port,height_m=buildup-pit,buildup_m=buildup,pit_m=pit))
    for node in graph['nodes']:
        if node['kind']=='weather_field' and (node.get('buildup_m') or node.get('pit_m')):
            require(id(node) in connected,'Connect physical weather directly to an overlay coverage socket')
    require(layers,'Connect a weather field with buildup or pit depth to layer coverage')
    result=dict(object_id=object_id,layers=layers,adaptive=settings)
    if settings.get('expose_layers'):
        from surface_weather_exposure import validate
        validate(graph,result)
    if floor_z_m is not None:
        require(np.isfinite(floor_z_m),'Invalid floor height')
        result['floor_z_m']=floor_z_m
    return result


def run(scene_path,recipe,out,renderer,*,object_id=None,floor_z_m=None,override=None,preview=False,cache=None,viewport=None,view_request=None):
    scene=json.loads(scene_path.read_text())
    object_id=recipe['object_id'] if recipe is not None else object_id
    obj=next(o for o in scene['objects'] if o['object_id']==object_id)
    t=obj['transform']
    require(scene['unit_system']=='meters' and scene['world_scale']==1 and not scene.get('hierarchy')
            and xyz(t['rotation'])==[0]*3 and xyz(t['scale'])==[1]*3,'Expected translation only in meters')
    rows=scene['extensions']['ray_tracing']['authoring']['object_materials']
    row=next(r for r in rows if r['object_id']==object_id)
    if override is not None:
        require(override['object_id']==object_id,'Object changed')
        row['surface_graph']=override['surface_graph']
    graph=row['surface_graph']
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/'graph.json'
        path.write_text(json.dumps(graph,allow_nan=False))
        subprocess.run([renderer,'--validate-surface-graph',path],check=True)
    if recipe is None:
        recipe=graph_recipe(graph,object_id,floor_z_m)
    elif recipe.get('adaptive',{}).get('expose_layers') or graph.get('refinement',{}).get('expose_layers'):
        require(recipe==graph_recipe(graph,object_id,recipe.get('floor_z_m')),
                'Rebuild exposure from the current graph using --object-id')
    if view_request is not None:
        view=json.loads(view_request.read_text())['inspection']
        require('adaptive' in recipe,'View priority needs adaptive refinement')
        recipe['adaptive'].update(view_origin_m=xyz(view['camera_position']),
                                  view_target_m=xyz(view['camera_look_at']))
    ref=obj['extensions']['line_drawing']
    rel=Path(ref['runtime_mesh_path'])
    require(not rel.is_absolute() and '..' not in rel.parts and
            sum(o['object_type']=='mesh_asset_instance' for o in scene['objects'])==1,
            'Use a single mesh and relative asset paths')
    asset=json.loads((scene_path.parent/rel).read_text())
    origin=np.asarray(xyz(t['position']))
    stats=adaptive_mesh(asset,graph,origin,recipe,cache,preview) if 'adaptive' in recipe else None
    attach_rest(obj,asset)
    stock={}
    report=bake(asset,graph,origin,recipe,stock=stock)
    if 'exposure' in report:
        obj['extensions']['ray_tracing']['rest_surface_v1'].update(
            coat_depths_m=stock['coat_depths_m'].tolist(),cut_m=stock['removed_m'].tolist())
    if stats:
        report['adaptive']=stats
        ref.update(runtime_vertex_count=asset['mesh']['vertex_count'],runtime_triangle_count=report['triangles'])
    ref['local_bounds']=asset['local_bounds']
    if viewport is not None:
        from surface_weather_preview import write_mesh
        rest=obj['extensions']['ray_tracing']['rest_surface_v1']
        write_mesh(asset,viewport,rest['positions'],rest if 'cut_m' in rest else None)
        if preview:
            print(report)
            return
    out.mkdir()
    if stock:
        np.savez_compressed(out/'stock.npz',**stock,topology=obj['extensions']['ray_tracing']['rest_surface_v1']['topology'])
    (out/rel).parent.mkdir(exist_ok=True,parents=True)
    for path,data in [(rel,asset),('scene.json',scene),('bake.json',report),('recipe.json',recipe)]:
        (out/path).write_text(json.dumps(data,allow_nan=False,indent=None if path==rel else 2))
    print(report)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    mode=parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--recipe',type=Path,help='Explicit legacy displacement recipe')
    mode.add_argument('--object-id',help='Bake physical controls from this saved material graph')
    parser.add_argument('--preset',type=Path,help='Apply a saved graph to --object-id in the new bake only')
    parser.add_argument('--view-request',type=Path,help='Prioritize the inspection camera of a render request')
    parser.add_argument('--floor-z-m',type=float)
    for key in ('scene','out','renderer'):
        parser.add_argument('--'+key,type=Path,required=True)
    args=parser.parse_args()
    if args.recipe and args.floor_z_m is not None:
        parser.error('Specify the floor inside the explicit recipe')
    if args.recipe and args.preset:
        parser.error('--preset requires --object-id')
    override=None
    if args.preset:
        override=dict(object_id=args.object_id,surface_graph=json.loads(args.preset.read_text()))
    run(args.scene,json.loads(args.recipe.read_text()) if args.recipe else None,args.out,args.renderer,
        object_id=args.object_id,floor_z_m=args.floor_z_m,view_request=args.view_request,override=override)
