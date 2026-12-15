"""Inspect one fixed RGB pixel window of a verified native range movie's source frames."""
import argparse
import hashlib
from fractions import Fraction
from pathlib import Path
import subprocess
import sys

from render_range_receipt import image_bytes, validated_range
from render_range_video import deliver
from render_scene_frames import digest
from shutter_sequence import json_bytes
from spectral_scene_inputs import read_strict, require


def sha(data):
    return hashlib.sha256(data).hexdigest()


def convert(data, codec, *output):
    command = ['ffmpeg', '-v', 'error', '-nostdin', '-f', 'image2pipe', '-vcodec', codec,
               '-i', 'pipe:0', '-frames:v', '1', *output, 'pipe:1']
    return subprocess.run(command, input=data, stdout=subprocess.PIPE, check=True, timeout=60).stdout


def pixels(data, codec):
    return convert(data, codec, '-f', 'rawvideo', '-pix_fmt', 'rgb24')


def review(movie, receipt_pin, crop, out, verify=False):
    movie = movie.resolve(strict=True)
    receipt = movie.with_suffix(movie.suffix+'.json')
    raw = receipt.read_bytes()
    require(sha(raw) == receipt_pin, 'wrong movie receipt pin')
    proof = read_strict(raw)
    root = Path(proof['source']['root'])
    source = deliver(root, movie, proof['rate'], proof['source']['range_sha256'],
                     proof['encoder'], verify=True)['source']
    require(digest(receipt) == receipt_pin, 'movie receipt changed')
    size = source['inputs']['size']
    width, height = size
    x, y, w, h = crop
    require(all(type(v) is int for v in crop) and x >= 0 and y >= 0 and
            w > 0 and h > 0 and x+w <= width and y+h <= height, 'crop outside source film')
    out = out.absolute()
    require(not out.resolve().is_relative_to(root.resolve()), 'keep review outside source range')
    if 'macro_parent' in source['inputs']:
        require(not out.resolve().is_relative_to(Path(source['inputs']['macro_parent'][0]).resolve()),
                'keep output outside macro parent')
    if source['inputs']['frames_pin']:
        require(not out.resolve().is_relative_to(Path(source['inputs']['scene']).resolve()),
                'keep review outside sealed input')
    manifest = out/'review.json'
    if verify:
        require(out.is_dir() and not out.is_symlink(), 'missing review directory')
        require(manifest.is_file() and not manifest.is_symlink(), 'missing review receipt')
        stored = read_strict(manifest.read_bytes())['frames']
    else:
        out.mkdir()

    rows = []
    for index, row in enumerate(source['frames']):
        bmp = image_bytes(root/row['path'], row, size)
        rgb = pixels(bmp, 'bmp')
        require(len(rgb) == 3*width*height, 'unexpected source pixel count')
        expected = b''.join(rgb[3*(j*width+x):3*(j*width+x+w)] for j in range(y,y+h))
        file = out/f'crop_{index:06d}.png'
        if verify:
            require(file.is_file() and not file.is_symlink(), f'missing crop {index}')
            png = file.read_bytes()
            require(sha(png) == stored[index]['sha256'], f'changed crop {index}')
        else:
            png = convert(bmp, 'bmp', '-vf', f'crop={w}:{h}:{x}:{y}:exact=1', '-pix_fmt', 'rgb24',
                          '-f', 'image2pipe', '-vcodec', 'png')
        require(png[:8] == b'\x89PNG\r\n\x1a\n' and
                [int.from_bytes(png[k:k+4], 'big') for k in (16,20)] == [w,h] and
                pixels(png, 'png') == expected, f'pixel mismatch at {index}')
        if not verify:
            with file.open('xb') as stream:
                stream.write(png)
        origin = source['requests'][str(row['request_index'])]['origin']
        rows.append(dict(index=index, pts=row['pts'], source_frame=row['frame'],
                         source_sha256=row['sha256'], request_index=row['request_index'],
                         seconds=origin.get('seconds') if origin else None,
                         path=file.name, sha256=sha(png), rgb24_sha256=sha(expected)))
    result = dict(schema='optic_range_crop_v1', movie=str(movie), receipt_sha256=receipt_pin,
                  range_sha256=source['range_sha256'], source_size=size, crop=list(crop),
                  rate=proof['rate'], duration=proof['duration'], frames=rows)
    require(validated_range(root, Fraction(proof['rate']), source['range_sha256']) == source,
            'source range changed during inspection')
    require(digest(receipt) == receipt_pin and digest(movie) == proof['video_sha256'],
            'movie or receipt changed during inspection')
    require({p.name for p in out.iterdir()} == {r['path'] for r in rows} |
            ({manifest.name} if verify else set()), 'unexpected review files')
    if verify:
        require(not manifest.is_symlink() and manifest.read_bytes() == json_bytes(result),
                'review provenance changed')
    else:
        with manifest.open('xb') as stream:
            stream.write(json_bytes(result))
    return digest(manifest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--movie', required=True, type=Path)
    parser.add_argument('--receipt-pin', required=True, help='SHA-256 of the adjacent .mp4.json or .mov.json')
    parser.add_argument('--crop', type=int, nargs=4, metavar=('X','Y','WIDTH','HEIGHT'), required=True)
    parser.add_argument('--out', required=True, type=Path)
    parser.add_argument('--verify', action='store_true')
    try:
        print(review(**vars(parser.parse_args())))
    except (ValueError, KeyError, TypeError, AttributeError, IndexError, ArithmeticError,
            OSError, subprocess.SubprocessError) as exc:
        sys.exit(f'crop refused: {exc}')
