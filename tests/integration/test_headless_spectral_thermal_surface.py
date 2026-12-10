#!/usr/bin/env python3
"""Bounded V3 thermal surface emission and receiver radiometry qualification."""

import argparse
import copy
import hashlib
import json
import math
from pathlib import Path

from test_headless_spectral_native import bench, run, save_profile
from test_headless_spectral_surface_path import cie
from optical_comparison_artifacts import bmp_rgba, png_bytes


def xyz_reference(temperature, emissivity):
    # Independent Planck calculation in metre spectral measure, converted by
    # the wavelength interval in the quadrature.
    h, c, k = 6.62607015e-34, 299792458, 1.380649e-23
    sums = [0.0, 0.0, 0.0]
    steps = 4000
    for i in range(steps):
        nm = 380 + (i + .5) * 400 / steps
        wavelength = nm * 1e-9
        radiance = emissivity * 2 * h * c**2 / (
            wavelength**5 * math.expm1(h * c / (wavelength * k * temperature))
        )
        for j, response in enumerate(cie(nm)):
            sums[j] += response * radiance * (400e-9 / steps)
    return sums


def receiver_factor(width, distance=1, rho=.75):
    # Differential Lambertian receiver, centered across from a square patch.
    # Each cosine is distance / length, and irradiance falls as length^-2.
    n = 120
    kernel = 0.0
    for row in range(n):
        for col in range(n):
            y, z = (width * ((index + .5) / n - .5) for index in (row, col))
            kernel += distance**2 / (distance**2 + y**2 + z**2)**2
    return rho * (width / n)**2 * kernel / math.pi


def fixture():
    objects = [
        bench.plane('receiver', (0, 0, 0), (0, 1, 0), (0, 0, 1), (1, 0, 0), 2, 2),
        bench.plane('heater', (1, 0, 0), (0, 1, 0), (0, 0, -1), (-1, 0, 0), .6, .6),
    ]
    profile = {
        'quality_profile': 'surface_path_v1',
        'exposure': .065,
        'surface_path_v1': {
            'samples': 8192, 'max_depth': 1, 'seed': 19,
            'surface_emission_v1': {'object_id': 'heater', 'temperature_k': 1800, 'emissivity': .8},
            'materials': [bench.material('receiver', .75), bench.material('heater', .12)],
            'probes': [{'name': 'center', 'x': 0, 'y': 0}],
            'path_trace': {'x': 0, 'y': 0, 'sample': 0},
        },
    }
    request = {
        'schema_version': 'ray_tracing_agent_render_request_v2',
        'render': {'integrator_3d': 'disney_v3_spectral', 'width': 1, 'height': 1},
        'inspection': {'camera_position': bench.v(.35, 0, 0),
                       'camera_look_at': bench.v(0, 0, 0), 'camera_zoom': 1000},
    }
    return request, bench.scene_root(objects), profile


def max_relative_error(a, b):
    return max(abs(x / y - 1) for x, y in zip(a, b))


def probe(summary):
    transport = summary['spectral_transport']
    assert transport['termination']['all_started_paths_classified']
    return summary['spectral_surface_path']['probes'][0]['total_xyz']


def render_review(root, cli):
    request, scene = bench.room()
    scene['objects'] = scene['objects'][:6]
    profile = request.pop('spectral')
    path = profile['surface_path_v1']
    path.pop('light')
    path.update(samples=96, max_depth=3, probes=[])
    path['materials'] = path['materials'][:6]
    scene['objects'].append(bench.plane('heater', (0, .9, 1.65), (1, 0, 0),
        (0, -1, 0), (0, 0, -1), .52, .45))
    path['materials'].append(bench.material('heater', .12))
    path['surface_emission_v1'] = {'object_id': 'heater', 'temperature_k': 1800, 'emissivity': .8}
    profile['exposure'] = .028
    request['render'].update(width=120, height=90)
    run(root, cli, 'review', request, save_profile(scene, profile))
    image = root/'review/output/frames/frame_0000.bmp'
    (root/'thermal-patch.png').write_bytes(png_bytes(*bmp_rgba(image)))


def qualify(root, cli):
    root.mkdir(parents=True)
    request, scene, profile = fixture()
    path = profile['surface_path_v1']
    emission = path['surface_emission_v1']
    saved = save_profile(scene, profile)
    pre, _ = run(root, cli, 'preflight', request, saved, render=False)
    sources = pre['spectral_transport']['sources']
    assert len(sources) == 1 and sources[0]['id'] == 'heater', sources
    assert sources[0]['representation'] == 'gray_diffuse_thermal_surface'
    assert sources[0]['temperature_k'] == 1800 and math.isclose(sources[0]['area_m2'], .36)
    assert pre['spectral_transport']['status'] == 'prepared'

    direct_camera = copy.deepcopy(request)
    direct_camera['inspection']['camera_look_at'] = bench.v(1, 0, 0)
    direct, pixels = run(root, cli, 'camera-hot', direct_camera, saved)
    assert direct['spectral_transport']['sources'] == sources
    assert direct['spectral_transport']['thermal_surface_hit_events'] == 8192
    hot = probe(direct)
    hot_reference = xyz_reference(1800, .8)
    assert max_relative_error(hot, hot_reference) < .002, (hot, hot_reference)
    events = direct['spectral_transport']['path_trace']['events']
    event = next(event for event in events if event['event'] == 'surface_emission')
    assert event['object_or_source_id'] == 'heater' and event['mis_weight'] == 1
    assert math.isclose(event['scalar_contribution'], event['source_weight'], rel_tol=1e-14)
    explicit_request = dict(direct_camera, spectral=profile)
    explicit, explicit_pixels = run(root, cli, 'request-equivalent', explicit_request, scene)
    assert explicit_pixels == pixels and explicit['spectral_transport'] == direct['spectral_transport']

    emission['temperature_k'] = 1200
    cool, _ = run(root, cli, 'camera-cool', direct_camera, save_profile(scene, profile))
    cool_reference = xyz_reference(1200, .8)
    cool_xyz = probe(cool)
    assert max_relative_error(cool_xyz, cool_reference) < .002
    assert hot[1] > cool_xyz[1] and cool_xyz[0] / cool_xyz[1] > hot[0] / hot[1]

    emission.update(temperature_k=1800, emissivity=.4)
    half, _ = run(root, cli, 'camera-half-emissivity', direct_camera, save_profile(scene, profile))
    assert max_relative_error(probe(half), [x / 2 for x in hot]) < 1e-14
    emission['emissivity'] = .8
    rear_request = copy.deepcopy(direct_camera)
    rear_request['inspection'].update(camera_position=bench.v(1.35, 0, 0))
    rear, _ = run(root, cli, 'camera-back', rear_request, saved)
    assert probe(rear) == [0, 0, 0]

    one, _ = run(root, cli, 'receiver-nee', request, saved)
    expected = [x * receiver_factor(.6) for x in hot_reference]
    one_xyz = probe(one)
    assert max_relative_error(one_xyz, expected) < .02, (one_xyz, expected)
    path['max_depth'] = 2
    two, _ = run(root, cli, 'receiver-mis', request, save_profile(scene, profile))
    two_xyz = probe(two)
    assert max_relative_error(two_xyz, expected) < .025, (two_xyz, expected)
    assert two['spectral_transport']['thermal_surface_hit_events'] > 0

    smaller = copy.deepcopy(scene)
    smaller['objects'][1]['primitive'].update(width=.3, height=.3)
    path['max_depth'] = 1
    small, _ = run(root, cli, 'receiver-quarter-area', request, save_profile(smaller, profile))
    small_expected = [x * receiver_factor(.3) for x in hot_reference]
    assert max_relative_error(probe(small), small_expected) < .02

    blocked_scene = copy.deepcopy(scene)
    blocked_scene['objects'].append(bench.plane('blocker', (.65, 0, 0),
        (0, 1, 0), (0, 0, -1), (-1, 0, 0), 1, 1))
    blocked_profile = copy.deepcopy(profile)
    blocked_profile['surface_path_v1']['materials'].append(bench.material('blocker', 0))
    blocked, _ = run(root, cli, 'receiver-blocked', request, save_profile(blocked_scene, blocked_profile))
    assert probe(blocked) == [0, 0, 0]
    assert any(event['occluder_id'] == 'blocker'
               for event in blocked['spectral_transport']['path_trace']['events'])

    native_scene = copy.deepcopy(scene)
    native_scene['lights'] = [{'light_id': 'key', 'kind': 'point', 'position': bench.v(.8, .2, 0),
        'color': {'r': 1, 'g': 1, 'b': 1}, 'intensity': 20, 'falloff_distance': 2, 'enabled': True}]
    mixed, _ = run(root, cli, 'mixed', request, save_profile(native_scene, profile))
    assert [source['id'] for source in mixed['spectral_transport']['sources']] == ['key', 'heater']
    native_profile = copy.deepcopy(profile)
    native_profile['surface_path_v1']['surface_emission_v1']['emissivity'] = 0
    native, _ = run(root, cli, 'native-control', request, save_profile(native_scene, native_profile))
    combined = [a + b for a, b in zip(probe(native), one_xyz)]
    assert max_relative_error(probe(mixed), combined) < .04

    # The native key also reflects from the emitting surface itself.
    reflected, _ = run(root, cli, 'patch-reflects', direct_camera, save_profile(native_scene, profile))
    reflection, _ = run(root, cli, 'patch-reflection-only', direct_camera,
                        save_profile(native_scene, native_profile))
    reflection_xyz = probe(reflection)
    assert reflection_xyz[1] > 0
    assert max_relative_error(probe(reflected), [a + b for a, b in zip(hot, reflection_xyz)]) < .02

    native_scene['lights'][0]['enabled'] = False
    disabled, _ = run(root, cli, 'disabled-native', request, save_profile(native_scene, profile))
    assert probe(disabled) == one_xyz
    off, _ = run(root, cli, 'receiver-off', request, save_profile(scene, native_profile))
    assert probe(off) == [0, 0, 0]

    for name, value in (
        ('null', None),
        ('unknown', dict(emission, extra=1)),
        ('string-kelvin', dict(emission, temperature_k='1800')),
        ('bad-emissivity', dict(emission, emissivity=True)),
        ('out-of-bounds', dict(emission, emissivity=1.01)),
        ('absent-object', dict(emission, object_id='missing')),
    ):
        invalid = copy.deepcopy(profile)
        invalid['surface_path_v1']['surface_emission_v1'] = value
        run(root, cli, 'refuse-' + name, request, save_profile(scene, invalid), render=False, valid=False)
    invalid = copy.deepcopy(profile)
    invalid['surface_path_v1']['light'] = bench.room()[0]['spectral']['surface_path_v1']['light']
    both, _ = run(root, cli, 'explicit-plus-heater', direct_camera, save_profile(scene, invalid))
    invalid['surface_path_v1'].pop('surface_emission_v1')
    area, _ = run(root, cli, 'explicit-only', direct_camera, save_profile(scene, invalid))
    assert max_relative_error(probe(both), [a+b for a,b in zip(hot, probe(area))]) < .025
    invalid_shape = copy.deepcopy(scene)
    invalid_shape['objects'][1] = bench.room()[1]['objects'][5]
    invalid_shape['objects'][1]['object_id'] = 'heater'
    run(root, cli, 'refuse-box', request, save_profile(invalid_shape, profile), render=False, valid=False)
    tiny = copy.deepcopy(scene)
    tiny['objects'][1]['primitive']['width'] = .00005
    run(root, cli, 'refuse-area', request, save_profile(tiny, profile), render=False, valid=False)

    (root/'measurements.json').write_text(json.dumps({
        'schema': 'optic_v3_thermal_surface_qualification_v1',
        'renderer_sha256': hashlib.sha256(cli.read_bytes()).hexdigest(),
        'camera_hot_xyz': hot, 'camera_hot_reference_xyz': hot_reference,
        'camera_cool_xyz': cool_xyz, 'camera_cool_reference_xyz': cool_reference,
        'receiver_nee_xyz': one_xyz, 'receiver_mis_xyz': two_xyz, 'receiver_reference_xyz': expected,
        'small_receiver_xyz': probe(small), 'small_receiver_reference_xyz': small_expected,
        'blocked_receiver_xyz': probe(blocked), 'mixed_xyz': probe(mixed), 'mixed_reference_xyz': combined,
        'absolute_planck_max_relative_error': max(max_relative_error(hot, hot_reference),
                                                  max_relative_error(cool_xyz, cool_reference)),
        'nee_max_relative_error': max_relative_error(one_xyz, expected),
        'mis_max_relative_error': max_relative_error(two_xyz, expected),
        'mixed_max_relative_error': max_relative_error(probe(mixed), combined),
    }, indent=2) + '\n')
    print('PASS thermal surface Planck XYZ, gray scaling, receiver NEE/MIS, occlusion, mixed sources and refusal')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--review', action='store_true')
    args = parser.parse_args()
    qualify(args.output.resolve(), args.cli.resolve())
    if args.review:
        render_review(args.output.resolve(), args.cli.resolve())
