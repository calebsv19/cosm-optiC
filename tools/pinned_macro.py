"""Validate a fixed inspection reframe against its independent sealed parent."""
from copy import deepcopy
import math

from pinned_surface_history import identity, check


def macro_camera(macro, observation):
    target = observation['objects'][macro['draw']]
    binding = {k:v for k,v in target.items() if k != 'material'}
    check(identity(binding) == macro['binding'] and (binding.get('flags') or {}).get('visible', True),
          'changed or hidden macro target')
    origin = binding['transform']['position']
    offset, eye = macro['aim_offset_m'], macro['eye_from_aim_m']
    fov = macro['vertical_fov_degrees']
    check(len(offset) == len(eye) == 3 and all(type(v) in (int,float) and math.isfinite(v)
          for v in [*offset,*eye,fov]) and 1 <= fov <= 179 and
          0 < math.hypot(*eye) < math.inf and math.hypot(*eye[:2])/math.hypot(*eye) >= 1e-6,
          'invalid macro viewpoint')
    # RuntimeScene3D uses a fixed 100 mm near plane for native inspection.
    # This is a check on the declared aim only. Other surfaces may still occlude it.
    distance = math.hypot(*eye)
    check(distance > 0.1, f"macro draw {macro['draw']} aim at {distance:.9g} m is clipped by "
          "the native 0.1 m near plane. Move the eye farther away and narrow the FOV in a new derivative.")
    aim = {k:origin[k]+v for k,v in zip('xyz',offset)}
    return dict(camera_position={k:aim[k]+v for k,v in zip('xyz',eye)}, camera_look_at=aim,
                camera_zoom=math.tan(math.radians(55/2))/math.tan(math.radians(fov/2)))


def validate_macro(child, parent, read):
    a, b = parent.report, child.report
    m = b['origin']['macro']
    check(set(m) == {'source_pin','binding','draw','aim_offset_m','eye_from_aim_m',
                     'resolution','vertical_fov_degrees'} and m['source_pin'] == parent.pin,
          'wrong macro source pin or fields')
    size = m['resolution']
    check(len(size)==2 and all(type(n) is int and 16 <= n <= 8192 for n in size), 'invalid macro resolution')
    expected = deepcopy(a)
    expected['origin']['macro'] = m
    for name in ('export_ray_camera_requests.py','scene_macro.py','scene_frames.py'):
        key = 'macro/'+name
        fingerprint = b['producer'][key]
        check(isinstance(fingerprint, str) and len(fingerprint) == 64 and
              all(c in '0123456789abcdef' for c in fingerprint), 'invalid macro producer digest')
        expected['producer'][key] = fingerprint
    check(expected['frames'] and len(expected['frames']) == len(b['frames']), 'wrong macro request count')
    for i, row in enumerate(expected['frames']):
        name = row['request']
        obs = a['observations'][row['observation']]
        view = macro_camera(m, obs)
        raw = parent.path(name).read_bytes()
        req = read(raw)
        original = {k:v for k,v in req['inspection'].items() if k.startswith('camera_')}
        check(row['index'] == i and name == f'request_{i:06d}.json' and
              row['request_sha256'] == a['files'][name] == identity(req) and
              set(original) == set(view) and row['camera'] == identity(original) and
              req['scene'] == dict(runtime_scene_path='scenes/'+row['observation']),
              f'inconsistent parent request {i}')
        template = {k:v for k,v in req.items() if k not in ('scene','output','progress')}
        check(set(template) <= {'schema_version','run_id','render','inspection','resources','volume'}
              and template['schema_version'] == 'ray_tracing_agent_render_request_v1'
              and template.get('volume', {'enabled':False}) == {'enabled':False}
              and template['render']['frame_count'] == template['render']['temporal_frames'] == 1
              and template['render']['start_frame'] == 0, 'expected static macro inspection')
        req['output'] = dict(root=f'output_{i:06d}',overwrite=False)
        req['progress'] = dict(summary_path=f'summary_{i:06d}.json',progress_path=f'progress_{i:06d}.json')
        template['inspection'].update(view)
        template['render'].update(width=size[0], height=size[1])
        key = [parent.pin, m['draw'], obs['runtime'], obs['seconds']]
        req['run_id'] = f'f{i}-'+identity([template,key,i])[:40]
        expected['files'][name] = row['request_sha256'] = identity(req)
        row['camera'] = identity(view)
    check(identity(expected) == identity(b), 'macro changed parent observations, requests or assets')
    return m
