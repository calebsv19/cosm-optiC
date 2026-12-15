"""Decode the native BMPs and PNG MOV independently, in presentation order."""
import json
from pathlib import Path
import subprocess
import tempfile

from render_range_receipt import image_bytes
from spectral_scene_inputs import require


def hashes(ffmpeg, inputs, frames=None):
    command = [ffmpeg, '-nostdin', '-v', 'error', '-xerror', '-threads', '1', '-filter_threads', '1',
               *inputs, '-map', '0:v:0', '-fps_mode', 'passthrough', '-pix_fmt', 'rgb24',
               '-f', 'framehash', '-hash', 'sha256', 'pipe:1']
    # File-backed hash output avoids blocking the input pipe on long sequences.
    with tempfile.TemporaryFile() as stream:
        with subprocess.Popen(command, stdin=subprocess.PIPE if frames is not None else subprocess.DEVNULL,
                              stdout=stream) as proc:
            try:
                if frames is not None:
                    for bmp in frames:
                        proc.stdin.write(bmp)
                    proc.stdin.close()
                require(proc.wait() == 0, 'cannot decode RGB frames')
            except BaseException:
                proc.kill()
                raise
        stream.seek(0)
        return [line.rsplit(b',', 1)[-1].strip().decode('ascii') for line in stream
                if line.strip() and not line.startswith(b'#')]


def exact_rgb(movie, source, rate, ffmpeg, ffprobe):
    probe = json.loads(subprocess.check_output([ffprobe, '-v', 'error', '-show_streams',
                                               '-of', 'json', str(movie)]))
    streams = probe['streams']
    require(len(streams) == 1 and streams[0]['codec_name'] == 'png' and streams[0]['pix_fmt'] == 'rgb24',
            'expected a single PNG RGB24 stream')
    root = Path(source['root'])
    size = source['inputs']['size']
    frames = (image_bytes(root/row['path'], row, size) for row in source['frames'])
    expected = hashes(ffmpeg, ['-f', 'image2pipe', '-framerate', str(rate), '-vcodec', 'bmp', '-i', 'pipe:0'], frames)
    actual = hashes(ffmpeg, ['-i', str(movie)])
    require(len(expected) == len(actual) == len(source['frames']), 'wrong decoded RGB frame count')
    for i, (a, b) in enumerate(zip(expected, actual)):
        require(len(a) == 64 and a == b, f'decoded RGB differs from native BMP at index {i}')
    return actual
