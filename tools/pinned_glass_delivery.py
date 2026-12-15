"""Provenance and native checks for opt-in projections of pinned RGB requests."""
import studio_rotation
from copy import deepcopy
from fractions import Fraction
from pathlib import Path

from pinned_surface_history import identity
from spectral_scene_inputs import project, read_strict, require


def plan_projection(args, plan, options, obs, out):
    if not args.mode:
        require(not options and not args.replace_inspection and args.start is None
                and args.count is None and args.size is None, 'derivative controls require an explicit --mode')
        return
    studio = args.mode=='glass_studio'
    require(studio or args.derive_glass, 'disney_v3_spectral requires --derive-glass')
    require(not plan['lighting'] or args.replace_inspection,
            'use --replace-inspection to discard source RGB lighting and sampling controls')
    start = args.start if args.start is not None else 0
    count = args.count if args.count is not None else plan['count']-start
    require(0<=start and count>0 and start+count<=plan['count'], 'invalid derivative frame range')
    size = obs.dimensions(args.size or plan['size'],out)
    require(all(n>0 and n%2==0 for n in size), 'need positive even derivative dimensions')
    resources = deepcopy(plan['resources'])
    if args.workers is not None:
        resources = dict(resources or {},max_workers=args.workers)
    source = {k:plan[k] for k in ('mode','size','count','lighting','resources')}
    settings = {k:read_strict(v.read_bytes()) if isinstance(v,Path) else v for k,v in options.items()}
    projection = dict(source=source,replace_inspection=args.replace_inspection,options=settings,resources=resources)
    pixels = count*size[0]*size[1]
    plan.update(mode=args.mode,start=start,count=count,size=size,resources=resources,projection=projection,
                primary_pixels=pixels,bmp_pixel_bytes=4*pixels,duration_s=str(count/Fraction(plan['rate'])),
                lighting='native studio preview' if studio else 'surface_path_v1')


def check_source(document, origin, projection):
    require('surface_history' not in origin and not any(
        'surface_sampling' in obj.get('extensions',{}).get('ray_tracing',{}) for obj in document['objects']),
        'sampled surfaces require the original pinned RGB route')
    source = projection['source']
    require(origin['replaced_inspection']==sorted(source['lighting'])
            and (not source['lighting'] or projection['replace_inspection'] is True),
            'unapproved inspection replacement')


def check_request(inputs, q, doc, meta, camera, original, index):
    projection = inputs['delivery_projection']
    source = projection['source']
    options = projection['options']
    film = original['render']
    lighting = {k:v for k,v in original['inspection'].items() if not k.startswith('camera_')}
    require(identity(lighting)==identity(source['lighting']) and source['mode']==film['integrator_3d']
            and source['size']==[film['width'],film['height']] and source['resources']==original.get('resources'),
            'wrong projection source')
    check_source(doc,meta['origin'],projection)
    resources = source['resources']
    if 'workers' in options:
        resources = dict(resources or {},max_workers=options['workers'])
    require(q.get('resources')==projection['resources']==resources, 'wrong projected CPU budget')
    if inputs['mode']=='glass_studio':
        controls = {k:v for k,v in options.items() if k.startswith('studio_') and k!='studio_passes'}
        controls = studio_rotation.evaluate(controls, index)
        require(identity(q['inspection'])==identity(dict(camera,preset='glass_studio',**controls))
                and q['render']['temporal_frames']==options.get('studio_passes',1)
                and q['render']['denoise_enabled'] is False and 'spectral' not in q
                and meta['lighting']=='native', 'wrong studio projection')
    else:
        require(inputs['mode']=='disney_v3_spectral' and inputs['derive_glass'] and options['derive_glass']
                and inputs['rgb_anchors']==options.get('rgb_anchors',False)
                and inputs['replace_native_lights']==options.get('replace_native_lights',False)
                and q['inspection']==camera, 'wrong V3 projection controls')
        settings, bindings = project(deepcopy(doc),inputs['rgb_anchors'],deepcopy(options.get('profile')),
                                     inputs['replace_native_lights'])
        require(identity(settings)==identity(q['spectral']) and meta['bindings']==bindings
                and meta['lighting']==('explicit' if 'light' in settings['surface_path_v1'] else 'native'),
                'wrong spectral projection or bindings')


def confirm_projection(summary,q):
    resources = q.get('resources')
    if resources is not None:
        require(summary['resources']['has_budget'] and all(summary['resources'].get(k)==v
                for k,v in resources.items()), 'native CPU budget differs from projection')
    require(summary['route_native_3d'] and summary['integrator_3d']==q['render']['integrator_3d']
            and summary['inspection']['preset']==q['inspection'].get('preset','none'), 'wrong projected native mode')
    if 'spectral' not in q:
        inspection = summary['inspection']
        require(summary['render']['temporal_frames']==q['render']['temporal_frames'], 'wrong studio pass count')
        if q['inspection'].get('studio_environment', {}).get('receivers'):
            require(inspection.get('studio_receiver_model'), 'missing native receiver model')
        return {k:inspection[k] for k in ('glass_studio','studio_geometry','studio_environment_model','studio_receiver_model','studio_environment',
                                          'studio_shadow_model') if k in inspection}
    path = q['spectral']['surface_path_v1']
    transport = summary['spectral_transport']
    glass = transport['smooth_glass']
    actual = [x['object_id'] for x in glass.get('objects',[])] or [glass.get('glass_id')]
    require(transport['route']=='surface_path_v1' and transport['requested_samples_per_pixel']==path['samples']
            and actual==[x['object_id'] for x in path['materials'] if x['model']=='smooth_glass']
            and glass['passes']==0, 'native V3 glass IDs, samples or transport differ from projection')
    receivers = [obj['object_id'] for obj in summary['object_audit']
                 if obj['object_id'] not in {m['object_id'] for m in path['materials']}]
    return dict(glass_ids=actual,native_rgb_receivers=receivers,samples=path['samples'],max_depth=path['max_depth'],caustic_passes=0,
                lighting='explicit' if 'light' in path else 'native')
