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


def check_history(scene, obs, record):
    """Authenticate selected resources and preserve distinct events with identical pixels."""
    channels = obs.get('channels', [])
    selected = [c for c in channels if 'sampling' in c or 'active_graph' in c]
    if record is None:
        check(not any(c.get('profile') == 'foundry_exposure/v1' for c in channels),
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
            check_exposure(scene, obs, record, c)
    if record is not None:
        targets = [c['target'][0] for c in selected]
        check(len(targets) == len(set(targets)) and set(targets) == record['model']['events'].keys(),
              'incomplete exposure targets')
    return dict(state=obs['state'], channels_sha256=identity(selected),
                draws={k:obs['objects'][k]['material'] for k in sorted(seen)})


def check_exposure(scene, obs, record, channel):
    """Check foundry_exposure/v1 event and graph references, without re-running the operator."""
    model = record['model']
    placement, _, key = channel['target']
    tick, index = channel['tick'], channel['sample_index']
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
    node = graph['nodes'][1]
    check(node['kind'] == 'surface_history' and channel['sha256'] ==
          identity([channel['support'], identity(record['faces']), node, state]),
          f'{key}: stale exposure state')
    # The v1 display graph retains the coat plus material operations in authored order.
    history = node['history']
    kinds = ['coat'] + [op for op in events if op in ('scratch', 'oxidize')]
    nodes = history['nodes'][:len(kinds)]
    check([n['kind'] for n in nodes] == kinds, f'{key}: wrong exposure operation order')
    active = dict(node, history=dict(history, nodes=nodes, output=nodes[-1]['id']))
    check(identity(dict(graph, nodes=[graph['nodes'][0], active, *graph['nodes'][2:]]))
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
