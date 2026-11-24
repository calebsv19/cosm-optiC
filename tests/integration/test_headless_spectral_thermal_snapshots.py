#!/usr/bin/env python3
"""Physical controls for mapped Growth surfaces and resolved thermal embers."""

import argparse
import copy
import json
import math
from pathlib import Path

from test_headless_spectral_native import bench, run, save_profile
from test_headless_spectral_thermal_surface import max_relative_error, probe, xyz_reference

DIGEST = 'f' * 64
RADIUS = .0003


def grid(size, hot_side=-1):
    rows = []
    for y in range(size):
        for x in range(size):
            at = -.5 + x / (size - 1)
            burn = int(at * hot_side > .25)
            rows.append([.4 if burn else 1, burn, .5 if burn else 0, .2 if burn else 0, 1800])
    return dict(object_id='bed', origin_m=[-.5, -.5, 0], cell_size_m=1/(size-1),
                width=size, height=size, nodes=rows, emissivity=.8, source_time_us=400000,
                checkpoint_sha256=DIGEST, temperature_provenance='authored_optical',
                sampling='node_centered_clipped_dual_area')


def ember(center=(.8, -.22, 0), kelvin=1800, radius=RADIUS, lifecycle='airborne'):
    return dict(id='ember-a', center_m=list(center), radius_m=radius, temperature_k=kelvin,
                emissivity=.8, lifecycle=lifecycle, source_time_us=1400000,
                checkpoint_sha256=DIGEST, temperature_provenance='authored_optical')


def profile(objects, **attachments):
    path = dict(samples=8192, max_depth=1, seed=19,
                materials=[bench.material(obj['object_id'], .75) for obj in objects],
                probes=[dict(name='center', x=0, y=0)],
                path_trace=dict(x=0, y=0, sample=0))
    path.update(attachments)
    return dict(quality_profile='surface_path_v1', exposure=.03, surface_path_v1=path)


def camera(at, target, zoom=1000):
    return dict(schema_version='ray_tracing_agent_render_request_v2',
                render=dict(integrator_3d='disney_v3_spectral', width=1, height=1),
                inspection=dict(camera_position=bench.v(*at),
                                camera_look_at=bench.v(*target), camera_zoom=zoom))


def check(root, cli, name, cam, scene, options):
    report, _ = run(root, cli, name, cam, save_profile(scene, options))
    return probe(report), report['spectral_transport']


def qualify(root, cli):
    root.mkdir(parents=True)
    bed = bench.plane('bed', (0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1), 1, 1)
    receiver = bench.plane('receiver', (0, 0, 1), (1, 0, 0), (0, -1, 0), (0, 0, -1), 2, 2)
    objects = [bed, receiver]
    scene = bench.scene_root(objects)
    active = profile(objects, growth_surface_v1=grid(3))
    mirrored = profile(objects, growth_surface_v1=grid(3, 1))
    refined = profile(objects, growth_surface_v1=grid(7))
    spectrum = xyz_reference(1800, .8)
    down = camera((-.35, .04, .43), (-.35, .035, 0))
    hot, readout = check(root, cli, 'grid-camera-hot', down, scene, active)
    dark, _ = check(root, cli, 'grid-camera-cold-node', down, scene, mirrored)
    assert max_relative_error(hot, spectrum) < .002
    assert dark == [0, 0, 0]
    assert readout['sources'][0]['burn_area_m2'] == .25

    up = camera((-.35, .04, .63), (-.35, .035, 1))
    near, _ = check(root, cli, 'grid-cast-near', up, scene, active)
    far, _ = check(root, cli, 'grid-cast-far', up, scene, mirrored)
    finer, _ = check(root, cli, 'grid-refined', up, scene, refined)
    assert near[1] > 1.5 * far[1] > 0
    assert finer == near
    p = copy.deepcopy(active)
    p['surface_path_v1']['max_depth'] = 2
    integrated, _ = check(root, cli, 'grid-mis', up, scene, p)
    assert max_relative_error(integrated, near) < .03

    # Fuel, char and residue affect reflected light on the same clipped cell.
    light_scene = copy.deepcopy(scene)
    light_scene['lights'] = [{'light_id': 'key', 'kind': 'point', 'position': bench.v(-.35, .035, .5),
        'color': {'r': 1, 'g': 1, 'b': 1}, 'intensity': 3, 'falloff_distance': 3, 'enabled': True}]
    for config in (active, mirrored):
        config['surface_path_v1']['growth_surface_v1']['emissivity'] = 0
    char, _ = check(root, cli, 'grid-char-reflection', down, light_scene, active)
    fuel, _ = check(root, cli, 'grid-fuel-reflection', down, light_scene, mirrored)
    assert math.isclose(char[1] / fuel[1], (.55+.45*.4)*(1-.7*.5)*(1-.2*.2), rel_tol=1e-12)
    active['surface_path_v1']['growth_surface_v1']['emissivity'] = .8

    panel = bench.plane('receiver', (0, 0, 0), (0, 1, 0), (0, 0, 1), (1, 0, 0), 2, 2)
    particle_scene = bench.scene_root([panel])
    snap = ember()
    selected = profile([panel], ember_sphere_v1=snap)
    macro = camera((.79, -.22, 0), (.8, -.22, 0))
    bright, report = check(root, cli, 'ember-macro-hot', macro, particle_scene, selected)
    assert max_relative_error(bright, spectrum) < .002
    assert report['sources'][0]['radius_m'] == RADIUS
    assert report['termination']['source_hit'] == 8192

    cool = profile([panel], ember_sphere_v1=ember(kelvin=1200))
    cooling, _ = check(root, cli, 'ember-macro-cool', macro, particle_scene, cool)
    assert max_relative_error(cooling, xyz_reference(1200, .8)) < .002
    queued = profile([panel], ember_sphere_v1=ember(lifecycle='queued'))
    landed = profile([panel], ember_sphere_v1=ember(lifecycle='landed'))
    for name, config in (('queued', queued), ('landed', landed)):
        image, report = check(root, cli, 'ember-' + name, macro, particle_scene, config)
        assert image == [0, 0, 0] and not report['sources'][0]['sampled']

    cam = camera((.3, -.22, 0), (0, -.22, 0))
    lit, _ = check(root, cli, 'ember-subpixel-receiver', cam, particle_scene, selected)
    expected = [.75 * channel * (RADIUS / .8)**2 for channel in spectrum]
    assert max_relative_error(lit, expected) < .04, (lit, expected)
    moved = profile([panel], ember_sphere_v1=ember(center=(.8, .22, 0)))
    other, _ = check(root, cli, 'ember-moved', cam, particle_scene, moved)
    factor = .8**3 / math.hypot(.8, .44)**3
    assert math.isclose(other[1]/lit[1], factor, rel_tol=.04)

    wall = bench.plane('wall', (.5, -.22, 0), (0, 1, 0), (0, 0, -1), (-1, 0, 0), 1, 1)
    blocked_scene = bench.scene_root([panel, wall])
    blocked = profile([panel, wall], ember_sphere_v1=snap)
    darkness, _ = check(root, cli, 'ember-shadow', cam, blocked_scene, blocked)
    assert darkness == [0, 0, 0]

    # An opaque cold ember can intervene on paths to another source.
    shadow_scene = copy.deepcopy(particle_scene)
    shadow_scene['lights'] = [{'light_id': 'key', 'kind': 'point', 'position': bench.v(1.2, -.22, 0),
        'color': {'r': 1, 'g': 1, 'b': 1}, 'intensity': 3, 'falloff_distance': 3, 'enabled': True}]
    dark_body = ember(radius=.01)
    dark_body['emissivity'] = 0
    shadowed, _ = check(root, cli, 'ember-opaque-while-dark', cam, shadow_scene,
                        profile([panel], ember_sphere_v1=dark_body))
    dark_body['lifecycle'] = 'queued'
    open_path, _ = check(root, cli, 'ember-queued-leaves-path-open', cam, shadow_scene,
                         profile([panel], ember_sphere_v1=dark_body))
    assert shadowed == [0, 0, 0] and open_path[1] > 0

    both = copy.deepcopy(active)
    # Use the whole plane in this source-selection control. Clipped sparse
    # cells have their own refinement, movement and MIS checks above.
    for node in both['surface_path_v1']['growth_surface_v1']['nodes']:
        node[1] = 1
    both['surface_path_v1']['ember_sphere_v1'] = ember((.2, .1, .55), radius=.075)
    combined, report = check(root, cli, 'grid-plus-ember', up, scene, both)
    assert [source['id'] for source in report['sources']] == ['bed', 'ember-a']

    plane_only = copy.deepcopy(both)
    plane_only['surface_path_v1']['ember_sphere_v1']['emissivity'] = 0
    plane_xyz, _ = check(root, cli, 'combined-plane-only', up, scene, plane_only)
    sphere_only = copy.deepcopy(both)
    sphere_only['surface_path_v1']['growth_surface_v1']['emissivity'] = 0
    sphere_xyz, _ = check(root, cli, 'combined-ember-only', up, scene, sphere_only)
    reference = [a+b for a,b in zip(plane_xyz, sphere_xyz)]
    assert combined[1] > plane_xyz[1] > 0 and sphere_xyz[1] > 0
    assert max_relative_error(combined, reference) < .04, (combined, reference)

    for name, change in (
        ('wrong-origin', lambda p: p['growth_surface_v1'].update(origin_m=[0, 0, 0])),
        ('missing-node', lambda p: p['growth_surface_v1']['nodes'].pop()),
        ('bad-digest', lambda p: p['growth_surface_v1'].update(checkpoint_sha256='g'*64)),
        ('no-kelvin-provenance', lambda p: p['growth_surface_v1'].pop('temperature_provenance')),
        ('bad-lifecycle', lambda p: p['ember_sphere_v1'].update(lifecycle='somewhere')),
        ('zero-radius', lambda p: p['ember_sphere_v1'].update(radius_m=0)),
        ('duplicate-id', lambda p: p['ember_sphere_v1'].update(id='bed')),
    ):
        invalid = copy.deepcopy(both)
        change(invalid['surface_path_v1'])
        run(root, cli, 'refuse-'+name, up, save_profile(scene, invalid), valid=False, render=False)

    (root/'measurements.json').write_text(json.dumps(dict(
        growth_camera_xyz=hot, growth_refinement_exact=True, growth_near_y=near[1],
        growth_far_y=far[1], growth_mis_xyz=integrated, char_to_fuel_reflectance_y=char[1]/fuel[1],
        ember_macro_xyz=bright, ember_cool_xyz=cooling, ember_receiver_xyz=lit,
        ember_receiver_reference_xyz=expected, ember_moved_to_initial_y=other[1]/lit[1],
        ember_moved_reference_ratio=factor, ember_shadow_xyz=darkness, combined_xyz=combined,
        combined_reference_xyz=reference,
    ), indent=2)+'\n')
    print('PASS V3 Growth dual cells, thermal ember geometry, receiver energy and mixed source controls')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    qualify(args.output.resolve(), args.cli.resolve())
