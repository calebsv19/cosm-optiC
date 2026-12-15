#!/usr/bin/env python3
"""Deliver independent native stills at an explicit playback cadence."""
import argparse
from fractions import Fraction
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from render_range_receipt import image_bytes, validated_range
from render_scene_frames import digest
from render_range_rgb import exact_rgb
from sequence_encoder import PROFILES, probe_encoder
from sequence_temporal_review import verify_video
from spectral_scene_inputs import read_strict, require


RANGE_PROFILES = dict(PROFILES, png=('png', ['-c:v', 'png', '-threads', '1']))


def inspect_movie(path, rate, source, encoder, ffmpeg, ffprobe):
    stream = verify_video(path,rate,len(source['frames']),ffmpeg,ffprobe)
    require(stream['codec_name']==RANGE_PROFILES[encoder][0] and
            [stream['width'],stream['height']]==source['inputs']['size'],'wrong codec or film dimensions')
    return stream


def deliver(root, output, rate, pin=None, encoder='libx264', ffmpeg='ffmpeg', ffprobe='ffprobe', verify=False):
    require(encoder in RANGE_PROFILES, 'unsupported range encoder')
    rgb = encoder == 'png'
    suffix, pixel_format = ('.mov', 'rgb24') if rgb else ('.mp4', 'yuv420p')
    codec, args = RANGE_PROFILES[encoder]
    rate = Fraction(rate)
    require(rate>0 and max(rate.numerator,rate.denominator)<=2147483647,'invalid playback rate')
    root = Path(root).resolve(strict=True)
    output = Path(output).absolute()
    receipt = output.with_suffix(output.suffix+'.json')
    require(output.suffix.lower()==suffix and output.parent.is_dir() and not output.resolve().is_relative_to(root),
            f'choose an external {suffix} in an existing directory')
    if not verify:
        require(not os.path.lexists(output) and not os.path.lexists(receipt),'output or receipt exists')
    source = validated_range(root,rate,pin)
    if 'macro_parent' in source['inputs']:
        require(not output.resolve().is_relative_to(Path(source['inputs']['macro_parent'][0]).resolve()),
                'keep output outside macro parent')
    if source['inputs']['frames_pin']:
        require(not output.resolve().is_relative_to(Path(source['inputs']['scene']).resolve()),
                'keep delivery outside the sealed observation directory')
    count = len(source['frames'])
    base = dict(schema='optic_render_range_rgb_video_v1' if rgb else 'optic_render_range_video_v1', source=source, rate=str(rate),
                duration=str(Fraction(count,1)/rate), frame_count=count, encoder=encoder)
    if verify:
        proof = read_strict(receipt.read_text())
        require(all(proof[key]==value for key,value in base.items()) and proof['video_sha256']==digest(output)
                and proof['all_pts_exact'] and proof['decoded'] and proof['ok'],'movie or provenance changed')
        stream = inspect_movie(output,rate,source,encoder,ffmpeg,ffprobe)
        require(stream==proof['stream'],'video stream changed')
        if rgb:
            require(exact_rgb(output, source, rate, ffmpeg, ffprobe) == proof['rgb24_sha256']
                    and proof['video_sha256'] == digest(output), 'RGB movie or frame hashes changed')
        return proof
    readiness = probe_encoder(ffmpeg,ffprobe,encoder,codec,args,suffix,pixel_format)
    ffmpeg,ffprobe = readiness['ffmpeg'],readiness['ffprobe']
    with tempfile.TemporaryDirectory(dir=output.parent,prefix='.optic-video-') as tmp:
        video = Path(tmp)/('movie'+suffix)
        metadata = Path(tmp)/'proof.json'
        command = [ffmpeg,'-v','error','-nostdin','-n','-f','image2pipe','-framerate',str(rate),
                   '-vcodec','bmp','-i','pipe:0','-frames:v',str(count),*args,
                   '-pix_fmt',pixel_format,'-movflags','+faststart','-video_track_timescale',str(rate.numerator),
                   '-movie_timescale',str(rate.numerator),str(video)]
        with subprocess.Popen(command,stdin=subprocess.PIPE) as proc:
            try:
                for row in source['frames']:
                    proc.stdin.write(image_bytes(root/row['path'],row,source['inputs']['size']))
                proc.stdin.close()
                require(proc.wait()==0,'encoder failed')
            except BaseException:
                proc.kill()
                raise
        stream = inspect_movie(video,rate,source,encoder,ffmpeg,ffprobe)
        if rgb:
            base['rgb24_sha256'] = exact_rgb(video, source, rate, ffmpeg, ffprobe)
        require(source==validated_range(root,rate,source['range_sha256']),'range changed during encode')
        proof = dict(**base,ok=True,encoder_readiness=readiness,all_pts_exact=True,decoded=True,
                     video_sha256=digest(video),stream=stream)
        metadata.write_text(json.dumps(proof,indent=2,allow_nan=False)+'\n')
        # Publish only verified artifacts. Hard links provide no-replace semantics.
        os.link(video,output)
        try:
            os.link(metadata,receipt)
        except BaseException:
            if output.samefile(video):
                output.unlink()
            raise
    return proof


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--range',required=True,type=Path,dest='root')
    parser.add_argument('--rate',required=True,help='playback frames per second, e.g. 24 or 24000/1001')
    parser.add_argument('--range-pin',dest='pin',help='independent SHA-256 of range.json')
    parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--encoder',choices=RANGE_PROFILES,default='libx264')
    parser.add_argument('--ffmpeg',default='ffmpeg')
    parser.add_argument('--ffprobe',default='ffprobe')
    parser.add_argument('--verify',action='store_true',help='recheck existing movie and source records')
    proof = deliver(**vars(parser.parse_args()))
    print(json.dumps({k:proof[k] for k in ('ok','encoder','rate','frame_count','duration','video_sha256')}))


if __name__=='__main__':
    try:
        main()
    except (ValueError,KeyError,TypeError,AttributeError,IndexError,ArithmeticError,OSError,subprocess.SubprocessError) as exc:
        sys.exit(f'range movie refused: {exc}')
