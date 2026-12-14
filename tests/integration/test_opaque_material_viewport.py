"""Compare CLI swatches, native viewport samples and V3 single-bounce probes on one saved scene.

Run prepare ROOT, then scene_editor_workspace_visual_test ROOT ROOT/scene.json
--opaque-preview, then compare ROOT --renderer RENDER_CLI --swatch-cli SWATCH_CLI. Use absolute paths for ROOT.
Prepare a second root with --meshes and run the same editor probe to compare the
prepared mesh samples with the planes in viewport.csv.
"""
import argparse
import copy
import csv
import json
import math
import os
from pathlib import Path
import subprocess

from test_headless_spectral_surface_path import cie
from spectral_room_testbench import bmp_rgba, plane, scene_root, v

REPO = Path(__file__).resolve().parents[2]
CASES = [(0, .35), (.04, .35), (.09, .35), (.04, .65), (.09, .65)]
LIGHT = [-.365148, -.182574, .912871]


def prepare(out, meshes):
    runtime = out / 'data/runtime'
    runtime.mkdir(parents=True)
    (out / 'config').symlink_to(REPO / 'config')
    (runtime / 'animation_config.json').write_text(json.dumps(dict(
        editorMode=1, spaceMode=1, windowWidth=1280, windowHeight=800,
        inputRoot=str(REPO / 'config'), outputRoot=str(runtime))))
    (runtime / 'scene_config.json').write_text('{"window":{"width":1280,"height":800}}')
    objects, rows = [], []
    for i, (f0, rough) in enumerate(CASES):
        name = f'swatch_{i}'
        objects.append(plane(name, (i*1.5, 0, 0), (1,0,0), (0,1,0), (0,0,1), 1, 1))
        graph = dict(version=1, color_space='linear', required_capability='optic.surface_graph_v1',
                     nodes=[dict(id='enamel', kind='color', value=[.03,.12,.06]),
                            dict(id='rough', kind='scalar', value=rough),
                            dict(id='coat', kind='scalar', value=f0)],
                     outputs=dict(base_color='enamel', roughness='rough', dielectric_f0='coat'))
        rows.append(dict(object_id=name, surface_graph=graph))
    scene = scene_root(objects)
    scene['extensions'] = {'ray_tracing': {'authoring': {'object_materials': rows}}}
    if meshes:
        fixture=REPO/'tests/fixtures/mesh_asset_runtime_spheres'
        template=json.loads((fixture/'scene_runtime.json').read_text())
        sphere=next(o for o in template['objects'] if o['object_id']=='obj_sphere_high')
        scene['materials']=template['materials']
        (out/'assets').symlink_to(fixture/'assets')
        for i,plane_object in enumerate(scene['objects']):
            obj=copy.deepcopy(sphere)
            obj['object_id']=plane_object['object_id']
            obj['transform'].update(position=v(i*1.5,0,0),scale=v(.60,.60,.60))
            scene['objects'][i]=obj
    (out / 'scene.json').write_text(json.dumps(scene, indent=2))


def display(value):
    value = max(0, min(1, value))
    return round(255*(12.92*value if value <= .0031308 else 1.055*value**(1/2.4)-.055))


def swatch_sample(out, cli, index, angle):
    request = dict(schema='ray_tracing_material_preview_request_v1', runtime_scene_path='scene.json',
                   object_id=f'swatch_{index}', width=129, height=129, view_angle_deg=angle,
                   output_path=f'cli-{index}-{angle}.bmp', summary_path='swatch-summary.json')
    request_path = out / 'swatch-request.json'
    request_path.write_text(json.dumps(request))
    subprocess.run([cli, '--request', request_path], cwd=out, check=True, stdout=subprocess.DEVNULL,
                   env=dict(os.environ, RAY_TRACING_PROGRAM_ROOT=str(out)))
    variant = json.loads((out/'swatch-summary.json').read_text())['variants'][0]
    assert variant['shading']=='authored_coating_viewport_light' and variant['dielectric_f0']==CASES[index][0]
    w,h,pixels = bmp_rgba(out/request['output_path'])
    center = 4*((h//2)*w+w//2)
    return list(pixels[center:center+3])


def compare(out, renderer, swatch_cli):
    # At these wavelengths optiC's RGB basis reproduces each graph channel.
    # Convert integrated cap radiance to the viewport's unit-direction response.
    omega = 2*math.pi*(1-math.cos(math.radians(1)))
    results = []
    for sample in csv.DictReader((out/'viewport.csv').read_text().splitlines()):
        i, angle = int(sample['object']), int(sample['angle'])
        a = math.radians(angle)
        vp = [int(sample[key]) for key in 'rgb']
        swatch = swatch_sample(out, swatch_cli, i, angle) if swatch_cli else None
        if swatch_cli:
            assert swatch == vp, (i, angle, swatch, vp)
        traced = []
        linear = []
        for nm in (610, 545, 455):
            path = dict(samples=4096, max_depth=1, seed=19,
                        light=dict(type='sky_cap', axis=LIGHT, half_angle_deg=1,
                                   spectrum=dict(lines=[[nm,1]])),
                        probes=[dict(name='center', x=0, y=0)])
            q = dict(schema_version='ray_tracing_agent_render_request_v2',
                     scene=dict(runtime_scene_path='scene.json'),
                     render=dict(integrator_3d='disney_v3_spectral', width=1, height=1),
                     inspection=dict(camera_position=v(i*1.5+math.sin(a),0,math.cos(a)),
                                     camera_look_at=v(i*1.5,0,0), camera_zoom=1000),
                     spectral=dict(surface_path_v1=path), output=dict(root='ray', overwrite=True))
            (out/'request.json').write_text(json.dumps(q))
            subprocess.run([renderer,'--request','request.json','--render','--summary','ray.json',
                            '--summary-file-only'], cwd=out, check=True, stdout=subprocess.DEVNULL,
                           env=dict(os.environ,RAY_TRACING_PROGRAM_ROOT=str(out)))
            receipt = json.loads((out/'ray.json').read_text())
            y = receipt['spectral_surface_path']['probes'][0]['total_xyz'][1]
            linear.append(2*y/(omega*cie(nm)[1]))
            traced.append(display(linear[-1]))
        results.append(dict(f0=CASES[i][0],roughness=CASES[i][1],view_deg=angle,
                            viewport=vp,swatch_cli=swatch,v3=traced,v3_linear=linear))
    (out/'comparison.json').write_text(json.dumps(results,indent=2))
    assert len(results)==len(CASES)*5
    worst = max(abs(a-b) for row in results for a,b in zip(row['viewport'],row['v3']))
    print(f'{len(results)} angles/material combinations, {3*len(results)} channels, maximum difference {worst}/255')
    assert worst <= 2, results


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('operation', choices=['prepare','compare'])
    parser.add_argument('root', type=Path)
    parser.add_argument('--renderer', type=Path)
    parser.add_argument('--swatch-cli', type=Path)
    parser.add_argument('--meshes',action='store_true')
    args=parser.parse_args()
    if args.operation=='prepare':
        prepare(args.root.resolve(), args.meshes)
    else:
        compare(args.root.resolve(), args.renderer.resolve(), args.swatch_cli.resolve() if args.swatch_cli else None)
