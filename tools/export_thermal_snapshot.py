#!/usr/bin/env python3
"""Project one validated GrowthSim or Particle Sim record into a V3 thermal field."""

import argparse
import base64
from decimal import Decimal
import json
import math
from pathlib import Path
import subprocess
import sys


def require(condition, message):
    if not condition:
        raise ValueError(message)


def bounded(value, low, high, label):
    require(type(value) in (int, float) and math.isfinite(value) and low <= value <= high, label)
    return value


def growth_snapshot(args):
    # Reuse the producer's bundle and native-state checks on its own bytes.
    sys.path.insert(0, str(args.growth_scripts.resolve(strict=True)))
    from fire_source.contract import bundle_valid, state_decode, strict_load
    initial, accepted = (bundle_valid(strict_load(p)) for p in (args.initial, args.accepted))
    original, current = initial['checkpoint'], accepted['checkpoint']
    require(original['config'] == current['config'] and original['producer'] == current['producer'],
            'initial and accepted source identities differ')
    require(initial['frame'] is None and accepted['frame'] is not None, 'expected genesis and accepted interval')
    config = current['config']
    original_state, state = (
        state_decode(base64.b64decode(cp['native_state_b64'], validate=True))
        for cp in (original, current)
    )
    require(original_state['tick'] == 0, 'expected tick-zero fuel baseline')
    width, height = config['width'], config['height']
    require(2 <= width <= 33 and 2 <= height <= 33, 'grid exceeds optiC 33-by-33 admission')
    surface = accepted['frame']['surface']
    require(surface['basis_u'] == [1, 0, 0] and surface['basis_v'] == [0, 1, 0] and
            surface['normal'] == [0, 0, 1] and all(surface['mask']),
            'expected a fully active, stationary XY source grid')
    clock = Decimal(str(config['dt_s'])) * state['tick'] * 1_000_000
    require(clock == clock.to_integral_value(), 'source time is not an exact microsecond')
    temperature = bounded(args.temperature_k, 250, 4000, 'authored temperature range')
    fields = state['fields']
    nodes = []
    for baseline, fuel, burn, ash in zip(original_state['fields']['fuel'], fields['fuel'],
                                          fields['burn'], fields['ash'], strict=True):
        require(baseline > 0 and fuel >= 0 and ash >= 0, 'invalid fuel/residue baseline')
        fuel_fraction = min(1, fuel / baseline)
        residue = ash / (ash + fuel + .05)
        char_fraction = (1 - fuel_fraction) * (1 - residue)
        nodes.append([fuel_fraction, min(1, max(0, burn)), char_fraction, residue, temperature])
    return {'growth_surface_v1': {
        'object_id': args.object_id, 'emissivity': args.emissivity,
        'origin_m': config['origin_m'], 'cell_size_m': config['cell_size_m'],
        'width': width, 'height': height, 'source_time_us': int(clock),
        'checkpoint_sha256': accepted['digest'],
        'temperature_provenance': 'authored_optical',
        'sampling': surface['sampling'], 'nodes': nodes,
    }}


def ember_snapshot(args):
    def inspect(window):
        return json.loads(subprocess.check_output(
            [sys.executable, '-B', str(args.particle_tool.resolve(strict=True)), 'inspect',
             '--result', str(args.replay.resolve(strict=True)), '--window', str(window)],
            timeout=20,
        ))
    selected = inspect(args.window)
    final = inspect(12)
    require(selected['result_sha256'] == final['result_sha256'], 'replay identity changed')
    particle = selected['particle']
    require(particle and particle['result'] in ('window_end', 'floor_hit'),
            'selected accepted state has no recorded ember')
    state = particle['state']
    temperature = state['temperature_k'] if args.temperature_k is None else args.temperature_k
    provenance = 'particle_sim' if args.temperature_k is None else 'authored_optical'
    launch_id = final['impact']['launch_id']
    radius = bounded(args.radius_m, .000001, 1, 'radius outside optiC admission')
    return {'ember_sphere_v1': {
        'id': launch_id, 'center_m': state['center_m'], 'radius_m': radius,
        'temperature_k': bounded(temperature, 250, 4000, 'temperature outside optiC admission'),
        'emissivity': args.emissivity,
        'lifecycle': 'landed' if particle['result'] == 'floor_hit' else 'airborne',
        'source_time_us': selected['accepted_us'],
        'checkpoint_sha256': selected['source_checkpoint_sha256'],
        'temperature_provenance': provenance,
    }}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True)
    growth = commands.add_parser('growth')
    growth.add_argument('--growth-scripts', type=Path, required=True)
    growth.add_argument('--initial', type=Path, required=True)
    growth.add_argument('--accepted', type=Path, required=True)
    growth.add_argument('--object-id', required=True)
    growth.add_argument('--temperature-k', type=float, required=True)
    growth.set_defaults(project=growth_snapshot)

    ember = commands.add_parser('ember')
    ember.add_argument('--particle-tool', type=Path, required=True)
    ember.add_argument('--replay', type=Path, required=True)
    ember.add_argument('--window', type=int, choices=range(13), required=True)
    ember.add_argument('--radius-m', type=float, required=True)
    ember.add_argument('--temperature-k', type=float)
    ember.set_defaults(project=ember_snapshot)

    for command in (growth, ember):
        command.add_argument('--emissivity', type=float, required=True)
        command.add_argument('--output', type=Path, required=True)

    args = parser.parse_args()
    bounded(args.emissivity, 0, 1, 'emissivity range')
    result = args.project(args)
    text = json.dumps(result, indent=2, allow_nan=False) + '\n'
    with args.output.open('x') as stream:
        stream.write(text)


if __name__ == '__main__':
    try:
        main()
    except (ValueError, TypeError, KeyError, OSError, subprocess.SubprocessError) as error:
        raise SystemExit(f'thermal snapshot: {error}')
