"""Opt-in projection of flat glass authoring and pinned, static scene observations."""
import hashlib
import json
import math


def read_strict(text):
    def fields(pairs):
        result = {}
        for name, value in pairs:
            require(name not in result, f'duplicate JSON field {name}')
            result[name] = value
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


class Observations:
    """Check the independent pin and all declared file digests without importing a workspace."""
    def __init__(self, root, pin, digest):
        self.root = root
        self.pin = pin
        self.digest = digest
        data = (root/'frames.json').read_bytes()
        require(hashlib.sha256(data).hexdigest() == pin, 'wrong frame report pin')
        self.report = read_strict(data)
        self.verify()

    def path(self, name):
        path = (self.root/name).resolve(strict=True)
        require(path.is_relative_to(self.root) and name in self.report['files'],
                f'unsealed frame dependency {name}')
        return path

    def verify(self):
        require(self.digest(self.root/'frames.json') == self.pin, 'changed frame report')
        for name, sha in self.report['files'].items():
            require(self.digest(self.path(name)) == sha, f'stale frame input {name}')

    def frame(self, index):
        row = self.report['frames'][index]
        observation = self.report['observations'][row['observation']]
        request = self.path(row['request'])
        require(row['index'] == index and self.digest(request) == row['request_sha256'],
                f'wrong request binding at {index}')
        template = read_strict(request.read_text())
        require(template['render'].get('start_frame', 0) == 0 and template['render'].get('frame_count', 1) == 1
                and not template.get('volume', {}).get('enabled') and not template.get('spectral'),
                'only static flat observations without attached volumes or request optics are supported')
        require(set(template['scene']) == {'runtime_scene_path'}, 'unsupported pinned scene overrides')
        path = self.path(template['scene']['runtime_scene_path'])
        require(self.digest(path) == observation['runtime'], f'wrong pose binding at {index}')
        camera = {k:v for k,v in template['inspection'].items() if k.startswith('camera_')}
        require(set(camera) == {'camera_position','camera_zoom','camera_look_at'}, 'incomplete camera')
        canonical = json.dumps(camera, sort_keys=True, separators=(',', ':'), allow_nan=False)
        require(hashlib.sha256(canonical.encode()).hexdigest() == row['camera'],
                f'wrong camera binding at {index}')
        for obj in read_strict(path.read_text())['objects']:
            require(obj.get('object_type') in {'mesh_asset_instance','plane_primitive'},
                    f"unsupported pinned primitive {obj.get('object_id')}")
            if obj.get('object_type') == 'mesh_asset_instance':
                asset = obj['extensions']['line_drawing']['runtime_mesh_path']
                name = (path.parent/asset).resolve().relative_to(self.root).as_posix()
                require(self.digest(self.path(name)) == self.report['files'][name], f'stale mesh {name}')
        return path, camera, dict(index=index, seconds=observation['seconds'], camera=row['camera'],
                                  request=row['request_sha256'], runtime=observation['runtime'],
                                  replaced_inspection=sorted(set(template['inspection'])-set(camera)))


def check_camera(summary, camera):
    value = summary['evaluated_camera']
    eye = [camera['camera_position'][k] for k in 'xyz']
    x, y, z = [camera['camera_look_at'][k]-v for k,v in zip('xyz',eye)]
    require(value['valid'] and value['position'] == eye and value['zoom'] == camera['camera_zoom']
            and abs(math.remainder(value['yaw']-math.atan2(x,-y), math.tau)) < 1e-8
            and abs(value['pitch']-math.atan2(z,math.hypot(x,y))) < 1e-8,
            'evaluated camera differs from pinned observation')
