#!/usr/bin/env python3
"""Preflight an authored scene or render an ordered range with the native local CLI."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import time


def digest(path):
    with path.open('rb') as stream:
        h = hashlib.sha256()
        for block in iter(lambda: stream.read(1 << 20), b''):
            h.update(block)
        return h.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('scene', type=Path)
    parser.add_argument('--cli', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True, help='new directory')
    parser.add_argument('--mode', required=True, help='native integrator label')
    parser.add_argument('--size', nargs=2, type=int, default=[320, 180], metavar=('WIDTH', 'HEIGHT'))
    parser.add_argument('--start', type=int, default=0)
    parser.add_argument('--count', type=int, default=1)
    parser.add_argument('--inspection', type=Path, help='JSON inspection object, passed unchanged')
    parser.add_argument('--render', action='store_true', help='render only after successful preflight')
    args = parser.parse_args()
    if args.start < 0 or args.count < 1 or args.start + args.count > 2147483647:
        parser.error('expected a positive count and a nonnegative 32-bit frame range')
    scene = args.scene.resolve(strict=True)
    cli = args.cli.resolve(strict=True)
    inspection = json.loads(args.inspection.read_text()) if args.inspection else None
    if args.inspection and not isinstance(inspection, dict):
        parser.error('--inspection must contain a JSON object')
    out = args.out.resolve()
    out.mkdir(parents=True)
    spectral = args.mode == 'disney_v3_spectral'
    # Preserve the RGB renderer's persistent frame loop. Ordinary V3 admits one
    # sharp sample per request, so preflight every absolute address separately.
    count = 1 if spectral else args.count
    end = args.start + args.count
    source = digest(scene)
    report = dict(scene=str(scene), scene_sha256=source, cli_sha256=digest(cli),
                  mode=args.mode, start=args.start, count=args.count)
    (out/'inputs.json').write_text(json.dumps(report, indent=2))
    admitted = {}
    with (out/'events.jsonl').open('x') as events:
        for op in (['preflight', 'render'] if args.render else ['preflight']):
            for start in range(args.start, end, count):
                if digest(scene) != source:
                    raise SystemExit('scene changed after admission')
                target = out/f'output_{start}'
                request = out/f'request_{start}.json'
                summary = out/f'{op}_{start}.json'
                if op == 'preflight':
                    payload = dict(schema_version='ray_tracing_agent_render_request_v2' if spectral
                                   else 'ray_tracing_agent_render_request_v1',
                                   run_id=f'local_{start}', scene=dict(runtime_scene_path=str(scene)),
                                   render=dict(integrator_3d=args.mode, start_frame=start,
                                               frame_count=count, width=args.size[0], height=args.size[1]),
                                   output=dict(root=target.name, overwrite=False))
                    if inspection is not None:
                        payload['inspection'] = inspection
                    request.write_text(json.dumps(payload, indent=2, allow_nan=False))
                    admitted[start] = digest(request)
                if digest(request) != admitted[start]:
                    raise SystemExit('request changed after admission')
                before = time.monotonic()
                log_path = out/f'{op}_{start}.log'
                with log_path.open('x') as log:
                    result = subprocess.run([cli, '--request', request, '--'+op,
                                             '--summary', summary, '--summary-file-only'],
                                            stdout=log, stderr=subprocess.STDOUT)
                event = dict(operation=op, start=start, count=count, exit=result.returncode,
                             seconds=time.monotonic()-before, log=log_path.name)
                if summary.is_file():
                    event['summary'] = summary.name
                    event['diagnostics'] = json.loads(summary.read_text()).get('diagnostics')
                if result.returncode and not event.get('diagnostics'):
                    with log_path.open('rb') as log:
                        log.seek(max(0, log_path.stat().st_size-1024))
                        event['diagnostics'] = log.read().decode(errors='replace').strip()
                print(json.dumps(event), file=events, flush=True)
                print(json.dumps(event), flush=True)
                if result.returncode:
                    raise SystemExit(result.returncode)
                if op == 'render':
                    for index in range(start, start+count):
                        frame = target/'frames'/f'frame_{index:04}.bmp'
                        print(json.dumps(dict(frame=index, path=str(frame.relative_to(out)),
                                              sha256=digest(frame))), file=events, flush=True)


if __name__ == '__main__':
    main()
