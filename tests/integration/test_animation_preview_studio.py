"""Native authored motion, retimed camera, cut, holds and portable glass assets."""

import argparse
from pathlib import Path
import shutil

from test_animation_preview import REPO, fixture
from animation_preview import current_plan, make_plan, render, review_action
from shutter_sequence import json_bytes, read_json
from spectral_room_testbench import v


def refused(operation, reason):
    try:
        operation()
    except ValueError as error:
        assert reason in str(error), error
    else:
        raise AssertionError(f"expected refusal: {reason}")


def check(cli, root):
    scene, profile, review = root / "scene.json", root / "profile.json", root / "review"
    fixture(scene)
    doc = read_json(scene)
    author = doc["extensions"]["ray_tracing"]["authoring"]
    clock = author["camera_rig"]["cameras"][0]["clock"]
    clock.update(speed={"numerator": 1, "denominator": 2}, duration_frames=3)
    asset = "asset_sphere_64x32"
    name = f"assets/mesh_assets/{asset}.runtime.json"
    mesh = root / name
    mesh.parent.mkdir(parents=True)
    shutil.copyfile(REPO / "tests/fixtures/mesh_asset_runtime_spheres" / name, mesh)
    binding = {"runtime_mesh_path": name}
    doc["objects"].append(dict(
        object_id="aqua", object_type="mesh_asset_instance", space_mode_intent="3d",
        dimensional_mode="full_3d", geometry_ref=dict(kind="mesh_asset", id=asset, variant="runtime_default"),
        extensions=dict(line_drawing=binding), flags=dict(visible=True, locked=False, selectable=True),
        transform=dict(position=v(0, 0, .93), rotation=v(0, 0, 0), scale=v(.35, .35, .35))))
    author["object_materials"] = [
        dict(object_id="surface", material_id=0, alpha=1, object_color=0xff7744),
        dict(object_id="aqua", material_id=5, alpha=.2, object_color=0x44ccff,
             glass_transport_override=True, glass_transmission=1, glass_ior=1.5,
             glass_thin_walled=False, glass_absorption_distance=.5, roughness=0)]
    env = read_json(REPO/"tests/fixtures/studio_environment/cove.json")
    env.update(receivers={"surface": .35}, rotation_degrees=[-3*i for i in range(23)])
    controls = json_bytes({"studio_environment": env, "studio_card_gain": 1.5, "studio_exposure_ev": 1})
    profile.write_bytes(controls)
    args = scene, 10, 22, 3, [11, 14], 96, 54, None

    def plan():
        scene.write_bytes(json_bytes(doc))
        return make_plan(*args, studio_profile=profile, studio_passes=2)

    for bad in (str(mesh), "assets/../scene.json"):
        binding["runtime_mesh_path"] = bad
        refused(plan, "path")
    link = root / "assets/link.json"
    link.symlink_to(mesh)
    binding["runtime_mesh_path"] = "assets/link.json"
    refused(plan, "symlink")
    binding["runtime_mesh_path"] = name
    author["sequence"] = {"source": "unsupported"}
    refused(plan, "self-contained")
    del author["sequence"]
    profile.write_bytes(json_bytes({"camera_zoom": 3}))
    refused(plan, "only glass_studio")
    profile.write_bytes(controls)
    mapping = plan()
    refused(lambda: make_plan(*args), "inline")
    refused(lambda: current_plan(mapping), "motion preview only")
    refused(lambda: make_plan(*args, studio_profile=profile, studio_passes=5), "passes")
    assert [r["frame"] for r in mapping["frame_map"]] == [10, 11, 13, 14, 15, 16, 19, 22]
    assert [r["hold_frames"] for r in mapping["frame_map"]] == [1, 2, 1, 1, 1, 3, 3, 1]
    result = render(review, mapping, cli, "libx264")
    receipt = read_json(Path(result["receipt"]))
    assert receipt["stream"]["avg_frame_rate"] == "24000/1001"
    assert int(receipt["stream"]["nb_frames"]) == 13
    for row in receipt["frames"]:
        f = row["frame"]
        assert row["evaluated_scene_source"] == 2  # No authored light timeline.
        assert row["objects"][0]["source"] == 3  # Authored scene timeline.
        x, y, z = row["objects"][0]["position"]
        assert row["objects"][0]["object_id"] == "surface"
        assert abs(x - (.1 * (f - 10) - .6)) < 1e-12 and y == z == 0
        fov = 42 + min((f - 10) / 2, 2) if f < 16 else 49
        assert abs(row["camera"]["fov_y"] - fov) < 1e-12, (f, row["camera"])
        assert {hit["object_id"] for hit in row["hits"] if hit["primary_hit_pixels"]} == {"surface", "aqua"}
        assert row["studio"]["glass_studio"]["camera_samples"] == 96 * 54 * 2
        assert row["studio"]["studio_environment"]["rotation_degrees"] == -3*f
        assert row["studio"]["studio_receiver_model"]
        print(f, x, fov, row["sha256"])
    job = result["job_id"]
    for resource in (mesh, profile):
        data = resource.read_bytes()
        resource.write_bytes(data + b" ")
        assert review_action(review, "results", job)["stale"]
        refused(lambda: review_action(review, "accept", job), "stale")
        refused(lambda: render(review, mapping, cli, "libx264"), "stale")
        resource.write_bytes(data)
    profile.write_bytes(json_bytes({"studio_exposure_ev": 500}))
    refused(lambda: render(review, plan(), cli, "libx264"), "preflight failed")
    profile.write_bytes(controls)
    assert not review_action(review, "accept", job)["stale"]
    print("PASS studio asset binding, retimed camera, interpolation, hold, cut, exact playback and recovery")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    args = parser.parse_args()
    args.output_root.mkdir()
    check(args.cli.resolve(strict=True), args.output_root.resolve())
