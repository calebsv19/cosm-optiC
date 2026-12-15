"""Authenticate placement_material/v1 and v2 against independent rigid and named material parents."""
from copy import deepcopy
from fractions import Fraction
import hashlib
import math
from pathlib import Path
import runpy
import struct

from pinned_graph_history import MULTI, graph_history, layout, verify_edit
from pinned_surface_history import check, check_history, identity

POSE = struct.Struct('<9d')
MAX_TIME = (1 << 64) - 1
DEFAULT_PRODUCER = hashlib.sha256(b'SCulpt rigid placement origin in metres, degrees XYZ and fixed scale/v1').hexdigest()


COUPLED = 'placement_material/v1'
WITH_PLAIN = 'placement_material/v2'


def plain_writers(source,tag):
    if tag['profile']==COUPLED:
        return {}
    triples = tag['plain_motion']
    check(isinstance(triples,list) and triples and all(
        isinstance(t,list) and len(t)==3 and all(type(v) is str and v for v in t) for t in triples)
        and triples==sorted(triples), 'expected sorted plain motion triples')
    snapshot = layout(source)
    placements = snapshot['objectFramework']['placements']
    meshes = {o['persistentId']:o['meshAssetInstance'] for o in snapshot['objects3d']}
    writers = {}
    for key,part,draw in triples:
        # graph_history has already checked the complete plain mesh and source digest.
        check(key not in writers and placements.get(key,{}).get('members')=={part:draw}
              and draw in meshes and 'namedGraph' not in meshes[draw], 'wrong plain motion member')
        writers[key] = part
    return writers


def tracks(obs, source, plan, doc, tag):
    bindings = doc['bindings']
    check(set(doc)==set('schema lineage revision parent domain assets bindings'.split())
          and isinstance(bindings,list), 'invalid placement recording')
    pin = plan['source']
    check(doc['schema']=='scene_recording/v1' and doc['domain']=='placement' and bindings
          and doc['lineage']==doc['parent']==pin and doc['revision']==identity(bindings),
          'wrong placement lineage or revision')
    for name, sha in doc['assets'].items():
        check(Path(name).as_posix()==name and not Path(name).is_absolute() and '..' not in Path(name).parts
              and obs.report['files']['poses/'+name]==sha, 'stale placement asset')
    producer = doc['assets'].get('origin.json', DEFAULT_PRODUCER)
    targets = {track['target'][0] for track in plan['tracks']}
    plain = plain_writers(source,tag)
    check(targets.isdisjoint(plain), 'plain motion conflicts with named control')
    seen = set()
    for b in bindings:
        check(set(b)==set('target profile shape clock grid unit support producer inputs receipt path offsets hashes'.split())
              and isinstance(b['clock'],list) and isinstance(b['hashes'],list), 'invalid placement binding')
        check(isinstance(b['target'],list) and len(b['target'])==3
              and all(type(v) is str and v for v in b['target']), 'invalid placement target')
        key, part, region = b['target']
        placement = layout(source)['objectFramework']['placements'].get(key)
        check(placement and part in placement['members'], f'{key}: wrong placement binding for {part}')
        draw = placement['members'][part]
        member = source['extensions']['shared_objects']['draws'][draw]
        check((key in targets or (key in plain and plain[key]==part))
              and key not in seen and region=='placement_origin'
              and (member['placement'],member['part'])==(key,part)
              and b['producer']==producer and b['inputs']==pin
              and b['support']==identity([placement,member['revision']])
              and b['receipt']==identity([pin,b['target'],draw,producer]), 'wrong placement binding')
        seen.add(key)
        rate, first, stride, count = b['clock']
        check(all(type(v) is int and 0<=v<=MAX_TIME for v in b['clock'])
              and rate and stride and 0<count<=100000 and first+(count-1)*stride<=MAX_TIME
              and len(b['hashes'])==count, 'invalid placement clock')
        check(b['profile']=='world_pose_xyz' and b['unit']=='m,deg,scale' and identity(b['shape'])==identity([9])
              and b['grid'] is b['offsets'] is None and b['path'] in doc['assets'],
              'expected contiguous rigid placement samples')
        path = obs.path('poses/'+b['path'])
        check(path.stat().st_size==count*POSE.size, 'wrong placement size')
        with path.open('rb') as stream:
            for sha in b['hashes']:
                decode_pose(stream.read(POSE.size), sha, placement['scale'])
    check(seen-targets==plain.keys(), 'missing plain motion writer')


def decode_pose(data, sha, scale):
    check(hashlib.sha256(data).hexdigest()==sha, 'wrong placement sample hash')
    values = POSE.unpack(data)
    check(all(map(math.isfinite, values)) and scale>0 and values[6:]==(scale,)*3,
          'nonfinite pose or animated scale')
    return dict(translation_m=list(values[:3]), rotation_deg=list(values[3:6]))


def apply_pose(obs, scene, doc, pin, seconds, provider):
    snapshot = layout(scene)
    catalog = snapshot['objectFramework']
    samples = []
    for b in doc['bindings']:
        rate, first, stride, count = b['clock']
        tick, remainder = divmod(seconds[0]*rate, seconds[1])
        seq, off = divmod(tick-first, stride)
        check(not remainder and not off and 0<=seq<count, 'unavailable exact placement sample')
        placement = catalog['placements'][b['target'][0]]
        with obs.path('poses/'+b['path']).open('rb') as stream:
            stream.seek(seq*POSE.size)
            placement.update(decode_pose(stream.read(POSE.size), b['hashes'][seq], placement['scale']))
        fields = {k:v for k,v in b.items() if k not in ('path','hashes','offsets')}
        samples.append(dict(fields, pin=pin, revision=doc['revision'], domain='placement',
                            rate=rate,tick=tick,sample_index=seq,sha256=b['hashes'][seq]))
    matrices = provider['world_matrices'](catalog)
    rows = {r['object_id']:r for r in scene['objects']}
    editable = {r['persistentId']:r for r in snapshot['objects3d']}
    for sample in samples:
        key = sample['target'][0]
        placement = catalog['placements'][key]
        parts = catalog['definitions'][placement['definition']]['parts']
        for part, draw in placement['members'].items():
            pose = provider['world_pose'](matrices[key,part])
            position = dict(zip('xyz',pose['translation_m']))
            rotation = dict(zip('xyz',pose['rotation_deg']))
            chain = []
            while part is not None:
                chain.append(parts[part]['scale'])
                part = parts[part].get('parent')
            scale = float(placement['scale'])
            for factor in reversed(chain):
                check(factor>0, 'invalid part scale')
                scale *= factor
            axes = dict.fromkeys('xyz',scale)
            check(rows[draw]['transform']['scale']==axes and
                  abs(pose['scale']-scale)<=8*(1+len(chain))*math.ulp(scale), 'changed member scale')
            rows[draw]['transform'].update(position=position,rotation=rotation,scale=axes)
            if draw in editable:
                editable[draw]['transform'].update(position=position,rotationDeg=rotation,scale=axes)
    provider['bind_objects'](scene,obs.path('scenes/source.json').parent)
    return samples


def verify_material(obs, parent, history, read):
    edits = {}
    for j,base in enumerate(parent['frames']):
        original = base['observation']
        check(type(base['index']) is int and base['request_sha256']==parent['files'][base['request']],
              'invalid material parent address')
        template = read(obs.path('material/'+base['request']).read_bytes())
        camera = {k:v for k,v in template['inspection'].items() if k.startswith('camera_')}
        check(template['scene']==dict(runtime_scene_path='scenes/'+original)
              and identity(camera)==base['camera'], 'wrong parent view')
        if original in edits:
            continue
        before = parent['observations'][original]
        path = obs.path('scenes/'+original)
        scene = read(path.read_bytes())
        check(before['runtime']==parent['files']['scenes/'+original] and
              before['bounds_m']==scene['extensions']['shared_objects']['bounds_m'], 'wrong parent runtime')
        obs.dependencies(path,scene,before)
        edit = verify_edit(scene,before,j,base,history,template)
        check_history(scene,before,None,edit=edit)
        edits[original] = edit
    return edits


def composition(obs, read, report=None):
    if report is None:
        report = obs.report
    files = report['files']
    tag = (report.get('origin') or {}).get('composition')
    if 'composition' not in (report.get('origin') or {}) and 'composition.json' not in files:
        return None
    check(isinstance(tag,dict) and tag.get('profile') in (COUPLED,WITH_PLAIN), 'missing composition parents or unsupported profile')
    expected_tag = dict(profile=tag['profile'],material_pin=files['material.json'],
                        placement_pin=files['poses/recording.json'])
    if tag['profile']==WITH_PLAIN:
        expected_tag['plain_motion'] = tag.get('plain_motion')
    check(tag==expected_tag, 'missing or stale composition parents')
    def load(name):
        return read(obs.path(name).read_bytes())

    parent = load('material.json')
    check(parent['origin']['profile']==MULTI and 'composition' not in parent['origin']
          and report['origin']==dict(parent['origin'],composition=tag)
          and all(report[k]==parent[k] for k in ('source','parent','recording','revision'))
          and 'presentation' not in report and 'presentation' not in parent, 'wrong material parent')
    for name, sha in parent['files'].items():
        relocated = 'material/'+name if name.startswith('request_') else name
        check(files[relocated]==sha, 'changed material parent file')
    history = graph_history(obs,read,parent)
    doc = load('poses/recording.json')
    tracks(obs,history[1],history[0],doc,tag)
    provider = runpy.run_path(str(Path(__file__).resolve().parents[1]/
        'third_party/codework_shared/core/core_scene_compile/tools/object_framework.py'))
    mapping = load('composition.json')
    check(isinstance(mapping,list) and mapping and len(mapping)==len(report['frames']),
          'invalid composition length')
    edits = verify_material(obs,parent,history,read)
    names, verified, results = {}, set(), []
    for i,address in enumerate(mapping):
        j, seconds = address['material_index'], address['placement_s']
        check(set(address)=={'material_index','placement_s'} and type(j) is int and 0<=j<len(parent['frames'])
              and isinstance(seconds,list) and len(seconds)==2 and all(type(v) is int and 0<=v<=MAX_TIME for v in seconds)
              and seconds[1]>0 and math.gcd(*seconds)==1, 'invalid composition address')
        base = parent['frames'][j]
        original = base['observation']
        before = parent['observations'][original]
        name = names.setdefault((original,*seconds), f'composed_{len(names):04d}.json')
        row = report['frames'][i]
        request = f'request_{i:06d}.json'
        check(identity(row)==identity(dict(index=i,observation=name,request=request,
              request_sha256=files[request],camera=base['camera'])), 'wrong composition row')
        template = load('material/'+base['request'])
        after = report['observations'][name]
        if name not in verified:
            scene = load('scenes/'+original)
            samples = apply_pose(obs,scene,doc,tag['placement_pin'],seconds,provider)
            runtime = identity(scene)
            check(runtime==files['scenes/'+name], 'wrong rigid projection or changed peer')
            objects = deepcopy(before['objects'])
            for obj in scene['objects']:
                if obj['object_id'] in objects:
                    objects[obj['object_id']]['transform'] = obj['transform']
            expected = dict(before,placement_s=seconds,poses=samples,objects=objects,state=identity(objects),
                            runtime=runtime,bounds_m=scene['extensions']['shared_objects']['bounds_m'])
            check(identity(after)==identity(expected), 'stale composed observation or pose metadata')
            verified.add(name)
        template.pop('scene')
        template.pop('progress')
        template.pop('output')
        key = identity([template,[report['recording'],tag['placement_pin'],address,after['runtime']],i])
        expected_request = dict(template,run_id=f'f{i}-{key[:40]}',scene=dict(runtime_scene_path='scenes/'+name),
                                output=dict(root=f'output_{i:06d}',overwrite=False),
                                progress=dict(summary_path=f'summary_{i:06d}.json',progress_path=f'progress_{i:06d}.json'))
        check(identity(expected_request)==files[request], 'wrong composed request or join key')
        results.append((edits[original],dict(tag,**address,poses=after['poses'],material_runtime=before['runtime'])))
    check(set(names.values())==report['observations'].keys(), 'unexpected composition observation')
    return results
