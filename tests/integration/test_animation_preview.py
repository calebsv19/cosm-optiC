#!/usr/bin/env python3
"""Local range, media and transactional-retirement checks for motion previews."""

import argparse
from fractions import Fraction
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools"))
from animation_preview import native_frame
from animation_preview_review import change, job_path, review_lock
from sequence_temporal_review import verify_video
from shutter_sequence import copy_config, file_digest, json_bytes, read_json

RATE = {"numerator": 24000, "denominator": 1001}


def fixture(path):
    source = REPO / "tests/fixtures/motion_orientation_mcp/scene_runtime.json"
    doc = read_json(source)
    doc["objects"] = doc["objects"][:1]
    doc["world_scale"] = 1
    timeline = doc["extensions"]["ray_tracing"]["authoring"]["scene_timeline"]
    template = timeline["tracks"][0]
    tracks = []
    for index, (target, prop, unit, values) in enumerate([
        ("camera/main", "camera/fov_y", "degrees", (42, 54)),
        ("object/surface", "object/transform/position_x", "world_distance", (-0.6, 0.6)),
        ("object/surface", "object/transform/position_y", "world_distance", (0, 0)),
        ("object/surface", "object/transform/position_z", "world_distance", (0, 0)),
    ]):
        keys = [{**template["keys"][0], "frame": frame, "value": value}
                for frame, value in zip((10, 22), values)]
        tracks.append({**template, "id": f"track-{index}", "target_id": target,
                       "property_id": prop, "unit": unit, "keys": keys})
    span = {"start_frame": 10, "frame_count": 13}
    zero, one = ({"numerator": n, "denominator": 1} for n in (0, 1))
    camera = {"id": "camera/main", "position": [0, -4.4, 1.42], "yaw": 3.14,
              "pitch": -0.21, "fov_y": 42, "zoom": 1, "clock": {
                  "mode": "continuous", "offset": zero, "speed": one,
                  "duration_frames": 13, "end_behavior": "hold"}}
    second_camera = {**camera, "id": "camera/second", "fov_y": 49}
    rig = {"schema": "ray_camera_rig_v1", "version": 1, "rate": RATE, "range": span,
           "cameras": [camera, second_camera], "shots": [
               {"id": "first", "camera_id": camera["id"], "start_frame": 0,
                "frame_count": 6, "clip_start": zero},
               {"id": "second", "camera_id": second_camera["id"], "start_frame": 6,
                "frame_count": 7, "clip_start": zero},
           ]}
    doc["extensions"] = {"ray_tracing": {"authoring": {
        "scene_timeline": {**timeline, "rate": {**RATE, "producer": "retain"},
                           "range": span, "tracks": tracks}, "camera_rig": rig}}}
    path.write_bytes(json_bytes(doc))


def check(tool, cli, temp):
    scene = temp / "scene.json"
    fixture(scene)
    scene_sha = file_digest(scene)
    review = temp / "review"

    def call(action, *options, error=None, env=None):
        run = subprocess.run([sys.executable, "-B", str(tool), action, *map(str, options)],
                             text=True, capture_output=True, env=env, timeout=90)
        if error is not None:
            assert run.returncode == 1 and error in run.stderr, run
            return
        assert run.returncode == 0, run.stderr
        return json.loads(run.stdout)

    def plan(first, last, *extra):
        return call("plan", "--scene", scene, "--first", first, "--last", last,
                    "--width", 64, "--height", 36, "--ambient", 0.65, *extra)

    def start(mapping, *, encoder="libx264", error=None, env=None):
        plan_path = temp / "plan.json"
        plan_path.write_bytes(json_bytes(mapping))
        return call("render", "--plan", plan_path, "--cli", cli, "--review", review,
                    "--encoder", encoder, error=error, env=env)

    def action(name, job=None, *, error=None):
        options = ["--job", job] if job is not None else []
        return call(name, "--review", review, *options, error=error)

    def runs(*results):
        dirs = set(review.glob("run-*"))
        assert dirs == {Path(r["video"]).parent for r in results}, dirs
        assert all({p.name for p in folder.iterdir()} == {"preview.mp4", "preview.json"}
                   for folder in dirs)

    mapping = plan(11, 18, "--pin", 12)
    assert not review.exists()
    assert mapping["rate"] == RATE
    assert mapping["duration_s"] == {"numerator": 1001, "denominator": 3000}
    assert [(r["frame"], r["hold_frames"]) for r in mapping["frame_map"]] == [
        (11, 1), (12, 2), (14, 1), (15, 1), (16, 1), (17, 1), (18, 1)]
    assert mapping["frame_map"][4]["pts_s"] == {"numerator": 1001, "denominator": 4800}
    assert plan(10, 10)["frame_map"][0]["hold_frames"] == 1

    # Use the native readback before retirement to prove absolute object and camera sampling.
    audit = temp / "audit"
    audit.mkdir()
    (audit / "tmp").mkdir()
    shutil.copyfile(scene, audit / "scene.json")
    copy_config(REPO / "config", audit / "config")
    with (audit / "lock").open("wb") as lock:
        native_frame(cli, audit, mapping, 14, lock.fileno())
    native = read_json(audit / "frame-14/summary.json")
    assert abs(native["evaluated_camera"]["fov_y"] - 46) < 1e-9
    body = next(o for o in native["evaluated_objects"] if o["object_id"] == "surface")
    assert abs(body["position"][0] - (-0.2)) < 1e-9
    shutil.rmtree(audit)

    first = start(mapping)
    runs(first)
    stream = verify_video(Path(first["video"]), Fraction(24000, 1001), 8)
    assert stream["codec_name"] == "h264" and first["working_bytes_retired"] > first["bytes"]
    first_receipt = read_json(Path(first["receipt"]))
    assert [f["frame"] for f in first_receipt["frames"]] == [11, 12, 14, 15, 16, 17, 18]
    assert len({f["sha256"] for f in first_receipt["frames"]}) > 1
    assert first_receipt["frames"][3]["camera"]["fov_y"] == 47
    assert first_receipt["frames"][4]["camera"]["fov_y"] == 49
    action("accept", first["job_id"])
    action("accept", first["job_id"])
    second = start(plan(14, 15))
    runs(first, second)
    third = start(plan(16, 17))
    assert third["retired_review_bytes"] == second["bytes"]
    runs(first, third)

    # Use the real encoder for admission, then fail only the range encode.
    bin_dir = temp / "encoder"
    bin_dir.mkdir()
    ffmpeg = bin_dir / "ffmpeg"
    real_ffmpeg = shutil.which("ffmpeg")
    ffmpeg.write_text("#!/bin/sh\n"
        'case "$*" in *slot_*) echo "injected encode failure" >&2; exit 7;; esac\n'
        f'exec {shlex.quote(real_ffmpeg)} "$@"\n')
    ffmpeg.chmod(0o700)
    env = {**os.environ, "PATH": str(bin_dir) + os.pathsep + os.environ["PATH"]}
    start(plan(13, 13), error="injected encode failure", env=env)
    runs(first, third)

    tampered = dict(mapping, last=17)
    start(tampered, error="preview plan changed")
    action("accept", second["job_id"], error="current candidate")
    original = scene.read_bytes()
    scene.write_bytes(original + b"\n")
    assert action("status")["candidate"]["stale"]
    action("accept", third["job_id"], error="scene is stale")
    scene.write_bytes(original)
    movie = Path(third["video"])
    original_movie = movie.read_bytes()
    movie.write_bytes(original_movie + b"changed")
    action("accept", third["job_id"], error="result or media changed")
    movie.write_bytes(original_movie)

    # Simulate interruption after publishing acceptance and before deleting old media.
    with review_lock(review) as (state, _, _):
        change(review, state, accepted=third["job_id"], candidate=None, retiring=first["job_id"])
    tracked = (review / "review.json").read_bytes()
    storage = action("inventory")
    assert {row["slot"] for row in storage["jobs"]} == {"accepted", "retiring"}
    assert action("prune-plan", third["job_id"])["bytes"] == third["bytes"]
    assert (review / "review.json").read_bytes() == tracked
    assert Path(first["video"]).is_file()
    reopened = action("status")
    assert reopened["accepted"]["job_id"] == third["job_id"]
    assert reopened["retired_review_bytes"] == first["bytes"]
    runs(third)

    # A native child can outlive its parent. A retained writer FD prevents
    # another command from deleting the shared working directory in that window.
    scratch_id = "f" * 32
    sentinel = temp / "user-owned.txt"
    sentinel.write_text("preserve")
    with review_lock(review) as (state, _, fd):
        change(review, state, working=scratch_id)
        working = job_path(review, scratch_id)
        working.mkdir()
        (working / "owned.txt").write_text("reclaim")
        (working / "outside").symlink_to(sentinel)
        reader = subprocess.Popen(["/bin/sleep", "30"], pass_fds=(fd,))
    try:
        action("status", error="active writer")
        action("prune", third["job_id"], error="active writer")
        assert working.is_dir()
    finally:
        reader.terminate()
        reader.wait(timeout=5)
    assert action("status")["retired_review_bytes"] == len("reclaim")
    assert sentinel.read_text() == "preserve"
    runs(third)

    last = start(plan(18, 18))
    assert action("discard", last["job_id"])["retired_review_bytes"] == last["bytes"]
    runs(third)
    replacement = start(plan(19, 19), encoder="mpeg4")
    accepted = action("accept", replacement["job_id"])
    assert accepted["retired_review_bytes"] == third["bytes"]
    runs(replacement)
    kept = replacement["job_id"]
    action("keep", kept)
    next_clip = start(plan(18, 19))
    assert action("accept", next_clip["job_id"])["retired_review_bytes"] == 0
    assert action("results", kept)["video"] == replacement["video"]
    assert not action("prune-plan", kept)["can_prune"]
    action("prune", kept, error="kept or has a final handoff")
    action("unkeep", kept)
    unknown = review / "untracked"
    unknown.mkdir()
    assert action("inventory")["untracked_entries"] == ["untracked"]
    assert action("prune", kept)["retired_review_bytes"] == replacement["bytes"]
    assert not Path(replacement["video"]).exists() and unknown.is_dir()
    assert action("prune", next_clip["job_id"])["retired_review_bytes"] == next_clip["bytes"]
    assert action("status")["accepted"] is None and unknown.is_dir()
    assert file_digest(scene) == scene_sha
    print("Animation preview passed exact rational timing, native poses, three generations, failed encode, staleness, restart cleanup, writer exclusion and discard.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    args = parser.parse_args()
    args.output_root.mkdir()
    check(REPO / "tools/animation_preview.py", args.cli.resolve(strict=True), args.output_root.resolve())
