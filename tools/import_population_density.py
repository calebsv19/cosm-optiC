#!/usr/bin/env python3
"""Convert synchronized, monodisperse ParticleSim number-density grids to one metric VF3D frame."""
import argparse
from array import array
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import sys
import tempfile

VF3D = struct.Struct('<5I4xdQd7fI3I4x')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def load_layer(density_path, checkpoint_path):
    if density_path.stat().st_size > 16 * 1024**2 or checkpoint_path.stat().st_size > 16 * 1024**2:
        raise ValueError('population input exceeds the native artifact budget')
    data = density_path.read_bytes()
    header, payload = data.split(b'\n', 1)
    grid = json.loads(header)
    checkpoint = checkpoint_path.read_bytes()
    envelope, content = checkpoint.split(b'\n\n', 1)
    fields = envelope.decode('ascii').splitlines()
    checkpoint_hash = digest(checkpoint)
    if (len(fields) != 5 or fields[0] not in ('particle_sim_artifact_v4', 'particle_sim_artifact_v5') or fields[1] != 'kind checkpoint'
            or fields[3] != f'payload {len(content)}' or fields[4] != 'sha256 '+digest(content)
            or grid['checkpoint_sha256'] != checkpoint_hash):
        raise ValueError('density/checkpoint identity mismatch')
    native = json.loads(content)
    exp, state = native['experiment'], native['state']
    recipe = exp['statistical_population']
    if (grid['schema'] != 'particle_sim_population_density_v1'
            or grid['layout'] != 'x_fastest_number_then_mass_float32_le'
            or exp['coordinate_system'] != 'right_handed_z_up_meters' or len(recipe['bins']) != 1):
        raise ValueError('expected SI monodisperse statistical population')
    expected_schema = fields[0].replace('_artifact_', '_checkpoint_')
    if (native['schema'] != expected_schema or not fields[2].startswith('engine ')
            or len(fields[2][7:]) != 64 or any(c not in '0123456789abcdef' for c in fields[2][7:])):
        raise ValueError('invalid native producer identity')
    dimensions = grid['dimensions']
    if len(dimensions) != 3 or any(type(n) is not int or not 2 <= n <= 129 for n in dimensions):
        raise ValueError('invalid native dimensions')
    dx = grid['spacing_m']
    rate, step_ticks = int(exp['timebase']['ticks_per_second']), int(exp['step_ticks'])
    if min(rate, step_ticks) <= 0:
        raise ValueError('invalid native timebase')
    dt = step_ticks / rate
    step = int(state['completed_steps'])
    seconds = int(state['ticks']) / int(exp['timebase']['ticks_per_second'])
    if (not math.isfinite(dx) or dx <= 0 or len(grid['origin_m']) != 3
            or not all(map(math.isfinite, grid['origin_m'])) or not 0 <= step <= 2147483647 or step != grid['native_step']
            or seconds != grid['seconds'] or not math.isclose(seconds, step*dt)):
        raise ValueError('invalid grid or simulation clock')
    count = math.prod(dimensions)
    if len(payload) != count*8:
        raise ValueError('invalid density payload length')
    values = array('f')
    values.frombytes(payload)
    if sys.byteorder != 'little':
        values.byteswap()
    if any(not math.isfinite(x) or x < 0 for x in values):
        raise ValueError('invalid native density')
    number, mass = values[:count], values[count:]
    diameter, rho = float(recipe['bins'][0]['diameter_m']), float(recipe['density_kg_m3'])
    expected = float(recipe['represented_count'])
    if not all(math.isfinite(v) and v > 0 for v in (diameter, rho, expected)):
        raise ValueError('invalid optical population')
    trajectories = int(recipe['count'])
    if len(state['physical']['particles']) != trajectories:
        raise ValueError('expected a complete live trajectory population')
    grain_volume = math.pi*diameter**3/6
    grain_mass = grain_volume * rho
    if any(not math.isclose(m, n * grain_mass, rel_tol=2e-6, abs_tol=1e-44)
           for m, n in zip(mass, number)):
        raise ValueError('mass and number channels disagree for monodisperse grains')
    if (not math.isclose(math.fsum(number)*dx**3, expected, rel_tol=2e-6)
            or not math.isclose(math.fsum(mass)*dx**3, expected*grain_volume*rho, rel_tol=2e-6)):
        raise ValueError('native count or mass conservation failed')
    identity = (dimensions, grid['origin_m'], dx, step, seconds, dt, diameter, rho)
    return identity, number, dict(producer_engine=fields[2][7:], checkpoint_sha256=checkpoint_hash, density_sha256=digest(data),
                                  trajectories=trajectories, represented_count=expected)


def convert(pairs, reference, output):
    if not pairs or not math.isfinite(reference) or reference <= 0:
        raise ValueError('positive reference number density and at least one layer required')
    layers, seen = [], set()
    total = identity = None
    for density, checkpoint in pairs:
        key, values, receipt = load_layer(density, checkpoint)
        if receipt['checkpoint_sha256'] in seen:
            raise ValueError('duplicate native checkpoint')
        seen.add(receipt['checkpoint_sha256'])
        if identity is None:
            identity, total = key, array('d', values)
        elif identity != key:
            raise ValueError('layers must share a clock, metric grid, diameter and grain density')
        else:
            for i, value in enumerate(values):
                total[i] += value
        layers.append(receipt)
    dims, origin, dx, step, seconds, dt, diameter, rho = identity
    peak_fraction = max(total)*math.pi*diameter**3/6
    if peak_fraction > 1e-4:
        raise ValueError('combined field exceeds native dilute population bound')
    normalized = array('f', (n/reference for n in total))
    represented = sum(row['represented_count'] for row in layers)
    recovered = math.fsum(normalized)*reference*dx**3
    if not math.isclose(recovered, represented, rel_tol=2e-6):
        raise ValueError('converted grid count conservation failed')
    if sys.byteorder != 'little':
        normalized.byteswap()
    frame = (VF3D.pack(0x56463344, 1, *dims, seconds, step, dt, *origin, dx, 0, 0, 1, 0, 0, 0, 0)
             + normalized.tobytes() + bytes(len(total)*17))
    with tempfile.NamedTemporaryFile(dir=output.parent) as staging:
        staging.write(frame)
        staging.flush()
        os.link(staging.name, output)
    return dict(schema='optic_population_density_import_v1', layers=layers, step=step, seconds=seconds,
                grid_origin_m=origin, dimensions=dims, spacing_m=dx, diameter_m=diameter,
                grain_density_kg_m3=rho, reference_number_density_per_m3=reference,
                represented_count=represented, recovered_count=recovered,
                peak_volume_fraction=peak_fraction, vf3d_sha256=digest(frame))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--layer', nargs=2, action='append', type=Path, required=True,
                        metavar=('DENSITY','CHECKPOINT'))
    parser.add_argument('--reference-number-density', required=True, type=float)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    print(json.dumps(convert(args.layer, args.reference_number_density, args.output), indent=2))
