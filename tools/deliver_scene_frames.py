#!/usr/bin/env python3
"""Plan pinned RGB delivery or an explicit native glass derivative. Add --render for a verified MOV and --mp4 for a viewing copy."""
import argparse
from contextlib import redirect_stdout
from fractions import Fraction
import json
from pathlib import Path
import subprocess

import pinned_render_context as contexts
from pinned_surface_history import identity
from pinned_exact_reuse import ExactReuse
from pinned_placement_material import COUPLED, WITH_PLAIN
from pinned_graph_history import baked_history_identity
from pinned_material_shots import ratio, verify_presentation
from render_range_video import RANGE_PROFILES, deliver
from render_scene_frames import digest, main as run_range, projection_arguments
from pinned_glass_delivery import plan_projection, confirm_projection
from sequence_encoder import probe_encoder
from spectral_scene_inputs import Observations, read_strict, require


def arguments():
    controls = argparse.ArgumentParser(add_help=False)
    projection_arguments(controls)
    parser = argparse.ArgumentParser(description=__doc__,parents=[controls],allow_abbrev=False)
    parser.add_argument('--mode', choices=('glass_studio','disney_v3_spectral'),
                        help='opt in to a derivative, default preserves the pinned RGB request')
    parser.add_argument('--replace-inspection', action='store_true',
                        help='allow a derivative to discard non-camera RGB inspection settings')
    parser.add_argument('--size',nargs=2,type=int,metavar=('WIDTH','HEIGHT'))
    parser.add_argument('--start',type=int)
    parser.add_argument('--count',type=int)
    parser.add_argument('source', type=Path, help='trusted local bake receipt.json, or pinned frames.json or its directory')
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True, help='new external directory, including for preflight')
    parser.add_argument('--frames-pin', help='independent frames.json SHA-256, required without a trusted receipt')
    parser.add_argument('--receipt-pin', help='optional independent SHA-256 of the selected bake receipt')
    parser.add_argument('--plan-pin', help='optional independent bake plan SHA-256 for receipt input')
    parser.add_argument('--rate', help='playback fps, required only without presentation.rate')
    parser.add_argument('--macro-parent', nargs=2, metavar=('DIRECTORY','PIN'))
    parser.add_argument('--render', action='store_true', help='render all addresses and verify lossless movie.mov')
    parser.add_argument('--reuse-exact', action='store_true',
                        help='preflight every indexed Disney V2 address, copy exact holds within this run (v3)')
    parser.add_argument('--mp4', action='store_true', help='also preflight or deliver H.264 movie.mp4')
    contexts.arguments(parser)
    args = parser.parse_args()
    return args,{k:getattr(args,k) for k,v in vars(controls.parse_args([])).items() if getattr(args,k) is not v}


def source(args):
    path = args.source.absolute()
    if path.name=='receipt.json' and not path.is_dir():
        base = path.parent.resolve(strict=True)
        receipt, plan, frames = (base/name for name in ('receipt.json','plan.json','range/frames.json'))
        for item in (receipt,plan,frames):
            require(item.resolve(strict=True)==item and item.is_file(), f'expected regular local file {item.name}')
        seal = digest(receipt)
        require(args.receipt_pin in (None,seal), 'wrong bake receipt pin')
        doc = read_strict(receipt.read_bytes())
        require(doc['schema']=='scene_sequence_bake/v1' and digest(receipt)==seal, 'wrong or changed bake receipt')
        require(digest(plan)==doc['plan_pin'] and args.plan_pin in (None,doc['plan_pin']), 'wrong bake plan pin')
        require(args.frames_pin in (None,doc['frames_pin']), 'conflicting frames pin')
        return frames.parent, base, dict(receipt_sha256=seal,plan_pin=doc['plan_pin'],frames_pin=doc['frames_pin'])
    require(args.plan_pin is None and args.receipt_pin is None and args.frames_pin,
            'supply --frames-pin for a direct range and --plan-pin or --receipt-pin only with a receipt')
    path = path.resolve(strict=True)
    root = path.parent if path.name=='frames.json' and path.is_file() else path
    require(root.is_dir() and (root/'frames.json').is_file(), 'expected range directory or frames.json')
    return root, root, dict(frames_pin=args.frames_pin)


def check_bake(base, obs, settings):
    # Never follow paths from the plan. Only compare known bindings to locally sealed inputs.
    receipt = read_strict((base/'receipt.json').read_bytes())
    plan = read_strict((base/'plan.json').read_bytes())
    files = obs.report['files']
    for key,name in dict(source='scenes/source.json',material_pin='material.json',composition_pin='parent.json',
                         map_pin='composition.json',placement_pin='poses/recording.json').items():
        if key in receipt:
            require(receipt[key]==files[name], f'stale bake {key}')
    camera = receipt.get('camera',{})
    if 'rate' in camera:
        require(ratio(camera['rate'])==Fraction(settings['rate']), 'stale bake rate')
    if 'frames' in camera:
        require(type(camera['frames']) is int and camera['frames']==settings['count'], 'stale bake count')
    composition = (obs.report.get('origin') or {}).get('composition')
    if composition or plan.get('profile') in (COUPLED,WITH_PLAIN):
        require(composition and plan.get('profile')==composition['profile'] in (COUPLED,WITH_PLAIN)
                and ('plain_motion' in plan)==('plain_motion' in composition)
                and plan.get('plain_motion')==composition.get('plain_motion'), 'stale bake composition profile or motion')
        require(plan['pin']==files['scenes/source.json'] and plan['placement_pin']==files['poses/recording.json']
                and baked_history_identity(plan['history'])==files['graph_keys.json'], 'stale bake plan source or history')
        mapping = plan['mapping']
        if isinstance(mapping,dict):
            require(set(mapping)=={'hold'}, 'expected one compact hold')
            rows = read_strict(obs.path('composition.json').read_bytes())
            hold = identity(mapping['hold'])
            require(isinstance(rows,list) and len(rows)==settings['count']
                    and all(identity(row)==hold for row in rows), 'stale expanded hold')
        else:
            require(isinstance(mapping,list) and identity(mapping)==files['composition.json'], 'stale bake plan mapping')
        require(Fraction(plan['fps'])==Fraction(settings['rate']) and plan['size']==settings['size'],
                'stale bake plan rate or dimensions')


def settings(obs, rate):
    report = obs.report
    count = len(report['frames'])
    require(0<count<=1000000, 'expected 1 to 1000000 addresses for movie verification')
    if 'presentation' in report:
        verify_presentation(report)
        declared = ratio(report['presentation']['rate'])
        require(rate is None or rate==declared, 'conflicting --rate and presentation.rate')
        rate = declared
    require(rate is not None, 'no presentation.rate, supply playback --rate independently of observation times')
    require(rate>0 and max(rate.numerator,rate.denominator)<=2147483647, 'invalid playback rate')
    first = None
    addresses = set()
    for i,row in enumerate(report['frames']):
        require(type(row['index']) is int and row['index']==i and row['request'] not in addresses,
                f'wrong ordered request address at {i}')
        addresses.add(row['request'])
        _,view,origin,scene,request = obs.frame_data(i,rgb=True)
        film = request['render']
        mode = film['integrator_3d']
        require({'width','height'} <= film.keys(), 'source film dimensions required, use render_scene_frames.py for overrides')
        size = [film['width'],film['height']]
        require(all(type(n) is int and n>0 and n%2==0 for n in size), 'need positive even range dimensions')
        require(scene.get('schema_family')=='codework_scene' and scene.get('schema_variant')=='scene_runtime_v1'
                and type(scene.get('schema_version')) is int and scene['schema_version']==1,
                f'expected scene_runtime_v1 with schema version 1 at {i}')
        lighting = {k:v for k,v in view.items() if not k.startswith('camera_')}
        current = dict(mode=mode,size=size,lighting=lighting,resources=origin['resources'])
        if first is None:
            first = current
        require(identity(first)==identity(current), f'mixed integrator, size, lighting or resources at {i}')
    pixels = count*first['size'][0]*first['size'][1]
    return dict(**first,count=count,rate=str(rate),duration_s=str(count/rate),
                rate_source='presentation' if 'presentation' in report else 'explicit',
                primary_pixels=pixels,bmp_pixel_bytes=4*pixels)


def save(path, data):
    with path.open('x') as stream:
        json.dump(data,stream,indent=2,allow_nan=False)
        stream.write('\n')


def main():
    args,options = arguments()
    root, base, pins = source(args)
    args.frames_pin = pins['frames_pin']
    obs = Observations(root,args.frames_pin,digest,args.macro_parent)
    require(not args.out.is_symlink(), 'choose a new output directory, not a symlink')
    out = args.out.resolve()
    require(not out.is_relative_to(base) and (not obs.parent or not out.is_relative_to(obs.parent.root)),
            'choose an output outside the bake or observation directory and any macro parent')
    plan = settings(obs,Fraction(args.rate) if args.rate is not None else None)
    if 'receipt_sha256' in pins:
        check_bake(base,obs,plan)
    plan_projection(args,plan,options,obs,out)
    reuse = ExactReuse() if args.reuse_exact else None
    if reuse is not None:
        require(not args.mode and plan['mode']=='disney_v2','exact reuse requires source Disney V2')
        plan['reuse_exact'] = True
    context = contexts.select(args)
    cli = args.cli.resolve(strict=True)
    encoders = [('png','.mov','rgb24')]
    if args.mp4:
        encoders.append(('libx264','.mp4','yuv420p'))
    plan.update(**pins,context_pin=context['digest'],cli_sha256=digest(cli),render=args.render,
                encoders=[name for name,_,_ in encoders])
    out.mkdir(parents=True)
    save(out/'plan.json',plan)
    for name,suffix,pixels in encoders:
        probe_encoder('ffmpeg','ffprobe',name,*RANGE_PROFILES[name],suffix,pixels)
    native = out/'range'
    command = [str(root),'--cli',str(cli),'--out',str(native),'--frames-pin',args.frames_pin,
               '--count',str(plan['count']),'--size',*map(str,plan['size']),'--mode',plan['mode'],
               '--context-pin',context['digest']]
    if args.mode:
        command.extend(['--start',str(plan['start'])])
        for key,value in options.items():
            command.append('--'+key.replace('_','-'))
            if value is not True:
                command.append(str(value))
    if args.defaults_dir:
        command.extend(['--defaults-dir',str(args.defaults_dir)])
    for slot in args.material_slot or []:
        command.extend(['--material-slot',*slot])
    if args.macro_parent:
        command.extend(['--macro-parent',*args.macro_parent])
    if args.render:
        command.append('--render')
    routes = set()

    proofs = {}

    def confirm(summary, op, i, request):
        if args.mode:
            proof = confirm_projection(summary,request)
            if op=='preflight':
                proofs[i] = proof
            else:
                require(proofs[i]==proof, f'changed native projection at {i}')
        accel = summary['prepared_acceleration']
        route = accel['active_trace_route']
        require(route and route==accel['requested_trace_route'] and not accel['route_flattened_fallback_calls']
                and not accel['route_acceleration_failure_calls'] and not accel['route_parity_mismatches'],
                f'unverified native trace route at {op} {i}')
        routes.add(route)

    def fresh():
        require(source(args)==(root,base,pins) and digest(cli)==plan['cli_sha256'], 'changed bake or CLI')
        for key,value in options.items():
            if isinstance(value,Path):
                require(identity(read_strict(value.read_bytes()))==identity(plan['projection']['options'][key]),
                        f'changed {key} input')
        obs.verify()
        contexts.verify(context)

    fresh()
    with (out/'native.log').open('x') as log, redirect_stdout(log):
        try:
            pin = run_range(command,native_check=confirm,projection=plan.get('projection'),reuse=reuse)
        except SystemExit as exc:
            log.flush()
            lines = (out/'native.log').read_text().splitlines()
            reason = read_strict(lines[-1]).get('diagnostics','') if lines else ''
            raise ValueError(f'native range failed ({exc}) {reason}, inspect {out/"native.log"} and {native}') from exc
    fresh()
    inputs = read_strict((native/'inputs.json').read_bytes())
    require(inputs['cli_sha256']==plan['cli_sha256'] and inputs['render_context']==context and routes,
            'native context or binary changed')
    result = dict(plan,trace_routes=sorted(routes),preflight=True,movies={})
    if reuse is not None:
        result['launches'] = dict(preflights=len(reuse.states),distinct=len(reuse.first),
                                  renders=len(reuse.traced),copies=len(reuse.references) if args.render else 0)
    if args.mode:
        result['native_projection'] = proofs
        if args.derive_glass:
            events = (native/'events.jsonl').read_text().splitlines()
            for event in map(read_strict,events):
                if 'bindings' in event:
                    proof = proofs[event['start']]
                    proof['bindings'] = event['bindings']
                    if 'rgb_anchors' in event['bindings'].values():
                        proof['approximation'] = 'RGB transmission anchors at 450, 550 and 650 nm'
    save(out/'preflight.json',result)
    if args.render:
        require(pin and digest(native/'range.json')==pin,'missing or changed completed range')
        result['range_pin'] = pin
        for encoder,suffix,_ in encoders:
            movie = out/('movie'+suffix)
            deliver(native,movie,plan['rate'],pin,encoder)
            proof = deliver(native,movie,plan['rate'],pin,encoder,verify=True)
            result['movies'][movie.name] = dict(sha256=proof['video_sha256'],
                                               receipt_sha256=digest(out/(movie.name+'.json')))
        fresh()
        save(out/'delivery.json',result)
    print(json.dumps(result,allow_nan=False))


if __name__=='__main__':
    try:
        main()
    except (ValueError,KeyError,OSError,TypeError,AttributeError,IndexError,ArithmeticError,subprocess.SubprocessError) as exc:
        raise SystemExit(f'delivery refused: {exc}') from exc
