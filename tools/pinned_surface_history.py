"""Verify sealed display inputs without evaluating a producer's material model."""
from fractions import Fraction
import hashlib
import json


def identity(value):
    data = json.dumps(value, allow_nan=False, sort_keys=True, separators=(',', ':')).encode()
    return hashlib.sha256(data).hexdigest()


def check(ok, message):
    if not ok:
        raise ValueError(message)


def exposure_origin(report, record):
    """Tie the sealed table and event schedule to the scene revision."""
    model = record['model']
    origin = report['origin']
    check(report['revision'] == report['recording'] and report['source'] == report['parent']
          == record['runtime_sha256'] and origin['producer'] == record['producer']
          and origin['scope'] == model['scope'] and origin['events'] == model['events']
          and origin['face_table'] == identity(record['faces']) and origin['support'] == record['support_sha256'],
          'stale exposure origin')


def scheduled_origin(report, record, plan, index, obs, ages=None):
    """Bind the presentation address to the separately sealed millisecond observation."""
    origin = report['origin']
    view = origin['revision_view']
    projected = report['files']['plan.json']
    if not ages:
        check(report['parent'] == origin['library'] and 'age_responses' not in origin, 'wrong exposure schedule origin')
    check(report['recording'] == report['revision'] == view['pin']
          == (report['files']['ages.json'] if ages else projected)
          and origin['library'] == plan['source']
          and report['source'] == record['runtime_sha256']
          and origin['exposure'] == report['files']['exposure.json']
          and origin['face_table'] == identity(record['faces']), 'wrong exposure schedule origin')
    times = plan['observations_ms']
    tick = times[index]
    check(len(times) == len(report['frames']) and type(tick) is int and 0 <= tick <= plan['duration_ms']
          and Fraction(tick, 1000) == Fraction(*obs['seconds']), 'wrong scheduled request time')
    clock = sorted(set(times))
    sample = clock.index(tick)
    check(view['clock'][sample] == [sample, *obs['seconds']], 'wrong scheduled sample address')
    bindings = plan['bindings']
    check(len(bindings) == len(obs['channels']) == len(view['targets']) == len(plan['assignments']),
          'incomplete scheduled bindings')
    steps = {0: [], plan['duration_ms']: []}
    for b, c, assignment, target in zip(bindings, obs['channels'], plan['assignments'], view['targets']):
        key = b['target'][2]
        keyed = ages is not None and b['target'][0] == ages['placement']
        stamp = identity([projected, b])
        if keyed:
            stamp = identity([report['recording'], stamp, ages['responses']])
        check(c['profile'] == 'scheduled_exposure' and c['tick'] == tick and c['rate'] == [1000, 1]
              and c['sample_index'] == sample and all(c[k] == b[k] for k in
              ('target', 'graph', 'support'))
              and b['target'][:2] == [target['placement'], target['part']]
              and assignment['placement'] == target['placement'] and assignment['graph'] == b['graph']
              and assignment.get('age') == b['age'] and target['support_sha256'] == b['support']
              and target['state_sha256'] == stamp,
              f'{key}: stale scheduled binding')
        expected = []
        if 'wet_ms' in assignment:
            wet = assignment['wet_ms']
            expected = sorted([[assignment['scratch_ms'], 'scratch'], [wet, 'wet'],
                               [wet + assignment['duration_ms'], 'oxidize'], [assignment['clean_ms'], 'clean']])
        check(expected == b['events_ms'], f'{key}: inconsistent scheduled events')
        for ms, op in expected:
            steps.setdefault(ms, []).append([target['placement'], op])
        ops = [op for ms, op in expected if ms <= tick]
        selected = ages['selected'] if keyed else b['age']
        check(c['age'] == selected, f'{key}: wrong selected age')
        if keyed and selected is not None:
            response = ages['response']
            check(c['face_table'] == response['face_table'] and c['sampling'] == response['sampling']
                  and c['response_sha256'] == response['response'] == identity(
                      [plan['source'], selected, c['authored_graph'], c['sampling'], c['face_table']]),
                  f'{key}: stale selected age response')
            if 'oxidize' not in ops:
                ops.append('oxidize')
        else:
            check(c['authored_graph'] == b['authored_graph'], f'{key}: stale scheduled graph')
        check(c['state']['events'] == ops and c['age_applied'] is ('oxidize' in ops)
              and c['sha256'] == identity([b['target'], b['support'], c['active_graph'], c['state']]),
              f'{key}: stale scheduled state')
    if ages:
        for ms, value in ages['keys']:
            events = steps.setdefault(ms, [])
            terminal = [ages['placement'], 'oxidize']
            if terminal in events:
                events.remove(terminal)
            events.append([ages['placement'], 'set_age', value])
    check([s['time_ms'] for s in origin['accepted_steps']] == sorted(steps), 'missing scheduled step')
    for step in origin['accepted_steps']:
        check(step['events'] == steps[step['time_ms']], 'mismatched scheduled events')
        if step['time_ms'] == tick:
            check(step['states'] == [c['sha256'] for c in obs['channels']], 'wrong scheduled step')


def check_history(scene, obs, record, plan=None, edit=None):
    """Authenticate selected resources and preserve distinct events with identical pixels."""
    channels = obs.get('channels', [])
    selected = [c for c in channels if 'sampling' in c or 'active_graph' in c]
    if any(c.get('profile') in ('named_history/v1','named_history/v2') for c in channels):
        check(record is None and edit and len(selected)==len(channels), 'unverified named history')
    if record is None:
        check(not any(c.get('profile') in ('foundry_exposure/v1', 'scheduled_exposure') for c in channels),
              'missing exposure recording')
    else:
        check(len(selected) == len(channels), 'mixed exposure channels')
    if not selected and record is None:
        return None
    check(selected and identity(obs['objects']) == obs['state'], 'missing or stale material observation')
    objects = {o['object_id']: o for o in scene['objects']}
    seen = set()
    for c in selected:
        placement, part, key = c['target']
        binding = obs['objects'][key]
        check(key not in seen and placement == binding['placement'] and part == binding['part']
              and c['support'] == binding['support'], f'{key}: wrong material target')
        seen.add(key)
        sample = objects[key]['extensions']['ray_tracing']['surface_sampling']
        check(c['sampling'] == identity(sample) and
              c['resources'] == {k:v['sha256'] for k,v in sample['channels'].items()},
              f'{key}: stale selected material resources')
        if record is not None:
            check_exposure(scene, obs, record, c, plan is not None)
    if record is not None:
        targets = [c['target'][0] for c in selected]
        expected = {b['target'][0] for b in plan['bindings']} if plan else record['model']['events'].keys()
        check(len(targets) == len(set(targets)) and set(targets) == expected,
              'incomplete exposure targets')
    return dict(state=obs['state'], channels_sha256=identity(selected),
                draws={k:obs['objects'][k]['material'] for k in sorted(seen)})


def check_exposure(scene, obs, record, channel, scheduled):
    """Check foundry_exposure/v1 event and graph references, without re-running the operator."""
    model = record['model']
    placement, _, key = channel['target']
    tick, index = channel['tick'], channel['sample_index']
    if scheduled:
        events = channel['state']['events']
    else:
        check(channel['profile'] == model['schema'] == 'foundry_exposure/v1'
              and type(index) is int and 0 <= index < len(model['seconds'])
              and tick == model['seconds'][index] == Fraction(*obs['seconds']),
              f'{key}: inconsistent exposure clock')
        events = [op for t,op in model['events'][placement] if t <= tick]
    state = channel['state']
    layout = scene['extensions']['line_drawing']['layout_snapshot']
    names = [o['meshAssetInstance']['namedGraph'] for o in layout['objects3d'] if o['persistentId'] == key]
    check(names == [channel['graph']], f'{key}: wrong authored graph')
    doc = layout['namedGraphs'][channel['graph']]
    check(identity(doc) == channel['authored_graph'] and state['events'] == events
          and record['support_sha256'] == channel['support'], f'{key}: stale exposure history')
    graph = doc['graph']
    histories = [i for i, n in enumerate(graph['nodes']) if n['kind'] == 'surface_history']
    check(len(histories) == 1, f'{key}: expected one surface history node')
    index = histories[0]
    node = graph['nodes'][index]
    if scheduled and channel['age_applied']:
        check(node['age'] == channel['age'], f'{key}: wrong active graph age')
    check(scheduled or channel['sha256'] ==
          identity([channel['support'], identity(record['faces']), node, state]),
          f'{key}: stale exposure state')
    # The v1 display graph retains the coat plus material operations in authored order.
    history = node['history']
    kinds = ['coat'] + [op for op in events if op in ('scratch', 'oxidize')]
    nodes = history['nodes'][:len(kinds)]
    check([n['kind'] for n in nodes] == kinds, f'{key}: wrong exposure operation order')
    active = dict(node, history=dict(history, nodes=nodes, output=nodes[-1]['id']))
    check(identity(dict(graph, nodes=[*graph['nodes'][:index], active, *graph['nodes'][index+1:]]))
          == channel['active_graph'], f'{key}: stale active graph')


def score_passes(scene):
    expected = {}
    for obj in scene['objects']:
        ray = obj.get('extensions', {}).get('ray_tracing', {})
        sampling = ray.get('surface_sampling', {})
        if 'score_v1' in sampling:
            key = obj['object_id']
            count = len(sampling['score_v1']['passes'])
            check(count and key not in expected, f'{key}: empty or duplicate score')
            expected[key] = count
    return expected


def confirm_scores(expected, summary):
    rows = summary.get('prepared_score_v1', [])
    actual = {row['object_id']: row['passes'] for row in rows}
    check(len(actual) == len(rows), 'duplicate prepared score binding')
    for key in expected.keys() | actual.keys():
        check(actual.get(key) == expected.get(key),
              f'{key}: native score_v1 pass count {actual.get(key)} differs from {expected.get(key)}, '
              'check the surface binding and use a CLI with prepared score readback')
