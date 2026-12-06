"""Import a sealed ParticleSim density-grid replay into an editable optiC project."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import struct
import tempfile
from fractions import Fraction

HEADER = struct.Struct('<5I4xdQd7fI3I4x')
FILES = ('request.json', 'scene_runtime.json', 'population.json', 'density.vf3d', 'phase.txt')
MAX_BYTES = 512 * 1024 * 1024


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_file(path, limit, expected=None):
    require(path.is_file() and not path.is_symlink() and path.stat().st_size <= limit,
            f'missing or oversized input {path.name}')
    data = path.read_bytes()
    require(len(data) <= limit and (expected is None or digest(data) == expected),
            f'content mismatch in {path.name}')
    return data


def ratio(x):
    x = Fraction(x)
    return dict(numerator=x.numerator, denominator=x.denominator)


def grid_shape_fits(dims):
    nx, ny, nz = dims
    return (min(dims) >= 3 and math.prod(dims) <= 129**3
            and nx*ny + nx*nz + ny*nz <= 3*129**2)


def checked_grid(data, pop, step, seconds):
    magic, version, nx, ny, nz, t, index, dt, x, y, z, spacing, *_ = HEADER.unpack_from(data)
    grid = pop['grid']
    dims = [nx, ny, nz]
    require(magic == 0x56463344 and version == 1 and index == step and t == seconds
            and dt > 0 and math.isclose(t, step * dt, abs_tol=1e-12)
            and dims == grid['dimensions'] and grid_shape_fits(dims)
            and len(data) == HEADER.size + math.prod(dims) * 21, 'invalid VF3D clock or dimensions')
    origin = grid['origin_m']
    require(len(origin) == len(pop['bounds_max_m']) == 3 and spacing > 0
            and all(math.isclose(a, b, rel_tol=1e-6, abs_tol=1e-9)
                for a, b in zip([x, y, z, spacing], [*origin, grid['spacing_m']]))
            and pop['bounds_min_m'] == origin
            and all(math.isclose(hi, lo+(n-1)*grid['spacing_m'], abs_tol=1e-9)
                    for hi, lo, n in zip(pop['bounds_max_m'], origin, dims)),
            'grid bounds or spacing differ')
    values = memoryview(data)[HEADER.size:HEADER.size+4*math.prod(dims)]
    density = [v for v, in struct.iter_unpack('<f', values)]
    require(all(v >= 0 and math.isfinite(v) for v in density), 'invalid relative density')
    count = math.fsum(density)*grid['spacing_m']**3*grid['reference_number_density_per_m3']
    probes = pop['particles']
    require(math.isclose(sum(p['mass_kg']*p['optical_multiplicity'] for p in probes),
                         pop['represented_mass_kg'], rel_tol=1e-8), 'represented mass differs')
    require(probes and len({p['id'] for p in probes}) == len(probes)
            and math.isclose(count, pop['represented_count'], rel_tol=1e-6)
            and math.isclose(count, sum(p['optical_multiplicity'] for p in probes), rel_tol=1e-6),
            'represented particle count differs')
    for p in probes:
        require(p['radius_m'] > 0 and p['mass_kg'] > 0 and p['optical_multiplicity'] > 0
                and p['optical_material'] == pop['optical_material']
                and len(p['position_m']) == len(p['velocity_m_s']) == 3 and all(map(math.isfinite, p['velocity_m_s']))
                and all(lo <= pos <= hi for lo, pos, hi in
                        zip(origin, p['position_m'], pop['bounds_max_m'])),
                'invalid metric probe')
    return Fraction(str(dt)).limit_denominator(10**7)


def author_scene(scene, request, recording, fps, dt):
    final_step = recording['frames'][-1]['step']
    duration = final_step * dt
    # The final recorded state owns one presentation frame.
    moving = math.ceil(duration * fps)
    require(moving == duration * fps, 'choose a presentation rate aligned with the final sample')
    rate, span = ratio(fps), dict(start_frame=0, frame_count=moving + 1)
    source_rate = math.lcm(fps, dt.denominator)
    segments = [dict(id='play', start_frame=0, frame_count=moving, kind='play',
                     source_start=ratio(0), speed=ratio(1)),
                dict(id='end', start_frame=moving, frame_count=1, kind='hold',
                     source_start=ratio(duration), speed=ratio(0))]
    source = dict(id=scene['scene_id'], revision=recording['replay_sha256'], first_tick=0,
                  last_tick=int(duration*source_rate), rate=ratio(source_rate))
    view = request['inspection']
    pos = [view['camera_position'][axis] for axis in 'xyz']
    dx, dy, dz = [view['camera_look_at'][axis]-p for axis, p in zip('xyz', pos)]
    camera = dict(id='camera/main', position=pos, yaw=math.atan2(dx,-dy),
                  pitch=math.atan2(dz,math.hypot(dx,dy)), zoom=view['camera_zoom'], fov_y=55,
                  clock=dict(mode='continuous', offset=ratio(0), speed=ratio(1),
                             duration_frames=moving+1, end_behavior='hold'))
    shot = dict(id='dust_view', camera_id=camera['id'], **span, clip_start=ratio(0))
    optical = request['spectral']
    optical['participating_volume_v1'].update(source_path=recording['frames'][0]['field_path'],
                                             mie_phase_path=recording['phase_path'], frame_index=0)
    shutter = dict(rate=ratio(1/dt), mie_phase_sha256=recording['phase_sha256'],
                   frames=[dict(tick=row['step'], path=row['field_path'], sha256=row['field_sha256'])
                           for row in recording['frames']])
    ray = scene.setdefault('extensions', {}).setdefault('ray_tracing', {})
    ray['editor_render_integrator_v1'] = 'disney_v3_spectral'
    ray['spectral_transport_v1'] = optical
    ray['authoring'] = dict(scene_timeline=dict(version=1, range=span, rate=rate, tracks=[]),
        sequence=dict(schema='ray_sequence_clock_v1', version=1, range=span, rate=rate,
                      source=source, segments=segments),
        camera_rig=dict(schema='ray_camera_rig_v1', version=1, rate=rate, range=span,
                        cameras=[camera], shots=[shot]), shutter_volume=shutter, particle_recording=recording)
    return scene


def build(index, project, fps):
    raw = read_file(index, 2*1024**2)
    replay = json.loads(raw)
    require(replay['schema'] == 'particle_sim_density_grid_replay_v1'
            and 2 <= len(replay['frames']) <= 128, 'expected 2–128 recorded ParticleSim samples')
    for k in ('scenario_sha256', 'native_engine', 'phase_sha256'):
        require(re.fullmatch('[a-f0-9]{64}', replay[k]), 'invalid producer digest')
    assets = project / 'source'
    assets.mkdir()
    (assets/'replay.json').write_bytes(raw)
    recording = dict(schema='optic_particle_recording_v1', replay_path='source/replay.json',
                     replay_sha256=digest(raw), phase_path='source/phase.txt',
                     phase_sha256=replay['phase_sha256'], frames=[], selected_frame=0)
    scene = request = dt = previous_identity = None
    total = 0
    for row in replay['frames']:
        step = row['step']
        try:
            require(type(step) is int and 0 <= step <= 2**31-1 and
                    (step > recording['frames'][-1]['step'] if recording['frames'] else step == 0),
                    'sample ordering')
            name = row['directory']
            require(re.fullmatch(r'[A-Za-z0-9_-]+', name), 'invalid frame directory')
            folder = index.parent/name
            require(folder.is_dir() and not folder.is_symlink(), 'missing sample directory')
            manifest_bytes = read_file(folder/'manifest.json', 65536, row['manifest_sha256'])
            manifest = json.loads(manifest_bytes)
            require(manifest['schema'] == 'particle_sim_density_grid_handoff_v1'
                    and manifest['source_sha256'] == replay['scenario_sha256']
                    and manifest['checkpoint_sha256'] == row['checkpoint_sha256']
                    and manifest['files']['phase.txt'] == replay['phase_sha256'], 'source seal differs')
            blobs = {}
            for file in FILES:
                blobs[file] = read_file(folder/file, min(MAX_BYTES-total, 64*1024**2), manifest['files'][file])
                total += len(blobs[file])
            population = json.loads(blobs['population.json'])
            require(population['checkpoint_sha256'] == row['checkpoint_sha256']
                    and population['physical_seconds'] == row['physical_seconds'], 'population clock differs')
            timestep = checked_grid(blobs['density.vf3d'], population, step, row['physical_seconds'])
            instrument = json.loads(blobs['request.json'])
            medium = instrument['spectral']['participating_volume_v1']
            require(medium['kind']=='vf3d_density' and medium['frame_index']==step and
                    medium['mie_phase_path']=='phase.txt' and medium['source_path']=='density.vf3d',
                    'optical request refers to a different field')
            medium['frame_index']=0
            identity = [instrument['spectral'],instrument['inspection'],blobs['scene_runtime.json'],
                        sorted((p['id'],p['radius_m'],p['mass_kg'],p['optical_multiplicity'],p['optical_material'])
                               for p in population['particles']),
                        [population['grid'][k] for k in ('dimensions', 'spacing_m', 'kernel_support_m',
                                                        'reference_number_density_per_m3')],
                        population['bounds_min_m'], population['bounds_max_m']]
            if previous_identity is None:
                previous_identity, dt = identity, timestep
                request, scene = instrument, json.loads(blobs['scene_runtime.json'])
                (assets/'phase.txt').write_bytes(blobs['phase.txt'])
                recording.update(material=population['optical_material'], represented_count=population['represented_count'],
                                 probe_count=len(population['particles']), step_seconds=ratio(dt),
                                 bounds_m=[population['bounds_min_m'],population['bounds_max_m']])
            require(identity==previous_identity and timestep==dt, 'instrument, material, population or clock changed')
            manifest_file=assets/f'{step}-manifest.json'
            manifest_file.write_bytes(manifest_bytes)
            frame=dict(step=step, checkpoint_sha256=row['checkpoint_sha256'],
                       manifest_path=manifest_file.relative_to(project).as_posix(), manifest_sha256=row['manifest_sha256'])
            for key, file in [('field','density.vf3d'),('population','population.json')]:
                dest=assets/f'{step}-{file}'
                dest.write_bytes(blobs[file])
                frame[key+'_path']=dest.relative_to(project).as_posix()
                frame[key+'_sha256']=manifest['files'][file]
            recording['frames'].append(frame)
        except (ValueError, KeyError, TypeError, IndexError, OSError, struct.error) as exc:
            raise ValueError(f'sample {step}: {exc}') from exc
    # Include the native clock when the original sealed scenario accompanies a legacy index.
    scenario=index.parent.parent/'initial.psa'
    if scenario.is_file() and not scenario.is_symlink():
        data=read_file(scenario,64*1024**2)
        if digest(data)==replay['scenario_sha256']:
            exp=json.loads(data.split(b'\n\n',1)[1])['experiment']
            require(exp['coordinate_system']=='right_handed_z_up_meters' and
                    Fraction(int(exp['step_ticks']),int(exp['timebase']['ticks_per_second']))==dt,
                    'native scenario clock or coordinate system differs')
            recording['step_ticks']=int(exp['step_ticks'])
    output=project/'scene.json'
    output.write_text(json.dumps(author_scene(scene,request,recording,fps,dt),indent=2,allow_nan=False)+'\n')
    return output


def import_recording(index, parent, fps=30):
    require(1<=fps<=240 and parent.is_dir(),'invalid destination or presentation rate')
    project=Path(tempfile.mkdtemp(prefix='particle-shot-',dir=parent))
    try:
        return build(index,project,fps)
    except BaseException:
        shutil.rmtree(project)
        raise


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('replay',type=Path);parser.add_argument('--parent',type=Path,required=True)
    parser.add_argument('--fps',type=int,default=30)
    args=parser.parse_args()
    try:
        print(import_recording(args.replay.absolute(),args.parent.resolve(),args.fps))
    except (ValueError,KeyError,TypeError,IndexError,OSError,struct.error) as exc:
        parser.exit(1,f'{exc}\n')
