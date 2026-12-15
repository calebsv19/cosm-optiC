#!/usr/bin/env python3
"""Plan, render and review an exact-duration local Direct Light motion clip."""

import argparse
from fractions import Fraction
import math
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
from uuid import uuid4

from animation_preview_review import (
    RETENTION_ACTIONS, SCHEMA as REVIEW_SCHEMA, change, inventory, job_path, manage_retention,
    recover, replace_accepted, review_lock, tree_bytes,
)
import studio_rotation
from animation_preview_studio import MESH, studio_inputs, studio_readback, verify_meshes
from scene_workflow_bundle import references
from scene_workflow_delivery import frame_manifest
from sequence_encoder import encoding_args, preflight_encoder
from sequence_temporal_review import verify_video
from shutter_sequence import (
    config_inventory, copy_config, file_digest, json_bytes, ratio, rational,
    read_json, require, sync_dir, value_digest, write_new,
)

PLAN = "optic_animation_preview_plan_v1"
RESULT = "optic_animation_preview_result_v1"
CONFIG = Path(__file__).resolve().parents[1] / "config"
INLINE_OBJECTS = {
    "box_primitive", "rect_prism_primitive", "plane_primitive", "sphere_primitive",
    "curve_path", "point_set", "edge_set",
}
MAX_FRAME = 1_000_000_000  # Native editor frame address domain.
TIMEOUT = 120
METADATA_BYTES = 4 * 1024 * 1024  # Same budget as the local JSON receipt reader.


def object_value(value, label):
    require(type(value) is dict, f"expected {label} object")
    return value


def authored_rate(value):
    value = object_value(value, "timeline rate")
    num, den = value.get("numerator"), value.get("denominator")
    require(all(type(n) is int and 1 <= n <= 1_000_000 for n in (num, den)),
            "invalid authored frame rate")
    return Fraction(num, den)


def authored_clock(doc, *, studio=False):
    require(doc.get("schema_family") == "codework_scene" and
            doc.get("schema_variant") == "scene_runtime_v1",
            "preview needs a saved codework_scene / scene_runtime_v1")
    extensions = object_value(doc.get("extensions"), "extensions")
    ray = object_value(extensions.get("ray_tracing"), "ray_tracing extension")
    author = object_value(ray.get("authoring"), "authoring")
    timeline = object_value(author.get("scene_timeline"), "scene_timeline")
    objects = doc.get("objects")
    allowed = INLINE_OBJECTS | {MESH} if studio else INLINE_OBJECTS
    require(type(objects) is list and all(type(o) is dict and o.get("object_type") in allowed
            and not o.get("curve_asset_ref") and not o.get("procedural_solid_material_ref")
            for o in objects), "preview needs inline scene geometry")
    require(not extensions.get("rigid_scene") and not ray.get("rigid_result") and
            not any(author.get(key) for key in ("sequence", "shutter_volume", "sequence_volume")) and
            (studio or not any(references(doc))), "preview needs a self-contained authored scene")
    rate = authored_rate(timeline.get("rate"))
    span = object_value(timeline.get("range"), "timeline range")
    start, count = span.get("start_frame"), span.get("frame_count")
    require(type(start) is int and type(count) is int and count > 0, "invalid authored frame range")
    cuts = []
    if "camera_rig" in author:
        rig = object_value(author["camera_rig"], "camera rig")
        rig_span = object_value(rig.get("range"), "rig range")
        require(authored_rate(rig.get("rate")) == rate and
                (rig_span.get("start_frame"), rig_span.get("frame_count")) == (start, count),
                "camera rig and authored timeline clocks differ")
        shots = rig.get("shots")
        require(type(shots) is list and bool(shots), "camera rig requires a shot edit")
        cursor = 0
        for shot in shots:
            shot = object_value(shot, "shot")
            first, length = shot.get("start_frame"), shot.get("frame_count")
            require(type(first) is int and first == cursor and type(length) is int and length > 0,
                    "invalid shot edit bounds")
            if cursor:
                cuts.append(start + cursor)
            cursor += length
        require(cursor == count, "shot edit must cover the authored timeline")
    return rate, start, start + count - 1, cuts


def make_plan(scene, first, last, step, pins, width, height, ambient, *, studio_profile=None, studio_passes=1):
    require(all(type(n) is int for n in (first, last, step, width, height)) and
            0 <= first <= last <= MAX_FRAME and step > 0, "invalid preview range or sample step")
    require(16 <= width <= 2048 and 16 <= height <= 2048 and
            width % 2 == height % 2 == 0, "preview needs even dimensions from 16 through 2048")
    require(type(pins) is list and all(type(n) is int and first <= n <= last for n in pins),
            "event pins must be whole frames inside the preview range")
    require(ambient is None or (type(ambient) in (int, float) and math.isfinite(ambient) and
            0 <= ambient <= 1), "ambient fill must be in [0, 1]")
    scene = scene.resolve(strict=True)
    digest = file_digest(scene)
    require(type(studio_passes) is int and 1 <= studio_passes <= 4 and
            (studio_profile is not None or studio_passes == 1), "use 1–4 passes with --studio-profile")
    doc = object_value(read_json(scene), "scene")
    rate, start, end, cuts = authored_clock(doc, studio=studio_profile is not None)
    require(file_digest(scene) == digest, "scene changed while planning")
    require(start <= first <= last <= end, f"preview range must be inside authored frames {start}–{end}")
    effective_pins = set(pins) | {last}
    for cut in cuts:
        if first <= cut <= last:
            effective_pins.add(cut)
            if cut > first:
                effective_pins.add(cut - 1)
    count = last - first + 1
    grid = range(first, last + 1, step)
    message = "preview frame map exceeds the metadata budget; select a shorter span or larger step"
    require(len(grid) + len(effective_pins) <= METADATA_BYTES // 128, message)
    frames = sorted(set(grid) | effective_pins)
    frame_map = [
        {"frame": f, "pts_s": rational(Fraction(f - first) / rate), "hold_frames": following - f}
        for f, following in zip(frames, frames[1:] + [last + 1])
    ]
    plan = {
        "schema": PLAN, "scene": str(scene), "scene_sha256": digest,
        "first": first, "last": last, "step": step, "pins": sorted(set(pins)),
        "rate": rational(rate), "frame_count": count, "duration_s": rational(Fraction(count) / rate),
        "width": width, "height": height, "ambient": ambient,
        "integrator": "direct_light", "temporal_passes": studio_passes,
        "camera_selection": "authored_shot_edit",
        "render_count": len(frames), "frame_map": frame_map,
        "estimated_frame_bytes": len(frames) * (width * height * 4 + 128),
    }
    if studio_profile is not None:
        require(ambient is None, "studio profiles cannot override ambient fill")
        plan["studio"] = studio_inputs(scene, doc, studio_profile)
        studio_rotation.evaluate(plan["studio"]["settings"], last)
    require(len(json_bytes(plan)) + 512 * len(frames) < METADATA_BYTES, message)
    return plan


def current_plan(plan, *, allow_studio=False):
    require(type(plan) is dict and plan.get("schema") == PLAN, "expected animation preview plan")
    require(allow_studio or "studio" not in plan, "studio plans are for authored motion preview only")
    profile = Path(plan["studio"]["profile"]) if "studio" in plan else None
    expected = make_plan(Path(plan["scene"]), plan["first"], plan["last"], plan["step"],
                         plan["pins"], plan["width"], plan["height"], plan["ambient"],
                         studio_profile=profile, studio_passes=plan["temporal_passes"])
    require(json_bytes(plan) == json_bytes(expected), "preview plan changed or scene is stale; plan again")
    return expected


class PreviewCanceled(ValueError):
    """The job stopped before publishing a new candidate."""


def render_process(args, lock_fd, *, cancel=None, **options):
    if cancel is None:
        return subprocess.run(args, capture_output=True, timeout=TIMEOUT, pass_fds=(lock_fd,), **options)
    deadline = time.monotonic() + TIMEOUT
    with subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          pass_fds=(lock_fd,), **options) as child:
        try:
            while True:
                cancel()
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise subprocess.TimeoutExpired(args, TIMEOUT)
                try:
                    out, err = child.communicate(timeout=min(0.15, remaining))
                    return subprocess.CompletedProcess(args, child.returncode, out, err)
                except subprocess.TimeoutExpired:
                    continue
        except BaseException:
            child.kill()
            child.communicate()
            raise


def native_frame(cli, workspace, plan, frame, lock_fd, cancel=None):
    run = workspace / f"frame-{frame}"
    run.mkdir()
    inspection = {"object_audit_enabled": False}
    if "studio" in plan:
        inspection.update(preset="glass_studio", object_audit_enabled=True, **studio_rotation.evaluate(plan["studio"]["settings"], frame))
    if plan["ambient"] is not None:
        inspection.update(environment_light_mode="ambient", ambient_strength=plan["ambient"])
    request = {
        "schema_version": "ray_tracing_agent_render_request_v1",
        "scene": {"runtime_scene_path": "../scene.json"},
        "volume": {"enabled": False},
        "render": {"start_frame": frame, "frame_count": 1, "width": plan["width"],
                   "height": plan["height"], "integrator_3d": plan["integrator"],
                   "temporal_frames": plan["temporal_passes"], "denoise_enabled": False},
        "output": {"root": "output", "overwrite": False},
        "inspection": inspection,
    }
    write_new(run / "request.json", request)
    env = {"PATH": os.environ.get("PATH", os.defpath), "LC_ALL": "C",
           "RAY_TRACING_PROGRAM_ROOT": str(workspace), "TMPDIR": str(workspace / "tmp")}

    def invoke(operation):
        path = run / ("summary.json" if operation == "render" else "preflight.json")
        result = render_process([
            str(cli), "--request", str(run / "request.json"), "--" + operation,
            "--summary", str(path), "--summary-file-only",
        ], lock_fd, cancel=cancel, cwd=workspace, env=env, text=True, errors="replace")
        summary = read_json(path) if path.is_file() else {}
        if result.returncode:
            detail = summary.get("diagnostics") or result.stderr.strip() or result.stdout.strip()
            raise ValueError(f"frame {frame} {operation} failed: {detail[-1000:]}")
        return summary

    details = {}
    if "studio" in plan:
        preflight = invoke("preflight")
        details = studio_readback(plan, preflight, frame)
    summary = invoke("render")
    if details:
        require(details == studio_readback(plan, summary, frame) and
                preflight["evaluated_camera"] == summary["evaluated_camera"],
                f"studio evaluation changed after preflight at frame {frame}")
    require(summary.get("schema_version") == "ray_tracing_headless_summary_v1" and
            summary.get("integrator_3d") == "direct_light" and
            summary.get("frames_rendered") == 1 and summary.get("route_native_3d") is True and
            summary.get("evaluated_scene_bound") is True and
            summary.get("evaluated_scene_first_frame") == summary.get("evaluated_scene_last_frame") == frame and
            summary.get("evaluated_camera", {}).get("valid") is True,
            f"native render did not verify authored frame {frame}")
    directory = run / "output" / "frames"
    entry, = frame_manifest(directory, frame, 1, plan["width"], plan["height"])
    return directory / entry["path"], {"frame": frame, "sha256": entry["sha256"],
                                       "camera": summary["evaluated_camera"], **details}


def encode_preview_slots(stage, movie, rate, count, dimensions, encoder, len_frames,
                         lock_fd, progress, cancel, *, extension):
    cancel()
    progress("encoding", len_frames, len_frames)
    encode = render_process([
        encoder["ffmpeg"], "-v", "error", "-nostdin", "-n", "-framerate", str(rate),
        "-start_number", "0", "-i", str(stage / f"slot_%010d.{extension}"),
        "-frames:v", str(count), *encoding_args(encoder["encoder"]),
        "-pix_fmt", "yuv420p", "-movflags", "+faststart", "-video_track_timescale",
        str(rate.numerator), "-movie_timescale", str(rate.numerator), str(movie),
    ], lock_fd, cancel=cancel, text=True, errors="replace")
    cancel()
    require(encode.returncode == 0, f"preview encode failed: {encode.stderr.strip()[-1000:]}")
    progress("verifying", len_frames, len_frames)
    stream = verify_video(movie, rate, count, encoder["ffmpeg"], encoder["ffprobe"],
                          TIMEOUT, pass_fds=(lock_fd,))
    require((stream["width"], stream["height"], stream["codec_name"]) ==
            (*dimensions, encoder["codec"]),
            "video dimensions or codec differ from the preview plan")
    return stream


def build_clip(root, plan, cli, encoder, lock_fd, progress, cancel):
    workspace = root / "work"
    workspace.mkdir()
    (workspace / "tmp").mkdir()
    scene = workspace / "scene.json"
    shutil.copyfile(plan["scene"], scene)
    require(file_digest(scene) == plan["scene_sha256"], "scene changed during preview snapshot")
    if "studio" in plan:
        verify_meshes(plan, workspace, snapshot=True)
    copy_config(CONFIG, workspace / "config")
    configs = config_inventory(workspace)
    renderer_digest = file_digest(cli)
    stage = workspace / "slots"
    stage.mkdir()
    receipts = []
    receipt_bytes = len(json_bytes(plan))
    slot = 0
    for row in plan["frame_map"]:
        cancel()
        progress("rendering", len(receipts), plan["render_count"])
        source, receipt = native_frame(cli, workspace, plan, row["frame"], lock_fd, cancel)
        receipts.append(receipt)
        receipt_bytes += len(json_bytes(receipt))
        require(receipt_bytes <= METADATA_BYTES, "preview receipt too large; select fewer frames")
        for i in range(slot, slot + row["hold_frames"]):
            # Link playback slots only inside disposable work. Native frame
            # files retain their absolute authored addresses.
            (stage / f"slot_{i:010d}.bmp").symlink_to(source)
        slot += row["hold_frames"]
    movie = root / "preview.mp4"
    stream = encode_preview_slots(stage, movie, ratio(plan["rate"]), plan["frame_count"],
                                  (plan["width"], plan["height"]), encoder, len(receipts),
                                  lock_fd, progress, cancel, extension="bmp")
    require(file_digest(scene) == plan["scene_sha256"] and file_digest(cli) == renderer_digest and
            config_inventory(workspace) == configs, "preview render inputs changed")
    if "studio" in plan:
        verify_meshes(plan, workspace)
    current_plan(plan, allow_studio=True)
    cancel()
    with movie.open("rb") as stream_file:
        os.fsync(stream_file.fileno())
    working_bytes = tree_bytes(workspace)
    receipt = {
        "schema": RESULT, "job_id": root.name.removeprefix("run-"), "plan": plan,
        "plan_sha256": value_digest(plan), "renderer_sha256": renderer_digest,
        "configuration_sha256": value_digest(configs), "encoder": encoder, "stream": stream,
        "video_sha256": file_digest(movie), "video_bytes": movie.stat().st_size,
        "frames": receipts, "working_bytes_retired": working_bytes,
    }
    require(len(json_bytes(receipt)) <= METADATA_BYTES, "preview receipt too large; select fewer frames")
    write_new(root / "preview.json", receipt)
    shutil.rmtree(workspace)
    sync_dir(root)


def retained_result(root, job, *, fresh=False):
    if job is None:
        return None
    directory = job_path(root, job)
    require(directory.is_dir() and not directory.is_symlink(), "preview result directory is missing")
    record = directory / "preview.json"
    movie = directory / "preview.mp4"
    receipt = read_json(record)
    require(receipt.get("schema") == RESULT and receipt.get("job_id") == job and
            value_digest(receipt["plan"]) == receipt["plan_sha256"] and
            file_digest(movie) == receipt["video_sha256"],
            "preview result or media changed")
    plan = receipt["plan"]
    if fresh:
        current_plan(plan, allow_studio=True)
    try:
        if not fresh and "studio" in plan:
            current_plan(plan, allow_studio=True)
        stale = file_digest(Path(plan["scene"])) != plan["scene_sha256"]
    except (OSError, ValueError):
        stale = True
    return {"job_id": job, "video": str(movie), "receipt": str(record),
            "bytes": movie.stat().st_size + record.stat().st_size, "plan_sha256": receipt["plan_sha256"],
            "stale": stale, "working_bytes_retired": receipt["working_bytes_retired"]}


def render(root, plan, cli, encoder_name, *, progress=lambda *_: None, cancel=lambda: None):
    current_plan(plan, allow_studio=True)
    scene = Path(plan["scene"])
    require(not scene.is_relative_to(root), "save the scene outside the preview review")
    if "studio" in plan:
        studio = plan["studio"]
        require(not Path(studio["profile"]).resolve().is_relative_to(root) and
                all(not (scene.parent / name).is_relative_to(root) for name in studio["meshes"]),
                "keep studio inputs outside the preview review")
    cli = cli.resolve(strict=True)
    require(cli.is_file() and os.access(cli, os.X_OK), "native renderer is not executable")
    progress("checking encoder", 0, plan["render_count"])
    cancel()
    encoder = preflight_encoder(encoder=encoder_name)
    cancel()
    def build(directory, lock_fd, _state):
        build_clip(directory, plan, cli, encoder, lock_fd, progress, cancel)
    return publish_preview(root, plan["estimated_frame_bytes"], build, retained_result, cancel)


def publish_preview(root, estimated_bytes, build, reader, cancel, *, schema=REVIEW_SCHEMA):
    with review_lock(root, create=True, schema=schema) as (state, reclaimed, lock_fd):
        require(shutil.disk_usage(root).free >= estimated_bytes,
                "available storage is smaller than the estimated native frames")
        job = uuid4().hex
        state = change(root, state, working=job)
        directory = job_path(root, job)
        directory.mkdir(mode=0o700)
        sync_dir(root)
        try:
            build(directory, lock_fd, state)
            result = reader(root, job, fresh=True)
            cancel()
        except Exception:
            recover(root, state)
            raise
        published = change(root, state, candidate=job, working=None, retiring=state["candidate"])
        _, replaced = recover(root, published)
        return {**result, "retired_review_bytes": reclaimed + replaced}


def review_action(root, action, job, *, reader=retained_result, schema=REVIEW_SCHEMA):
    read_only = action in ("results", "inventory", "prune-plan")
    with review_lock(root, schema=schema, read_only=read_only) as (state, reclaimed, _):
        if action == "inventory":
            return inventory(root, state)
        if action in RETENTION_ACTIONS:
            result = manage_retention(root, state, action, job)
            if action == "prune":
                result["recovered_bytes"] = reclaimed
            return result
        if action == "results":
            require(job and job in (state["accepted"], state["candidate"], *state["archived"]),
                    "expected a retained preview job ID")
            return reader(root, job)
        if action == "status":
            return {**{slot: reader(root, state[slot]) for slot in ("accepted", "candidate")},
                    "inventory": inventory(root, state), "retired_review_bytes": reclaimed}
        if action == "accept" and job == state["accepted"]:
            return {**reader(root, job, fresh=True), "retired_review_bytes": reclaimed}
        require(job == state["candidate"], "expected the current candidate job ID")
        if action == "accept":
            result = reader(root, job, fresh=True)
            updated = change(root, state, **replace_accepted(state, job))
            _, replaced = recover(root, updated)
            return {**result, "retired_review_bytes": reclaimed + replaced}
        require(action == "discard", "unknown preview review action")
        updated = change(root, state, candidate=None, retiring=job)
        _, discarded = recover(root, updated)
        return {"discarded": job, "retired_review_bytes": reclaimed + discarded}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    plan = actions.add_parser("plan", help="describe an authored range without rendering")
    plan.add_argument("--scene", type=Path, required=True)
    plan.add_argument("--first", type=int, required=True)
    plan.add_argument("--last", type=int, required=True)
    plan.add_argument("--step", type=int, default=3)
    plan.add_argument("--pin", type=int, action="append", default=[])
    plan.add_argument("--width", type=int, default=256)
    plan.add_argument("--height", type=int, default=144)
    plan.add_argument("--ambient", type=float, help="optional RGB preview ambient fill in [0, 1]")
    plan.add_argument("--studio-profile", type=Path, help="glass_studio inspection controls JSON")
    plan.add_argument("--studio-passes", type=int, default=1, choices=range(1, 5))
    start = actions.add_parser("render", help="render and verify a candidate from saved plan JSON")
    start.add_argument("--plan", type=Path, required=True)
    start.add_argument("--cli", type=Path, required=True)
    start.add_argument("--encoder", choices=("libx264", "mpeg4"), default="libx264")
    for action in ("render", "status", "accept", "discard", "results", *RETENTION_ACTIONS):
        command = start if action == "render" else actions.add_parser(action)
        command.add_argument("--review", type=Path, required=True)
        if action not in ("render", "status", "inventory"):
            command.add_argument("--job", required=True)
    a = parser.parse_args()
    try:
        if a.action == "plan":
            result = make_plan(a.scene, a.first, a.last, a.step, a.pin, a.width, a.height, a.ambient,
                               studio_profile=a.studio_profile, studio_passes=a.studio_passes)
        else:
            require(not a.review.is_symlink(), "preview review root is a symlink")
            root = a.review.resolve()
            if a.action == "render":
                result = render(root, read_json(a.plan), a.cli, a.encoder)
            else:
                result = review_action(root, a.action, getattr(a, "job", None))
        sys.stdout.buffer.write(json_bytes(result))
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"Preview {a.action}: {exc}\n")


if __name__ == "__main__":
    main()
