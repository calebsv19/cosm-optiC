"""Exercise a sealed SR13 rigid translation fixture, relocation, edits and replay."""

import argparse
from fractions import Fraction
from pathlib import Path
import shutil
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools"))
from animation_preview import make_plan, render
from bake_scene_frames import run
from shutter_sequence import file_digest, json_bytes, read_json


def refused(call, reason):
    try:
        call()
    except ValueError as error:
        assert reason in str(error), error
    else:
        raise AssertionError(f"missing refusal for {reason}")


def exercise(root, args):
    source = args.source.resolve()
    pin = args.frames_pin
    cli = args.cli.resolve(strict=True)
    project = root / "baked"
    options = dict(rate=args.rate, fov=args.fov_y)
    wrong = "0" * 64
    refused(lambda: run(source, wrong, project, **options), "wrong frame report pin")
    refused(lambda: run(source, pin, project, fov=args.fov_y,
                        rate=Fraction(1) if args.rate is None else None), "rate")
    assert not project.exists()
    result = run(source, pin, project, **options)
    refused(lambda: run(source, pin, project, **options), "new bake directory")
    new = root / "relocated"
    project.rename(new)
    bake_pin = result["bake_pin"]
    refused(lambda: run(source, pin, new, bake_pin=wrong), "wrong bake pin")
    assert run(source, pin, new, bake_pin=bake_pin) == result
    record = read_json(new / "bake.json")
    scene = new / "scene.json"
    doc = read_json(scene)
    timeline = doc["extensions"]["ray_tracing"]["authoring"]["scene_timeline"]
    z = next(t for t in timeline["tracks"] if t["property_id"] == "object/transform/position_z")
    profile = root / "studio.json"
    profile.write_bytes(json_bytes({"studio_exposure_ev": 1}))
    first, last = (record["frames"][i]["authored_frame"] for i in (0, -1))

    def capture(end):
        plan = make_plan(scene, first, end, 1, [], 96, 54, None, studio_profile=profile)
        movie = render(root / ("preview" if end == last else "edit"), plan, cli, "libx264")
        return Path(movie["receipt"])

    receipt = capture(last)
    assert run(source, pin, new, bake_pin=bake_pin, preview=(receipt, file_digest(receipt)))["video_sha256"]
    refused(lambda: run(source, pin, new, bake_pin=bake_pin, preview=(receipt, wrong)), "wrong preview")
    frames = read_json(receipt)["frames"]
    assert [r["frame"] for r in frames] == list(range(first, last + 1))
    for i, row in enumerate(record["frames"]):
        if row["cut_before"]:
            assert z["keys"][i-1]["interpolation"] == "step"
        if row["repeated_view"]:
            assert frames[i]["camera"] == frames[i-1]["camera"]
    invalid = root / "invalid-preview.json"
    stale = read_json(receipt)
    stale["frames"][0]["objects"][0]["position"][0] += 1
    invalid.write_bytes(json_bytes(stale))
    refused(lambda: run(source, pin, new, bake_pin=bake_pin,
                        preview=(invalid, file_digest(invalid))), "native placement mismatch")
    print("native BMP hashes", [r["sha256"] for r in frames])
    z["keys"][0]["value"] += 0.125
    scene.write_bytes(json_bytes(doc))
    refused(lambda: run(source, pin, new, bake_pin=bake_pin), "edited or stale")
    edited = read_json(capture(first))["frames"][0]
    name = z["target_id"].removeprefix("object/")
    moved = next(o for o in edited["objects"] if o["object_id"] == name)
    assert moved["position"][2] == z["keys"][0]["value"] and frames[0]["sha256"] != edited["sha256"]
    print("edited", name, moved["position"], edited["sha256"])
    z["keys"][0]["value"] = record["frames"][0]["positions"][name][2]
    scene.write_bytes(json_bytes(doc))
    assert run(source, pin, new, bake_pin=bake_pin) == result
    mesh = new / next(iter(record["base_index"]["assets"]))
    with mesh.open("ab") as stream:
        stream.write(b" ")
    refused(lambda: run(source, pin, new, bake_pin=bake_pin), "stale baked mesh")

    # Mutate only disposable copies. Re-pin each inconsistent source to exercise
    # semantic refusal independently of ordinary file digest verification.
    copy = root / "copy"
    shutil.copytree(source, copy, symlinks=True)
    assert run(copy, pin, root / "regenerated", **options) == result
    manifest = copy / "frames.json"
    report = read_json(manifest)
    out = root / "invalid"
    row = report["frames"][-1]
    runtime = read_json(copy / row["request"])["scene"]["runtime_scene_path"]
    pose = copy / runtime
    original = pose.read_bytes()
    pose.write_bytes(original + b" ")
    refused(lambda: run(copy, pin, out, **options), "stale frame input")
    for kind in ("material", "rotation", "geometry"):
        pose.write_bytes(original)
        data = read_json(pose)
        report = read_json(source / "frames.json")
        obs = report["observations"][row["observation"]]
        obj = next(o for o in data["objects"] if o["object_id"] == name)
        if kind == "material":
            data["extensions"]["ray_tracing"]["authoring"]["object_materials"][0]["roughness"] = .321
        elif kind == "rotation":
            obj["transform"]["rotation"]["z"] = 17
            obs["objects"][name]["transform"] = obj["transform"]
        else:
            obj["geometry_ref"]["id"] = "changed"
        pose.write_bytes(json_bytes(data))
        report["files"][runtime] = obs["runtime"] = file_digest(pose)
        manifest.write_bytes(json_bytes(report))
        refused(lambda: run(copy, file_digest(manifest), out, **options), "geometry")
        assert not out.exists()
    assert file_digest(source / "frames.json") == pin
    print("PASS native placement bake, cut/hold checks, relocation, stale inputs, edit and refusals")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--frames-pin", required=True)
    parser.add_argument("--rate", type=Fraction)
    parser.add_argument("--fov-y", type=float, required=True)
    parser.add_argument("--cli", required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        exercise(Path(folder), args)
