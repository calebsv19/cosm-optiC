"""Opt-in projection of flat glass authoring and pinned, static scene observations."""
from fractions import Fraction
from pathlib import Path
from pinned_macro import validate_macro
from pinned_placement_material import composition
from pinned_composition_shots import composition_shots
from pinned_graph_history import graph_history, verify_edit
from pinned_material_shots import material_shots
import hashlib
import json
import math

from pinned_age_samples import age_projection
from pinned_surface_history import check_history, exposure_origin, identity, scheduled_origin


def read_strict(text):
    def fields(pairs):
        result = dict(pairs)
        if len(result) != len(pairs):
            seen = set()
            for name, _ in pairs:
                require(name not in seen, f'duplicate JSON field {name}')
                seen.add(name)
        return result
    return json.loads(text, object_pairs_hook=fields)


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def unique(rows):
    result = {}
    for row in rows:
        key = row['object_id']
        require(isinstance(key, str) and key and key not in result, f'duplicate or empty object ID {key}')
        result[key] = row
    return result


def glass(row, obj, anchors):
    key = row['object_id']
    def check(ok, reason):
        require(ok, f'{key}: {reason}')

    def number(name, low, high):
        x = row.get(name)
        check(type(x) in (int, float) and low <= x <= high, f'need {name} in [{low}, {high}]')
        return x

    check(obj.get('object_type') == 'mesh_asset_instance', 'glass requires a closed mesh instance')
    check(row.get('material_id') == 5 and row.get('glass_transport_override') is True,
          'need an explicit transparent preset override or a spectral material row')
    check(row.get('glass_thin_walled') is False, 'thin or unspecified wall mode')
    check(not set(obj) & {'procedural_solid_material_ref', 'material_binding'} and
          not obj.get('extensions', {}).get('ray_tracing'), 'explicit spectral row required for material bindings')
    allowed = {'object_id', 'material_id', 'object_color', 'alpha', 'roughness', 'reflectivity',
               'glass_transport_override', 'glass_thin_walled', 'glass_ior', 'glass_absorption_distance',
               'glass_transmission', 'glass_absorption_color'}
    check(not set(row)-allowed, f'unsupported glass fields {sorted(set(row)-allowed)}')
    number('glass_transmission', 1, 1)
    number('roughness', 0, 0)
    eta = number('glass_ior', 1.0001, 2.5)
    distance = number('glass_absorption_distance', .25, 8)
    color = row.get('glass_absorption_color', row.get('object_color'))
    check(type(color) is int and 0 <= color <= 0xffffff, 'need packed 24-bit absorption or object color')
    coefficients = [-math.log(max(((color >> shift) & 255)/255, 1e-12))/distance
                    for shift in (0, 8, 16)]
    out = dict(object_id=key, model='smooth_glass', glass='constant', ior=eta)
    if len(set(coefficients)) == 1:
        out['absorption_per_m'] = coefficients[0]
    else:
        check(anchors, 'RGB tint needs --rgb-anchors or explicit spectral coefficients')
        out['absorption_450_550_650_per_m'] = coefficients
    return out


def project(scene, anchors, profile, replace_lights):
    require(scene.get('unit_system') == 'meters' and scene.get('world_scale') == 1,
            'glass projection requires a meter-scale scene')
    native = scene.get('extensions', {}).get('ray_tracing', {})
    saved = native.get('spectral_transport_v1')
    require(profile is None or saved is None, 'choose either a saved profile or --profile')
    settings = profile if profile is not None else saved
    require('spectral_transport_v1' not in native or isinstance(saved, dict), 'invalid saved profile')
    if settings is None:
        settings = dict(quality_profile='surface_path_v1', surface_path_v1={})
    require(settings.get('quality_profile', 'surface_path_v1') == 'surface_path_v1',
            'requires an ordinary surface_path_v1 profile')
    path = settings.setdefault('surface_path_v1', {})
    require('light' not in path or not scene.get('lights') or replace_lights,
            'explicit spectral light would replace scene lights; use --replace-native-lights')
    require(not any(k in path for k in ('thermal_volume_v1','surface_emission_v1','ember_sphere_v1','medium')),
            'thermal and medium sources require independent qualification')
    objects = unique(scene['objects'])
    authored = unique(native.get('authoring', {}).get('object_materials', []))
    rows = unique(path.get('materials', []))
    provenance = {key:'explicit' for key in rows}
    for key in sorted(set(rows) | set(authored)):
        require(key in objects, f'{key}: stale material binding')
    for key, row in authored.items():
        if key in rows:
            continue
        if row.get('material_id') == 5 or any(k.startswith('glass_') for k in row):
            rows[key] = glass(row, objects[key], anchors)
            provenance[key] = ('rgb_anchors' if 'absorption_450_550_650_per_m' in rows[key]
                               else 'native_scalar')
    require(any(r.get('model') == 'smooth_glass' for r in rows.values()), 'no smooth glass bindings')
    require(path.setdefault('caustics', {'passes':0}).get('passes') == 0,
            'glass projection requires explicit zero caustic passes')
    path['materials'] = list(rows.values())
    path.setdefault('samples', 32)
    path.setdefault('max_depth', 10)
    path.setdefault('seed', 19)
    return settings, provenance


def check_draws(scene, observation):
    """Recompute the SR13 draw identities consumed by this pose, including field resources."""
    extensions = scene.get('extensions', {})
    index = extensions.get('shared_objects')
    bindings = observation.get('objects', {})
    if index is None:
        require(not any('material' in b or 'evaluated' in b for b in bindings.values()),
                'missing shared draw index')
        return
    objects = unique(scene['objects'])
    draws, assets = index['draws'], index['assets']
    require(draws.keys() == bindings.keys() and draws.keys() <= objects.keys(),
            'wrong observed draw set')
    materials = scene.get('materials', [])
    slots = {row['material_id']: row for row in materials}
    require(len(slots) == len(materials), 'duplicate scene material ID')
    author = extensions.get('ray_tracing', {}).get('authoring', {})
    rows = unique(author.get('object_materials', []))
    catalog = extensions.get('line_drawing', {}).get('layout_snapshot', {}).get('objectFramework')
    for key, draw in draws.items():
        obj, binding = objects[key], bindings[key]
        ext = obj.get('extensions', {})
        ref = obj['geometry_ref']
        require(all(binding.get(k) == draw[k] for k in ('placement','part','definition','revision','geometry_id'))
                and binding['geometry_id'] == ref['id'] and binding['transform'] == obj['transform']
                and binding['flags'] == obj.get('flags'), f'{key}: stale geometry or placement binding')
        material = slots[obj['material_ref']['id']] if 'material_ref' in obj else None
        payload = [material, rows.get(key), ext.get('ray_tracing')]
        require(binding.get('material') == identity(payload),
                f'{key}: stale geometry/material binding')
        if catalog is not None:
            definition = catalog['definitions'][draw['definition']]
            member = catalog['placements'][draw['placement']]['members'][draw['part']]
            require(member == key and definition['parts'][draw['part']]['source_sha256'] == binding['support'],
                    f'{key}: wrong source member')
        if obj['object_type'] == 'mesh_asset_instance':
            line = ext['line_drawing']
            path = line['runtime_mesh_path']
            field = line.get('surface_field_source')
            require(line.get('mesh_asset_id', ref['id']) == ref['id'] and
                    (field is None or field['baked_id'] == ref['id']), f'{key}: wrong field mesh')
            support = assets[field['path'] if field else path]
            require(support == binding['support'], f'{key}: wrong source mesh')
        else:
            require(obj['object_type'] == 'curve_asset_instance', f'{key}: unsupported draw')
            path = ref['runtime_path']
            # A deformed curve has a distinct rest support in the retained catalog.
            if catalog is None:
                require(binding['support'] == ref['sha256'], f'{key}: wrong curve support')
        require(assets[path] == binding['evaluated'] == ref.get('sha256', assets[path]),
                f'{key}: wrong evaluated geometry')
        for channel in ext.get('ray_tracing', {}).get('surface_sampling', {}).get('channels', {}).values():
            require(assets.get(channel['path']) == channel['sha256'], f'{key}: stale field index')


def pose_dependencies(scene, sealed, observation=None):
    if observation is not None:
        check_draws(scene, observation)
    assets = scene.get('extensions', {}).get('shared_objects', {}).get('assets', {}) if observation is not None else {}
    for obj in scene['objects']:
        kind = obj.get('object_type')
        if kind == 'mesh_asset_instance':
            drawing = obj['extensions']['line_drawing']
            sealed(drawing['runtime_mesh_path'], assets.get(drawing['runtime_mesh_path']))
            if 'surface_field_source' in drawing:
                source = drawing['surface_field_source']['path']
                sealed(source, assets.get(source))
        elif kind == 'curve_asset_instance':
            ref = obj['geometry_ref']
            sealed(ref['runtime_path'], ref['sha256'])
            if observation is not None:
                binding = observation['objects'][obj['object_id']]
                require(binding['evaluated'] == ref['sha256'] and binding['geometry_id'] == ref['id'],
                        f"wrong evaluated curve {obj['object_id']}")
        else:
            # Same non-rendering layout helpers as the native mesh and curve loaders.
            require(kind in {'plane_primitive','point_set','curve_path','edge_set'},
                    f"unsupported pinned primitive {obj.get('object_id')}")
        sampling = obj.get('extensions', {}).get('ray_tracing', {}).get('surface_sampling', {})
        for channel in sampling.get('channels', {}).values():
            sealed(channel['path'], channel['sha256'])
    extensions = scene.get('extensions', {})
    for draw in extensions.get('shared_objects', {}).get('draws', {}).values():
        sample = draw.get('sample', {})
        if 'payload_path' in sample:
            sealed(sample['payload_path'], sample['payload_sha256'])
    author = extensions.get('ray_tracing', {}).get('authoring', {})
    require('sequence' not in author and 'camera_rig' not in author, 'expected a static pinned pose')

class Observations:
    """Check the independent pin and all declared file digests without importing a workspace."""
    def __init__(self, root, pin, digest, macro_parent=None):
        self.root = root
        self.pin = pin
        self.digest = digest
        data = (root/'frames.json').read_bytes()
        require(hashlib.sha256(data).hexdigest() == pin, 'wrong frame report pin')
        self.report = read_strict(data)
        self.material_shots = material_shots(self.report)
        self.parent = None
        self.macro = None
        has_macro = 'macro' in (self.report.get('origin') or {})
        require(has_macro == (macro_parent is not None), 'macro inputs require --macro-parent DIRECTORY PIN exclusively')
        if has_macro:
            directory, parent_pin = macro_parent
            self.parent = Observations(Path(directory).resolve(strict=True), parent_pin, digest)
        self.verify()
        shots = composition_shots(self,read_strict)
        self.composition, self.composition_shots = shots or (composition(self, read_strict), None)
        self.graph_history = None if self.composition else graph_history(self, read_strict)
        if has_macro:
            self.macro = validate_macro(self, self.parent, read_strict)

    def dimensions(self, size, out):
        if self.composition_shots:
            sealed = self.composition_shots['resolution']
            require(size is None or size==sealed, 'use sealed composition shot dimensions')
            return sealed
        if not self.macro:
            return size or [320, 180]
        require(not out.is_relative_to(self.parent.root), 'choose output outside macro parent')
        require(size is None or size == self.macro['resolution'], 'use sealed macro dimensions')
        return self.macro['resolution']

    def path(self, name):
        path = (self.root/name).resolve(strict=True)
        require(path.is_relative_to(self.root) and name in self.report['files'],
                f'unsealed frame dependency {name}')
        return path

    def verify(self):
        if self.parent:
            self.parent.verify()
        require(self.digest(self.root/'frames.json') == self.pin, 'changed frame report')
        for name, sha in self.report['files'].items():
            require(self.digest(self.path(name)) == sha, f'stale frame input {name}')

    def dependencies(self, path, scene, observation):
        def sealed(asset, expected=None):
            resolved = (path.parent/asset).resolve(strict=True)
            name = resolved.relative_to(self.root).as_posix()
            require(name in self.report['files'], f'unsealed frame dependency {name}')
            actual = self.digest(resolved)
            require(actual == self.report['files'][name] and (expected is None or actual == expected),
                    f'stale pose asset {name}')

        pose_dependencies(scene, sealed, observation)

    def frame(self, index, rgb=False):
        return self.frame_data(index,rgb)[:3]

    def frame_data(self, index, rgb=False):
        """Use one fresh byte snapshot per request and scene for hashing and decoding."""
        row = self.report['frames'][index]
        observation = self.report['observations'][row['observation']]
        request = self.path(row['request']).read_bytes()
        require(row['index'] == index and hashlib.sha256(request).hexdigest() == row['request_sha256'],
                f'wrong request binding at {index}')
        template = read_strict(request.decode())
        require(template['render'].get('start_frame', 0) == 0 and template['render'].get('frame_count', 1) == 1
                and not template.get('volume', {}).get('enabled') and not template.get('spectral'),
                'only static flat observations without attached volumes or request optics are supported')
        require(set(template['scene']) == {'runtime_scene_path'}, 'unsupported pinned scene overrides')
        path = self.path(template['scene']['runtime_scene_path'])
        data = path.read_bytes()
        require(hashlib.sha256(data).hexdigest() == observation['runtime'], f'wrong pose binding at {index}')
        camera = {k:v for k,v in template['inspection'].items() if k.startswith('camera_')}
        require(set(camera) == {'camera_position','camera_zoom','camera_look_at'}, 'incomplete camera')
        canonical = json.dumps(camera, sort_keys=True, separators=(',', ':'), allow_nan=False)
        require(hashlib.sha256(canonical.encode()).hexdigest() == row['camera'],
                f'wrong camera binding at {index}')
        scene = read_strict(data.decode())
        del data
        self.dependencies(path, scene, observation)
        record = plan = ages = None
        files = self.report['files']
        if 'ages.json' in files or 'age_responses' in (self.report.get('origin') or {}):
            require({'ages.json','parent.json','plan.json','exposure.json'} <= files.keys(),
                    'missing age projection inputs')
        if 'exposure.json' in self.report['files']:
            def sealed_doc(name):
                data = self.path(name).read_bytes()
                require(hashlib.sha256(data).hexdigest() == self.report['files'][name], f'changed {name}')
                return read_strict(data)
            record = sealed_doc('exposure.json')
            if 'plan.json' in self.report['files']:
                plan = sealed_doc('plan.json')
                if 'ages.json' in files:
                    ages = age_projection(self.report, plan, record, sealed_doc, plan['observations_ms'][index])
                scheduled_origin(self.report, record, plan, index, observation, ages)
            else:
                require(self.report['recording'] == self.report['files']['exposure.json'], 'wrong exposure recording')
                exposure_origin(self.report, record)
        edit = verify_edit(scene, observation, index, row, self.graph_history, template) if self.graph_history else None
        if self.composition:
            edit, placement = self.composition[index]
        history = check_history(scene, observation, record, plan, edit)
        if edit:
            history['named_control' if edit['profile']=='named_history/v1' else 'named_tracks'] = edit
        origin = dict(index=index, seconds=observation['seconds'], camera=row['camera'],
                      request=row['request_sha256'], runtime=observation['runtime'],
                      replaced_inspection=sorted(set(template['inspection'])-set(camera)))
        if self.composition:
            origin['composition'] = placement
        if self.macro:
            origin['macro'] = self.macro
        if history:
            if ages:
                response = ages['response']
                history['age_sample'] = dict(placement=ages['placement'], age=ages['selected'],
                                             response_sha256=response['response'] if response else None)
            origin['surface_history'] = history
        if 'presentation' in self.report:
            timeline = self.report['presentation']
            shot = timeline['frames'][index]
            if self.material_shots:
                origin.update(material_shots=self.material_shots, camera_source=timeline['cameras'][shot['camera_id']])
            if self.composition_shots:
                origin.update(composition_shots=self.composition_shots, camera_source=timeline['cameras'][shot['camera_id']])
            rate = Fraction(*timeline['rate'])
            require(rate > 0 and len(timeline['frames']) == len(self.report['frames'])
                    and shot['frame'] == timeline['frames'][0]['frame'] + index
                    and Fraction(*shot['pts_s']) == shot['frame']/rate
                    and shot['simulation_s'] == observation['seconds'], f'wrong presentation at {index}')
            origin.update(presentation=shot, rate=timeline['rate'], state=observation['state'],
                          revisions={key: obj['revision'] for key,obj in observation['objects'].items()})
        if rgb:
            film = template['render']
            mode = film['integrator_3d']
            require(mode in PINNED_RGB, f'unsupported source mode {mode} at {index}, expected direct_light or disney_v2')
            require(template.get('schema_version') == 'ray_tracing_agent_render_request_v1'
                    and set(template) <= {'schema_version','run_id','scene','render','output','inspection',
                                          'resources','volume','progress'}
                    and set(film) <= {'integrator_3d','width','height','normalized_t','temporal_frames',
                                      'start_frame','frame_count','denoise_enabled'}, 'unsupported pinned RGB request')
            require(film.get('normalized_t', 0) == 0 and film.get('temporal_frames', 1) == 1
                    and film.get('denoise_enabled', False) is False, 'expected one sharp RGB pose')
            require(set(origin['replaced_inspection']) <= {
                'ambient_strength','background_brightness','environment_light_mode','environment_preset',
                'light_intensity','light_radius','secondary_diffuse_samples_3d','transmission_samples_3d',
                'top_fill_strength','forward_decay','trace_route'}, 'unsupported pinned RGB inspection')
            origin.update(replaced_inspection=[], source_integrator=film['integrator_3d'],
                          resources=template.get('resources'))
            return path, template['inspection'], origin, scene, template
        return path, camera, origin, scene, template


PINNED_RGB = {'direct_light', 'disney_v2'}


def check_rgb(summary, mode, inspection, rendering, resources):
    if resources is not None:
        require(summary['resources']['has_budget'] and all(summary['resources'].get(k) == v
                for k, v in resources.items()), 'unconfirmed RGB resource budget')
    require(summary['route_native_3d'] and summary['prepared_frame'] and summary['evaluated_scene_bound']
            and summary['integrator_3d'] == mode and summary['inspection']['preset'] == 'none'
            and summary['rendered_frames'] is rendering and summary['frames_rendered'] == int(rendering),
            f'unconfirmed pinned RGB route {mode}')
    for key, value in inspection.items():
        if not key.startswith('camera_'):
            require(summary['inspection'].get('has_'+key+'_override')
                    and summary['inspection'][key] == value, f"unconfirmed RGB control {key}: requested {value!r}, "
                    f"native {summary['inspection'].get(key)!r}")
    if 'trace_route' in inspection:
        accel = summary['prepared_acceleration']
        require(accel['active_trace_route'] == accel['requested_trace_route'] == inspection['trace_route']
                and not accel['route_flattened_fallback_calls'] and not accel['route_acceleration_failure_calls']
                and not accel['route_parity_mismatches'], 'unconfirmed pinned trace route')
    film = summary['render']
    require(summary['evaluated_scene_first_frame'] == summary['evaluated_scene_last_frame'] == 0
            and film['start_frame'] == 0 and film['frame_count'] == 1
            and film['temporal_frames'] == 1 and not film['denoise_enabled'] and film['normalized_t'] == 0,
            'expected one sharp RGB pose')


def check_camera(summary, camera, macro=None, composition_shots=None):
    value = summary['evaluated_camera']
    if composition_shots is not None:
        require(value['fov_y']==55, 'shot projection requires native 55 degree base FOV')
    if macro is not None:
        require(value['fov_y'] == 55, 'macro projection requires native 55 degree base FOV')
    require('zoom' in value, 'rebuild the native CLI for evaluated camera zoom readback')
    eye = [camera['camera_position'][k] for k in 'xyz']
    x, y, z = [camera['camera_look_at'][k]-v for k,v in zip('xyz',eye)]
    require(value['valid'] and value['position'] == eye and value['zoom'] == camera['camera_zoom']
            and abs(math.remainder(value['yaw']-math.atan2(x,-y), math.tau)) < 1e-8
            and abs(value['pitch']-math.atan2(z,math.hypot(x,y))) < 1e-8,
            'evaluated camera differs from pinned observation')
