"""Pack and verify a local, shared-mesh batch of native glass_studio stills."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess

from scene_workflow_bundle import contained, references, sha, write
import pinned_render_context
import studio_rotation
import studio_surface_fields as fields
from spectral_scene_inputs import Observations, check_camera, read_strict, require


def read(path):
    return read_strict(path.read_bytes())


def addresses(indices):
    require(1 <= len(indices) <= 16 and all(type(i) is int and 0 <= i <= 2147483647 for i in indices)
            and sorted(set(indices)) == indices, 'expected 1-16 increasing source indices')


def check_summary(q, report, rendered):
    view = q['inspection']
    actual = report['inspection']
    require(report['schema_version'] == 'ray_tracing_headless_summary_v1'
            and report['run_id'] == q['run_id'] and report['scene_applied'] and report['route_native_3d']
            and report['integrator_3d'] == 'direct_light' and report['rendered_frames'] is rendered
            and report['frames_rendered'] == int(rendered), 'wrong native result')
    check_camera(report, view)
    require(actual['preset'] == view['preset'] == 'glass_studio' and actual['studio_environment_model']
            and actual['studio_environment'] == view['studio_environment'], 'wrong environment')
    if view['studio_environment'].get('receivers'):
        require(actual.get('studio_receiver_model'), 'missing receiver model')
    for key in ('studio_spheres', 'studio_shadow_mode'):
        require(actual.get(key) == view.get(key), f'wrong {key}')
    for key in ('studio_exposure_ev', 'studio_card_gain', 'studio_pixel_budget'):
        if key in view:
            require(actual['glass_studio'][key] == view[key], f'wrong {key}')
    for key, value in q['render'].items():
        if key != 'integrator_3d':
            require(report['render'][key] == value, f'wrong render {key}')


def dependencies(scene):
    return scene_assets(scene, read(scene))


def scene_assets(scene, doc):
    if fields.has_fields(doc):
        return fields.field_assets(scene.parent, doc)
    names = {}
    for obj in doc['objects']:
        if obj['object_type'] != 'mesh_asset_instance':
            continue
        name = obj['extensions']['line_drawing']['runtime_mesh_path']
        path = contained(scene.parent, name)
        require(name.startswith('assets/') and Path(name).as_posix() == name, 'expected portable assets/')
        if name not in names:
            require(not any(references(read(path))), 'nested mesh dependency')
            names[name] = sha(path)
        require(obj['geometry_ref'].get('sha256',names[name]) == names[name], 'mesh digest mismatch')
    require(set(references(doc)) == set(names), 'only static scenes with explicit mesh dependencies')
    return names


def pose_template(path):
    """Only evaluated translation/rotation and derived bounds may differ."""
    doc = read(path)
    doc.get('extensions',{}).get('shared_objects',{}).pop('bounds_m',None)
    for obj in doc['objects']:
        for field in ('position','rotation'):
            obj['transform'].pop(field,None)
    return doc


def pack_defaults(out, context, files):
    current, data = pinned_render_context.snapshot(
        Path(context['directory']), context['runtime_overrides'], context.get('slot_filenames_sha256', {}))
    require(current == context, 'changed preflight defaults')
    identity = {k: context[k] for k in ('schema','sha256','slot_filenames_sha256') if k in context}
    data['identity.json'] = json.dumps(identity, sort_keys=True).encode()
    for name, raw in data.items():
        path = out/'config'/name
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open('xb') as stream:
            stream.write(raw)
        files['config/'+name] = sha(path)
    require(files['config/identity.json'] == context['digest'], 'wrong context identity')


def defaults_files(root, batch):
    key = 'config/identity.json'
    digest = batch['context_sha256']
    require(batch['files'].get(key) == digest, 'wrong context binding')
    identity = read(root/key)
    require(identity.get('schema') == 'optic_pinned_defaults_v1'
            and set(identity) <= {'schema','sha256','slot_filenames_sha256'}
            and hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest() == digest,
            'invalid defaults identity')
    slots = identity.get('slot_filenames_sha256', {})
    require(isinstance(slots, dict) and len(slots) <= 10 and len(set(slots.values())) == len(slots)
            and set(slots) == {str(i+6) for i in range(len(slots))}
            and all(isinstance(v,str) and len(v)==64 and all(c in '0123456789abcdef' for c in v)
                    for v in slots.values()), 'invalid preset slots')
    names = set(pinned_render_context.SETTINGS)
    names.update('materials/'+n for n in pinned_render_context.PRESETS)
    names.update('pinned_slots/'+i+'.json' for i in slots)
    require(set(identity['sha256']) == names and all(
        batch['files'].get('config/'+k) == v for k,v in identity['sha256'].items()),
        'changed packed defaults')
    expected = {key, *('config/'+n for n in names)}
    require({p.relative_to(root).as_posix() for p in (root/'config').rglob('*')
             if not p.is_dir() or p.is_symlink()} == expected
            and not any((root/'data/runtime'/k).exists() for k in pinned_render_context.SETTINGS),
            'unexpected defaults or runtime override')
    return expected


def pack(source, indices, out, frames_pin, size=None, *, poses=False):
    addresses(indices)
    inputs = read(source/'inputs.json')
    events = [read_strict(line) for line in (source/'events.jsonl').read_bytes().splitlines()]
    require(inputs['mode'] == 'glass_studio' and inputs['frames_pin'] == inputs['input_sha256'] == frames_pin
            and len(events) == 2*inputs['count'], 'need pinned studio preflight')
    pinned_render_context.verify(inputs['render_context'])
    obs = Observations(Path(inputs['scene']),frames_pin,sha)
    studio_rotation.validate(inputs)
    rows, files = [], {}
    out.mkdir()
    for i in indices:
        name = f'request_{i}.json'
        src = source/name
        pos = 2*(i-inputs['start'])
        require(0 <= pos < len(events), 'outside preflight range')
        address, event = events[pos:pos+2]
        path, camera, origin, doc, _ = obs.frame_data(i)
        require(address['start'] == event['start'] == i and address['origin'] == origin
                and event['operation'] == 'preflight' and event['count'] == 1
                and event['context_sha256'] == inputs['render_context']['digest'], 'wrong source binding')
        summary = source/f'preflight_{i}.json'
        require(event['exit'] == 0 and event['request_sha256'] == sha(src)
                and event['summary_sha256'] == sha(summary), 'changed or failed preflight')
        q = read(src)
        require(set(q) == {'schema_version','scene','run_id','render','output','inspection'}
                and q['run_id'] == f"r{inputs['range_id']}_{i}"
                and q['output'] == dict(root=f'output_{i}', overwrite=False)
                and set(q['scene']) == {'runtime_scene_path'}, 'unexpected request or address')
        require(all(q['inspection'][k] == v for k,v in camera.items())
                and q['inspection']['studio_environment'] == studio_rotation.evaluate(inputs,i)['studio_environment']
                and q['scene']['runtime_scene_path'] == str(path), 'wrong scene, camera or environment')
        report = read(summary)
        check_summary(q, report, False)
        scene = Path(q['scene']['runtime_scene_path'])
        require(scene.is_absolute() and not scene.is_symlink(), 'expected absolute scene input')
        if not rows:
            shared = scene
            assets = scene_assets(scene, doc)
            template = pose_template(scene) if poses else None
            for key in assets:
                target = out/key
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(scene.parent/key, target)
            files.update(assets)
        elif poses:
            require(pose_template(scene) == template and scene_assets(scene, doc) == assets,
                    'split at a geometry, material or dependency change')
        else:
            require(scene == shared, 'split at a scene change or use --poses')
        local = f'scene_{i}.json' if poses else 'scene.json'
        if local not in files:
            shutil.copyfile(scene,out/local)
            files[local] = sha(out/local)
        require(files[local] == origin['runtime'], 'pose digest mismatch')
        q['scene']['runtime_scene_path'] = local
        if size:
            q['render'].update(width=size[0], height=size[1])
        write(out/name, q)
        files[name] = sha(out/name)
        row = dict(index=i, origin=origin, original=event['request_sha256'], preflight=event['summary_sha256'])
        if fields.has_fields(doc):
            observation = obs.report['frames'][i]['observation']
            row['field_objects'] = obs.report['observations'][observation]['objects']
            fields.check_bindings(doc, row)
            fields.check_native(doc, report)
        rows.append(row)
    obs.verify()
    pack_defaults(out, inputs['render_context'], files)
    write(out/'batch.json', dict(schema='optic_studio_poses_v2' if poses else 'optic_studio_stills_v2',
                                 context_sha256=inputs['render_context']['digest'], frames_pin=inputs['frames_pin'],
                                 rows=rows, files=files, size_override=size))
    pin = sha(out/'batch.json')
    validate(out, pin)
    return pin


def validate(root, pin):
    require(sha(root/'batch.json') == pin, 'changed batch')
    batch = read(root/'batch.json')
    schema = batch['schema']
    poses = schema in ('optic_studio_poses_v1','optic_studio_poses_v2')
    require(poses or schema in ('optic_studio_stills_v1','optic_studio_stills_v2'), 'wrong batch')
    require(('context_sha256' in batch) == schema.endswith('_v2'), 'wrong context version')
    indices = [r['index'] for r in batch['rows']]
    addresses(indices)
    files = batch['files']
    for key, digest in files.items():
        require(sha(contained(root, key)) == digest, f'changed {key}')
    first = f'scene_{indices[0]}.json' if poses else 'scene.json'
    first_doc = read(root/first)
    expected = set(scene_assets(root/first, first_doc))
    if schema.endswith('_v2'):
        expected.update(defaults_files(root, batch))
    with_fields = fields.has_fields(first_doc)
    template = pose_template(root/first) if poses else None
    for row in batch['rows']:
        i = row['index']
        scene = f'scene_{i}.json' if poses else 'scene.json'
        request = f'request_{i}.json'
        expected.update((request,scene))
        q = read(contained(root,request))
        camera = {k:q['inspection'][k] for k in ('camera_position','camera_look_at','camera_zoom')}
        encoded = json.dumps(camera,sort_keys=True,separators=(',',':'),allow_nan=False).encode()
        require(hashlib.sha256(encoded).hexdigest() == row['origin']['camera'], 'wrong indexed camera')
        require(row['origin']['index'] == i and files[scene] == row['origin']['runtime']
                and q['scene'] == {'runtime_scene_path':scene}
                and q['output'] == dict(root=f'output_{i}', overwrite=False), 'wrong indexed input')
        if with_fields:
            fields.check_bindings(first_doc if scene == first else read(root/scene), row)
        else:
            require('field_objects' not in row, 'unexpected field bindings')
        if poses:
            require(pose_template(root/scene) == template, 'non-pose change')
    require(set(files) == expected, 'incomplete dependencies')
    return indices


def results(root, indices):
    root = root.resolve(strict=True)
    rows = []
    batch = read(root/'batch.json')
    field_indices = {r['index'] for r in batch['rows'] if 'field_objects' in r}
    for i in indices:
        q = read(root/f'request_{i}.json')
        if i in field_indices:
            doc = read(contained(root, q['scene']['runtime_scene_path']))
        row = dict(index=i, run_id=q['run_id'], request=sha(root/f'request_{i}.json'))
        for op in ('preflight', 'render'):
            path = contained(root, f'{op}_{i}.json')
            summary = read(path)
            require(Path(summary['runtime_scene_path']).name == q['scene']['runtime_scene_path'],
                    'wrong indexed scene in summary')
            require(summary.get('context_sha256') == batch.get('context_sha256'), 'wrong native context')
            check_summary(q, summary, op == 'render')
            if i in field_indices:
                fields.check_native(doc, summary)
            row[op] = sha(path)
        image = contained(root, f'output_{i}/frames/frame_0000.bmp')
        with image.open('rb') as stream:
            header = stream.read(54)
        require(header[:2] == b'BM' and int.from_bytes(header[2:6],'little') == image.stat().st_size
                and struct.unpack_from('<ii',header,18) == (q['render']['width'], q['render']['height']),
                'bad native BMP')
        rows.append(dict(row, path=image.relative_to(root).as_posix(), bmp=sha(image)))
    require({p.relative_to(root).as_posix() for p in root.glob('output_*/frames/*.bmp')}
            == {r['path'] for r in rows}, 'unexpected frame files')
    for op in ('preflight','render'):
        require({p.name for p in root.glob(f'{op}_*.json')} == {f'{op}_{i}.json' for i in indices},
                f'unexpected {op} summaries')
    return rows


def run(root, pin, cli, *, worker=None):
    indices = validate(root, pin)
    expected = {'batch.json', *read(root/'batch.json')['files']}
    folders = {parent.as_posix() for f in expected for parent in Path(f).parents if parent != Path('.')}
    require({p.relative_to(root).as_posix() for p in root.rglob('*')} == expected | folders,
            'need fresh bundle')
    cli = cli.resolve(strict=True)
    binary = sha(cli)
    if worker:
        worker = worker.resolve(strict=True)
        runtime = sha(worker)
        args = [worker,'studio-local','--message','batch.json','--pin',pin,'--render-cli',cli]
    else:
        mode = '--studio-poses' if read(root/'batch.json')['schema'] in ('optic_studio_poses_v1','optic_studio_poses_v2') else '--studio-batch'
        args = [cli,mode,'--render',*map(str,indices)]
    with (root/'native.log').open('xb') as log:
        subprocess.run(args,cwd=root,stdout=log,stderr=subprocess.STDOUT,check=True)
    require(binary == sha(cli) and validate(root,pin) == indices, 'changed inputs during render')
    if worker:
        receipt = sha(root/'receipt.json')
        doc = verify(root,pin,receipt)
        require(doc.get('worker') == runtime == sha(worker) and doc['cli'] == binary, 'wrong producer')
        return receipt
    doc = dict(schema='optic_studio_results_v1', batch=pin, cli=binary, rows=results(root,indices))
    if context := read(root/'batch.json').get('context_sha256'):
        doc['context_sha256'] = context
    write(root/'receipt.json', doc)
    return sha(root/'receipt.json')


def verify(root, pin, receipt):
    require(sha(root/'receipt.json') == receipt, 'changed receipt')
    doc = read(root/'receipt.json')
    require(doc['schema'] == 'optic_studio_results_v1' and doc['batch'] == pin
            and doc.get('context_sha256') == read(root/'batch.json').get('context_sha256')
            and doc['rows'] == results(root,validate(root,pin)), 'changed results')
    return doc


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest='action', required=True)
    prepare = actions.add_parser('pack')
    prepare.add_argument('source',type=Path)
    prepare.add_argument('--frames-pin',required=True)
    prepare.add_argument('--indices',nargs='+',type=int,required=True)
    prepare.add_argument('--out',type=Path,required=True)
    prepare.add_argument('--poses',action='store_true',help='indexed rigid poses sharing identical meshes')
    prepare.add_argument('--size',nargs=2,type=int,help='explicit local resolution derivative')
    for action in ('run','verify'):
        command = actions.add_parser(action)
        command.add_argument('root',type=Path)
        command.add_argument('--pin',required=True)
        if action == 'run':
            command.add_argument('--worker',type=Path,help='local native worker runtime with studio-local')
            command.add_argument('--cli',type=Path,required=True)
        else:
            command.add_argument('--receipt',required=True)
    args = vars(parser.parse_args())
    function = {'pack':pack,'run':run,'verify':verify}[args.pop('action')]
    result = function(**args)
    print(json.dumps(result) if isinstance(result,dict) else result)
