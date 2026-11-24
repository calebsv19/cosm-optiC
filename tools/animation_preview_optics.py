"""Matched ordinary V3 stills on the marked frames of an exact motion plan."""

import argparse
import copy
from fractions import Fraction
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

from animation_preview import CONFIG, current_plan, publish_preview, render_process, review_action
from animation_preview_review import RETENTION_ACTIONS, job_path, tree_bytes
from scene_workflow_delivery import frame_manifest
from shutter_sequence import (
    config_inventory, copy_config, file_digest, json_bytes, ratio, rational, read_json,
    require, sync_dir, temporal_identity, value_digest, write_new,
)

RESULT = "optic_animation_preview_optics_v1"
REVIEW_SCHEMA = "optic_animation_preview_optical_review_v1"
QUALITY = {"quick": (24, 12, 2), "fine": (96, 24, 4)}
MODES = {"off": ("off",), "physical": ("physical",), "both": ("off", "physical")}


def options_for(plan, options, *, selected_frames=None):
    plan = current_plan(plan)
    require(type(options) is dict and set(options) <=
            {"frame", "mode", "quality", "duration", "alignment", "crop"}, "invalid optical preview settings")
    pins = plan["pins"]
    require(bool(pins), "Mark at least one authored frame in the motion plan.")
    frame = options.get("frame", -1)
    require(type(frame) is int and (frame == -1 or frame in pins), "Select a marked frame or all marks.")
    mode = options.get("mode", "both")
    quality = options.get("quality", "quick")
    require(mode in MODES and quality in QUALITY, "Select Off, Physical or both, and Quick or Fine.")
    root = read_json(Path(plan["scene"]))
    require(file_digest(Path(plan["scene"])) == plan["scene_sha256"], "Saved scene changed during planning.")
    ray = root["extensions"]["ray_tracing"]
    profile = ray.get("spectral_transport_v1")
    require(type(profile) is dict and type(profile.get("surface_path_v1")) is dict and
            not profile.get("surface_photon_map"), "Optical checks need a saved ordinary V3 surface profile.")
    preset = ray.get("editor_shutter_v1", {})
    requested = options.get("duration")
    if requested:
        require(type(requested) is str and len(requested) <= 45 and
                all(part.isascii() and part.isdigit() for part in requested.split("/")),
                "Enter shutter duration as positive rational seconds.")
        duration = Fraction(requested)
    else:
        duration = ratio(preset.get("duration_s", {"numerator": 1, "denominator": 48}))
    require(duration > 0, "Shutter duration must be positive.")
    alignment = options.get("alignment", "saved")
    if alignment == "saved":
        alignment = preset.get("alignment", "center")
    require(alignment in ("center", "open"), "Choose Center or Open shutter alignment.")
    width, height = plan["width"], plan["height"]
    crop = options.get("crop") or [0, 0, width, height]
    require(type(crop) is list and len(crop) == 4 and all(type(n) is int for n in crop),
            "Crop requires four whole pixels in x, y, width, height order.")
    x, y, w, h = crop
    require(min(x, y) >= 0 and w > 0 and h > 0 and x + w <= width and y + h <= height,
            "Optical comparison crop is outside the planned image.")
    rig = ray["authoring"].get("camera_rig")
    require("physical" not in MODES[mode] or rig, "Physical checks require a saved authored camera rig.")
    frames = selected_frames if selected_frames is not None else pins if frame == -1 else [frame]
    cameras = {}
    if rig:
        origin = rig["range"]["start_frame"]
        for mark in frames:
            shot = next(s for s in rig["shots"] if s["start_frame"] <= mark - origin <
                        s["start_frame"] + s["frame_count"])
            cameras[mark] = shot["camera_id"]
    family = {"motion_plan_sha256": value_digest(plan), "mode": mode, "crop": crop,
              "duration_s": rational(duration), "alignment": alignment}
    return plan, frames, profile, cameras, family, quality


def run(args, lock, cancel, label, **kwargs):
    cancel()
    proc = render_process(args, lock, cancel=cancel, text=True, errors="replace", **kwargs)
    require(proc.returncode == 0, f"{label}: {(proc.stderr.strip() or proc.stdout.strip())[-1000:]}")
    return proc.stdout


def off_still(cli, work, frame, plan, profile, camera, budget, lock, cancel):
    directory = work / f"off-{frame}"
    directory.mkdir()
    profile = copy.deepcopy(profile)
    profile["surface_path_v1"].update(samples=budget, linear_components=False)
    scene = {"runtime_scene_path": "../scene.json"}
    if camera:
        scene["camera_id"] = camera
    request = {"schema_version": "ray_tracing_agent_render_request_v2", "scene": scene,
               "render": {"start_frame": frame, "frame_count": 1, "width": plan["width"],
                          "height": plan["height"], "integrator_3d": "disney_v3_spectral",
                          "temporal_frames": 1, "denoise_enabled": False, "use_tiled_renderer": False},
               "spectral": profile, "output": {"root": "out", "overwrite": False}}
    write_new(directory / "request.json", request)
    summary_file = directory / "summary.json"
    run([str(cli), "--request", str(directory / "request.json"), "--render", "--summary",
         str(summary_file), "--summary-file-only"], lock, cancel, f"Frame {frame} Shutter Off",
        cwd=work, env=runtime_env(work))
    summary = read_json(summary_file)
    quality = summary["spectral_transport"]["quality"]
    require(summary["integrator_3d"] == "disney_v3_spectral" and summary["frames_rendered"] == 1 and
            summary["evaluated_scene_first_frame"] == summary["evaluated_scene_last_frame"] == frame and
            summary["evaluated_camera"]["valid"] and
            summary["spectral_transport"]["requested_samples_per_pixel"] == budget,
            f"Shutter Off frame {frame} did not verify.")
    frames = directory / "out/frames"
    image, = frame_manifest(frames, frame, 1, plan["width"], plan["height"])
    return frames / image["path"], {"spp": budget, "image_sha256": image["sha256"],
                                    "lens": quality.get("camera_lens", {"mode": "off"}),
                                    "camera": summary["evaluated_camera"]}


def runtime_env(work):
    return {"PATH": os.environ.get("PATH", os.defpath), "LC_ALL": "C",
            "RAY_TRACING_PROGRAM_ROOT": str(work), "TMPDIR": str(work / "tmp")}


def physical_request(work, frame, plan, camera, family, strata, spp):
    directory = work / f"physical-{frame}"
    directory.mkdir()
    request = {"schema": "optic_v3_shutter_capture_v1",
               "scene": {"runtime_scene_path": "../scene.json", "sha256": plan["scene_sha256"]},
               "capture": {"domain": "simulation", "timestamp_s": rational(Fraction(frame) / ratio(plan["rate"])),
                           "camera_id": camera},
               "shutter": {"mode": "physical", "duration_s": family["duration_s"],
                           "alignment": family["alignment"], "response": "normalized"},
               "sampling": {"time_strata": strata, "camera_spp_per_stratum": spp, "replicates": 1, "seed": 8191},
               "render": {"width": plan["width"], "height": plan["height"]}, "output": {"root": "out"}}
    path = directory / "request.json"
    write_new(path, request)
    return path


def physical_still(cli, work, path, frame, witness, lock, cancel):
    run([str(cli), "--shutter-request", str(path), "--render"], lock, cancel,
        f"Frame {frame} Physical shutter", cwd=work, env=runtime_env(work))
    output = path.parent / "out"
    receipt = read_json(output / "exposure.json", limit=64 * 1024 * 1024)
    require(receipt.get("complete") is True and all(receipt[k] == witness[k] for k in
            ("renderer_sha256", "request_sha256", "render_plan_sha256", "photograph_sha256")) and
            temporal_identity(receipt) == temporal_identity(witness),
            f"Physical shutter frame {frame} differs from its preflight.")
    for role, name in (("image", "still.bmp"), ("linear_components", "still.bmp.components.npy")):
        artifact = receipt[role]
        require(artifact["file"] == name and file_digest(output / name) == artifact["sha256"],
                f"Physical shutter frame {frame} failed {role} verification.")
    samples = [{"simulation_time_s": sample["simulation_time_s"], "camera_time_s": sample["camera_time_s"],
                "lens": sample["prepared"].get("camera_lens", {"mode": "off"}),
                "camera_origin_m": sample["prepared"]["origin_m"],
                "camera_forward": sample["prepared"]["forward"],
                "world_sha256": value_digest(sample["prepared"]["primitives"]),
                "shot_id": sample["prepared"]["shot_id"]} for sample in receipt["samples"]]
    return output / "still.bmp", {key: receipt[key] for key in
        ("image", "linear_components", "linear_payload_bytes", "photograph", "photograph_sha256",
         "render_plan_sha256", "time_strata", "camera_spp_per_stratum", "total_spp")} | {"samples": samples}


def png(ffmpeg, inputs, filter_graph, output, lock, cancel):
    args = [ffmpeg, "-v", "error", "-nostdin", "-n"]
    for image in inputs:
        args.extend(("-i", str(image)))
    if filter_graph:
        args.extend(("-filter_complex", filter_graph))
    args.extend(("-frames:v", "1", "-pix_fmt", "rgb24", "-threads", "1", str(output)))
    run(args, lock, cancel, "Optical comparison assembly")


def previous_rows(directory, state, family, renderer, configs):
    root = directory.parent
    for slot in ("candidate", "accepted"):
        if not state[slot]:
            continue
        result = optics_result(root, state[slot])
        receipt = read_json(Path(result["receipt"]))
        if (receipt["family"] == family and receipt["renderer_sha256"] == renderer and
                receipt["configuration_sha256"] == value_digest(configs)):
            return Path(result["image"]), receipt["rows"]
    return None, []


def optical_workspace(directory, plan, cli):
    work = directory / "work"
    work.mkdir()
    (work / "tmp").mkdir()
    scene = work / "scene.json"
    shutil.copyfile(plan["scene"], scene)
    require(file_digest(scene) == plan["scene_sha256"], "Scene changed during optical snapshot.")
    copy_config(CONFIG, work / "config")
    configs, renderer = config_inventory(work), file_digest(cli)
    return work, configs, renderer


def verified_optical_inputs(work, plan, cli, configs, renderer):
    current_plan(plan)
    require(file_digest(work / "scene.json") == plan["scene_sha256"] and file_digest(cli) == renderer and
            config_inventory(work) == configs, "Optical render inputs changed.")


def capture_rows(work, plan, frames, profile, cameras, family, quality, cli,
                 renderer, ffmpeg, progress, cancel, lock):
    modes = MODES[family["mode"]]
    off_spp, strata, spp = QUALITY[quality]
    witnesses = {}
    if "physical" in modes:
        progress("checking shutter apertures", 0, len(frames))
        for frame in frames:
            path = physical_request(work, frame, plan, cameras[frame], family, strata, spp)
            output = run([str(cli), "--shutter-request", str(path), "--preflight"], lock, cancel,
                         f"Frame {frame} Physical shutter preflight", cwd=work, env=runtime_env(work))
            receipt = json.loads(output.splitlines()[-1])
            require(receipt.get("complete") is False and receipt["request_sha256"] == file_digest(path) and
                    receipt["renderer_sha256"] == renderer and receipt["photograph"]["scene_sha256"] == plan["scene_sha256"],
                    f"Physical shutter preflight did not verify frame {frame}.")
            witnesses[frame] = path, receipt
    x, y, width, height = family["crop"]
    total = len(frames) * len(modes)
    rows, done = {}, 0
    for frame in frames:
        images, evidence = [], {}
        for mode in modes:
            progress("rendering optical stills", done, total)
            if mode == "off":
                image, info = off_still(cli, work, frame, plan, profile, cameras.get(frame), off_spp, lock, cancel)
            else:
                path, witness = witnesses[frame]
                image, info = physical_still(cli, work, path, frame, witness, lock, cancel)
            images.append(image)
            evidence[mode] = info
            done += 1
        row = work / f"row-{frame}.png"
        crop = f"crop={width}:{height}:{x}:{y}:exact=1"
        graph = (f"[0:v]{crop}[a];[1:v]{crop}[b];[a][b]hstack=inputs=2" if len(images) == 2 else crop)
        png(ffmpeg, images, graph, row, lock, cancel)
        rows[frame] = row, {"frame": frame, "camera_id": cameras.get(frame), "quality": quality, **evidence}

    return rows


def build(directory, state, lock, plan, frames, profile, cameras, family, quality, cli, ffmpeg, ffprobe, progress, cancel):
    work, configs, renderer = optical_workspace(directory, plan, cli)
    rows = capture_rows(work, plan, frames, profile, cameras, family, quality, cli,
                        renderer, ffmpeg, progress, cancel, lock)
    modes = MODES[family["mode"]]
    _, _, width, height = family["crop"]
    total = len(frames) * len(modes)
    # A higher-quality single-mark rerender replaces its row while keeping
    # compatible verified rows at their original sampling budgets.
    if len(frames) < len(plan["pins"]):
        sheet, previous = previous_rows(directory, state, family, renderer, configs)
        for index, old in enumerate(previous):
            frame = old["frame"]
            if frame in rows:
                continue
            row = work / f"row-{frame}.png"
            png(ffmpeg, [sheet], f"crop={width * len(modes)}:{height}:0:{height * index}:exact=1", row, lock, cancel)
            rows[frame] = row, old
    progress("verifying comparison", total, total)
    ordered = [rows[f] for f in sorted(rows)]
    destination = directory / "comparison.png"
    png(ffmpeg, [p for p, _ in ordered], f"vstack=inputs={len(ordered)}" if len(ordered) > 1 else None,
        destination, lock, cancel)
    probe = run([ffprobe, "-v", "error", "-select_streams", "v:0", "-show_entries",
                 "stream=width,height,codec_name", "-of", "json", str(destination)],
                lock, cancel, "Optical comparison inspection")
    stream, = json.loads(probe)["streams"]
    require(stream == {"codec_name": "png", "width": width * len(modes), "height": height * len(ordered)},
            "Published optical comparison dimensions differ.")
    run([ffmpeg, "-v", "error", "-nostdin", "-xerror", "-i", str(destination), "-f", "null", "-"],
        lock, cancel, "Optical comparison decode")
    verified_optical_inputs(work, plan, cli, configs, renderer)
    with destination.open("rb") as stream_file:
        os.fsync(stream_file.fileno())
    receipt = {"schema": RESULT, "job_id": directory.name.removeprefix("run-"),
               "plan": plan, "family": family, "modes": list(modes), "image_sha256": file_digest(destination),
               "renderer_sha256": renderer, "configuration_sha256": value_digest(configs),
               "rows": [summary for _, summary in ordered], "working_bytes_retired": tree_bytes(work)}
    write_new(directory / "preview.json", receipt)
    shutil.rmtree(work)
    sync_dir(directory)


def optics_result(root, job, *, fresh=False):
    if job is None:
        return None
    directory = job_path(root, job)
    require(directory.is_dir() and not directory.is_symlink(), "Optical result directory is missing.")
    record, image = directory / "preview.json", directory / "comparison.png"
    receipt = read_json(record)
    require(receipt["schema"] == RESULT and receipt["job_id"] == job and
            receipt["family"]["motion_plan_sha256"] == value_digest(receipt["plan"]) and
            file_digest(image) == receipt["image_sha256"], "Optical comparison or receipt changed.")
    plan = receipt["plan"]
    if fresh:
        current_plan(plan)
    try:
        stale = file_digest(Path(plan["scene"])) != plan["scene_sha256"]
    except (OSError, ValueError):
        stale = True
    return {"job_id": job, "image": str(image), "receipt": str(record), "stale": stale,
            "frames": [row["frame"] for row in receipt["rows"]], "modes": receipt["modes"],
            "bytes": image.stat().st_size + record.stat().st_size,
            "working_bytes_retired": receipt["working_bytes_retired"]}


def render_optics(root, plan, cli, options, *, progress=lambda *_: None, cancel=lambda: None):
    plan, frames, profile, cameras, family, quality = options_for(plan, options)
    require(not Path(plan["scene"]).is_relative_to(root), "Save the scene outside the optical review.")
    cli = cli.resolve(strict=True)
    require(os.access(cli, os.X_OK) and cli.is_file(), "Native renderer is not executable.")
    ffmpeg, ffprobe = shutil.which("ffmpeg"), shutil.which("ffprobe")
    require(ffmpeg and ffprobe, "Optical preview needs FFmpeg and ffprobe.")
    estimated_bytes = len(frames) * plan["width"] * plan["height"] * (272 if family["mode"] != "off" else 8)
    return publish_preview(root, estimated_bytes,
        lambda directory, lock, state: build(directory, state, lock, plan, frames, profile, cameras, family,
                                             quality, cli, ffmpeg, ffprobe, progress, cancel),
        optics_result, cancel, schema=REVIEW_SCHEMA)


def optics_action(root, action, job=None):
    return review_action(root, action, job, reader=optics_result, schema=REVIEW_SCHEMA)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    for action in ("render", "status", "accept", "discard", "results", *RETENTION_ACTIONS):
        command = actions.add_parser(action)
        command.add_argument("--review", type=Path, required=True)
        if action == "render":
            command.add_argument("--plan", type=Path, required=True)
            command.add_argument("--cli", type=Path, required=True)
            command.add_argument("--mode", choices=MODES, default="both")
            command.add_argument("--quality", choices=QUALITY, default="quick")
            command.add_argument("--frame", type=int, default=-1)
            command.add_argument("--duration")
            command.add_argument("--alignment", choices=("center", "open", "saved"), default="saved")
            command.add_argument("--crop", nargs=4, type=int)
        elif action not in ("status", "inventory"):
            command.add_argument("--job", required=True)
    a = parser.parse_args()
    try:
        require(not a.review.is_symlink(), "Optical review root is a symlink.")
        root = a.review.resolve()
        if a.action == "render":
            settings = {key: getattr(a, key) for key in ("frame", "mode", "quality", "duration", "alignment", "crop")}
            result = render_optics(root, read_json(a.plan), a.cli, settings)
        else:
            result = optics_action(root, a.action, getattr(a, "job", None))
        sys.stdout.buffer.write(json_bytes(result))
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"Optical preview {a.action}: {exc}\n")


if __name__ == "__main__":
    main()
