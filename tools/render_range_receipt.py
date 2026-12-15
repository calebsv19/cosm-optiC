"""Validate one completed local still range without synthesizing motion receipts."""
from fractions import Fraction
import hashlib
import studio_rotation
import pinned_render_context as contexts
import pinned_exact_reuse as holds
from pathlib import Path
import struct

from pinned_surface_history import confirm_scores, score_passes, identity
from pinned_glass_delivery import check_request, confirm_projection
from authored_poses import AuthoredPoses
from render_scene_frames import digest, mesh_pins
from spectral_scene_inputs import PINNED_RGB, Observations, check_rgb, check_camera, read_strict, require


def image_bytes(path, frame, size):
    data = path.read_bytes()
    require(hashlib.sha256(data).hexdigest()==frame['sha256'], f'changed image {path}')
    require(len(data)>=54 and data[:2]==b'BM' and int.from_bytes(data[2:6],'little')==len(data)
            and list(struct.unpack_from('<ii',data,18))==size, f'invalid BMP or dimensions {path}')
    return data


def validated_range(root, rate, pin=None):
    root = Path(root).resolve(strict=True)

    unpinned = object()

    def checked(name, expected=unpinned):
        path = root/name
        require(path.resolve(strict=True)==path and path.is_file(), f'expected local regular file {name}')
        data = path.read_bytes()
        sha = hashlib.sha256(data).hexdigest()
        require(expected is unpinned or expected==sha, f'stale {name}')
        return data.decode(), sha

    text, seal = checked('range.json',unpinned if pin is None else pin)
    marker = read_strict(text)
    require(marker['schema'] in ('optic_render_range_v1','optic_render_range_v2',holds.SCHEMA),'expected a completed native still range')
    inputs = read_strict(checked('inputs.json',marker['inputs_sha256'])[0])
    require(inputs['range_id']==marker['range_id'],'mixed range IDs')
    context = inputs.get('render_context')
    pairs = inputs.get('authored_poses')
    if 'macro_parent' in inputs:
        require(inputs['frames_pin'] and not pairs, 'unexpected macro parent')
    if 'authored_poses' in inputs:
        require(pairs and inputs['frames_pin'] is None and marker['schema']=='optic_render_range_v2',
                'mixed or missing authored poses')
    reuse = holds.ExactReuse() if marker['schema']==holds.SCHEMA else None
    if reuse is not None:
        holds.scope(inputs)
    else:
        require('reuse_exact' not in inputs,'exact reuse needs a v3 marker')
    if marker['schema'] in ('optic_render_range_v2',holds.SCHEMA):
        require((inputs['frames_pin'] or pairs) and context and marker['context_sha256'] == context['digest'],
                'missing or changed pinned render context')
        contexts.verify(context)
    else:
        require('render_context' not in inputs and 'context_sha256' not in marker, 'mixed legacy context')
    events = iter(checked('events.jsonl',marker['events_sha256'])[0].splitlines())

    def take():
        line = next(events,None)
        require(line is not None,'incomplete range event history')
        return read_strict(line)

    start,count = inputs['start'],inputs['count']
    require(type(start) is int and type(count) is int and 0<=start and 1<=count<=1000000
            and start+count<=2147483647,'invalid range')
    size = inputs['size']
    require(len(size)==2 and all(type(n) is int and n>0 and n%2==0 for n in size),'need even dimensions for yuv420p')
    source = Path(inputs['scene'])
    mode = inputs['mode']
    studio = mode=='glass_studio'
    studio_rotation.validate(inputs)
    rgb = (inputs['frames_pin'] is not None or pairs is not None) and mode in PINNED_RGB
    group = 1 if rgb or studio or mode=='disney_v3_spectral' else count
    observations = None
    if pairs:
        require(len(pairs)==count and start==0 and (rgb or studio or inputs['derive_glass']),
                'invalid authored pose range')
        observations = AuthoredPoses([(r['scene'],r['inspection']) for r in pairs], digest)
        require(observations.rows == pairs and observations.pin == inputs['input_sha256']
                and source == observations.paths[0][0], 'changed authored poses or assets')
    elif inputs['frames_pin'] is not None:
        require((rgb or studio or mode=='disney_v3_spectral') and
                inputs['frames_pin']==inputs['input_sha256'] and group==1,'inconsistent pinned range')
        observations = Observations(source,inputs['frames_pin'],digest,inputs.get('macro_parent'))
        observations.dimensions(size, root)
    else:
        require(digest(source)==inputs['input_sha256'] and mesh_pins(source)==inputs['mesh_sha256'],
                'changed scene or referenced mesh')
    groups = {}
    frames = []
    booked_slots = {}
    integrator = 'direct_light' if studio else mode
    common = None
    scored = {}
    if 'score_readback' in inputs:
        require(rgb and inputs['score_readback'] is True, 'invalid pinned score readback policy')
    for op in ('preflight','render'):
        rendering = op=='render'
        for index in range(start,start+count,group):
            native = 0 if observations else index
            if not rendering:
                meta = take() if observations or inputs['derive_glass'] else {}
                if observations:
                    scene,camera,origin,doc,original = observations.frame_data(index,rgb=rgb)
                else:
                    scene,camera,origin = source,None,None
                    doc = read_strict(scene.read_text())
                if observations or inputs['derive_glass']:
                    require(meta['start']==index and meta.get('origin')==origin, f'wrong origin {index}')
                if inputs.get('score_readback'):
                    scored[index] = score_passes(doc)
                if context and 'slot_filenames_sha256' in context:
                    booked_slots[index] = contexts.additional_bindings(context, doc)
                author = doc.get('extensions',{}).get('ray_tracing',{}).get('authoring',{})
                require('sequence' not in author and 'camera_rig' not in author,
                        'authored clocks and rigs require their own sequence delivery checks')
                request, sha = checked(f'request_{index}.json')
                q = read_strict(request)
                run = f"r{marker['range_id']}_{index}"
                require(q['run_id']==run and q['scene']=={'runtime_scene_path':str(scene)}
                        and q['output']==dict(root=f'output_{index}',overwrite=False)
                        and q['render']['integrator_3d']==integrator, f'mixed request {index}')
                if 'delivery_projection' in inputs:
                    require(inputs['frames_pin'] and not rgb and
                            inputs['delivery_projection']['source']['count']==len(observations.report['frames']),
                            'wrong glass delivery source')
                    check_request(inputs,q,doc,meta,camera,original,index)
                settings = q.get('inspection',{})
                film = q['render']
                require(film['start_frame']==native and film['frame_count']==group
                        and [film['width'],film['height']]==size, f'wrong request address or size {index}')
                if rgb:
                    require(q.get('resources') == origin['resources'] and not inputs['derive_glass']
                            and q['schema_version'] == 'ray_tracing_agent_render_request_v1'
                            and set(q) <= {'schema_version','run_id','scene','render','output','inspection','resources'}
                            and film == dict(integrator_3d=mode, start_frame=0, frame_count=1, width=size[0],
                                             height=size[1], normalized_t=0, temporal_frames=1, denoise_enabled=False),
                            f'wrong RGB pose settings {index}')
                if reuse is not None:
                    require(identity(meta)==identity(dict(start=index,origin=origin,lighting='native'))
                            and identity(settings)==identity(camera), f'changed exact reuse provenance at {index}')
                controls = ({k:v for k,v in settings.items() if not (observations and k.startswith('camera_'))},
                            {k:v for k,v in film.items() if k!='start_frame'}, q.get('resources'))
                if 'studio_environment' in inputs:
                    expected = studio_rotation.evaluate(inputs, index)['studio_environment']
                    require(studio and identity(settings.get('studio_environment')) == identity(expected),
                            f'wrong authored environment at {index}')
                    controls[0].pop('studio_environment')
                require(common is None or common==controls, f'mixed range controls {index}')
                common = controls
                if observations:
                    require((not rgb or settings == camera) and all(settings[k]==v for k,v in camera.items()), f'wrong requested camera {index}')
                groups[index] = dict(run_id=run, request_sha256=sha, scene=str(scene),
                                     inspection=settings, origin=origin, bindings=meta.get('bindings'))
            record = groups[index]
            event = take()
            require(event.get('context_sha256') == (context['digest'] if context else None),
                    f'mixed render context at {op} {index}')
            if rendering and reuse is not None and index in reuse.references:
                ref = reuse.verify_copy(root,index,event,record['request_sha256'],context)
                record['reuse'] = ref
                row = take()
                path = holds.bmp(root,index)
                expected = dict(frame=index,path=str(path.relative_to(root)),sha256=ref['source_image_sha256'])
                require(identity(row)==identity(expected), f'wrong reused BMP address or hash at {index}')
                holds.independent(path)
                image_bytes(path,row,size)
                frames.append(dict(**row,request_index=index,pts=str(Fraction(index-start,1)/rate)))
                continue
            name = f'{op}_{index}.json'
            require(event['operation']==op and event['start']==index and event['count']==group
                    and event['exit']==0 and event['summary']==name
                    and event['request_sha256']==record['request_sha256'], f'invalid {op} at {index}')
            summary = read_strict(checked(name,event['summary_sha256'])[0])
            record[op+'_sha256'] = event['summary_sha256']
            render = summary['render']
            require(summary['schema_version']=='ray_tracing_headless_summary_v1'
                    and summary['run_id']==record['run_id'] and summary['runtime_scene_path']==record['scene']
                    and summary['route_native_3d'] and summary['prepared_frame'] and summary['evaluated_scene_bound']
                    and summary['integrator_3d']==integrator and summary['evaluated_camera']['valid']
                    and summary['inspection']['preset']==record['inspection'].get('preset','none')
                    and (not studio or summary['inspection'].get('glass_studio'))
                    and summary['rendered_frames'] is rendering and summary['frames_rendered']==(group if rendering else 0)
                    and [render['width'],render['height']]==size and render['start_frame']==native
                    and render['frame_count']==group and summary['evaluated_scene_first_frame']==native
                    and summary['evaluated_scene_last_frame']==native+(group-1 if rendering else 0),
                    f'mismatched native receipt {name}')
            if 'delivery_projection' in inputs:
                confirm_projection(summary,read_strict(checked(f'request_{index}.json',record['request_sha256'])[0]))
            if studio:
                require(record['inspection'].get('studio_spheres')==summary['inspection'].get('studio_spheres'),
                        f'wrong studio geometry at {index}')
                require(record['inspection'].get('studio_shadow_mode')==summary['inspection'].get('studio_shadow_mode')
                        and ('studio_shadow_mode' not in record['inspection'] or
                             summary['inspection'].get('studio_shadow_model')),
                        f'wrong studio shadow mode at {index}')
                require(record['inspection'].get('studio_environment')==summary['inspection'].get('studio_environment')
                        and ('studio_environment' not in record['inspection'] or
                             summary['inspection'].get('studio_environment_model')),
                        f'wrong studio environment at {index}')
                if record['inspection'].get('studio_environment', {}).get('receivers'):
                    require(summary['inspection'].get('studio_receiver_model'), 'missing receiver model')
                budget = summary['inspection']['glass_studio']
                for key in ('studio_card_gain','studio_exposure_ev','studio_pixel_budget'):
                    if key in record['inspection']:
                        require(record['inspection'][key]==budget[key],f'unconfirmed {key} at {index}')
            if observations:
                contexts.confirm_bindings(booked_slots.get(index), summary)
                check_camera(summary,record['inspection'],record['origin'].get('macro'),
                             record['origin'].get('composition_shots'))
                if rgb:
                    require(event['diagnostics'] == summary['diagnostics'],
                            f'changed pinned RGB controls or diagnostics {index}')
                    if index in scored:
                        confirm_scores(scored[index], summary)
                    check_rgb(summary, mode, record['inspection'], rendering, record['origin']['resources'])
                    record[op+'_diagnostics'] = summary['diagnostics']
            if not rendering:
                if reuse is not None:
                    reuse.preflight(index,inputs,q,doc,origin,summary,event)
                record['first_camera'] = summary['evaluated_camera']
                continue
            record['last_camera'] = summary['evaluated_camera']
            if group==1:
                require(record['first_camera']==record['last_camera'], f'camera changed at {index}')
            for address in range(index,index+group):
                row = take()
                relative = f'output_{index}/frames/frame_{0 if observations else address:04}.bmp'
                path = root/relative
                if reuse is not None:
                    require(set(row)=={'frame','path','sha256'}, 'unexpected native BMP metadata')
                require(type(row['frame']) is int and row['frame']==address and row['path']==relative,
                        f'expected ordered frame {address}')
                require(path.resolve(strict=True)==path and path.is_file(), f'nonlocal image {relative}')
                image_bytes(path,row,size)
                if reuse is not None:
                    holds.independent(path)
                    reuse.rendered(index,summary,event['summary_sha256'],row['sha256'])
                frames.append(dict(**row, request_index=index, pts=str(Fraction(address-start,1)/rate)))
    require(next(events,None) is None,'extra range events')
    require({str(p.relative_to(root)) for p in root.glob('output_*/frames/*.bmp')}=={f['path'] for f in frames},
            'unexpected frame files')
    require(not any(root.glob('output_*/frames/*.sequence.json')), 'use sequence_video.py for native motion receipts')
    return dict(root=str(root), range_sha256=seal, marker=marker, inputs=inputs, frames=frames,
                requests={str(k):v for k,v in groups.items()})
