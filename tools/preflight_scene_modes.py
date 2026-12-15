#!/usr/bin/env python3
"""Compare native preflight receipts for one address. Never starts a render."""
import argparse
import pinned_render_context as contexts
import json
from pathlib import Path
import subprocess
import sys

from render_scene_frames import digest
from spectral_scene_inputs import PINNED_RGB, Observations, read_strict, require


def probe(args, mode, folder, projected):
    command = [sys.executable, '-B', Path(__file__).with_name('render_scene_frames.py'),
               args.scene, '--cli', args.cli, '--mode', mode, '--size', *map(str,args.size),
               '--start', str(args.frame), '--out', folder]
    if mode=='glass_studio':
        if args.studio_passes:
            command.extend(['--studio-passes', str(args.studio_passes)])
        if args.studio_shadow_mode:
            command.extend(['--studio-shadow-mode',args.studio_shadow_mode])
        if args.studio_environment:
            command.extend(['--studio-environment',args.studio_environment])
        if args.studio_spheres:
            command.extend(['--studio-spheres',args.studio_spheres])
    if args.macro_parent:
        command.extend(['--macro-parent', *args.macro_parent])
    if args.frames_pin:
        command.extend(['--frames-pin', args.frames_pin, '--context-pin', args.context['digest']])
        for key, name in args.material_slot or []:
            command.extend(['--material-slot', key, name])
        if args.defaults_dir:
            command.extend(['--defaults-dir', args.defaults_dir])
    if args.inspection:
        command.extend(['--inspection', args.inspection])
    if projected:
        command.append('--derive-glass')
        if args.rgb_anchors:
            command.append('--rgb-anchors')
    result = subprocess.run(command, capture_output=True, text=True)
    row = dict(mode=mode, projected=projected, directory=folder.name, exit=result.returncode,
               admitted=False, approximations=[])
    events = folder/'events.jsonl'
    entries = [json.loads(line) for line in events.read_text().splitlines()] if events.exists() else []
    attempt = next((e for e in entries if e.get('operation')=='preflight'), None)
    origin = next((e for e in entries if e.get('origin')), None)
    if origin:
        row['origin'] = origin['origin']
    if not attempt:
        row.update(stage='helper',reason=result.stderr.strip()[-1500:] or 'missing preflight receipt')
        return row
    row.update(stage='native',request_sha256=attempt['request_sha256'])
    if result.returncode:
        row['reason'] = attempt.get('diagnostics') or result.stderr.strip()[-1500:] or 'preflight failed'
        return row
    if args.context:
        require(attempt.get('context_sha256') == args.context['digest']
                and read_strict((folder/'inputs.json').read_text())['render_context'] == args.context,
                'mode probe used different pinned defaults')
        row['context_sha256'] = args.context['digest']
    if 'summary' not in attempt:
        row.update(stage='receipt',reason='missing native summary')
        return row
    proof = read_strict((folder/attempt['summary']).read_text())
    inspection = proof['inspection']
    studio = mode=='glass_studio'
    row.update(integrator=proof['integrator_3d'], preset=inspection['preset'],
               camera=proof['evaluated_camera'], summary=attempt['summary'])
    if (not proof['route_native_3d'] or row['integrator']!=('direct_light' if studio else mode)
            or row['preset']!=('glass_studio' if studio else 'none') or not row['camera']['valid']
            or proof['rendered_frames'] or proof['frames_rendered']):
        row.update(stage='receipt',reason='requested native route, camera or preflight status not confirmed')
        return row
    if args.frames_pin and mode in PINNED_RGB:
        row['pinned_rgb'] = dict(inspection='source', frame_count=1,
                                 resources=proof['resources'], diagnostics=proof['diagnostics'])
    if projected and 'spectral_transport' not in proof:
        row.update(stage='receipt',reason='missing projected spectral transport')
        return row
    if studio:
        for key,model in [('studio_shadow_mode','studio_shadow_model'),
                          ('studio_environment','studio_environment_model'),('studio_spheres','studio_geometry')]:
            if key in inspection:
                row[key]=inspection[key]
                row['approximations'].append(inspection[model])
        row['budget'] = inspection['glass_studio']
        row['approximations'].append(row['budget']['approximation'])
    elif 'spectral_transport' in proof:
        transport = proof['spectral_transport']
        row['transport'] = transport['route']
        if projected:
            request = read_strict((folder/f'request_{args.frame}.json').read_text())
            rows = request['spectral']['surface_path_v1']['materials']
            glass = transport.get('smooth_glass', {})
            actual = [x['object_id'] for x in glass.get('objects',[])] or [glass.get('glass_id')]
            if actual != [x['object_id'] for x in rows if x['model']=='smooth_glass']:
                row.update(stage='receipt',reason='projected glass IDs do not match native receipt')
                return row
            row['bindings'] = next(e['bindings'] for e in entries if 'bindings' in e)
            if 'rgb_anchors' in row['bindings'].values():
                row['approximations'].append('RGB transmission anchors at 450, 550 and 650 nm')
            row['native_receivers'] = [x['object_id'] for x in proof['object_audit']
                                       if x['object_id'] not in row['bindings']]
            if row['native_receivers']:
                row['approximations'].append('Native opaque RGB basis for unlisted receivers')
        else:
            row['material_representation'] = transport.get('material_representation')
            if row['material_representation']=='native_rgb_basis_approximation':
                row['approximations'].append('Native RGB basis for spectral material response')
    else:
        row['approximations'].append('Preflight alone does not establish glass transmission or spectral parity')
    row.update(admitted=True,reason=proof['diagnostics'])
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scene',type=Path)
    parser.add_argument('--cli',required=True,type=Path)
    parser.add_argument('--out',required=True,type=Path)
    parser.add_argument('--size',nargs=2,type=int,default=None)
    parser.add_argument('--frame',type=int,default=0)
    parser.add_argument('--frames-pin')
    parser.add_argument('--inspection',type=Path,help='camera-only inspection JSON')
    parser.add_argument('--studio-passes', type=int, choices=(1,2,3,4))
    parser.add_argument('--studio-shadow-mode', choices=('stable_disk','stable_chord'),
                        help='fixed sphere lamp samples, optional measured glass chords for straight shadows')
    parser.add_argument('--studio-environment',type=Path,help='gradient and card profile for glass_studio only')
    parser.add_argument('--studio-spheres',type=Path,help='analytic sphere map for glass_studio only')
    parser.add_argument('--modes',nargs='+',default=['direct_light','glass_studio','disney_v2','disney_v3_spectral'])
    parser.add_argument('--derive-glass',action='store_true',help='also test a separate V3 glass projection')
    parser.add_argument('--rgb-anchors',action='store_true')
    parser.add_argument('--macro-parent', nargs=2, metavar=('DIRECTORY', 'PIN'),
                        help='sealed original range and its independent frames.json SHA-256 for a camera derivative')
    contexts.arguments(parser)
    args = parser.parse_args()
    if args.macro_parent and not args.frames_pin:
        parser.error('--macro-parent requires --frames-pin')
    if args.size is None and not args.macro_parent:
        args.size = [320,180]
    args.context = contexts.select(args)
    require(args.frame>=0 and (args.size is None or min(args.size)>0),'invalid frame or dimensions')
    require(not args.rgb_anchors or args.derive_glass,'--rgb-anchors requires --derive-glass')
    require(not args.derive_glass or 'disney_v3_spectral' in args.modes,'include disney_v3_spectral for projection')
    require(len(set(args.modes))==len(args.modes),'duplicate modes')
    require(all(m.isidentifier() for m in args.modes),'use native integrator labels')
    source = args.scene.resolve(strict=True)
    out = args.out.resolve()
    observations = None
    if args.frames_pin is not None:
        require(not args.inspection and not out.is_relative_to(source),'use an external output and the pinned camera')
        observations = Observations(source,args.frames_pin,digest,args.macro_parent)
        args.size = observations.dimensions(args.size, out)
        require(args.frame<len(observations.report['frames']),'observation out of range')
        source,_,_ = observations.frame(args.frame)
    if args.inspection:
        camera = read_strict(args.inspection.read_text())
        require(isinstance(camera,dict) and set(camera)<= {'camera_zoom','camera_look_at','camera_position'},
                'provide only camera_position, camera_look_at and camera_zoom')
    inputs = [source,args.cli] + ([args.inspection] if args.inspection else [])
    studio_inputs = [f for f in (args.studio_environment,args.studio_spheres) if f]
    require(not (studio_inputs or args.studio_shadow_mode or args.studio_passes) or 'glass_studio' in args.modes,'include glass_studio for studio inputs')
    inputs.extend(studio_inputs)
    hashes = [digest(f) for f in inputs]
    out.mkdir(parents=True)
    report = dict(scene=str(source), scene_sha256=hashes[0], cli_sha256=hashes[1],
                  frame=args.frame, frames_pin=args.frames_pin, size=args.size, results=[])
    if args.context:
        report['render_context'] = args.context
    modes = [(mode,False) for mode in args.modes]
    if args.derive_glass:
        modes.append(('disney_v3_spectral',True))
    evaluated = None
    for i,(mode,projected) in enumerate(modes):
        row = probe(args,mode,out/f'probe_{i}',projected)
        require(hashes==[digest(f) for f in inputs],'inputs changed during comparison')
        if row['admitted']:
            if evaluated is not None and row['camera']!=evaluated:
                row.update(admitted=False,stage='receipt',reason='evaluated camera differs between modes')
            else:
                evaluated = row['camera']
        report['results'].append(row)
    if observations:
        observations.verify()
        contexts.verify(args.context)
    report['all_admitted'] = all(row['admitted'] for row in report['results'])
    text = json.dumps(report,indent=2,allow_nan=False)
    (out/'modes.json').write_text(text+'\n')
    print(text)
    return 0 if report['all_admitted'] else 1


if __name__=='__main__':
    try:
        sys.exit(main())
    except (ValueError,KeyError,OSError,TypeError,AttributeError,IndexError,ArithmeticError) as exc:
        print(f'comparison refused: {exc}',file=sys.stderr)
        sys.exit(2)
