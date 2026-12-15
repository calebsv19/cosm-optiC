"""Same-run, one-hop holds for pinned frame-zero Disney V2 mesh renders."""
import hashlib
import json
import os
import shutil

from pinned_graph_history import check_mesh_assignments
from pinned_render_context import additional_bindings, confirm_bindings
from pinned_surface_history import identity
from spectral_scene_inputs import require


SCHEMA = 'optic_render_range_v3'


def scope(inputs):
    require(inputs.get('reuse_exact') is True and inputs.get('frames_pin') and inputs.get('render_context')
            and inputs.get('score_readback') is True and inputs['mode']=='disney_v2'
            and not inputs['derive_glass'] and 'delivery_projection' not in inputs
            and 'authored_poses' not in inputs, 'exact reuse requires pinned Disney V2 RGB frames')


def check_scene(doc,origin):
    # Require an indexed scene. Observations.frame_data has checked the live
    # runtime, graph, mesh, sample channels and support against sealed hashes.
    ext = doc.get('extensions',{})
    require('shared_objects' in ext and 'surface_history' in origin
            and set(ext)=={'shared_objects','ray_tracing','line_drawing'}
            and set(ext['ray_tracing'])=={'authoring'}
            and set(ext['ray_tracing']['authoring'])=={'object_materials'}
            and all(not light.get('moving') for light in doc.get('lights',[])),
            'exact reuse requires indexed mesh histories and static lighting, omit --reuse-exact for other scenes')
    check_mesh_assignments(doc)
    for row in ext['ray_tracing']['authoring']['object_materials']:
        require(set(row)<={'material_id','object_id','object_color','alpha','reflectivity','roughness','surface_graph'}
                and type(row.get('material_id')) is int,
                f"{row['object_id']}: unsupported material for exact reuse")
    for obj in doc['objects']:
        attrs = obj['extensions']
        require(set(attrs)<={'line_drawing','ray_tracing'} and
                set(attrs.get('ray_tracing',{}))<={'surface_mapping','surface_sampling'},
                f"{obj['object_id']}: unsupported mesh extension for exact reuse")


def native_state(summary):
    film = summary['render']
    accel = summary['prepared_acceleration']
    require(film['camera_pixel_sampler']=='center' and summary['resources']['max_workers']==1
            and not summary['volume_attached'] and not summary['water_surface_loaded']
            and accel['active_trace_route']==accel['requested_trace_route']=='tlas_blas'
            and not any(accel[k] for k in ('route_flattened_fallback_calls','route_acceleration_failure_calls',
                                           'route_parity_mismatches')), 'unqualified exact reuse route or sampling')
    # Both phases report these quantities. Exclude timing, caches and output paths.
    state = {name:summary[name] for name in (
        'render','resources','integrator_3d','runtime_scene_path','evaluated_camera','evaluated_light',
        'evaluated_camera_orientation','evaluated_objects','evaluated_scene_first_frame','evaluated_scene_last_frame',
        'inspection','environment_lighting','registered_lights','light_timeline','object_audit')}
    # A native scene with no score passes omits the score array. Both
    # phases already checked the exact bindings with confirm_scores.
    state['prepared_score_v1'] = summary.get('prepared_score_v1',[])
    return identity(state)


def address_key(inputs,request,sha,doc,origin,state_hash):
    def encoded(q):
        return hashlib.sha256(json.dumps(q,indent=2,allow_nan=False).encode()).hexdigest()

    check_scene(doc,origin)
    budget = request.get('resources') or {}
    require(type(budget.get('max_workers')) is int and budget['max_workers']==1
            and request['inspection'].get('trace_route')=='tlas_blas'
            and request['inspection'].get('environment_light_mode')=='ambient',
            'exact reuse requires max_workers=1, explicit tlas_blas and ambient lighting')
    require(encoded(request)==sha and request['output']['overwrite'] is False,
            'noncanonical exact reuse request')
    # Preserve key order, signed zero and JSON number types. Only the two
    # per-launch destinations may differ in generated native request bytes.
    normalized = dict(request,run_id='',output=dict(request['output'],root=''))
    width,height = inputs['size']
    require(identity(request['render'])==identity(dict(integrator_3d='disney_v2',start_frame=0,
            frame_count=1,width=width,height=height,normalized_t=0,temporal_frames=1,denoise_enabled=False)),
            'exact reuse requires one sharp frame at native frame zero')
    require(identity(request['resources'])==identity(origin['resources'])
            and origin['source_integrator']==request['render']['integrator_3d']=='disney_v2',
            'wrong exact reuse source mode or resources')
    state = {k:v for k,v in origin.items() if k not in ('index','request','presentation')}
    return identity([inputs['cli_sha256'],inputs['render_context'],inputs['frames_pin'],
                     encoded(normalized),state,state_hash])


def bmp(root,index):
    return root/f'output_{index}/frames/frame_0000.bmp'


def independent(path):
    require(path.resolve(strict=True)==path and path.is_file() and path.stat().st_nlink==1,
            f'exact reuse requires an independent regular BMP at {path}')


class ExactReuse:
    def __init__(self):
        self.first = {}
        self.references = {}
        self.states = {}
        self.preflights = {}
        self.traced = {}
        self.requests = {}

    def preflight(self,index,inputs,request,doc,origin,summary,event):
        state = native_state(summary)
        confirm_bindings(additional_bindings(inputs['render_context'],doc),summary)
        key = address_key(inputs,request,event['request_sha256'],doc,origin,state)
        first = self.first.setdefault(key,index)
        if first!=index:
            self.references[index] = first
        self.states[index] = state
        self.preflights[index] = event['summary_sha256']
        self.requests[index] = event['request_sha256']

    def rendered(self,index,summary,render_sha,image_sha):
        require(index not in self.references and native_state(summary)==self.states[index],
                f'native state changed after preflight at {index}')
        self.traced[index] = dict(source_index=index,source_render_sha256=render_sha,source_image_sha256=image_sha)

    def event(self,index,request_sha,context):
        source = self.references[index]
        require(source<index and source in self.traced, 'expected a prior direct render')
        return dict(operation='reuse',start=index,count=1,request_sha256=request_sha,
                    context_sha256=context['digest'],**self.traced[source])

    def copy(self,root,index,request_sha,context,digest):
        event = self.event(index,request_sha,context)
        src = event['source_index']
        source = bmp(root,src)
        target = bmp(root,index)
        independent(source)
        require(digest(root/f'request_{src}.json')==self.requests[src]
                and digest(root/f'render_{src}.json')==event['source_render_sha256']
                and digest(root/f'preflight_{src}.json')==self.preflights[src]
                and digest(root/f'preflight_{index}.json')==self.preflights[index], 'changed native reuse evidence')
        target.parent.parent.mkdir()
        target.parent.mkdir()
        with source.open('rb') as inp, target.open('xb') as out:
            shutil.copyfileobj(inp,out)
        independent(target)
        require(digest(target)==event['source_image_sha256'], 'changed source BMP for exact reuse')
        return event

    def verify_copy(self,root,index,event,request_sha,context):
        expected = self.event(index,request_sha,context)
        require(identity(event)==identity(expected), f'wrong exact reuse event at {index}')
        require(not any(os.path.lexists(root/f'render_{index}.{suffix}') for suffix in ('json','log')),
                f'unexpected render evidence at reused frame {index}')
        return self.traced[self.references[index]]
