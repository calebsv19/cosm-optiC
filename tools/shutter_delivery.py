#!/usr/bin/env python3
"""Export, admit and deliver a renderer-pinned V3 shutter sequence."""

import argparse
from copy import deepcopy
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile

from scene_workflow_bundle import contained
from sequence_encoder import PROFILES, encoding_args, preflight_encoder
from sequence_temporal_review import verify_video
from shutter_sequence import (
    FILES, check_inputs, check_planned, copy_input, file_digest, frame_name,
    frame_request, load_seal, locked, native, ratio, read_json, require, sync_dir,
    unique_fields, value_digest, verify_completed, write_new,
)

DELIVERY = "optic_v3_shutter_delivery_v1"
CAPABILITIES = {
    "schema": "optic_shutter_worker_v1",
    "capture": "optic_v3_shutter_capture_v1",
    "receipt": "optic_v3_shutter_exposure_v1",
}


def negotiate(cli, expected_digest):
    digest = file_digest(cli)
    require(digest == expected_digest, "worker binary differs from the selected renderer identity")
    result = subprocess.run([str(cli), "--shutter-capabilities"], text=True,
                            capture_output=True, timeout=10)
    require(result.returncode == 0, "worker lacks the shutter capture capability")
    try:
        advertised = json.loads(result.stdout, object_pairs_hook=unique_fields)
    except ValueError as exc:
        raise ValueError("worker lacks the shutter capture capability") from exc
    require(advertised == {**CAPABILITIES, "renderer_sha256": digest},
            "worker capability or renderer identity does not match")


def input_pins(seal):
    pins = {"scene.json": seal["scene_sha256"], **seal["config_files"],
            **seal.get("rigid_inputs", {}), **seal.get("recorded_volume_inputs", {})}
    asset = seal.get("glass_asset")
    if asset:
        pins[asset["path"]] = asset["sha256"]
    return pins


def copy_inputs(source, destination, seal):
    for name, digest in input_pins(seal).items():
        src = contained(source, name)
        require(file_digest(src) == digest, f"export input changed: {name}")
        copy_input(src, destination / name)
    check_inputs(destination, seal)


def create_root(path):
    path.mkdir()
    (path / "attempts").mkdir()
    (path / "frames").mkdir()


def publish_json(root, filename, value):
    temporary = root / ("." + filename + ".tmp")
    write_new(temporary, value)
    os.link(temporary, root / filename)
    temporary.unlink()
    sync_dir(root)


def export_inputs(root, destination):
    with locked(root):
        seal = load_seal(root)
        require(all("temporal_sha256" in frame for frame in seal["frames"]),
                "portable delivery requires a sequence sealed with shutter worker timing witnesses")
        create_root(destination)
        copy_inputs(root, destination, seal)
        publish_json(destination, "sequence.json", seal)
        return {"source_seal_sha256": seal["seal_sha256"], "inputs": len(input_pins(seal))}


def adopt_inputs(source, root, cli, source_digest, renderer_digest, timeout):
    seal = load_seal(source)
    require(seal["seal_sha256"] == source_digest, "transfer does not match the selected source seal")
    negotiate(cli, renderer_digest)
    require(all("temporal_sha256" in frame for frame in seal["frames"]),
            "transferred sequence lacks worker timing witnesses")
    create_root(root)
    with locked(root):
        copy_inputs(source, root, seal)
        adopted = deepcopy(seal)
        adopted.pop("seal_sha256")
        adopted["source_seal_sha256"] = source_digest
        adopted["renderer_sha256"] = renderer_digest
        with tempfile.TemporaryDirectory(dir=root / "attempts", prefix="admission-") as run:
            request = Path(run) / "request.json"
            for entry in adopted["frames"]:
                request.unlink(missing_ok=True)
                write_new(request, frame_request(adopted["still_template"], entry["frame"], ratio(adopted["rate"])))
                require(file_digest(request) == entry["request_sha256"], "transferred request identity changed")
                plan = native(cli, root, request, False, timeout)
                planned = {key: value for key, value in entry.items() if key != "render_plan_sha256"}
                check_planned(plan, adopted, planned)
                require(plan["photograph_sha256"] == entry["photograph_sha256"] and
                        plan["linear_payload_bytes"] == entry["linear_payload_bytes"],
                        "worker resolved a different photograph or film")
                entry["render_plan_sha256"] = plan["render_plan_sha256"]
        check_inputs(root, adopted, cli)
        adopted["seal_sha256"] = value_digest(adopted)
        publish_json(root, "sequence.json", adopted)
        return {"source_seal_sha256": source_digest, "worker_seal_sha256": adopted["seal_sha256"],
                "renderer_sha256": renderer_digest, "planned": len(adopted["frames"])}


def assemble_video(root, seal, destination, ffmpeg, ffprobe, encoder):
    rate = ratio(seal["rate"])
    count = seal["frame_count"]
    require(max(rate.numerator, rate.denominator) <= 2147483647, "sequence rate exceeds MP4 timescale range")
    film = seal["still_template"]["render"]
    width, height = film["width"], film["height"]
    odd_dimensions = width % 2 or height % 2
    require(encoder != "mpeg4" or not odd_dimensions, "the mpeg4 profile requires even film dimensions")
    pixel_format = "yuv444p" if odd_dimensions else "yuv420p"
    preflight_encoder(ffmpeg, ffprobe, encoder)
    with tempfile.TemporaryDirectory(dir=destination.parent, prefix="video-index-") as run:
        staging = Path(run)
        for ordinal, entry in enumerate(seal["frames"]):
            image = root / "frames" / frame_name(entry["frame"]) / "output" / FILES["image"]
            os.symlink(image, staging / f"frame-{ordinal:04d}.bmp")
        subprocess.run([
            ffmpeg, "-v", "error", "-n", "-framerate", str(rate), "-start_number", "0",
            "-i", str(staging / "frame-%04d.bmp"), "-frames:v", str(count), *encoding_args(encoder),
            "-pix_fmt", pixel_format, "-movflags", "+faststart", "-video_track_timescale", str(rate.numerator),
            "-movie_timescale", str(rate.numerator), str(destination)], check=True)
    stream = verify_video(destination, rate, count, ffmpeg, ffprobe)
    require((stream["width"], stream["height"]) == (width, height), "MP4 dimensions differ from the sealed film")
    return stream


def delivery_files(root, seal):
    files = {"sequence.json": root / "sequence.json"}
    for entry in seal["frames"]:
        directory = "frames/" + frame_name(entry["frame"])
        for suffix in ("request.json", "frame.json", "output/exposure.json",
                       *("output/" + filename for filename in FILES.values())):
            name = f"{directory}/{suffix}"
            files[name] = root / name
    return files


def build_delivery(root, destination, ffmpeg, ffprobe, *, encoder="libx264"):
    with locked(root):
        seal = load_seal(root)
        require(verify_completed(root, seal) == {entry["frame"] for entry in seal["frames"]},
                "cannot deliver a sequence with missing indexed photographs")
        require(not os.path.lexists(destination), "delivery destination already exists")
        with tempfile.TemporaryDirectory(dir=destination.parent, prefix="shutter-delivery-") as run:
            staging = Path(run)
            movie = staging / "sequence.mp4"
            stream = assemble_video(root, seal, movie, ffmpeg, ffprobe, encoder)
            files = {**delivery_files(root, seal), "sequence.mp4": movie}
            record = {
                "schema": DELIVERY, "seal_sha256": seal["seal_sha256"],
                "source_seal_sha256": seal.get("source_seal_sha256", seal["seal_sha256"]),
                "renderer_sha256": seal["renderer_sha256"], "rate": seal["rate"],
                "indices": [entry["frame"] for entry in seal["frames"]],
                "video_encoder": encoder, "video_duration_ts": int(stream["duration_ts"]),
                "video_time_base": stream["time_base"],
                "files": {name: {"sha256": file_digest(path), "size_bytes": path.stat().st_size}
                          for name, path in files.items()},
            }
            delivery = staging / "delivery.json"
            write_new(delivery, record)
            archive = staging / "delivery.tar.gz"
            with tarfile.open(archive, "x:gz") as output:
                output.add(delivery, arcname="delivery.json", recursive=False)
                for name, path in files.items():
                    output.add(path, arcname=name, recursive=False)
            digest = file_digest(archive)
            verify_delivery(archive, digest)
            require(load_seal(root) == seal and len(verify_completed(root, seal)) == seal["frame_count"],
                    "sequence changed during assembly")
            with archive.open("rb") as stream_file:
                os.fsync(stream_file.fileno())
            os.link(archive, destination)
            sync_dir(destination.parent)
            return {"archive_sha256": digest, "archive_bytes": destination.stat().st_size,
                    "seal_sha256": seal["seal_sha256"], "file_count": len(files),
                    "indices": record["indices"], "video_encoder": encoder, "video_pts_verified": True}


def verify_delivery(archive, expected_sha):
    require(file_digest(archive) == expected_sha, "delivery archive checksum differs")
    with tarfile.open(archive, "r|gz") as payload:
        first = payload.next()
        require(first and first.name == "delivery.json" and first.isfile() and
                0 < first.size <= 512 * 1024, "delivery manifest is absent or invalid")
        with payload.extractfile(first) as stream:
            record = json.loads(stream.read(), object_pairs_hook=unique_fields)
        require(record["schema"] == DELIVERY, "unsupported shutter delivery manifest")
        seen = set()
        for entry in payload:
            if entry is first:
                continue
            name = entry.name
            require(name in record["files"] and name not in seen and entry.isfile() and
                    re.fullmatch(r"sequence\.(json|mp4)|frames/frame_[0-9]+/(request\.json|frame\.json|output/(exposure\.json|still\.bmp(\.components\.npy)?))", name),
                    "unexpected, nonregular or duplicate delivery member")
            expected = record["files"][name]
            with payload.extractfile(entry) as stream:
                require(entry.size == expected["size_bytes"] and
                        hashlib.file_digest(stream, "sha256").hexdigest() == expected["sha256"],
                        f"bulk readback differs for {name}")
            seen.add(name)
        require(seen == set(record["files"]), "incomplete shutter bulk readback")
    return record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="command", required=True)
    push = actions.add_parser("export")
    push.add_argument("--root", type=Path, required=True)
    push.add_argument("--destination", type=Path, required=True)
    worker = actions.add_parser("adopt")
    worker.add_argument("--export", type=Path, required=True)
    worker.add_argument("--root", type=Path, required=True)
    worker.add_argument("--cli", type=Path, required=True)
    worker.add_argument("--source-sha256", required=True)
    worker.add_argument("--renderer-sha256", required=True)
    worker.add_argument("--timeout", type=int, default=180)
    deliver = actions.add_parser("deliver")
    deliver.add_argument("--root", type=Path, required=True)
    deliver.add_argument("--archive", type=Path, required=True)
    deliver.add_argument("--ffmpeg", default="ffmpeg")
    deliver.add_argument("--ffprobe", default="ffprobe")
    deliver.add_argument("--encoder", choices=PROFILES, default="libx264",
                         help="explicit MP4 encoder profile (default: libx264)")
    readback = actions.add_parser("verify-delivery")
    readback.add_argument("--archive", type=Path, required=True)
    readback.add_argument("--sha256", required=True)
    args = parser.parse_args()
    try:
        if args.command == "export":
            answer = export_inputs(args.root.resolve(), args.destination.absolute())
        elif args.command == "adopt":
            require(args.timeout > 0, "timeout must be positive")
            answer = adopt_inputs(args.export.resolve(), args.root.absolute(), args.cli.resolve(),
                                  args.source_sha256, args.renderer_sha256, args.timeout)
        elif args.command == "deliver":
            answer = build_delivery(args.root.resolve(), args.archive.absolute(), args.ffmpeg, args.ffprobe,
                                    encoder=args.encoder)
        else:
            answer = verify_delivery(args.archive, args.sha256)
        print(json.dumps(answer, sort_keys=True))
    except (ValueError, KeyError, TypeError, OSError, tarfile.TarError, subprocess.SubprocessError) as exc:
        parser.exit(2, f"shutter delivery: {exc}\n")


if __name__ == "__main__":
    main()
