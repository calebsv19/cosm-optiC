#!/usr/bin/env python3
"""Local sparse scheduling, restart, and independent held-world camera proof."""
from copy import deepcopy
from fractions import Fraction
import json
import math
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import test_headless_spectral_shutter as still
import shutter_sequence as scheduler


def command(*args, error=None):
    result = subprocess.run(
        [sys.executable, str(still.REPO / "tools/shutter_sequence.py"), *map(str, args)],
        capture_output=True, text=True, timeout=180,
    )
    if error:
        assert result.returncode != 0 and error in result.stderr, (args, result.stderr)
        return
    assert result.returncode == 0, (args, result.stderr)
    return json.loads(result.stdout)


def bytes_of(directory):
    return {p.relative_to(directory).as_posix(): p.read_bytes()
            for p in directory.rglob("*") if p.is_file()}


def identity(directory):
    return {p.relative_to(directory).as_posix(): (still.sha(p), p.stat().st_mtime_ns, p.stat().st_ino)
            for p in directory.rglob("*") if p.is_file()}


def sequence_proof(root, cli):
    (root / "source.json").write_text(json.dumps(
        still.scene(object_speed=4, camera_speed=2, clock=Fraction(1, 2))) + "\n")
    template = still.request(strata=4, spp=16)
    template.pop("output")
    template["capture"].pop("timestamp_s")
    template["scene"]["runtime_scene_path"] = "source.json"
    template["shutter"]["duration_s"] = still.rat(1, 8)
    template["render"] = {"width": 64, "height": 48}
    schedule = {"schema": scheduler.SCHEMA, "first_frame": 18, "frame_count": 7,
                "rate": still.rat(24), "still_template": template}
    spec = root / "schedule.json"
    spec.write_text(json.dumps(schedule, indent=2) + "\n")
    sparse_root = root / "sparse"
    ordered_root = root / "ordered-reference"
    for directory in (sparse_root, ordered_root):
        assert command("seal", "--root", directory, "--schedule", spec, "--cli", cli)["planned"] == 7
    assert (sparse_root / "sequence.json").read_bytes() == (ordered_root / "sequence.json").read_bytes()
    seal = json.loads((sparse_root / "sequence.json").read_text())
    assert all(still.number(entry["timestamp_s"]) == Fraction(entry["frame"], 24)
               for entry in seal["frames"])

    first_order = (18, 24, 21)
    first = command("render", "--root", sparse_root, "--cli", cli, "--frames", *first_order)
    assert first["rendered"] == list(first_order) and not first["reused"]
    state = command("verify", "--root", sparse_root)
    assert state["completed"] == [18, 21, 24] and state["missing"] == [19, 20, 22, 23]
    originals = {index: identity(sparse_root / "frames" / scheduler.frame_name(index)) for index in first_order}

    # Model a renderer that stopped after the request and a partial output
    # reached disk, with no published directory or completion receipt.
    abandoned = sparse_root / "attempts" / "interrupted-frame-22"
    (abandoned / "output").mkdir(parents=True)
    request = scheduler.frame_request(seal["still_template"], 22, Fraction(24))
    (abandoned / "request.json").write_bytes(scheduler.json_bytes(request))
    assert still.sha(abandoned / "request.json") == seal["frames"][4]["request_sha256"]
    (abandoned / "output/still.bmp").write_bytes(b"BM partial")
    witness = bytes_of(abandoned)
    assert command("verify", "--root", sparse_root) == state

    second_order = (23, 18, 20, 24, 22, 19, 21)
    filled = command("render", "--root", sparse_root, "--cli", cli, "--frames", *second_order)
    assert filled["rendered"] == [23, 20, 22, 19] and filled["reused"] == [18, 24, 21]
    assert bytes_of(abandoned) == witness
    for index, before in originals.items():
        assert identity(sparse_root / "frames" / scheduler.frame_name(index)) == before
    complete = list(range(18, 25))
    assert command("verify", "--root", sparse_root)["completed"] == complete
    assert command("verify", "--root", sparse_root)["missing"] == []
    assert command("render", "--root", sparse_root, "--cli", cli)["rendered"] == []

    ordered = command("render", "--root", ordered_root, "--cli", cli)
    assert ordered["rendered"] == complete
    assert bytes_of(sparse_root / "frames") == bytes_of(ordered_root / "frames")
    assert len({still.sha(p) for p in (sparse_root / "frames").glob("*/output/still.bmp")}) == 7

    command("render", "--root", sparse_root, "--cli", cli, "--frames", 18, 18,
            error="duplicate or unplanned")
    command("render", "--root", sparse_root, "--cli", cli, "--frames", 42,
            error="duplicate or unplanned")
    with scheduler.locked(sparse_root):
        command("verify", "--root", sparse_root, error="active writer")
    original = ordered_root / "frames" / scheduler.frame_name(19) / "output/still.bmp"
    data = original.read_bytes()
    original.write_bytes(data[:-1] + bytes([data[-1] ^ 1]))
    command("verify", "--root", ordered_root, error="image bytes changed")
    command("render", "--root", ordered_root, "--cli", cli, "--frames", 19,
            error="image bytes changed")
    original.write_bytes(data)
    config = ordered_root / "config/animation_config.json"
    config.write_bytes(config.read_bytes() + b"\n")
    command("render", "--root", ordered_root, "--cli", cli, "--frames", 19,
            error="renderer config changed")

    return {"first_rendered": list(first_order), "second_requested": list(second_order),
            "filled": filled["rendered"], "reused": filled["reused"], "completed": complete,
            "prior_frames_same_inode_mtime_and_bytes": True, "exact_against_ordered_reference": True,
            "interrupted_attempt_preserved": True, "tamper_and_lock_refusals": True,
            "seal_sha256": seal["seal_sha256"]}


def orbit_scene():
    source = still.scene(object_speed=4)
    author = source["extensions"]["ray_tracing"]["authoring"]
    camera = author["camera_rig"]["cameras"][0]
    camera["clock"]["speed"] = still.rat(1, 2)
    position = still.track("orbit-position", still.CAMERA_ID, "camera/position",
                           ([0, -4, 0], [0, -4, 0]), vector=True)
    yaw = still.track("orbit-yaw", still.CAMERA_ID, "camera/yaw", (math.pi, math.pi))
    yaw["unit"] = "radians"
    for t in (position, yaw):
        prototype = t["keys"][0]
        t["keys"] = []
        for frame in range(2 * still.R + 1):
            angle = 1.4 * (frame / still.R - .5)
            value = [-1 + 4 * math.sin(angle), -4 * math.cos(angle), 0] if t is position else math.pi + angle
            t["keys"].append({**prototype, "frame": frame, "value": value})
    author["scene_timeline"]["tracks"].extend((position, yaw))
    return source


def held_proof(root, cli):
    source = orbit_scene()
    held_request = still.request(strata=8, spp=32)
    held_request["capture"].update(domain="presentation", held_simulation_time_s=still.rat(3, 4))
    held_request["shutter"]["mode"] = "held_world"
    directory, held = still.invocation(root, cli, "held-orbit", source, held_request)
    assert held["photograph"]["mode"] == "held_world"
    assert still.number(held["photograph"]["held_simulation_time_s"]) == Fraction(3, 4)
    assert held["photograph"]["aperture_domain"] == "presentation"
    assert all(still.number(s["simulation_time_s"]) == Fraction(3, 4) and
               s["timeline_address"] == {"frame": 18, "subframe": still.rat(0)} for s in held["samples"])
    origins = []
    for i, s in enumerate(held["samples"]):
        presentation = Fraction(3, 4) + Fraction(2 * i + 1, 32)
        camera_time = presentation / 2
        assert still.number(s["presentation_time_s"]) == presentation
        assert still.number(s["camera_time_s"]) == camera_time
        address = s["presentation_address"]
        assert address["frame"] + still.number(address["subframe"]) == 24 * presentation
        primitives = {p["object_id"]: p["origin_m"] for p in s["prepared"]["primitives"]}
        assert primitives["target"] == [-1.0, 0.0, .35]
        x, y, _ = s["prepared"]["origin_m"]
        origins.append(x)
        # Camera positions are authored at 24 Hz and linearly joined,
        # so the short chord follows the radius within this error.
        assert abs(math.hypot(x + 1, y) - 4) < .002
        angle = 1.4 * (float(camera_time) - .5)
        assert math.isclose(s["prepared"]["forward"][0], -math.sin(angle), abs_tol=1e-12)
        assert math.isclose(s["prepared"]["forward"][1], math.cos(angle), abs_tol=1e-12)
    assert max(origins) - min(origins) > 1

    # Independent optical reference: author the held target as permanently
    # static and let ordinary Physical advance the same sampled camera.
    baked = deepcopy(source)
    tracks = baked["extensions"]["ray_tracing"]["authoring"]["scene_timeline"]["tracks"]
    tracks[:] = [t for t in tracks if t["target_id"] != "object/target"]
    baked["objects"][0]["transform"]["position"]["x"] = -1
    baked["objects"][0]["primitive"]["frame"]["origin"]["x"] = -1
    reference_request = still.request(strata=8, spp=32)
    _, preflight = still.invocation(root, cli, "baked-static-plan", baked, reference_request, preflight=True)
    reference_request["sampling"]["seed"] ^= (held["samples"][0]["camera_seeds"][0] ^
                                                preflight["samples"][0]["camera_seeds"][0])
    reference_dir, reference = still.invocation(root, cli, "baked-static-reference", baked, reference_request)
    for actual, expected in zip(held["samples"], reference["samples"]):
        assert actual["prepared"] == expected["prepared"]
        assert actual["camera_seeds"] == expected["camera_seeds"]
    for filename in ("still.bmp", "still.bmp.components.npy"):
        assert (directory / "output" / filename).read_bytes() == (reference_dir / "output" / filename).read_bytes()

    _, physical = still.invocation(root, cli, "moving-world-control", source, still.request(strata=8, spp=32))
    assert held["image"]["sha256"] != physical["image"]["sha256"]
    for actual, control in zip(held["samples"], physical["samples"]):
        assert actual["prepared"]["origin_m"] == control["prepared"]["origin_m"]
        if still.number(actual["presentation_time_s"]) != Fraction(3, 4):
            assert actual["prepared"]["primitives"] != control["prepared"]["primitives"]
    invalid = deepcopy(held_request)
    invalid["capture"]["held_simulation_time_s"] = still.rat(9)
    still.invocation(root, cli, "held-outside-coverage", source, invalid, error="shutter interval")
    return {"simulation_time_s": held["photograph"]["held_simulation_time_s"],
            "camera_motion_clock_rate": still.rat(1, 2), "camera_travel_x_m": max(origins) - min(origins),
            "strata": len(held["samples"]), "target_origin_m": [-1, 0, .35],
            "exact_baked_static_reference": True, "held_differs_from_moving_world": True}


def run(root, cli):
    metrics = {"sequence": sequence_proof(root, cli), "held_world": held_proof(root, cli)}
    (root / "verification.json").write_text(json.dumps(metrics, indent=2) + "\n")
    print(json.dumps(metrics, indent=2))


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-root", type=Path)
    args = parser.parse_args()
    if args.output_root:
        args.output_root.mkdir()
        run(args.output_root.resolve(), args.cli.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="optic-shutter-sequence-test-") as path:
            run(Path(path), args.cli.resolve())
