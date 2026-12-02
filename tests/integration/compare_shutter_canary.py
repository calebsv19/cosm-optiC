#!/usr/bin/env python3
"""Independently verify the two Stage 5 canary deliveries and compare their films."""
import argparse
from fractions import Fraction
import json
import math
from pathlib import Path
import shutil
import tarfile
import tempfile

import test_headless_spectral_shutter as still
from sequence_temporal_review import verify_video
from shutter_delivery import verify_delivery
from shutter_sequence import frame_name, temporal_identity

# Native builds can choose different machine code for the same physical plan.
# This fixture uses analytic planes, a continuous camera, and explicit sky.
GEOMETRY_ABS = 1e-10
FILM_ABS = 1e-9
FILM_REL = 1e-8


def compare_tree(a, b):
    if isinstance(a, float) and isinstance(b, (float, int)):
        delta = abs(a-b)
        assert delta <= GEOMETRY_ABS, (a, b, delta)
        return delta
    if isinstance(a, dict):
        assert a.keys() == b.keys()
        return max((compare_tree(a[k],b[k]) for k in a), default=0)
    if isinstance(a, list):
        assert len(a) == len(b)
        return max((compare_tree(x,y) for x,y in zip(a,b)), default=0)
    assert a == b, (a,b)
    return 0


def unpack_member(tar, name, target):
    with tar.extractfile(name) as source, target.open("xb") as destination:
        shutil.copyfileobj(source, destination)


def compare(a_path, a_hash, b_path, b_hash):
    a_meta=verify_delivery(a_path,a_hash)
    b_meta=verify_delivery(b_path,b_hash)
    for key in ("source_seal_sha256","rate","indices"):
        assert a_meta[key]==b_meta[key], key
    count=len(a_meta["indices"])
    rate=still.number(a_meta["rate"])
    geometry=film_error=0
    identical_bmps=0
    with tarfile.open(a_path,"r:gz") as a, tarfile.open(b_path,"r:gz") as b:
        with tempfile.TemporaryDirectory(prefix="shutter-readback-") as run:
            staging=Path(run)
            for idx, archive in enumerate((a,b)):
                movie=staging/f"delivery-{idx}.mp4"
                unpack_member(archive,"sequence.mp4",movie)
                stream=verify_video(movie,rate,count,"ffmpeg","ffprobe")
                assert int(stream["duration_ts"])*Fraction(stream["time_base"])==count/rate
            for index in a_meta["indices"]:
                root=f"frames/{frame_name(index)}/output"
                exposure=root+"/exposure.json"
                ar, br=(json.loads(source.extractfile(exposure).read()) for source in (a,b))
                for key in ("photograph","photograph_sha256","request_sha256"):
                    assert ar[key]==br[key], key
                assert temporal_identity(ar)==temporal_identity(br), index
                for sa,sb in zip(ar["samples"],br["samples"]):
                    geometry=max(geometry,compare_tree(sa["prepared"],sb["prepared"]))
                xyz_file=root+"/still.bmp.components.npy"
                for idx, archive in enumerate((a,b)):
                    unpack_member(archive,xyz_file,staging/f"{idx}.npy")
                aw,ah,xyz_a=still.film.read(staging/"0.npy")
                bw,bh,xyz_b=still.film.read(staging/"1.npy")
                assert (aw,ah)==(bw,bh)
                assert all(math.isfinite(x) and math.isfinite(y) and
                           abs(x-y) <= FILM_ABS + FILM_REL * max(abs(x),abs(y))
                           for x,y in zip(xyz_a,xyz_b)), index
                film_error=max(film_error,max(abs(x-y) for x,y in zip(xyz_a,xyz_b)))
                (staging/"0.npy").unlink()
                (staging/"1.npy").unlink()
                identical_bmps+=ar["image"]["sha256"]==br["image"]["sha256"]
    return {"frames":count,"max_geometry_abs_error":geometry,"max_xyz_abs_error":film_error,
            "bmp_byte_identical_frames":identical_bmps,"clock_seed_and_weight_exact":True,
            "both_mp4_timelines_exact":True,"renderer_sha256":[a_meta["renderer_sha256"],b_meta["renderer_sha256"]]}


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("local",type=Path)
    parser.add_argument("local_sha256")
    parser.add_argument("candidate",type=Path)
    parser.add_argument("candidate_sha256")
    args=parser.parse_args()
    print(json.dumps(compare(args.local,args.local_sha256,args.candidate,args.candidate_sha256),indent=2))
