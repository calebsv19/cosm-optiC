#!/usr/bin/env python3
"""Physical controls for V3 thermal volume emission and illumination."""

import argparse
import copy
import json
import math
from pathlib import Path

from test_headless_spectral_thermal_snapshots import bench, camera, ember, profile, run, save_profile
from test_headless_spectral_thermal_surface import max_relative_error, probe, xyz_reference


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

    (root/'slab-measurements.json').write_text(json.dumps(dict(
        uniform_xyz=actual,uniform_reference_xyz=expected,refinement_xyz=tiled,
        zero_extinction_xyz=thin,layered_xyz=layers,layered_reference_xyz=layer_reference,
        reverse_xyz=reverse,reverse_reference_xyz=reversed_reference,
        masked_xyz=result,clipped_xyz=clipped,blocked_xyz=blocked,
    ),indent=2)+'\n')
    print('PASS camera slab, two-layer/reversed transfer, zero extinction, refinement, mask, and wall clipping')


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

    (root/'smoke-measurements.json').write_text(json.dumps(dict(
        surface_xyz=surface,ember_xyz=particle,both_xyz=both,ember_blocked_xyz=occluded,
        lower_scattering_xyz=light_smoke,absorbing_only_xyz=dark,
        transmitted_ember_xyz=visible_ember,transmitted_ember_reference_xyz=expected,
    ),indent=2)+'\n')
    print('PASS surface and ember light nonemissive smoke, wall occlusion, density response, and visible ember attenuation')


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

    for name, mutate in (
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
    args.add_argument('--stage',choices=('slab','smoke','flame','all'),default='all')
    q=args.parse_args()
    if q.stage in ('slab','all'):
        qualify_slab(q.output.resolve()/'slab',q.cli.resolve())
    if q.stage in ('smoke','all'):
        qualify_smoke(q.output.resolve()/'smoke',q.cli.resolve())
    if q.stage in ('flame','all'):
        qualify_flame(q.output.resolve()/'flame',q.cli.resolve())
