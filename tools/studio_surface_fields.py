"""Portable named surface fields for pinned studio mesh observations."""
from collections import Counter
from pathlib import Path

from pinned_render_context import confirm_bindings
from pinned_graph_history import check_mesh_assignments, layout
from pinned_surface_history import confirm_scores, identity, score_passes
from scene_workflow_bundle import contained, references, sha
from spectral_scene_inputs import check_draws, read_strict, require


def has_fields(scene):
    return any('surface_field_source' in obj.get('extensions', {}).get('line_drawing', {})
               for obj in scene['objects'])


def field_assets(root, scene):
    """Account for each path by role, including shared and unevaluated supports."""
    check_mesh_assignments(scene)
    index = scene['extensions']['shared_objects']
    require(index['schema'] == 'shared_object_index_v1', 'unsupported field draw index')
    assets = index['assets']
    names = {entry['persistentId']: entry['meshAssetInstance']
             for entry in layout(scene)['objects3d']}
    files, meshes, uses = {}, {}, Counter()

    def pin(name, prefix):
        path = contained(root, name)
        require(name.startswith(prefix) and Path(name).as_posix() == name, 'nonportable field asset')
        uses[name] += 1
        if name not in files:
            require(path.is_file(), 'missing field dependency')
            files[name] = sha(path)
            require(files[name] == assets.get(name), 'field asset digest mismatch')
        return path

    def mesh(name, expected):
        path = pin(name, 'assets/')
        if name not in meshes:
            doc = read_strict(path.read_bytes())
            require(not any(references(doc)), 'nested mesh dependency')
            meshes[name] = doc['asset_id']
        require(meshes[name] == expected, 'wrong field mesh ID')

    for obj in scene['objects']:
        key = obj['object_id']
        obj_ext = obj['extensions']
        line = obj_ext['line_drawing']
        ref = obj['geometry_ref']
        path = line['runtime_mesh_path']
        mesh(path, ref['id'])
        require(ref.get('sha256', files[path]) == files[path]
                and index['draws'][key]['geometry_id'] == ref['id'], 'wrong draw mesh')
        source = line.get('surface_field_source')
        if source is None:
            continue
        require(source['id'] == names[key]['assetId'] and source['path'] == names[key]['runtimePath']
                and source['baked_id'] == ref['id'], 'wrong field support')
        mesh(source['path'], source['id'])
        sampling = obj_ext['ray_tracing']['surface_sampling']
        require(sampling['required_capability'] == 'optic.surface_sampling_v1', 'unsupported field sampling')
        for role, channel in sampling['channels'].items():
            spaces = {'linear', 'srgb'} if role == 'base_color' else {'data'}
            require(role in {'base_color', 'height', 'roughness', 'normal'}
                    and channel['color_space'] in spaces, 'invalid field channel')
            name = channel['path']
            pin(name, 'assets/surface_fields/')
            require(channel['sha256'] == files[name], 'wrong field channel digest')
    require(files == assets and Counter(references(scene)) == uses, 'unaccounted field dependency')
    return files


def check_bindings(scene, row):
    if not has_fields(scene):
        require('field_objects' not in row, 'unexpected field bindings')
        return
    objects = row.get('field_objects')
    history = row['origin'].get('surface_history')
    require(isinstance(objects, dict) and history and identity(objects) == history['state'],
            'missing or stale field observation')
    check_draws(scene, {'objects': objects})
    require(all(k in objects and objects[k]['material'] == digest
                for k, digest in history['draws'].items()), 'cross-wired material history')


def check_native(scene, report):
    confirm_scores(score_passes(scene), report)
    rows = scene['extensions']['ray_tracing']['authoring']['object_materials']
    confirm_bindings({r['object_id']: r['material_id'] for r in rows if 'material_id' in r}, report)
    ids = [entry['object_id'] for entry in report['object_audit']]
    require(len(ids) == len(set(ids)) and set(ids) == scene['extensions']['shared_objects']['draws'].keys(),
            'wrong native field draw set')
