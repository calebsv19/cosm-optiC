#!/usr/bin/env python3
"""Check matched final V3 inputs and duration-preserving optical transitions."""

import argparse
from fractions import Fraction
from pathlib import Path
import subprocess

from test_animation_preview_optics import optical_scene
from animation_preview import make_plan, render, review_action
from animation_preview_handoff import bind, checked, export, physical_schedules, release, request_for, seal
from animation_preview_optics import render_optics, optics_action
from animation_preview_transition import render_transition, transition_action
from sequence_temporal_review import verify_video
from shutter_sequence import load_seal
from shutter_sequence import file_digest, json_bytes, ratio, read_json


def reject(message, call):
    try:
        call()
    except ValueError as exc:
        assert message in str(exc), exc
    else:
        raise AssertionError(message)


def check(cli, root):
    saved = root / "scene.json"
    optical_scene(saved)
    original = saved.read_bytes()
    plan = make_plan(saved, 10, 16, 4, [12, 14], 96, 64, .65)
    motion, optics, transition = (root / name for name in ("motion", "optics", "transition"))
    final = {"mode": "physical", "width": 96, "height": 64, "strata": 3, "spp": 2}
    candidate = render(motion, plan, cli, "libx264")
    review_action(motion, "accept", candidate["job_id"])
    stills = render_optics(optics, plan, cli, {"duration": "1/24"})
    optics_action(optics, "accept", stills["job_id"])
    accepted = bind(motion, optics, final)
    assert (accepted["first"], accepted["last"], accepted["frame_count"]) == (10, 16, 7)
    assert accepted["reviewed_frames"] == [12, 14]
    assert accepted["focus_tracks"] == [{"camera_id": "camera/main", "track_id": "focus", "key_count": 3}]
    assert accepted["lens"]["aperture_diameter_m"] == .1
    assert ratio(accepted["shutter"]["duration_s"]) == Fraction(1, 24)
    chunks = list(physical_schedules({**accepted, "shots": [
        {"first": 10, "last": 267, "camera_id": "camera/first", "shot_id": "first"},
        {"first": 268, "last": 271, "camera_id": "camera/next", "shot_id": "next"},
    ]}))
    assert [(s["first_frame"], s["frame_count"], s["still_template"]["capture"]["camera_id"])
            for s in chunks] == [(10, 256, "camera/first"), (266, 2, "camera/first"), (268, 4, "camera/next")]

    for settings, reason in [
        ({"first": 11}, "final range differs"),
        ({"height": 48}, "same aspect ratio"),
        ({"duration": "1/48"}, "shutter duration differs"),
        ({"alignment": "open"}, "shutter alignment differs"),
    ]:
        reject(reason, lambda: bind(motion, optics, {**final, **settings}))
    draft_dir = root / "physical-draft"
    export(motion, optics, final, draft_dir)
    protected = review_action(motion, "prune-plan", candidate["job_id"])
    assert not protected["can_prune"] and protected["handoffs"] == [str(draft_dir)]
    reject("final handoff dependency", lambda: review_action(motion, "prune", candidate["job_id"]))
    with checked(draft_dir) as (draft, files):
        assert draft == accepted
        spec = files["shutter-0001.json"]
        assert spec["first_frame"] == 10 and spec["frame_count"] == 7
        assert spec["still_template"]["sampling"]["time_strata"] == 3
    seals = root / "sealed"
    result = seal(draft_dir, seals, cli)
    assert result["seals"]["shutter-0001.json"]["planned"] == 7
    prepared = read_json(seals / "shutter-0001/sequence.json")
    assert [ratio(f["timestamp_s"]) for f in prepared["frames"]] == [Fraction(f, 24) for f in range(10, 17)]
    assert not list(seals.rglob("*.bmp")) and not list(seals.rglob("*.npy"))

    off = root / "off-draft"
    export(motion, optics, {"mode": "off", "width": 96, "height": 64}, off)
    request = request_for(off, 14)
    assert request["render"]["start_frame"] == 14 and request["scene"]["camera_id"] == "camera/main"
    path = off / "frame-14.json"
    path.write_bytes(json_bytes(request))
    run = subprocess.run([str(cli), "--request", str(path), "--preflight"], cwd=off,
                         capture_output=True, text=True, timeout=90)
    assert run.returncode == 0, run.stderr
    reject("outside the reviewed range", lambda: request_for(off, 17))
    wire = draft_dir / "shutter-0001.json"
    wire_bytes = wire.read_bytes()
    wire.write_bytes(wire_bytes + b"\n")
    reject("native request changed", lambda: seal(draft_dir, root / "tampered-seal", cli))
    assert not (root / "tampered-seal").exists()
    wire.write_bytes(wire_bytes)
    saved.write_bytes(original + b"\n")
    reject("Saved scene changed", lambda: request_for(off, 14))
    saved.write_bytes(original)

    clip = render_transition(transition, plan, cli, {
        "mark": 12, "before": 5, "after": 4, "step": 3, "mode": "both", "duration": "1/24",
        "crop": [8, 8, 72, 48],
    })
    assert (clip["first"], clip["last"], clip["render_count"]) == (10, 16, 4)
    assert ratio(clip["duration_s"]) == Fraction(7, 24)
    movie = Path(clip["video"])
    stream = verify_video(movie, Fraction(24), 7)
    assert (stream["width"], stream["height"]) == (144, 48)
    receipt = read_json(Path(clip["receipt"]))
    assert [frame["frame"] for frame in receipt["frames"]] == [10, 12, 13, 16]
    for row in receipt["frames"]:
        assert ratio(row["physical"]["photograph"]["timestamp_s"]) == Fraction(row["frame"], 24)
    assert {p.name for p in movie.parent.iterdir()} == {"transition.mp4", "preview.json"}
    transition_action(transition, "accept", clip["job_id"])
    assert read_json(draft_dir / "handoff.json")["draft"] == bind(motion, optics, final)
    assert file_digest(saved) == accepted["scene_sha256"]
    replacement = render_optics(optics, plan, cli, {"frame": 12, "mode": "both", "duration": "1/24"})
    optics_action(optics, "accept", replacement["job_id"])
    reject("Accepted review or intended final plan changed", lambda: request_for(off, 14))
    assert Path(stills["image"]).is_file()
    assert len(release(off)["released_jobs"]) == len(release(draft_dir)["released_jobs"]) == 2
    assert release(off)["released_jobs"] == []
    assert optics_action(optics, "prune", stills["job_id"])["retired_review_bytes"] == stills["bytes"]
    assert review_action(motion, "prune", candidate["job_id"])["retired_review_bytes"] == candidate["bytes"]
    assert load_seal(seals / "shutter-0001", cli)["frame_count"] == 7
    assert file_digest(draft_dir / "scene.json") == accepted["scene_sha256"]
    print("Reviewed final Off preflight and Physical seals, drift refusals, paired transition PTS and retirement PASS")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    args = parser.parse_args()
    args.output_root.mkdir()
    check(args.cli.resolve(strict=True), args.output_root.resolve())
