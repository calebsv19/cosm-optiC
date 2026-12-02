#!/usr/bin/env python3
"""Physical controls for V3 thermal volume emission and illumination."""

import argparse
import copy
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess

from test_headless_spectral_thermal_snapshots import bench, camera, ember, profile, run, save_profile
from test_headless_spectral_thermal_surface import max_relative_error, probe, xyz_reference
from test_headless_spectral_surface_path import cie


def box(lower, upper, cells, dimensions=(1, 1, 1), g=0):
    return dict(id='flame', bounds_min_m=list(lower), bounds_max_m=list(upper),
                dimensions=list(dimensions), cells=cells, g=g,
                sampling='cell_centered_constant', temperature_provenance='authored_optical')


def plane(name, x, y=0, z=0, width=2, height=2, facing=-1):
    return bench.plane(name, (x, y, z), (0, 1, 0), (0, 0, facing),
                       (facing, 0, 0), width, height)


def render(root, cli, name, cam, objects, grid, *, depth=1, **fields):
    options = profile(objects, thermal_volume_v1=grid, **fields)
    options['surface_path_v1']['max_depth']=depth
    if name.startswith('visible-'):
        for material in options['surface_path_v1']['materials']:
            material['reflectance'] = [[380, 0], [780, 0]]
    summary, _ = run(root, cli, name, cam, save_profile(bench.scene_root(objects), options))
    return probe(summary), summary['spectral_transport']


def factor(sigma, distance):
    return -math.expm1(-sigma*distance)/sigma if sigma else distance


def sum_xyz(a, b):
    return [x+y for x,y in zip(a,b)]


def scale_xyz(values, factor):
    return [v*factor for v in values]


def qualify_reacting_optics(root, cli):
    root.mkdir(parents=True)
    view = camera((.02, 0, 0), (1, 0, 0))
    room = [plane('dark-back', 2)]
    spectrum = xyz_reference(1800,1)
    grid = box((.3,-.4,-.4),(1.3,.4,.4),[[2e5,.001,.002,1800,False]])
    keys = ('reaction_emission_m2_per_w', 'soot_mass_absorption_m2_per_kg',
            'smoke_mass_extinction_m2_per_kg')
    for name, scales, extinction, emitting in (
        ('reaction', (2e-6,0.,0.), 0., .4),
        ('soot', (0.,300.,0.), .3, .3),
        ('smoke-attenuates', (2e-6,0.,200.), .4, .4),
        ('combined', (2e-6,300.,200.), .7, .7),
    ):
        grid['reacting_optics_v1']=dict(zip(keys,scales,strict=True), smoke_single_scatter_albedo=0)
        actual, report = render(root,cli,f'visible-reacting-{name}',view,room,grid)
        assert max_relative_error(actual,scale_xyz(spectrum,emitting*factor(extinction,1)))<.002
        info=report['thermal_volume']['reacting_optics_v1']
        assert all(info[k]==1 for k in ('reaction_cells','hot_soot_cells','smoke_cells'))
        assert [info[k] for k in keys]==list(scales)

    grid['reacting_optics_v1'].update(smoke_single_scatter_albedo=.5)
    smooth=copy.deepcopy(grid)
    smooth['sampling']='cell_centered_trilinear'
    result,report=render(root,cli,'visible-reacting-scattering',view,room,smooth)
    equivalent=box((.3,-.4,-.4),(1.3,.4,.4),[[.5,.2,.7,1800,False]])
    equivalent['sampling']='cell_centered_trilinear'
    raw,_=render(root,cli,'visible-reacting-legacy-equivalent',view,room,equivalent)
    assert result==raw
    assert report['thermal_volume']['scattering_enabled']

    for mutation in ('solid', 'nonfinite-scale', 'coefficient-overflow'):
        invalid=copy.deepcopy(grid)
        if mutation=='solid':
            invalid['cells'][0][-1]=True
        elif mutation=='nonfinite-scale':
            invalid['reacting_optics_v1'][keys[1]]='NaN'
        else:
            invalid['cells'][0][0]=1e9
            invalid['reacting_optics_v1'][keys[0]]=.001
        options=profile(room,thermal_volume_v1=invalid)
        run(root,cli,f'refuse-reacting-{mutation}',view,save_profile(bench.scene_root(room),options),
            valid=False,render=False)
    print('PASS separated reaction, hot-soot and smoke mapping, native transport parity and admission')


def gas_profile(fraction=.002):
    return dict(reaction_emission_m2_per_w=0, soot_mass_absorption_m2_per_kg=0,
                smoke_mass_extinction_m2_per_kg=0, smoke_single_scatter_albedo=0,
                visible_gas_emission_v1=dict(visible_fraction=fraction, spectrum_id='authored-CH-control',
                    relative_spectrum=[[380, 0], [429, 0], [431, 1], [433, 0], [780, 0]]))


def qualify_visible_gas(root, cli):
    root.mkdir(parents=True)
    view = camera((.02, 0, 0), (1, 0, 0))
    room = [plane('dark-back', 2)]
    grid = box((.3, -.4, -.4), (1.3, .4, .4), [[2e5, 0, .002, 300, False]])
    grid['reacting_optics_v1'] = gas_profile()
    # Independent triangular-band quadrature in radiometric spectral measure.
    band_xyz = [math.fsum(cie(nm)[i] * (1-abs(nm-431)/2) * .001 / 2
                 for nm in (429 + (j+.5)*.001 for j in range(4000))) for i in range(3)]
    emission = 2e5 * .002 / (4 * math.pi)
    for mode in ('constant', 'trilinear'):
        grid['sampling'] = 'cell_centered_' + mode
        actual, report = render(root, cli, f'visible-band-{mode}', view, room, grid)
        assert max_relative_error(actual, scale_xyz(band_xyz, emission)) < .004, actual
        assert report['thermal_volume']['reacting_optics_v1']['visible_gas_emission_v1']['emitting_cells'] == 1
        assert report['sources'][-1]['id'] == 'flame'

    grid['reacting_optics_v1']['smoke_mass_extinction_m2_per_kg'] = 200
    attenuated, _ = render(root, cli, 'visible-band-under-smoke', view, room, grid)
    assert max_relative_error(attenuated, scale_xyz(band_xyz, emission*factor(.4, 1))) < .004
    grid['reacting_optics_v1'] = gas_profile(0)
    off, _ = render(root, cli, 'visible-band-zero', view, room, grid)
    grid['reacting_optics_v1'].pop('visible_gas_emission_v1')
    old, _ = render(root, cli, 'visible-band-omitted', view, room, grid)
    assert off == old == [0, 0, 0]
    grid['reacting_optics_v1']['soot_mass_absorption_m2_per_kg'] = 400
    grid['cells'] = [[2e5, .002, 0, 1800, False]]
    old, _ = render(root, cli, 'visible-band-omitted-hot-soot', view, room, grid)
    grid['reacting_optics_v1']['visible_gas_emission_v1'] = gas_profile(0)['visible_gas_emission_v1']
    off, _ = render(root, cli, 'visible-band-disabled-hot-soot', view, room, grid)
    assert off == old and old[1] > 0

    grid = box((.8, -.22, -.16), (1.2, .22, .16), [[2e5, 0, 0, 300, False]])
    grid['reacting_optics_v1'] = gas_profile()
    receiver = [plane('receiver', 0, facing=1)]
    view = camera((.3, 0, 0), (0, 0, 0))
    lit, report = render(root, cli, 'band-illuminates-receiver', view, receiver, grid)
    expected = scale_xyz(band_xyz, emission * volume_factor((.8, -.22, -.16), (1.2, .22, .16)))
    assert max_relative_error(lit, expected) < .09, (lit, expected)
    assert report['thermal_volume']['light_contributions'] > 0
    blocked, _ = render(root, cli, 'band-blocked-by-wall', view, [*receiver, plane('wall', .5)], grid)
    assert blocked == [0, 0, 0]
    continued, _ = render(root, cli, 'band-diffuse-continuation', view, receiver, grid, depth=2)
    assert continued == lit

    for name, change in (
        ('empty-band', lambda r: r['visible_gas_emission_v1'].update(relative_spectrum=[[380, 0], [780, 0]])),
        ('double-reaction-model', lambda r: r.update(reaction_emission_m2_per_w=.0001)),
        ('over-unity-fraction', lambda r: r['visible_gas_emission_v1'].update(visible_fraction=1.01)),
    ):
        invalid = copy.deepcopy(grid)
        change(invalid['reacting_optics_v1'])
        options = profile(receiver, thermal_volume_v1=invalid)
        run(root, cli, name, view, save_profile(bench.scene_root(receiver), options), valid=False, render=False)
    print('PASS visible gas slab, spectrum, smoke attenuation, receiver, shadow, off parity and admission')


def qualify_asset(root, cli):
    root.mkdir(parents=True)
    view = camera((.02, 0, 0), (1, 0, 0))
    objects = [plane('dark-back', 2)]
    row = (2e5, 0, 0, 300, 0)
    encoded = struct.pack('<ffffI', *row)
    grid = box((.3, -.4, -.4), (1.3, .4, .4), [[*row[:4], False]])
    grid['reacting_optics_v1'] = gas_profile()
    reference, _ = render(root, cli, 'visible-asset-inline', view, objects, grid)
    grid.pop('cells')
    grid['dimensions'] = [48, 2, 2]
    payload = encoded * math.prod(grid['dimensions'])
    descriptor = dict(path='fields.bin', sha256=hashlib.sha256(payload).hexdigest(),
                      encoding='f32le_fields_u32le_mask_v1')
    grid['cells_asset_v1'] = descriptor

    def attempt(name, obj, data, *, valid=False):
        d = root / name
        d.mkdir()
        (d / 'config').symlink_to(bench.REPO / 'config', target_is_directory=True)
        (d / 'fields.bin').write_bytes(data)
        options = profile(objects, thermal_volume_v1=obj)
        options['surface_path_v1']['max_depth'] = 1
        options['surface_path_v1']['materials'][0]['reflectance'] = [[380, 0], [780, 0]]
        scene = save_profile(bench.scene_root(objects), options)
        # The saved spruce route also applies authored scene tables before
        # rendering. Exercise that nested import with the spectral profile.
        scene['extensions']['ray_tracing']['authoring'] = {'object_materials': []}
        (d / 'scene.json').write_text(json.dumps(scene))
        q = dict(view, scene={'runtime_scene_path': 'scene.json'}, output={'root': 'output', 'overwrite': False})
        (d / 'request.json').write_text(json.dumps(q))
        for operation in (('preflight', 'render') if valid else ('preflight',)):
            result = subprocess.run([str(cli), '--request', 'request.json', '--' + operation,
                '--summary', operation + '.json', '--summary-file-only'], cwd=d, capture_output=True, timeout=90)
            assert (result.returncode == 0) == valid, (name, operation, result.stdout, result.stderr)
        if not valid:
            assert not (d / 'output').exists()
            return
        for filename in ('preflight.json', 'render.json'):
            report = json.loads((d / filename).read_text())
            volume = report['spectral_transport']['thermal_volume']
            assert volume['cells_asset_sha256'] == descriptor['sha256']
            assert volume['cells_asset_bytes'] == len(payload)
            assert volume['dimensions'] == [48, 2, 2]
        assert max_relative_error(probe(report), reference) < 1e-10

    attempt('sealed-grid', grid, payload, valid=True)
    attempt('changed-bytes', grid, payload[:-8] + struct.pack('<fI', 301, 0))
    attempt('truncated-grid', grid, payload[:-1])
    attempt('trailing-byte', grid, payload + b'\x00')
    attempt('bad-mask', grid | {'cells_asset_v1': descriptor | {'sha256':
        hashlib.sha256(payload[:-4] + struct.pack('<I', 2)).hexdigest()}}, payload[:-4] + struct.pack('<I', 2))
    nonfinite = payload[:-8] + struct.pack('<fI', math.nan, 0)
    attempt('nonfinite-cell', grid | {'cells_asset_v1': descriptor | {'sha256':
        hashlib.sha256(nonfinite).hexdigest()}}, nonfinite)
    attempt('escaping-path', grid | {'cells_asset_v1': descriptor | {'path': '../sealed-grid/fields.bin'}}, payload)
    attempt('oversized-axis', grid | {'dimensions': [65, 1, 1]}, payload)
    attempt('dual-storage', grid | {'cells': []}, payload)
    print('PASS digest-bound 48-cell grid, inline radiometric parity, bounded admission and corrupt input refusal')


def qualify_slab(root, cli):
    root.mkdir(parents=True)
    view = camera((.02, 0, 0), (1, 0, 0))
    room = [plane('dark-back', 2)]
    spectrum = xyz_reference(1800,1)
    volume = box((.3,-.4,-.4),(1.3,.4,.4), [[1.2,0,.4,1800,False]])
    actual, report = render(root,cli,'visible-slab',view,room,volume)
    expected = scale_xyz(spectrum,.4*factor(1.2,1))
    assert max_relative_error(actual,expected)<.002,(actual,expected)
    assert report['thermal_volume']['camera_or_delta_emission_events']==8192
    assert report['thermal_volume']['scattering_events']==0
    assert report['film_components_xyz']['volume']==[0,0,0]
    assert report['film_components_xyz']['direct']==report['film_components_xyz']['total']
    assert all(source['id']!='compat_scene_light' for source in report['sources'])

    repeat = box((.3,-.4,-.4),(1.3,.4,.4), volume['cells']*16, (4,2,2))
    tiled, _ = render(root,cli,'visible-refined',view,room,repeat)
    assert max_relative_error(tiled,actual)<1e-13,(tiled,actual)
    no_extinction = copy.deepcopy(volume)
    no_extinction['cells'][0][0]=0
    thin, _ = render(root,cli,'visible-zero-extinction',view,room,no_extinction)
    assert max_relative_error(thin,scale_xyz(spectrum,.4))<.002

    layered = box((.3,-.4,-.4),(1.3,.4,.4),
                  [[1,0,.4,1500,False],[.2,0,.3,1800,False]], (2,1,1))
    layers,_=render(root,cli,'visible-two-layers',view,room,layered)
    layer_reference=sum_xyz(scale_xyz(xyz_reference(1500,1),.4*factor(1,.5)),
                           scale_xyz(spectrum,math.exp(-.5)*.3*factor(.2,.5)))
    assert max_relative_error(layers,layer_reference)<.002,(layers,layer_reference)
    back_view = camera((1.6,0,0),(.3,0,0))
    reverse,_=render(root,cli,'visible-reversed-layers',back_view,room,layered)
    reversed_reference=sum_xyz(scale_xyz(xyz_reference(1500,1),math.exp(-.1)*.4*factor(1,.5)),
                               scale_xyz(spectrum,.3*factor(.2,.5)))
    assert max_relative_error(reverse,reversed_reference)<.002,(reverse,reversed_reference)

    masked=copy.deepcopy(layered)
    masked['cells'][0]=[0,0,0,300,True]
    result,report=render(root,cli,'visible-masked-cell',view,room,masked)
    assert report['thermal_volume']['masked_cells']==1
    assert max_relative_error(result,scale_xyz(spectrum,.3*factor(.2,.5)))<.002
    clipped,_=render(root,cli,'visible-wall-clips-emission',view,[plane('cut',.55),*room],volume)
    assert max_relative_error(clipped,scale_xyz(spectrum,.4*factor(1.2,.25)))<.002
    blocked,_=render(root,cli,'visible-wall-blocks-all',view,[plane('front',.23),*room],volume)
    assert blocked==[0,0,0]

    smooth = copy.deepcopy(volume)
    smooth['sampling']='cell_centered_trilinear'
    smoothed, smooth_report = render(root,cli,'visible-smooth-uniform',view,room,smooth)
    assert max_relative_error(smoothed,actual)<1e-13
    assert smooth_report['thermal_volume']['sampling']=='cell_centered_trilinear'
    smooth['cells'] = [[0,0,.3,1800,False],[0,0,.7,1500,False]]
    smooth['dimensions'] = [2,1,1]
    interpolated, _ = render(root,cli,'visible-smooth-spectral-transfer',view,room,smooth)
    wanted = sum_xyz(scale_xyz(spectrum,.15),scale_xyz(xyz_reference(1500,1),.35))
    assert max_relative_error(interpolated,wanted)<.002

    stripe = box((.3,-.5,-.4),(1.3,.5,.4),[[0,0,0,300,False],[0,0,1,1800,False]],(1,2,1))
    stripe['sampling']='cell_centered_trilinear'
    near = camera((.02,-.1,0),(1,-.1,0))
    far = camera((.02,.1,0),(1,.1,0))
    low,_ = render(root,cli,'visible-smooth-low',near,room,stripe)
    high,_ = render(root,cli,'visible-smooth-high',far,room,stripe)
    assert max_relative_error(low,scale_xyz(spectrum,.3))<.002
    assert max_relative_error(high,scale_xyz(spectrum,.7))<.002
    assert max_relative_error(sum_xyz(low,high),spectrum)<.002
    stripe['cells'][0][-1]=True
    dark,_ = render(root,cli,'visible-smooth-solid',near,room,stripe)
    full,_ = render(root,cli,'visible-smooth-solid-boundary',far,room,stripe)
    assert dark==[0,0,0]
    assert max_relative_error(full,spectrum)<.002

    (root/'slab-measurements.json').write_text(json.dumps(dict(
        uniform_xyz=actual,uniform_reference_xyz=expected,refinement_xyz=tiled,
        zero_extinction_xyz=thin,layered_xyz=layers,layered_reference_xyz=layer_reference,
        reverse_xyz=reverse,reverse_reference_xyz=reversed_reference,
        masked_xyz=result,clipped_xyz=clipped,blocked_xyz=blocked,
    ),indent=2)+'\n')
    print('PASS camera slab, two-layer/reversed transfer, zero extinction, refinement, trilinear conservation, mask and wall clipping')


def smoke_fixture(scattering=50):
    grid=box((.005,-.002,-.002),(.015,.002,.002), [[5,scattering,0,300,False]],g=.2)
    wall=plane('dark-back',.017,width=.03,height=.03)
    patch=bench.plane('hot-patch',(.01,-.006,0),(0,0,1),(1,0,0),(0,1,0),.0032,.0032)
    panel=dict(object_id='hot-patch',temperature_k=1800,emissivity=.8)
    sphere=ember((.0104,.006,0),radius=.0003)
    view=camera((.001,0,0),(.02,0,0))
    barrier=bench.plane('barrier',(.01,.004,0),(1,0,0),(0,0,1),(0,-1,0),.06,.04)
    return grid,wall,patch,panel,sphere,view,barrier


def qualify_smoke(root,cli):
    root.mkdir(parents=True)
    grid,wall,patch,panel,sphere,view,barrier=smoke_fixture()
    surface,surface_report=render(root,cli,'visible-smoke-surface',view,[wall,patch],grid,
                                  surface_emission_v1=panel)
    particle,particle_report=render(root,cli,'visible-smoke-ember',view,[wall],grid,
                                    ember_sphere_v1=sphere)
    for values,report in ((surface,surface_report),(particle,particle_report)):
        assert values[1]>0 and report['thermal_volume']['scattering_events']>0
        assert report['film_components_xyz']['direct']==[0,0,0]
        assert report['film_components_xyz']['volume']==values
    assert surface_report['sources'][0]['id']=='hot-patch'
    assert particle_report['sources'][0]['id']==sphere['id']

    both,both_report=render(root,cli,'visible-smoke-both',view,[wall,patch],grid,
                              surface_emission_v1=panel,ember_sphere_v1=sphere)
    assert max_relative_error(both,sum_xyz(surface,particle))<.12,(both,surface,particle)
    assert len(both_report['sources'])>=2
    occluded,_=render(root,cli,'visible-smoke-ember-blocked',view,[wall,barrier],grid,
                      ember_sphere_v1=sphere)
    assert occluded==[0,0,0]

    diluted=copy.deepcopy(grid)
    diluted['cells'][0][1]=15
    light_smoke,_=render(root,cli,'visible-diluted-smoke',view,[wall],diluted,ember_sphere_v1=sphere)
    assert 0<light_smoke[1]<particle[1]
    absorbing=copy.deepcopy(grid)
    absorbing['cells'][0]=[60,0,0,300,False]
    dark,_=render(root,cli,'visible-absorption-only-smoke',view,[wall],absorbing,ember_sphere_v1=sphere)
    assert dark==[0,0,0]

    through=ember((.02,0,0),radius=.0003)
    visible_ember,readout=render(root,cli,'visible-ember-through-medium',view,[plane('back',.025)],
                                 absorbing,ember_sphere_v1=through)
    expected=scale_xyz(xyz_reference(1800,.8),math.exp(-60*.01))
    assert max_relative_error(visible_ember,expected)<.002
    assert readout['termination']['source_hit']==8192

    smooth_absorber = copy.deepcopy(absorbing)
    smooth_absorber.update(sampling='cell_centered_trilinear', dimensions=[2,1,1],
                           cells=[[20,0,0,300,False],[100,0,0,300,False]])
    smooth_transmitted,_=render(root,cli,'visible-ember-through-smooth-medium',view,
                                [plane('back',.025)],smooth_absorber,ember_sphere_v1=through)
    assert max_relative_error(smooth_transmitted,visible_ember)<1e-13

    smooth_smoke=copy.deepcopy(grid)
    smooth_smoke.update(sampling='cell_centered_trilinear',dimensions=[2,1,1],
                        cells=[[5,20,0,300,False],[5,80,0,300,False]])
    lit_smoke,smooth_report=render(root,cli,'visible-smooth-smoke-ember',view,[wall],
                                  smooth_smoke,ember_sphere_v1=sphere)
    blocked_smoke,_=render(root,cli,'visible-smooth-smoke-blocked',view,[wall,barrier],
                           smooth_smoke,ember_sphere_v1=sphere)
    assert lit_smoke[1]>0 and smooth_report['thermal_volume']['scattering_events']>0
    assert blocked_smoke==[0,0,0]

    (root/'smoke-measurements.json').write_text(json.dumps(dict(
        surface_xyz=surface,ember_xyz=particle,both_xyz=both,ember_blocked_xyz=occluded,
        lower_scattering_xyz=light_smoke,absorbing_only_xyz=dark,
        transmitted_ember_xyz=visible_ember,transmitted_ember_reference_xyz=expected,
    ),indent=2)+'\n')
    print('PASS surface and ember light nonemissive smoke, wall occlusion, density response, and constant/trilinear ember attenuation')


def volume_factor(lower,upper):
    # Lambertian receiver at the origin facing +X. Independently integrate
    # the volume-point formulation, including the solid-angle jacobian.
    n=28
    h=[(b-a)/n for a,b in zip(lower,upper)]
    total=0.
    for i in range(n):
        x=lower[0]+(i+.5)*h[0]
        for j in range(n):
            y=lower[1]+(j+.5)*h[1]
            for k in range(n):
                z=lower[2]+(k+.5)*h[2]
                total+=x/(x*x+y*y+z*z)**1.5
    return .75 * math.prod(h) * total / math.pi


def qualify_flame(root,cli):
    root.mkdir(parents=True)
    view=camera((.3,0,0),(0,0,0))
    objects=[plane('receiver',0,facing=1)]
    lower=(.8,-.22,-.16)
    upper=(1.2,.22,.16)
    grid=box(lower,upper,[[0,0,.6,1800,False]]*8,(2,2,2))
    light,report=render(root,cli,'flame-lights-receiver',view,objects,grid)
    expected=scale_xyz(xyz_reference(1800,1),.6*volume_factor(lower,upper))
    assert max_relative_error(light,expected)<.05,(light,expected)
    details=report['thermal_volume']
    assert details['light_samples']==8192 and details['light_contributions']>0
    assert details['camera_or_delta_emission_events']==0
    assert [source['id'] for source in report['sources']]==['flame']
    with_continuation,_=render(root,cli,'flame-with-bsdf-continuation',view,objects,grid,depth=2)
    assert with_continuation==light, (with_continuation,light)
    blocked,_=render(root,cli,'flame-behind-wall',view,[*objects,plane('blocker',.5)],grid)
    assert blocked==[0,0,0]
    off=copy.deepcopy(grid)
    for cell in off['cells']:
        cell[2]=0
    dark,_=render(root,cli,'flame-emission-off',view,objects,off)
    assert dark==[0,0,0]

    # Same box, disjoint cold scattering and hot emitting layers on Y.
    turns=box((.005,-.003,-.003),(.015,.009,.003),
              [[5,50,0,300,False],[0,0,0,300,False],[5,0,45,1800,False]],(1,3,1),g=.2)
    along=camera((.001,0,0),(.02,0,0))
    wall=plane('dark-back',.017,width=.03,height=.03)
    lit,report=render(root,cli,'visible-flame-lights-smoke',along,[wall],turns)
    assert lit[1]>0 and report['film_components_xyz']['volume']==lit
    assert report['thermal_volume']['camera_or_delta_emission_events']==0
    assert report['thermal_volume']['light_contributions']>0
    barrier=bench.plane('barrier',(.01,.003,0),(1,0,0),(0,0,1),(0,-1,0),.06,.04)
    shadow,_=render(root,cli,'visible-flame-smoke-shadow',along,[wall,barrier],turns)
    assert shadow==[0,0,0]

    retained=copy.deepcopy(grid)
    retained.update(temperature_provenance='physics_sim',source_time_us=1320000,
                    checkpoint_sha256='ab'*32)
    accepted, report=render(root,cli,'accepted-reacting-volume',view,objects,retained)
    assert accepted == light
    assert report['thermal_volume']['temperature_provenance']=='physics_sim'
    assert report['thermal_volume']['source_time_us']==1320000
    assert report['thermal_volume']['checkpoint_sha256']=='ab'*32
    assert report['sources'][-1]['provenance']=='physics_sim'
    assert report['sources'][-1]['checkpoint_sha256']=='ab'*32

    for name, mutate in (
        ('unbound-physics-temperature',lambda v:v.update(temperature_provenance='physics_sim')),
        ('authored-with-source-time',lambda v:v.update(source_time_us=1320000)),
        ('invalid-physics-digest',lambda v:v.update(temperature_provenance='physics_sim',
            source_time_us=1320000,checkpoint_sha256='not-a-digest')),
        ('unsupported-sampling',lambda v:v.update(sampling='arbitrary')),
        ('number-mask',lambda v:v['cells'][0].__setitem__(4,0)),
        ('masked-emission',lambda v:v['cells'][0].__setitem__(4,True)),
        ('missing-temperature-provenance',lambda v:v.pop('temperature_provenance')),
        ('dimension-mismatch',lambda v:v.update(dimensions=[2,2,3])),
        ('reversed-bounds',lambda v:v.update(bounds_max_m=[0,0,0])),
        ('colliding-source-id',lambda v:v.update(id='receiver')),
    ):
        invalid=copy.deepcopy(grid)
        mutate(invalid)
        options=profile(objects,thermal_volume_v1=invalid)
        run(root,cli,'refuse-'+name,view,save_profile(bench.scene_root(objects),options),
            valid=False,render=False)

    (root/'flame-measurements.json').write_text(json.dumps(dict(
        receiver_xyz=light,receiver_reference_xyz=expected,continuation_xyz=with_continuation,
        receiver_shadow_xyz=blocked,off_xyz=dark,flame_lit_smoke_xyz=lit,flame_smoke_shadow_xyz=shadow,
    ),indent=2)+'\n')
    print('PASS flame lights diffuse receiver and smoke, independent volume integral, disjoint BSDF estimator, shadows and strict admission')


if __name__=='__main__':
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument('--cli',type=Path,required=True)
    args.add_argument('--output',type=Path,required=True)
    args.add_argument('--stage',choices=('slab','smoke','flame','reacting','visible-gas','asset','all'),default='all')
    q=args.parse_args()
    if q.stage in ('slab','all'):
        qualify_slab(q.output.resolve()/'slab',q.cli.resolve())
    if q.stage in ('smoke','all'):
        qualify_smoke(q.output.resolve()/'smoke',q.cli.resolve())
    if q.stage in ('flame','all'):
        qualify_flame(q.output.resolve()/'flame',q.cli.resolve())
    if q.stage in ('reacting','all'):
        qualify_reacting_optics(q.output.resolve()/'reacting',q.cli.resolve())
    if q.stage in ('visible-gas','all'):
        qualify_visible_gas(q.output.resolve()/'visible-gas',q.cli.resolve())
    if q.stage in ('asset','all'):
        qualify_asset(q.output.resolve()/'asset',q.cli.resolve())
