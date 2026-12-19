#!/usr/bin/env python3
"""Check actionable graph failures through the public CLI and scene preflight."""
import argparse
import copy
import json
import os
from pathlib import Path
import platform
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
from surface_material_m6 import default_graph
from smooth_mesh_reflection.prepare_reflection_matrix import build_request


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output-root', type=Path, required=True)
    parser.add_argument("--renderer", type=Path)
    args = parser.parse_args()
    out = args.output_root.resolve()
    out.mkdir(parents=True, exist_ok=False)
    renderer = ROOT / f'build/toolchains/clang/{platform.machine()}/tools/cli/ray_tracing_render_headless'
    if args.renderer:
        renderer = args.renderer.resolve()
    env = dict(os.environ, RAY_TRACING_PROGRAM_ROOT=str(ROOT))
    results = {}

    def run(name, command, expected=None, object_id='-'):
        result = subprocess.run([str(x) for x in command], capture_output=True, text=True,
                                env=env, timeout=60)
        text = result.stdout + result.stderr
        (out / f'{name}.log').write_text(text)
        if expected is None:
            assert result.returncode == 0, (name, text)
        else:
            code, node, prop = expected
            assert result.returncode != 0, (name, text)
            for field in (f'code={code}', f'object={object_id}', f'node={node}', f'property={prop}'):
                assert field in text, (name, field, text)
            assert 'invalid or unsupported capability, node, edge' not in text
        results[name] = {'returncode': result.returncode, 'expected': expected}

    def graph_case(name, modify, expected, source='noise3d'):
        graph = default_graph(source)
        modify(graph)
        path = out / f'{name}.json'
        path.write_text(json.dumps(graph))
        run(name, [renderer, '--validate-surface-graph', path], expected)

    def opaque(graph):
        graph.update(version=2, required_capability="optic.opaque_finish_mix_v1")
        source = graph["outputs"]["roughness"]
        graph["nodes"].append(dict(id="mix_r",kind="roughness_mix",inputs=[source]*3))
        graph["outputs"]["roughness"]="mix_r"

    def shaped(graph):
        graph.update(version=3, required_capability="optic.surface_mask_ramp_v1")
        graph["nodes"].append(dict(id="shaped",kind="mask_shape",coverage=.5,softness=.3,inputs=["pattern"]))
        graph["nodes"].append(dict(id="ramp",kind="color_ramp",start=.2,end=.8,inputs=["dark","light","shaped"]))
        graph["outputs"]["base_color"]="ramp"

    graph_case('bad_member',lambda g:g.update(node_groups=[
        dict(name='Dirt',members=['pattern'],controls={'unknown':'Load'})]),
        ('invalid_group','-','node_groups'))
    graph_case('shared_member',lambda g:g.update(node_groups=[
        dict(name=k,members=['pattern'],controls={}) for k in ('A','B')]),
        ('invalid_group','-','node_groups'))
    graph_case('slot_type',lambda g:g['outputs'].update(layer_detail_normal='pattern'),
        ('output_type','pattern','outputs.layer_detail_normal'))
    graph_case('slot_step',lambda g:g['outputs'].update(top_step_m='pattern'),
        ('output_type','pattern','outputs.top_step_m'))
    graph_case('bad_radius', lambda g: g['nodes'].append(
        dict(id='bad',kind='surface_cavity',radius_m=0)),
        ('parameter_range','bad','radius_m'))
    graph_case('bad_lobe', lambda g: g['outputs'].update(top_dielectric_f0='pattern'),
               ('output_type','pattern','outputs.top_dielectric_f0'))
    graph_case('conflicting_finish', lambda g: g['outputs'].update(
        top_reflection=g['outputs']['roughness'],top_dielectric_f0=g['outputs']['roughness']),
        ('conflicting_finish','-','outputs.top_dielectric_f0'))
    graph_case('layer_type', lambda g: g['outputs'].update(layer_coverage='dark'),
               ('output_type','dark','outputs.layer_coverage'))
    graph_case('top_type', lambda g: g['outputs'].update(top_color='pattern'),
               ('output_type','pattern','outputs.top_color'))
    graph_case('finish_constant', lambda g: g['outputs'].update(top_reflection='pattern'),
               ('output_type','pattern','outputs.top_reflection'))
    graph_case('bad_elevation', lambda g: g['nodes'].append(
        dict(id='alt',kind='surface_elevation',low_m=2,high_m=2)),
        ('parameter_range','alt','high_m'))
    graph_case('detail_height_type', lambda g: g['outputs'].update(height='dark'),
               ('output_type','dark','outputs.height'))
    graph_case('detail_normal_type', lambda g: g['outputs'].update(detail_normal='pattern'),
               ('output_type','pattern','outputs.detail_normal'))
    graph_case('detail_missing_mask', lambda g: g['outputs'].update(detail_coverage='missing'),
               ('missing_reference','-','outputs.detail_coverage'))
    graph_case('detail_step_field', lambda g: g['outputs'].update(step_m='pattern'),
               ('output_type','pattern','outputs.step_m'))
    def zero_step(g):
        g['nodes'].append(dict(id='bad_step',kind='scalar',value=0))
        g['outputs']['step_m']='bad_step'
    graph_case('detail_step_zero', zero_step, ('parameter_range','bad_step','outputs.step_m'))

    for source in ("dark", "pattern", "missing"):
        graph_case("invalid_coating_" + source,
                   lambda graph: graph["outputs"].update(dielectric_f0=source),
                   ("invalid_dielectric_f0", "-", "outputs.dielectric_f0"))
    graph_case("shaped_valid",shaped,None)
    def reversed_ramp(graph):
        shaped(graph)
        graph["nodes"][-1]["end"]=.2
    graph_case("invalid_ramp_range",reversed_ramp,("parameter_range","ramp","end"))
    def invalid_width(graph):
        shaped(graph)
        graph["nodes"][-2]["softness"]=-.01
    graph_case("invalid_edge_width",invalid_width,("parameter_range","shaped","softness"))
    def legacy_mask(graph):
        shaped(graph)
        graph.update(version=2,required_capability="optic.opaque_finish_mix_v1")
    graph_case("legacy_mask",legacy_mask,("unsupported_node","shaped","kind"))
    graph_case("opaque_valid", opaque, None)
    def image_in_opaque(graph):
        opaque(graph)
        graph["nodes"].append(dict(id="image",kind="image_color",resource="base_color"))
    graph_case("opaque_image", image_in_opaque, ("unsupported_node","image","kind"))
    def mix_in_legacy(graph):
        opaque(graph)
        graph.update(version=1,required_capability="optic.surface_graph_v1")
    graph_case("legacy_rough_mix", mix_in_legacy, ("unsupported_node","mix_r","kind"))
    graph_case('valid', lambda g: None, None)
    graph_case('reordered', lambda g: g['nodes'].reverse(), None)
    graph_case('capability', lambda g: g.update(required_capability='future'),
               ('unsupported_capability', '-', 'required_capability'))
    graph_case('version', lambda g: g.update(version=2), ('unsupported_version', '-', 'version'))
    graph_case('encoding', lambda g: g.update(color_space='srgb'), ('unsupported_encoding', '-', 'color_space'))
    graph_case('required_feature', lambda g: g.update(required_features=['future']),
               ('unsupported_feature', '-', 'required_features'))
    graph_case('null_required_feature', lambda g: g.update(required_features=None),
               ('unsupported_feature', '-', 'required_features'))
    graph_case('node_required_feature', lambda g: g['nodes'][1].update(required_features=None),
               ('unsupported_feature', 'pattern', 'required_features'))
    graph_case('node_id', lambda g: g['nodes'][1].pop('id'), ('invalid_node_id', '-', 'nodes[1].id'))
    graph_case('duplicate_id', lambda g: g['nodes'][1].update(id='position'),
               ('duplicate_node_id', 'position', 'id'))
    graph_case('kind', lambda g: g['nodes'][1].update(kind='future'), ('unsupported_node', 'pattern', 'kind'))
    graph_case('input_count', lambda g: g['nodes'][5].update(inputs=['dark']),
               ('input_count', 'finish', 'inputs'))
    graph_case('reference', lambda g: g['nodes'][5]['inputs'].__setitem__(0, 'absent'),
               ('missing_reference', 'finish', 'inputs[0]'))
    graph_case('input_type', lambda g: g['nodes'][5]['inputs'].__setitem__(0, 'rough'),
               ('input_type', 'finish', 'inputs[0]'))
    graph_case('cycle', lambda g: g['nodes'][5]['inputs'].__setitem__(0, 'finish'),
               ('cycle', 'finish', 'inputs[0]'))
    graph_case('scale', lambda g: g['nodes'][0].update(scale_m=0),
               ('parameter_range', 'position', 'scale_m'))
    graph_case('space', lambda g: g['nodes'][0].update(space='uv'),
               ('unsupported_space', 'position', 'space'))
    graph_case('offset', lambda g: g['nodes'][0].update(offset=[0, 1e7, 0]),
               ('parameter_range', 'position', 'offset[1]'))
    graph_case('seed', lambda g: g['nodes'][1].update(seed=.5), ('parameter_range', 'pattern', 'seed'))
    graph_case('sharpness', lambda g: g['nodes'][1].update(sharpness=0),
               ('parameter_range', 'pattern', 'sharpness'), 'triplanar_checker')
    graph_case('color', lambda g: g['nodes'][2].update(value=[0, -1, 0]),
               ('parameter_range', 'dark', 'value[1]'))
    graph_case('output_type', lambda g: g['outputs'].update(base_color='rough'),
               ('output_type', 'rough', 'outputs.base_color'))
    graph_case('output_missing', lambda g: g['outputs'].update(base_color='absent'),
               ('missing_reference', '-', 'outputs.base_color'))
    graph_case('output_unknown', lambda g: g['outputs'].update(displacement='rough'),
               ('unsupported_output', '-', 'outputs.displacement'))
    graph_case('too_many', lambda g: g['nodes'].extend(copy.deepcopy(g['nodes']) * 64),
               ('node_limit', '-', 'nodes'))

    scene = json.loads((ROOT / 'tests/fixtures/disney_v2_visual_matrix/mirror_surface_unification/scene_prism_runtime.json').read_text())
    scene['objects'] = [scene['objects'][0]]
    obj = scene['objects'][0]
    obj['object_id'] = 'diagnostic-surface'
    obj.setdefault('extensions', {}).setdefault('ray_tracing', {}).pop('surface_mapping', None)
    rows = [{'object_id': obj['object_id'], 'material_id': 0, 'surface_graph': default_graph()}]
    scene['extensions']['ray_tracing']['authoring']['object_materials'] = rows

    def scene_case(name, modify, expected):
        candidate = copy.deepcopy(scene)
        modify(candidate)
        path = out / f'{name}-scene.json'
        path.write_text(json.dumps(candidate))
        req = build_request(out / name, 'direct', 'flattened')
        req['scene']['runtime_scene_path'] = str(path)
        request = out / f'{name}-request.json'
        request.write_text(json.dumps(req))
        run(name, [renderer, '--request', request, '--preflight'], expected, obj['object_id'])

    def row(s):
        return s['extensions']['ray_tracing']['authoring']['object_materials'][0]

    scene_case('scene_valid', lambda s: None, None)
    scene_case('scene_node_identity', lambda s: row(s)['surface_graph']['nodes'][0].update(scale_m=0),
               ('parameter_range', 'position', 'scale_m'))
    scene_case('scene_mixed_source', lambda s: row(s).update(material_texture_stack={'layers': []}),
               ('mixed_source', '-', 'material_texture_stack'))
    scene_case('scene_transform', lambda s: s['objects'][0]['transform'].update(scale={'x': 0, 'y': 1, 'z': 1}),
               ('transform_range', '-', 'transform.scale.x'))
    (out / 'acceptance.json').write_text(json.dumps(results, indent=2) + '\n')
    print(f'{len(results)} graph diagnostic cases passed')


if __name__ == '__main__':
    main()
