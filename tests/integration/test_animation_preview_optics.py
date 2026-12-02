#!/usr/bin/env python3
"""Qualify optical preview clocks, lens inheritance and bounded comparison storage."""

import argparse
from fractions import Fraction
import json
import math
from pathlib import Path
import subprocess
import sys

from test_headless_spectral_shutter import REPO, scene, track

sys.path.insert(0, str(REPO / "tools"))
from animation_preview import make_plan, render, review_action
from animation_preview_optics import optics_action, render_optics
from shutter_sequence import file_digest, json_bytes, ratio, read_json

MARKS = [12, 24, 36]


def optical_scene(path):
    document = scene(object_speed=.7)
    ray = document["extensions"]["ray_tracing"]
    ray["spectral_transport_v1"]["surface_path_v1"]["camera_lens"] = {
        "mode": "thin_lens", "focus_distance_m": 4, "aperture_diameter_m": .1}
    yaw = track("yaw", "camera/main", "camera/yaw", (math.pi - .24, math.pi))
    yaw["unit"] = "radians"
    start, end = yaw["keys"]
    start["interpolation"] = "cubic_bezier"
    start["outgoing_handle"] = {"frame_offset": 8, "value_offset": .1}
    middle = {**end, "frame": 24, "incoming_handle": {"frame_offset": -8, "value_offset": 0}}
    yaw["keys"].insert(1, middle)
    focus = track("focus", "camera/main", "camera/focus_distance", (4, 6))
    focus["keys"].insert(1, {**focus["keys"][-1], "frame": 24})
    ray["authoring"]["scene_timeline"]["tracks"].extend([yaw, focus])
    path.write_bytes(json_bytes(document))


def pixel_row(png, width, height, index):
    return subprocess.check_output(["ffmpeg", "-v", "error", "-nostdin", "-i", str(png),
        "-vf", f"crop={width}:{height}:0:{height*index}:exact=1", "-pix_fmt", "rgb24",
        "-threads", "1", "-f", "rawvideo", "pipe:1"])


def check(cli, root):
    path = root / "scene.json"
    optical_scene(path)
    digest = file_digest(path)
    plan = make_plan(path, 8, 40, 8, MARKS, 96, 64, .65)
    motion = root / "motion"
    motion_result = render(motion, plan, cli, "libx264")
    review_action(motion, "accept", motion_result["job_id"])
    video = Path(motion_result["video"])
    video_digest = file_digest(video)
    review = root / "optics"
    opts = {"duration": "1/24", "crop": [8, 8, 72, 48]}
    try:
        render_optics(motion, plan, cli, opts)
    except ValueError as exc:
        assert "different review kind" in str(exc), exc
    else:
        raise AssertionError("Optical jobs must refuse a motion review root")
    candidate = render_optics(review, plan, cli, opts)
    assert candidate["frames"] == MARKS and candidate["modes"] == ["off", "physical"]
    assert candidate["working_bytes_retired"] > 4_000_000
    quick = read_json(Path(candidate["receipt"]))
    for row in quick["rows"]:
        frame = row["frame"]
        assert row["quality"] == "quick" and row["off"]["spp"] == 24
        assert row["off"]["lens"]["focus_distance_m"] == min(6, 4 + 2*frame/24)
        physical = row["physical"]
        exposure = physical["photograph"]
        assert exposure["camera_focus_source"] == "timeline"
        assert ratio(exposure["timestamp_s"]) == Fraction(frame, 24)
        assert physical["total_spp"] == 24
        for i, sample in enumerate(physical["samples"]):
            midpoint = Fraction(frame, 24) - Fraction(1, 48) + Fraction(2*i + 1, 24*24)
            assert ratio(sample["simulation_time_s"]) == ratio(sample["camera_time_s"]) == midpoint
            assert abs(sample["lens"]["focus_distance_m"] - min(6, 4 + 2*float(midpoint))) < 1e-10
        vectors = {tuple(s["camera_forward"]) for s in physical["samples"]}
        assert (len(vectors) == 12 if frame == 12 else 1 < len(vectors) < 12 if frame == 24 else len(vectors) == 1)
        assert len({s["world_sha256"] for s in physical["samples"]}) == 12

    def retain(action, job=None):
        return optics_action(review, action, job)

    retain("accept", candidate["job_id"])
    image = Path(candidate["image"])
    before = [pixel_row(image, 144, 48, i) for i in range(3)]
    refined = render_optics(review, plan, cli, {**opts, "frame": 24, "quality": "fine"})
    new_image = Path(refined["image"])
    after = [pixel_row(new_image, 144, 48, i) for i in range(3)]
    assert before[0] == after[0] and before[1] != after[1] and before[2] == after[2]
    updated = read_json(Path(refined["receipt"]))
    assert [row["quality"] for row in updated["rows"]] == ["quick", "fine", "quick"]
    assert updated["rows"][1]["off"]["spp"] == updated["rows"][1]["physical"]["total_spp"] == 96
    assert updated["rows"][0] == quick["rows"][0] and updated["rows"][2] == quick["rows"][2]

    edge = make_plan(path, 0, 4, 2, [0], 96, 64, .65)
    try:
        render_optics(review, edge, cli, opts)
    except ValueError as exc:
        assert "Frame 0 Physical shutter preflight" in str(exc), exc
    else:
        raise AssertionError("Centered frame zero must exceed the authored shutter range")
    assert retain("status")["candidate"]["job_id"] == refined["job_id"]
    retain("accept", refined["job_id"])
    assert not image.exists()
    assert list(review.glob("run-*")) == [new_image.parent]
    assert {p.name for p in new_image.parent.iterdir()} == {"comparison.png", "preview.json"}
    for mode in ("off", "physical"):
        result = render_optics(review, plan, cli, {**opts, "frame": 36, "mode": mode})
        assert result["modes"] == [mode] and result["frames"] == [36]
        retain("discard", result["job_id"])
    assert file_digest(video) == video_digest
    assert review_action(motion, "status", None)["accepted"]["job_id"] == motion_result["job_id"]
    assert file_digest(path) == digest
    assert not list(root.rglob("*.bmp")) and not list(root.rglob("*.npy"))
    print("Optical preview exact clocks and focus, moving-to-settled camera, crop, single-row refinement, separate acceptance and raw retirement PASS")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    args = parser.parse_args()
    args.output_root.mkdir()
    check(args.cli.resolve(), args.output_root.resolve())
