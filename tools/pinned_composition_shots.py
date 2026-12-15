"""Verify a camera-only derivative without relaxing its static composition parent."""
import math

from pinned_material_shots import ratio, sha, verify_presentation
from pinned_placement_material import composition
from pinned_surface_history import check, identity


def finite(value):
    return type(value) in (int,float) and math.isfinite(value)


def vector(point):
    check(set(point)==set('xyz') and all(finite(v) for v in point.values()), 'invalid camera vector')
    return [point[k] for k in 'xyz']


def view(sample, timeline):
    """Mirror the representable unrolled camera in the native 55-degree inspection contract."""
    scale = {'mm':.001,'cm':.01,'m':1}[timeline['camera_unit']]
    eye = [v*scale+offset for v,offset in zip(vector(sample['position']),timeline['translation_m'])]
    forward, up = vector(sample['forward']), vector(sample['up'])
    x,y,z = forward
    h = math.hypot(x,y)
    aim = {k:p+d for k,p,d in zip('xyz',eye,forward)}
    check(h>0 and math.hypot(aim['x']-eye[0],aim['y']-eye[1])>=math.cos(math.radians(89)) and
          all(abs(sum(v*v for v in axis)-1)<=1e-4 for axis in (forward,up)), 'unsupported camera pitch or axes')
    check(all(abs(a-b)<=1e-4 for a,b in zip(up,(-x*z/h,-y*z/h,h))), 'camera roll unsupported')
    fov, near, far = (sample[k] for k in ('vertical_fov_degrees','near_clip','far_clip'))
    check(all(map(finite,(fov,near,far))) and 1<=fov<=179 and 0<near<far, 'invalid camera FOV or clip metadata')
    return dict(camera_position=dict(zip('xyz',eye)),
                camera_look_at=aim,
                camera_zoom=math.tan(math.radians(27.5))/math.tan(math.radians(fov/2)))


def camera_frames(obs, read, key, meta):
    check(sha(meta['pin']) and type(meta['fps']) is int, 'invalid camera metadata')
    path = 'cameras/'+meta['pin']+'.json'
    check(obs.report['files'][path]==meta['pin'], 'stale camera file')
    doc = read(obs.path(path).read_bytes())
    check(doc['schema']=='line_drawing_camera_samples_v1' and doc['camera_id']==key==meta['camera_id']
          and doc['path_id']==meta['path_id'] and meta['path_id'] and type(doc['fps']) is int
          and doc['fps']==meta['fps'] and doc['fps']>0, 'wrong camera source identity')
    duration = doc['duration_seconds']
    check(finite(duration) and duration>=0, 'invalid camera duration')
    check(isinstance(doc['frames'],list) and doc['frames'], 'missing camera samples')
    frames = {}
    for sample in doc['frames']:
        i = sample['index']
        check(type(i) is int and 0<=i<len(doc['frames']) and i not in frames
              and finite(sample['seconds']) and sample['seconds']==min(i/doc['fps'],duration),
              'wrong camera sample index or time')
        frames[i] = sample
    return frames


def check_request(parent_request, child, source_pin, shot, camera, i):
    template = parent_request.copy()
    for name in ('inspection','render'):
        template[name] = parent_request[name].copy()
    scene = template.pop('scene')
    template.pop('output')
    template.pop('progress')
    template['inspection'].update(camera)
    size = [child['render'][k] for k in ('width','height')]
    check(all(type(n) is int and n>0 for n in size), 'invalid shot size')
    template['render'].update(width=size[0],height=size[1])
    key = identity([template,[source_pin,shot],i])
    expected = dict(template,scene=scene,run_id=f'f{i}-{key[:40]}',
                    output=dict(root=f'output_{i:06d}',overwrite=False),
                    progress=dict(summary_path=f'summary_{i:06d}.json',progress_path=f'progress_{i:06d}.json'))
    check(identity(expected)==identity(child), f'wrong camera projection or modified parent request at {i}')
    return size


def composition_shots(obs, read):
    report = obs.report
    origin = report.get('origin') or {}
    if 'composition_shots' not in origin:
        return None
    files = report['files']
    link = origin['composition_shots']
    check(link==dict(source_pin=files['parent.json']), 'wrong composition shot source pin')
    parent = read(obs.path('parent.json').read_bytes())
    check('composition' in parent['origin'] and 'composition_shots' not in parent['origin']
          and origin==dict(parent['origin'],composition_shots=link)
          and all(identity(report[k])==identity(parent[k])
                  for k in ('source','parent','recording','revision','observations'))
          and len(parent['frames'])==len(report['frames']), 'changed composition parent')
    for name,sha in parent['files'].items():
        dest = 'parent/'+name if name.startswith('request_') else name
        check(files[dest]==sha, 'changed composition dependency')
    verified = composition(obs,read,parent)
    check(verified, 'missing placement and material composition')
    verify_presentation(report)
    timeline = report['presentation']
    samples = {k:camera_frames(obs,read,k,meta) for k,meta in timeline['cameras'].items()}
    resolution = None
    steps = {}
    for i,shot in enumerate(timeline['frames']):
        before = parent['frames'][i]
        after = report['frames'][i]
        state = parent['observations'][before['observation']]
        check(identity(shot['placement_s'])==identity(state['placement_s']) and
              identity(shot['simulation_s'])==identity(state['seconds']), f'wrong state clocks at {i}')
        sample = samples[shot['camera_id']][shot['camera_sample']]
        time = ratio(shot['camera_s'])
        check(identity(sample)==shot['sample_sha256'] and sample['seconds']==float(time)
              and shot['camera_s']==[time.numerator,time.denominator], f'wrong camera sample at {i}')
        if i and shot['shot_offset']:
            delta = time-ratio(timeline['frames'][i-1]['camera_s'])
            check(delta>=0 and steps.setdefault(shot['shot'],delta)==delta, 'wrong in-shot camera stride')
        camera = view(sample,timeline)
        name = before['request']
        expected = dict(before,camera=identity(camera),request_sha256=files[name])
        check(identity(after)==identity(expected), f'wrong shot frame binding at {i}')
        size = check_request(read(obs.path('parent/'+name).read_bytes()),read(obs.path(name).read_bytes()),
                             link['source_pin'],shot,camera,i)
        check(not resolution or resolution==size, 'mixed camera film dimensions')
        resolution = size
    return verified,dict(link,resolution=resolution,clip_policy='native_inspection')
