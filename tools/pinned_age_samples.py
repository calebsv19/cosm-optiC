"""Validate authored age response selection. This reader never runs a material operator."""
import math

from pinned_surface_history import check, identity


def age_projection(report, plan, record, sealed_doc, tick):
    config = sealed_doc('ages.json')
    parent = sealed_doc('parent.json')
    files = report['files']
    check(config['schedule'] == files['parent.json'] == report['parent']
          and config['projection'] == files['plan.json']
          and files['ages.json'] == report['recording']
          and dict(parent, observations_ms=plan['observations_ms']) == plan,
          'stale age plan or projection')
    placement = config['placement']
    assignment, = (a for a in plan['assignments'] if a['placement'] == placement)
    keys = config['keys_ms']
    previous = assignment['wet_ms']
    age = 0
    selected = None
    for ms, value in keys:
        check(type(ms) is int and ms > previous and type(value) in (int, float)
              and age <= value <= assignment['age'], 'invalid absolute age key')
        previous, age = ms, value
        if ms <= tick:
            selected = value
    check(keys and previous == assignment['wet_ms'] + assignment['duration_ms']
          and age == assignment['age'], 'missing terminal age')
    responses = report['origin']['age_responses']
    check([r['age'] for r in responses] == sorted({v for _,v in keys}), 'wrong age response set')
    response = None
    if selected is not None:
        response, = (r for r in responses if r['age'] == selected)
        name = response['face_file']
        faces = record['faces'] if name == 'exposure.json' else sealed_doc(name)
        check(identity(faces) == response['face_table'] and len(faces) == len(record['faces'])
              and all(a[:4] == b[:4] for a,b in zip(faces, record['faces']))
              and [math.fsum(col) for col in zip(*faces, strict=True)] == response['totals'],
              'stale selected age face table')
    return dict(placement=placement, keys=keys, selected=selected, response=response, responses=responses)
