"""Render a planar graph and check the actual V3 primary light sample."""
import argparse
import copy
import json
import math
from pathlib import Path
import tempfile

from test_material_integrator_matrix import MODES, prepare, render, v


def events(data):
    if isinstance(data, dict):
        if 'shading_dot_light' in data:
            yield data
        else:
            for child in data.values():
                yield from events(child)
    elif isinstance(data, list):
        for child in data:
            yield from events(child)


def check(root, cli):
    prepare(root, False)
    scene = json.loads((root / 'scene.json').read_text())
    scene['objects'] = scene['objects'][:1]
    scene['lights'] = []
    ray = scene['extensions']['ray_tracing']
    rows = ray['authoring']['object_materials']
    del rows[1:]
    path = dict(samples=8, max_depth=1, seed=617,
                light=dict(type='sky_cap', axis=[0, 0, 1], half_angle_deg=22,
                           spectrum=dict(continuum=[[380, .14], [780, .14]])),
                path_trace=dict(x=32, y=24, sample=0))
    ray['spectral_transport_v1'] = dict(quality_profile='surface_path_v1', exposure=1,
                                        surface_path_v1=path)
    graph = rows[0]['surface_graph']
    next(node for node in graph['nodes'] if node['id'] == 'coat')['value'] = .04
    graph['nodes'].extend([
        dict(id='pos', kind='coordinate', space='object_rest', scale_m=.12, offset=[0]*3),
        dict(id='grain', kind='noise3d', seed=37, inputs=['pos']),
        dict(id='flat', kind='color', value=[.5,.5,1]),
        dict(id='tilt', kind='color', value=[.75,.5,1]),
        *[dict(id=k, kind='scalar', value=x) for k, x in
          [('zero',0), ('half',.5), ('depth',.1), ('step',.01), ('limit',.2)]]])
    mode = 'disney_v3_spectral'

    def run(name, component='total', **outputs):
        doc = copy.deepcopy(scene)
        rt = doc['extensions']['ray_tracing']
        rt['authoring']['object_materials'][0]['surface_graph']['outputs'].update(outputs)
        rt['spectral_transport_v1']['surface_path_v1']['output_component'] = component
        pixels = render(root, cli, doc, mode, name, saved_profile=True)
        event = next(events(json.loads((root / name / mode / 'summary.json').read_text())))
        return pixels, event

    baseline, plain = run('off')
    controls = dict(height='grain', height_m='depth', step_m='step', max_slope='limit')
    for name, patch in [('constant',dict(height='half',detail_coverage='grain')),
                        ('disabled',dict(detail_strength='zero')),
                        ('masked',dict(detail_coverage='zero')),
                        ('no_depth',dict(height_m='zero'))]:
        pixels, hit = run(name, **{**controls, **patch})
        assert pixels == baseline and not hit['detail_active'], name
    assert run('neutral',detail_normal='flat')[0] == baseline
    changed, hit = run('height', **controls)
    assert changed != baseline and hit['detail_active']
    assert hit['smooth_normal'] == plain['smooth_normal']
    assert hit['geometric_normal'] == plain['geometric_normal']
    assert hit['base_color'] == plain['base_color'] and hit['roughness'] == plain['roughness']
    assert math.hypot(hit['slope_u'],hit['slope_v']) <= .2
    _, tilt = run('tilt',detail_normal='tilt',max_slope='limit',detail_coverage='half')
    expected = -.25 / math.hypot(1, .25/.2)
    assert math.isclose(tilt['slope_u'], expected, abs_tol=1e-7) and tilt['slope_v'] == 0
    assert tilt['slope_limited'] and tilt['detail_coverage'] == .5
    assert math.isclose(tilt['smooth_dot_shading'], 1/math.hypot(1,expected), abs_tol=1e-7)
    for view in ['base_color','roughness','detail_coverage','detail_height_mm','detail_slope',
                 'geometric_normal','smooth_normal','shading_normal','normal_deviation',
                 'direct_diffuse','direct_specular']:
        run(view, view, **controls)
    graph['nodes'].extend([
        dict(id='up', kind='surface_up'),
        dict(id='level', kind='surface_elevation', low_m=-1, high_m=1),
        dict(id='full', kind='scalar', value=1)])
    layers = dict(layer_coverage='half', layer_color='flat', layer_roughness='half',
                  top_coverage='half', top_color='tilt', top_roughness='depth')
    _, stacked = run('layers', **controls, **layers)
    assert stacked['detail_coverage'] == .75
    for a, lo, hi, result in zip(plain['base_color'], [.5,.5,1], [.75,.5,1], stacked['base_color']):
        assert math.isclose(.25*a + .25*lo + .5*hi, result, abs_tol=1e-6)
    assert math.isclose(stacked['roughness']**2,
                        .25*plain['roughness']**2 + .25*.25 + .5*.01, abs_tol=1e-6)
    # The substrate has F0=.04. Half coverage at F0=.01 contributes
    # one fifth of reflected energy to the effective GGX width.
    _, faint = run('faint', layer_coverage='half', layer_roughness='half', layer_reflection='step')
    assert math.isclose(faint['roughness']**2, .8*plain['roughness']**2+.2*.25, abs_tol=1e-6)
    _, full = run('full_cover', **{**layers, 'top_coverage':'full'})
    assert full['base_color'] == [.75,.5,1]
    _, override = run('override', detail_coverage='zero', **controls, **layers)
    assert not override['detail_active'] and override['base_color'] == stacked['base_color']
    for field, expected in [('up', plain['smooth_normal'][2]), ('level', (plain['position_m'][2]+1)/2)]:
        _, hit = run('field_'+field, 'layer_coverage', layer_coverage=field, **controls)
        assert math.isclose(hit['detail_coverage'], min(1,max(0,expected)), abs_tol=1e-6)
    # Same sampled direction and wavelength. The direct response and MIS
    # density must both equal the visible-area sum of three pure finishes.
    finishes = dict(layers, layer_dielectric_f0='step', top_dielectric_f0='depth')
    mixed = run('joint', **finishes)[1]
    lower = run('lower', **dict(finishes,layer_coverage='full',top_coverage='zero'))[1]
    upper = run('upper', **dict(finishes,top_coverage='full'))[1]
    for key in ('bsdf_f_cos_or_phase', 'continuation_pdf'):
        expected = .25*plain[key] + .25*lower[key] + .5*upper[key]
        assert expected > 0 and math.isclose(mixed[key], expected, rel_tol=1e-7), (key, mixed[key], expected)
        print(key, mixed[key], 'expected', expected)
    # Independent normals must use their own cosine and GGX density. With
    # opposing tilts their average normal alone cannot reconstruct lighting.
    graph['nodes'].append(dict(id='opposite',kind='color',value=[.25,.5,1]))
    separate = dict(finishes, base_detail_normal='tilt', layer_detail_normal='opposite',
                    top_detail_normal='flat', layer_max_slope='limit')
    joint = run('split_normals', **separate)[1]
    singles = [run('split_'+str(i), **dict(separate,layer_coverage=a,top_coverage=b))[1]
               for i,(a,b) in enumerate([('zero','zero'), ('full','zero'), ('full','full')])]
    for key in ('bsdf_f_cos_or_phase','continuation_pdf'):
        expected = sum(x[key]*a for x,a in zip(singles,[.25,.25,.5]))
        assert not math.isclose(expected,mixed[key],rel_tol=1e-4)
        assert math.isclose(expected,joint[key],rel_tol=1e-7), (key,expected,joint[key])
        print('Independent normals', key, joint[key], 'expected', expected)
    assert singles[0]['slope_u'] < 0 < singles[1]['slope_u']
    assert not singles[2]['detail_active']
    common = dict(layers,layer_coverage='full',top_coverage='zero')
    lower_pixels = run('lower_grain',**common,layer_height='grain',layer_height_m='depth')[0]
    assert lower_pixels != run('lower_flat',**common)[0]
    assert lower_pixels == run('hidden_grain',**common,layer_height='grain',layer_height_m='depth',
                               top_detail_normal='tilt',base_detail_normal='opposite')[0]
    assert run('disabled_layer',**common,layer_height='grain',layer_height_m='depth',
               layer_detail_strength='zero')[0] == run('unwired',**common)[0]
    # Exercise continuation, not just direct-light evaluation. A completely
    # hidden finish must not alter the seed stream or the sampled direction.
    path['max_depth'] = 3
    deep = run('continuation', **separate)[0]
    assert deep != run('continuation_shared', **finishes)[0]
    summary = json.loads((root/'continuation'/mode/'summary.json').read_text())
    trace = summary['spectral_transport']['path_trace']['events']
    bounce = next(e for e in trace if e.get('reason')=='elastic_reflection')
    assert bounce['continuation_pdf'] > 0 and math.isfinite(bounce['continuation_weight'])
    assert run('deep_hidden',**common,layer_height='grain',layer_height_m='depth',
               base_detail_normal='opposite',top_detail_normal='tilt')[0] == run(
                   'deep_only',**common,layer_height='grain',layer_height_m='depth')[0]
    path['max_depth'] = 1
    print('V3 depth-three continuation and hidden-layer parity passed')
    for k in ['surface_cavity','surface_convexity','surface_curvature',
              'sky_visibility','surface_proximity']:
        graph['nodes'].append(dict(id=k,kind=k,radius_m=.1 if k.startswith('surface_c') else 1))
        _, probe = run('clear_'+k,layer_coverage=k,**controls)
        assert math.isclose(probe['detail_coverage'],float(k=='sky_visibility'),abs_tol=1e-6)
    # A small overhead blocker misses the slanted primary ray.
    from spectral_room_testbench import plane
    x,y,z = plain['position_m']
    scene['objects'].append(plane('shelter',(x,y,z+.6),(1,0,0),(0,1,0),(0,0,1),.09,.09))
    for k, value in [('sky_visibility',0),('surface_proximity',.4)]:
        _, probe = run('blocked_'+k,layer_coverage=k,**controls)
        assert math.isclose(probe['detail_coverage'],value,abs_tol=1e-5), probe
    scene['objects'].pop()
    # Repeat with one ordinary point light and the standard profiles.
    del ray['spectral_transport_v1']
    scene['lights'] = [dict(light_id='key', kind='point', position=v(-.5,.2,2),
                            color=dict(r=1,g=1,b=1), intensity=4, falloff_distance=2, enabled=True)]
    for integrator in MODES:
        plain = render(root, cli, scene, integrator, 'ordinary')
        active = copy.deepcopy(scene)
        outputs = active['extensions']['ray_tracing']['authoring']['object_materials'][0]['surface_graph']['outputs']
        outputs.update(controls)
        assert render(root, cli, active, integrator, 'raised') != plain, integrator
        outputs['detail_strength'] = 'zero'
        assert render(root, cli, active, integrator, 'disabled_all') == plain, integrator
        outputs.update(layers)
        assert render(root, cli, active, integrator, 'layered') != plain, integrator
        outputs.update(layer_coverage='zero', top_coverage='zero')
        assert render(root, cli, active, integrator, 'bare') == plain, integrator
    print('All seven integrators respond to height and match baseline with zero strength')
    print('V3 procedural relief, flat parity, coverage, tangent tilt, bounds and diagnostic views passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli', type=Path, required=True)
    with tempfile.TemporaryDirectory(prefix='optic-relief-') as scratch:
        check(Path(scratch), parser.parse_args().cli.resolve())
