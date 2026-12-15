#!/usr/bin/env python3
"""Bake sealed SR13 placement samples into one editable optiC scene, or verify a bake."""

import argparse
from fractions import Fraction
from itertools import groupby
import math
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from animation_preview import authored_clock, MAX_FRAME, PLAN, RESULT
from placement_bake import read_poses, vector
from placement_rotation import check_rotation
from scene_workflow_bundle import contained, references
from sequence_temporal_review import verify_video
from spectral_scene_inputs import check_camera
from shutter_sequence import file_digest, json_bytes, ratio, rational, read_json, require, value_digest, write_new


def camera_values(views):
    previous = None
    for view in views:
        eye = vector(view["camera_position"])
        x, y, z = [v - e for v, e in zip(vector(view["camera_look_at"]), eye)]
        require(math.hypot(x, y) > 0 and view["camera_zoom"] > 0, "unsupported camera axis or zoom")
        yaw = math.atan2(x, -y)
        if previous is not None:
            yaw = previous + math.remainder(yaw - previous, math.tau)
        previous = yaw
        yield eye, yaw, math.atan2(z, math.hypot(x, y))


def author(scene, poses, rate, fov):
    require(1 <= fov <= 179, "supply the verified native vertical FOV in degrees")
    start = poses[0].get("presentation", {}).get("frame", 0)
    require(0 <= start <= MAX_FRAME - len(poses) + 1, "outside authored frame range")
    span = dict(start_frame=start, frame_count=len(poses))
    tracks, shots, cameras, cuts = [], [], [], set()

    def track(target, channel, unit, first, values):
        require(len(target.encode()) < 64, f"native timeline target too long: {target}")
        keys = []
        for frame, value in enumerate(values, start + first):
            keys.append(dict(frame=frame, value=value,
                             interpolation="step" if frame + 1 in cuts else "linear",
                             incoming_handle=dict(frame_offset=0, value_offset=0),
                             outgoing_handle=dict(frame_offset=0, value_offset=0)))
        tracks.append(dict(id=f"bake_{len(tracks)}", target_id=target, property_id=channel,
                           source="authored", enabled=True, unit=unit, keys=keys,
                           value_type="vec3" if isinstance(values[0], list) else "scalar"))

    for i, (name, segment) in enumerate(groupby(poses, lambda p: p.get("presentation", {}).get("shot"))):
        rows = list(segment)
        first = rows[0]["index"]
        if first:
            cuts.add(start + first)
        shot_id, camera_id = f"shot_{i}", f"camera/bake_{i}"
        views = [row["view"] for row in rows]
        zoom = views[0]["camera_zoom"]
        require(all(v["camera_zoom"] == zoom for v in views), f"{name}: varying zoom within a shot")
        for j, row in enumerate(rows):
            if "presentation" in row:
                shot = row["presentation"]
                require(shot["shot_offset"] == j and shot["camera_id"] == rows[0]["presentation"]["camera_id"],
                        "inconsistent shot offsets or cameras")
            row.update(authored_frame=start + first + j, clip_pts_s=rational(Fraction(first + j) / rate),
                       native_shot=shot_id, native_camera=camera_id,
                       cut_before=bool(first and not j), repeated_view=bool(j and views[j] == views[j-1]))
        eyes, yaws, pitches = zip(*camera_values(views))
        shots.append(dict(id=shot_id, camera_id=camera_id, start_frame=first, frame_count=len(rows),
                          clip_start=rational(Fraction(0))))
        cameras.append(dict(id=camera_id, position=eyes[0], yaw=yaws[0], pitch=pitches[0],
                            fov_y=fov, zoom=zoom, clock=dict(mode="continuous", offset=rational(Fraction(0)),
                            speed=rational(Fraction(1)), duration_frames=len(poses), end_behavior="hold")))
        track(camera_id, "camera/position", "world_distance", first, eyes)
        track(camera_id, "camera/yaw", "radians", first, yaws)
        track(camera_id, "camera/pitch", "radians", first, pitches)
    for name in sorted(poses[0]["positions"]):
        for axis, key in enumerate("xyz"):
            track("object/" + name, "object/transform/position_" + key, "world_distance", 0,
                  [p["positions"][name][axis] for p in poses])
    for name in poses[0].get("rotation_degrees", {}):
        for axis, key in enumerate("xyz"):
            track("object/" + name, "object/transform/euler_" + key, "degrees", 0,
                  [p["rotation_degrees"][name][axis] for p in poses])
    require(len(tracks) <= 64 and len(cameras) <= 16, "exceeds native 64 tracks or 16 cameras")
    settings = scene["extensions"]["ray_tracing"]["authoring"]
    settings["scene_timeline"] = dict(version=1, rate=rational(rate), range=span, tracks=tracks)
    settings["camera_rig"] = dict(schema="ray_camera_rig_v1", version=1, rate=rational(rate),
                                  range=span, cameras=cameras, shots=shots)
    authored_clock(scene, studio=True)


def derive(root, pin, rate, fov, euler):
    source, fps, scene, assets, inspection, poses = read_poses(root, pin, rate, euler)
    # The producer index describes a single frozen pose. Preserve it separately
    # so an edited timeline never claims those bounds are its evaluated bounds.
    index = scene["extensions"].pop("shared_objects")
    paths = [o["extensions"]["line_drawing"]["runtime_mesh_path"] for o in scene["objects"]
             if o["object_type"] == "mesh_asset_instance"]
    require(set(paths) == assets.keys() and sorted(paths) == sorted(references(scene)),
            "expected only indexed local runtime mesh dependencies")
    for name, path in assets.items():
        mesh = read_json(path)
        require(mesh["schema_family"] == "codework_geometry" and
                mesh["schema_variant"] == "mesh_asset_runtime_v1" and not any(references(mesh)),
                f"{name}: expected self-contained runtime mesh")
    author(scene, poses, fps, fov)
    report = source.report
    record = dict(schema="optic_placement_bake_v1", frames_pin=pin, scene_sha256=value_digest(scene),
                  kind="editable_sampled_placements", world_unit="m", rate=rational(fps),
                  rate_origin="presentation" if "presentation" in report else "explicit",
                  fov_y_degrees=fov, fov_origin="explicit", base_index=index, frames=poses,
                  interpolation="linear sampled XYZ and unwrapped yaw/pitch, step object keys before cuts",
                  source_inspection_not_applied=inspection,
                  source={k: v for k, v in report.items() if k not in ("files", "observations", "frames")})
    if "rotation_degrees" in poses[0] or "states" in report["origin"]:
        record["euler_xyz"] = True
        record["interpolation"] += ", absolute signed Euler degrees X then Y then Z, no wrapping"
    return source, scene, assets, record


def verify_files(out, scene, record):
    require(file_digest(contained(out, "scene.json")) == value_digest(scene),
            "edited or stale scene, derivative no longer matches the bake")
    for name, sha in record["base_index"]["assets"].items():
        require(file_digest(contained(out, name)) == sha, f"stale baked mesh {name}")
    require(file_digest(contained(out, "bake.json")) == value_digest(record),
            "bake provenance differs from source or selected settings")


def verify_preview(path, pin, record):
    """Bind a separately pinned, full-rate animation_preview result by content after relocation."""
    require(file_digest(path) == pin, "wrong preview pin")
    result = read_json(path)
    plan = result["plan"]
    rows = record["frames"]
    require(result["schema"] == RESULT and plan["schema"] == PLAN and
            result["plan_sha256"] == value_digest(plan) and plan["scene_sha256"] == record["scene_sha256"] and
            plan["studio"]["meshes"] == record["base_index"]["assets"] and plan["rate"] == record["rate"] and
            len(result["frames"]) == len(plan["frame_map"]) == plan["frame_count"] == len(rows),
            "expected a full authored studio preview of this bake")
    for row, slot, sample in zip(rows, plan["frame_map"], result["frames"]):
        f = row["authored_frame"]
        require(sample["frame"] == slot["frame"] == f and slot["pts_s"] == row["clip_pts_s"] and
                slot["hold_frames"] == 1, f"frame {f}: preview address or playback mismatch")
        check_camera({"evaluated_camera": sample["camera"]}, row["view"])
        require(sample["camera"]["fov_y"] == record["fov_y_degrees"] and not sample["orientation"]["enabled"],
                f"frame {f}: camera projection changed")
        check_rotation(sample["objects"], row.get("rotation_degrees", {}), f)
        positions = {o["object_id"]: o["position"] for o in sample["objects"]
                     if o["source"] == 3}
        require(positions == row["positions"] and len(positions) == len(sample["objects"]),
                f"frame {f}: native placement mismatch")
    movie = path.resolve().with_name("preview.mp4")
    require(file_digest(movie) == result["video_sha256"], "changed preview movie")
    stream = verify_video(movie, ratio(plan["rate"]), len(rows), timeout=120)
    require((stream["width"], stream["height"]) == (plan["width"], plan["height"]) and
            file_digest(movie) == result["video_sha256"] and file_digest(path) == pin, "preview changed")
    return result["video_sha256"]


def run(root, pin, out, rate=None, fov=None, bake_pin=None, preview=None, *, euler=False):
    root = root.resolve(strict=True)
    out = out.absolute()
    require(not out.is_symlink() and not out.resolve().is_relative_to(root), "use a separate output directory")
    if bake_pin is not None:
        record = contained(out, "bake.json")
        require(file_digest(record) == bake_pin, "wrong bake pin")
        meta = read_json(record)
        euler = meta.get("euler_xyz", False)
        fov = meta["fov_y_degrees"]
        rate = None if meta["rate_origin"] == "presentation" else ratio(meta["rate"])
    else:
        require(not out.exists(), "select a new bake directory")
    source, scene, assets, record = derive(root, pin, rate, fov, euler)
    if bake_pin is None:
        with tempfile.TemporaryDirectory(dir=out.parent, prefix=".optic-bake-") as tmp:
            stage = Path(tmp)
            for name, path in assets.items():
                target = contained(stage, name)
                target.parent.mkdir(parents=True, exist_ok=True)
                require(not target.exists(), f"mesh path collision: {name}")
                shutil.copyfile(path, target)
            write_new(stage / "scene.json", scene)
            write_new(stage / "bake.json", record)
            read_json(stage / "bake.json")
            read_json(stage / "scene.json")
            verify_files(stage, scene, record)
            source.verify()
            require(not out.exists() and not out.is_symlink(), "output appeared during bake")
            stage.rename(out)
    else:
        require(value_digest(record) == bake_pin, "bake does not derive from these pinned frames")
        verify_files(out, scene, record)
        source.verify()
    result = dict(bake_pin=value_digest(record), frames_pin=pin, scene_sha256=record["scene_sha256"],
                  frame_count=len(record["frames"]), rate=record["rate"])
    if preview is not None:
        path, digest = preview
        result.update(preview_pin=digest, video_sha256=verify_preview(Path(path), digest, record))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    for action in ("bake", "verify"):
        command = actions.add_parser(action)
        command.add_argument("source", type=Path)
        command.add_argument("--frames-pin", required=True)
        command.add_argument("--out", type=Path, required=True, help="editable project directory")
        if action == "bake":
            command.add_argument("--euler-xyz", action="store_true", help="key signed mesh XYZ angles in degrees")
            command.add_argument("--rate", help="required only without a presentation clock")
            command.add_argument("--fov-y", required=True, type=float, help="source native FOV in degrees")
        else:
            command.add_argument("--preview", nargs=2, metavar=("PREVIEW_JSON", "SHA256"))
            command.add_argument("--bake-pin", required=True, help="independent bake.json SHA-256")
    args = parser.parse_args()
    try:
        rate = Fraction(args.rate) if getattr(args, "rate", None) is not None else None
        result = run(args.source, args.frames_pin, args.out, rate,
                     getattr(args, "fov_y", None), getattr(args, "bake_pin", None), getattr(args, "preview", None),
                     euler=getattr(args, "euler_xyz", False))
        sys.stdout.buffer.write(json_bytes(result))
    except (ValueError, OSError, KeyError, IndexError, TypeError, ArithmeticError, AttributeError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"Placement {args.action}: {exc}\n")


if __name__ == "__main__":
    main()
