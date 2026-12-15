"""Native rigid projection, offline world-space oracle and editable Euler controls."""

import argparse
import copy
from pathlib import Path
import math
import shutil
import tempfile

from test_bake_scene_frames import refused
from animation_preview import make_plan, render
from bake_scene_frames import run
from placement_rotation import xyz_matrix
from shutter_sequence import file_digest, json_bytes, read_json


def exercise_fixture(root, fixture, pin, cli, old):
    source = root / "input"
    shutil.copytree(fixture / "range", source, symlinks=True)
    oracle = read_json(fixture / "expected.json")
    assert oracle["pin"] == pin
    out = root / "bake"
    refused(lambda: run(source, pin, out, fov=55), "--euler-xyz")
    result = run(source, pin, out, fov=55.0, euler=True)
    moved = root / "relocated"
    out.rename(moved)
    scene = moved / "scene.json"
    record = read_json(moved / "bake.json")
    project = read_json(scene)
    profile = root / "studio.json"
    profile.write_text("{}")
    mesh = read_json(moved / next(iter(record["base_index"]["assets"])))["mesh"]
    body = oracle["binding"]["object_id"]
    tracks = project["extensions"]["ray_tracing"]["authoring"]["scene_timeline"]["tracks"]

    def plan(last=0):
        return make_plan(scene, 0, last, 1, [], 160, 90, None, studio_profile=profile)

    if old:
        refused(lambda: render(root / "older", plan(), old, "libx264"), "preflight failed")
        assert not list((root / "older").rglob("*.bmp"))
    receipt = Path(render(root / "review", plan(7), cli, "libx264")["receipt"])
    verified = run(source, pin, moved, bake_pin=result["bake_pin"], preview=(receipt, file_digest(receipt)))
    rows = read_json(receipt)["frames"]
    assert verified["frame_count"] == len(rows) == len(oracle["frames"]) == 8
    assert rows[3]["camera"] == rows[4]["camera"] == rows[5]["camera"]
    assert rows[5]["objects"] == rows[6]["objects"] == rows[7]["objects"]
    assert [i for i, r in enumerate(record["frames"]) if r["cut_before"]] == [3, 6]
    for row, reference in zip(rows, oracle["frames"], strict=True):
        obj, = row["objects"]
        assert obj["object_id"] == reference["object_id"] == body
        matrix = xyz_matrix(obj["rotation_radians"])
        translation = obj["position"]

        def world(point):
            return [sum(a*b for a, b in zip(line, point, strict=True)) + offset
                    for line, offset in zip(matrix, translation, strict=True)]

        for i, line in enumerate(matrix):
            assert math.dist([*line, translation[i]], reference["world_from_source"][i]) < 1e-12
        assert math.dist(world(oracle["binding"]["source_center_m"]), reference["com_m"]) < 1e-12
        for vertex, expected in zip(mesh["vertices"], reference["vertices_world_m"], strict=True):
            assert math.dist(world([vertex[k] for k in "xyz"]), expected) < 1e-12
        print(reference["tick"], row["sha256"])

    angles = [t for t in tracks if t["property_id"].startswith("object/transform/euler_")]
    assert len(angles) == 3 and all(t["keys"][2]["interpolation"] == "step" for t in angles)
    key = angles[2]["keys"][0]
    initial = key["value"]

    def edited():
        scene.write_bytes(json_bytes(project))
        refused(lambda: run(source, pin, moved, bake_pin=result["bake_pin"]), "edited or stale")
        path = Path(render(root / "edit", plan(), cli, "libx264")["receipt"])
        return read_json(path)["frames"][0]

    for delta in (-720, 360, 27):
        key["value"] = initial + delta
        frame = edited()
        assert frame["timeline_revision"] != rows[0]["timeline_revision"]
        assert abs(frame["objects"][0]["rotation_radians"][2] - math.radians(initial + delta)) < 1e-12
        assert (frame["sha256"] == rows[0]["sha256"]) == (delta % 360 == 0)
    key["value"] = initial
    for case in ("partial", "progress", "reserved", "unit", "missing-position", "overflow"):
        data = copy.deepcopy(project)
        channels = data["extensions"]["ray_tracing"]["authoring"]["scene_timeline"]["tracks"]
        axis = next(t for t in channels if t["id"] == angles[0]["id"])
        if case == "partial":
            axis["enabled"] = False
        elif case == "progress":
            progress = copy.deepcopy(axis)
            progress.update(id="progress", property_id="object/path_progress", unit="unitless")
            for k in progress["keys"]:
                k["value"] = 0
            channels.append(progress)
        elif case == "reserved":
            axis["value_type"] = "rotation_reserved"
        elif case == "unit":
            axis["unit"] = "radians"
        elif case == "missing-position":
            next(t for t in channels if t["property_id"].endswith("/position_y"))["enabled"] = False
        else:
            axis["keys"][0]["value"], axis["keys"][1]["value"] = 1e308, -1e308
        scene.write_bytes(json_bytes(data))
        refused(lambda: render(root / case, plan(), cli, "libx264"), "preflight failed")

    # Change signed source orientation or geometry under independently re-pinned copies.
    manifest = source / "frames.json"
    original = read_json(manifest)
    report = copy.deepcopy(original)
    states = report["origin"]["states"]
    states[0]["orientation_wxyz"] = [-v for v in states[0]["orientation_wxyz"]]
    manifest.write_bytes(json_bytes(report))
    equivalent = run(source, file_digest(manifest), root / "equivalent", fov=55.0, euler=True)
    assert equivalent["scene_sha256"] == result["scene_sha256"] and equivalent["bake_pin"] != result["bake_pin"]
    report["origin"]["binding"]["source_center_m"][0] += .001
    manifest.write_bytes(json_bytes(report))
    refused(lambda: run(source, file_digest(manifest), root / "wrong", fov=55.0, euler=True), "principal frame")
    request = original["frames"][1]
    name = read_json(source / request["request"])["scene"]["runtime_scene_path"]
    runtime = source / name
    doc = read_json(runtime)
    doc["objects"][0]["transform"]["scale"]["y"] = math.nextafter(1.0, 2.0)
    runtime.write_bytes(json_bytes(doc))
    obs = original["observations"][request["observation"]]
    obs["objects"][body]["transform"] = doc["objects"][0]["transform"]
    original["files"][name] = obs["runtime"] = file_digest(runtime)
    manifest.write_bytes(json_bytes(original))
    refused(lambda: run(source, file_digest(manifest), root / "scale", fov=55.0, euler=True), "unit-scale")
    print("PASS principal frame, pose, equivalent turns, retimed holds, edit, ownership and scale controls")


def scale_control(root, source, pin, cli):
    """Check exact-scale endpoint samples without changing the original oracle."""
    copy_root = root / "scale-control"
    shutil.copytree(source, copy_root, symlinks=True)
    out = root / "scale-bake"
    proof = run(copy_root, pin, out, fov=55.0, euler=True)
    meta = read_json(out / "bake.json")
    states = meta["source"]["origin"]["states"]
    ticks = [states[r["sample_index"]]["tick"] for r in meta["frames"]]
    assert ticks == [0, 40, 80, 120, 160, 200, 200, 200]
    assert read_json(out / "scene.json")["objects"][0]["transform"]["scale"] == dict.fromkeys("xyz", 1)
    plan = make_plan(out / "scene.json", 0, 7, 1, [], 96, 54, None, studio_profile=root / "studio.json")
    path = Path(render(root / "scale-review", plan, cli, "libx264")["receipt"])
    run(copy_root, pin, out, bake_pin=proof["bake_pin"], preview=(path, file_digest(path)))
    print("PASS scale", ticks, proof["bake_pin"], [f["sha256"] for f in read_json(path)["frames"]])
    report = read_json(copy_root / "frames.json")
    for i in (0, 5):
        request = report["frames"][i]
        name = read_json(copy_root / request["request"])["scene"]["runtime_scene_path"]
        path = copy_root / name
        data = path.read_bytes()
        scene = read_json(path)
        transform = scene["objects"][0]["transform"]
        assert transform["scale"] == dict.fromkeys("xyz", 1)
        transform["scale"]["x"] = math.nextafter(1.0, 0.0)
        path.write_bytes(json_bytes(scene))
        changed = copy.deepcopy(report)
        obs = changed["observations"][request["observation"]]
        obs["objects"][scene["objects"][0]["object_id"]]["transform"] = transform
        changed["files"][name] = obs["runtime"] = file_digest(path)
        manifest = copy_root / "frames.json"
        manifest.write_bytes(json_bytes(changed))
        refused(lambda: run(copy_root, file_digest(manifest), root / "bad-scale", fov=55.0, euler=True),
                "unit-scale")
        path.write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("--frames-pin", required=True)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--previous-cli", type=Path)
    parser.add_argument("--scale-control", nargs=2, metavar=("RANGE", "PIN"))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        exercise_fixture(Path(folder), args.fixture, args.frames_pin, args.cli, args.previous_cli)
        if args.scale_control:
            scale_control(Path(folder), Path(args.scale_control[0]), args.scale_control[1], args.cli)
