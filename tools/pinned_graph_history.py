"""Verify a direct numeric named-history edit without running the producer's evaluator."""
from copy import deepcopy
from fractions import Fraction
import math

from pinned_surface_history import check, identity

PROFILE = 'named_history/v1'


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
              if obj['meshAssetInstance']['namedGraph'] == plan['graph']]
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


def validate_plan(report, plan, source):
    files = report['files']
    check(report['origin']['profile']==plan['profile']==PROFILE
          and plan['source']==report['source']==report['parent']==files['scenes/source.json']
          and report['revision']==report['recording']==files['graph_keys.json']==identity(plan)
          and not {'exposure.json','ages.json','plan.json'} & files.keys(), 'wrong named history origin')
    _,control,_,_ = assignment(source,plan)
    lo,hi = control['minimum'],control['maximum']
    check(number(lo) and number(hi) and lo<hi and lo<=control['value']<=hi, 'invalid control bounds')
    previous = -1
    for t,v in plan['keys_ms']:
        check(type(t) is int and t>previous and number(v) and lo<=v<=hi,'invalid graph key order or value')
        previous = t
    times = plan['observations_ms']
    check(previous>=0 and times and len(times)==len(report['frames'])
          and all(type(t) is int and t>=plan['keys_ms'][0][0] for t in times),
          'invalid graph observation times')
    names = {tick:f'frame_{i:04d}.json' for i,tick in enumerate(sorted(set(times)))}
    check(set(names.values())==report['observations'].keys(), 'wrong graph observation set')
    responses = {}
    for i,(row,tick) in enumerate(zip(report['frames'],times)):
        check(row['index']==i and row['observation']==names[tick]
              and row['request']==f'request_{i:06d}.json', f'wrong graph address at {i}')
        obs = report['observations'][names[tick]]
        check(len(obs['channels'])==1, 'expected one named history channel')
        value = next(v for t,v in reversed(plan['keys_ms']) if t<=tick)
        check(responses.setdefault(value, obs['runtime'])==obs['runtime'],
              f'changed named history response at {i}')


def graph_history(obs, read):
    report = obs.report
    named = (report.get('origin') or {}).get('profile')==PROFILE
    tagged = any(c.get('profile')==PROFILE for item in report['observations'].values()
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
             for channel in obj['extensions']['ray_tracing']['surface_sampling']['channels'].values()}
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
    keys = plan['keys_ms']
    selected = max(j for j,(t,_) in enumerate(keys) if t<=tick)
    value = keys[selected][1]
    seconds = Fraction(tick,1000)
    check(observation['seconds']==[seconds.numerator,seconds.denominator]
          and len(observation['channels'])==1, 'wrong named history time or channel count')
    channel = observation['channels'][0]
    expected = {k:plan[k] for k in ('profile','graph','target','control','path')}
    expected.update(tick_ms=tick, key_index=selected, value=value)
    check(identity({k:channel[k] for k in expected})==identity(expected), 'wrong named graph key or target')
    draw = plan['target'][2]
    trial = deepcopy(source)
    doc,control,node,field = assignment(trial,plan)
    original = identity(doc['graph'])
    baseline = control['value']
    control['value'] = node[field] = value
    check(original==channel['authored_graph'] and identity(doc['graph'])==channel['active_graph'],
          f'{draw}: stale authored or active graph')
    bind_sample(trial,scene,draw,baseline==value)
    check(identity(trial)==identity(scene), f'{draw}: changed graph, support, peer or scene')
    return dict(**channel,source=plan['source'],recording=identity(plan))
