"""Exercise native range admission, framing readback and safe refusal."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def check_range(cli, root):
    repo = Path(__file__).resolve().parents[2]
    fixture = repo/'tests/fixtures/agent_render_image_export_request.json'
    scene = (fixture.parent/json.loads(fixture.read_text())['scene']['runtime_scene_path']).resolve()
    inspection = root/'inspection.json'
    inspection.write_text('{"camera_zoom": 1.37}')
    command = [sys.executable, '-B', repo/'tools/render_scene_frames.py', scene, '--cli', cli,
               '--inspection', inspection, '--start', '2', '--count', '3', '--size', '80', '48',
               '--out', root/'ok', '--mode', 'direct_light', '--render']
    subprocess.run(command, check=True)
    rows = [json.loads(x) for x in (root/'ok/events.jsonl').read_text().splitlines()]
    assert [row['frame'] for row in rows[2:]] == [2,3,4]
    assert json.loads((root/'ok/render_2.json').read_text())['evaluated_camera']['zoom'] == 1.37
    command[-4] = root/'bad'
    command[-2] = 'unrecognized'
    assert subprocess.run(command).returncode != 0
    assert not list((root/'bad').rglob('*.bmp'))
    assert json.loads((root/'bad/events.jsonl').read_text())['operation'] == 'preflight'


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--cli', type=Path, required=True)
    with tempfile.TemporaryDirectory() as tmp:
        check_range(parser.parse_args().cli.resolve(), Path(tmp))
