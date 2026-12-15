"""Verify direct numeric named-history edits without running the producer's evaluator."""
from bisect import bisect_right
from copy import deepcopy
from fractions import Fraction
import math

from pinned_surface_history import check, identity

PROFILE = 'named_history/v1'
MULTI = 'named_history/v2'
PROFILES = (PROFILE,MULTI)


def one(rows, field, value):
    choices = [row for row in rows if row[field] == value]
    check(len(choices) == 1, f'expected a unique {field} binding for {value}')
    return choices[0]


def layout(scene):
    return scene['extensions']['line_drawing']['layout_snapshot']


def sample(scene, draw):
    return one(scene['objects'], 'object_id', draw)['extensions']['ray_tracing']['surface_sampling']


def number(value):
    return type(value) in (int,float) and math.isfinite(value)


def assignment(scene, plan):
    placement, part, draw = plan['target']
    index = scene['extensions']['shared_objects']
    member = index['draws'][draw]
    catalog = layout(scene)
    mesh = one(catalog['objects3d'], 'persistentId', draw)['meshAssetInstance']
    owners = [obj['persistentId'] for obj in catalog['objects3d']
              if obj['meshAssetInstance'].get('namedGraph') == plan['graph']]
    check(owners == [draw] and not mesh.get('graphBindings')
          and [member['placement'], member['part']] == [placement,part], 'wrong or shared graph assignment')
    doc = catalog['namedGraphs'][plan['graph']]
    control = one(doc['controls'],'id',plan['control'])
    node_id, field = plan['path'].split('.')
    node = one(doc['graph']['nodes'],'id',node_id)
    check(one(doc['controls'],'target',plan['path']) is control and control['type']=='number'
          and node['kind']=='surface_history' and number(node[field]) and number(control['value'])
          and node[field]==control['value'] and any('$'+field in op['args'].values()
              for op in node['history']['nodes']), 'wrong or disconnected history control')
    return doc, control, node, field


def tracks_by_draw(plan):
    groups = {}
    paths = set()
    previous = None
    tracks = plan['tracks'] if plan['profile']==MULTI else [plan]
    check(isinstance(tracks,list) and tracks, 'empty named history tracks')
    for track in tracks:
        if plan['profile']==MULTI:
            check(set(track)=={'target','graph','control','path','keys_ms'}, 'unsupported track fields')
        target = track['target']
        check(isinstance(target,list) and len(target)==3 and
              all(isinstance(v,str) and v for v in [*target,track['graph'],track['control'],track['path']]),
              'invalid named history address')
        draw = target[2]
        key = draw,track['control']
        check(previous is None or key>previous, 'duplicate or unordered draw/control')
        check((draw,track['path']) not in paths, 'duplicate control path')
        paths.add((draw,track['path']))
        groups.setdefault(draw,[]).append(track)
        previous = key
    return groups


def baked_history_identity(history):
    """Mirror the producer's value conversion and track ordering on a private copy."""
    plan = deepcopy(history)
    check(plan['profile']==MULTI and isinstance(plan['tracks'],list), 'expected named_history/v2 tracks')
    for track in plan['tracks']:
        keys = track['keys_ms']
        check(isinstance(keys,list) and keys, 'missing graph keys')
        previous = -1
        for pair in keys:
            check(isinstance(pair,list) and len(pair)==2, 'expected time and control value')
            tick,value = pair
            check(type(tick) is int and tick>previous and number(value), 'invalid bake key order or value')
            previous = tick
            pair[1] = float(value)
    plan['tracks'].sort(key=lambda track:(track['target'][2],track['control']))
    tracks_by_draw(plan)
    return identity(plan)


def selection(track, tick):
    keys = track['keys_ms']
    i = bisect_right(keys,tick,key=lambda pair:pair[0])-1
    check(i>=0, 'missing initial graph key')
    return dict(control=track['control'],path=track['path'],key_index=i,value=keys[i][1])


def check_mesh_assignments(scene):
    # Only a direct named assignment participates in an edit. A plain mesh
    # keeps its original geometry, ordinary material row and exact asset path.
    snapshot = layout(scene)
    index = scene['extensions']['shared_objects']
    runtime = {obj['object_id']:obj for obj in scene['objects']}
    meshes = {obj['persistentId']:obj['meshAssetInstance'] for obj in snapshot['objects3d']}
    rows = scene['extensions']['ray_tracing']['authoring']['object_materials']
    materials = {row['object_id']:row for row in rows}
    check(len(meshes)==len(snapshot['objects3d']) and len(runtime)==len(scene['objects'])
          and len(materials)==len(rows) and meshes.keys()==runtime.keys()==index['draws'].keys()==materials.keys(),
          'expected unique indexed mesh assignments')
    for key,mesh in meshes.items():
        obj = runtime[key]
        ext = obj['extensions']
        line = ext['line_drawing']
        ray = ext.get('ray_tracing',{})
        check(obj['object_type']=='mesh_asset_instance' and not {'objectGraph','graphBindings'} & mesh.keys(),
              f'{key}: expected direct graph assignment or plain mesh')
        if 'namedGraph' in mesh:
            name = mesh['namedGraph']
            check(isinstance(name,str) and name and name in snapshot['namedGraphs']
                  and ray.get('surface_sampling',{}).get('channels')
                  and ray.get('surface_mapping') and line.get('surface_field_source'), f'{key}: incomplete named graph assignment')
            continue
        ref = obj['geometry_ref']
        path = line['runtime_mesh_path']
        member = index['draws'][key]
        part = snapshot['objectFramework']['definitions'][member['definition']]['parts'][member['part']]
        check(not {'surface_sampling','surface_mapping'} & ray.keys() and 'surface_field_source' not in line
              and 'surface_graph' not in materials[key] and mesh['runtimePath']==path
              and 'sample' not in member and not part.get('graph_defaults')
              and mesh['assetId']==ref['id']==member['geometry_id'] and ref['kind']=='mesh_asset'
              and index['assets'][path]==part['source_sha256']==ref.get('sha256',part['source_sha256']), f'{key}: inconsistent plain mesh')


def validate_plan(report, plan, source):
    check_mesh_assignments(source)
    files = report['files']
    check(report['origin']['profile']==plan['profile'] and plan['profile'] in PROFILES
          and plan['source']==report['source']==report['parent']==files['scenes/source.json']
          and report['revision']==report['recording']==files['graph_keys.json']==identity(plan)
          and not {'exposure.json','ages.json','plan.json'} & files.keys(), 'wrong named history origin')
    if plan['profile']==MULTI:
        check(set(plan)=={'profile','source','tracks','observations_ms'}, 'unsupported graph plan fields')
    groups = tracks_by_draw(plan)
    times = plan['observations_ms']
    check(isinstance(times,list) and times and len(times)==len(report['frames'])
          and all(type(t) is int and t>=0 for t in times), 'invalid graph observation times')
    earliest = min(times)
    for tracks in groups.values():
        for track in tracks:
            _,control,_,_ = assignment(source,track)
            lo,hi = control['minimum'],control['maximum']
            check(number(lo) and number(hi) and lo<hi and lo<=control['value']<=hi, 'invalid control bounds')
            keys = track['keys_ms']
            check(isinstance(keys,list) and keys, 'missing graph keys')
            previous = -1
            for t,v in keys:
                check(type(t) is int and t>previous and number(v) and lo<=v<=hi,'invalid graph key order or value')
                previous = t
            check(keys[0][0]<=earliest, 'missing initial graph key')
    names = {tick:f'frame_{i:04d}.json' for i,tick in enumerate(sorted(set(times)))}
    check(set(names.values())==report['observations'].keys(), 'wrong graph observation set')
    responses, runtimes = {}, {}
    for i,(row,tick) in enumerate(zip(report['frames'],times)):
        check(row['index']==i and row['observation']==names[tick]
              and row['request']==f'request_{i:06d}.json', f'wrong graph address at {i}')
        obs = report['observations'][names[tick]]
        check(len(obs['channels'])==len(groups), 'wrong named history channel count')
        vector = []
        for (draw,tracks),channel in zip(groups.items(),obs['channels']):
            values = tuple(selection(t,tick)['value'] for t in tracks)
            vector.append(values)
            if plan['profile']==MULTI:
                response = (channel['sampling'],channel['active_graph'],obs['objects'][draw]['material'])
                check(responses.setdefault((draw,values),response)==response,
                      f'{draw}: changed field for held controls at {i}')
        check(runtimes.setdefault(tuple(vector),obs['runtime'])==obs['runtime'],
              f'changed named history response at {i}')


def graph_history(obs, read, report=None):
    if report is None:
        report = obs.report
    named = (report.get('origin') or {}).get('profile') in PROFILES
    tagged = any(c.get('profile') in PROFILES for item in report['observations'].values()
                 for c in item.get('channels',[]))
    if not (named or tagged or 'graph_keys.json' in report['files']):
        return None
    check(named and tagged and 'graph_keys.json' in report['files'], 'missing named history plan or channels')
    plan = read(obs.path('graph_keys.json').read_bytes())
    source = read(obs.path('scenes/source.json').read_bytes())
    validate_plan(report, plan, source)
    for name,sha in source['extensions']['shared_objects']['assets'].items():
        check(report['files']['scenes/'+name]==sha,'stale named history source asset')
    return plan, source


def bind_sample(trial, scene, draw, baseline):
    """Unchanged field bytes retain their authored path, including intentionally shared paths."""
    initial, sampled = sample(trial,draw), sample(scene,draw)
    original = initial['channels']
    selected = sampled['channels']
    check(original.keys()==selected.keys(), f'{draw}: changed field channel set')
    if baseline:
        check(identity(initial)==identity(sampled), f'{draw}: changed source response')
    assets = trial['extensions']['shared_objects']['assets']
    peers = {channel['path'] for obj in trial['objects'] if obj['object_id']!=draw
             for channel in obj['extensions'].get('ray_tracing',{}).get('surface_sampling',{}).get('channels',{}).values()}
    for key,prior in original.items():
        field = selected[key]
        check(assets[prior['path']]==prior['sha256'], f'{draw}: wrong source field')
        if field['sha256']==prior['sha256']:
            check(field['path']==prior['path'], f'{draw}: reassigned unchanged field {key}')
        check(dict(prior,path=field['path'],sha256=field['sha256'])==field,
              f'{draw}: changed field metadata {key}')
    for path in {v['path'] for v in original.values()} - peers:
        del assets[path]
    for channel in selected.values():
        check(assets.setdefault(channel['path'], channel['sha256'])==channel['sha256'],
              f'{draw}: conflicting field address')
    initial.clear()
    initial.update(sampled)


def verify_edit(scene, observation, index, row, history, request):
    plan,source = history
    tick = plan['observations_ms'][index]
    check(request['scene']['runtime_scene_path']=='scenes/'+row['observation'],
          'wrong named history scene address')
    seconds = Fraction(tick,1000)
    check(identity(observation['seconds'])==identity([seconds.numerator,seconds.denominator]),
          'wrong named history time')
    trial = deepcopy(source)
    groups = tracks_by_draw(plan)
    channels = observation['channels']
    check(len(channels)==len(groups), 'wrong named history channel count')
    for (draw,tracks),channel in zip(groups.items(),channels):
        controls = [selection(track,tick) for track in tracks]
        expected = dict(profile=plan['profile'],graph=tracks[0]['graph'],target=tracks[0]['target'],tick_ms=tick)
        if plan['profile']==PROFILE:
            expected.update(controls[0])
        else:
            expected['controls'] = controls
            check(set(channel)==set(expected)|{'support','authored_graph','active_graph','sampling','resources'},
                  'unsupported named history channel fields')
        check(identity({k:channel[k] for k in expected})==identity(expected),
              f'{draw}: wrong named graph key or target')
        original = identity(layout(source)['namedGraphs'][expected['graph']]['graph'])
        baseline = True
        for track,chosen in zip(tracks,controls):
            doc,control,node,field = assignment(trial,track)
            baseline = baseline and control['value']==chosen['value']
            control['value'] = node[field] = chosen['value']
        check(original==channel['authored_graph'] and identity(doc['graph'])==channel['active_graph'],
              f'{draw}: stale authored or active graph')
        bind_sample(trial,scene,draw,baseline)
    check(identity(trial)==identity(scene), 'changed graph, support, peer or scene')
    selection_record = channels[0] if plan['profile']==PROFILE else dict(profile=MULTI, channels=channels)
    return dict(**selection_record,source=plan['source'],recording=identity(plan))
