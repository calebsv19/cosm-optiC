#!/usr/bin/env python3
"""Prepare and verify final V3 requests against the two accepted optiC reviews."""

import argparse
from contextlib import contextmanager
import copy
from fractions import Fraction
import os
from pathlib import Path
import shutil
import subprocess
import sys

from animation_preview import CONFIG, current_plan, retained_result
from animation_preview_optics import REVIEW_SCHEMA as OPTICS_SCHEMA, optics_result
from animation_preview_review import change, review_lock
from shutter_sequence import (
    CONFIG_FILES, MAX_FRAMES, SCHEMA as SHUTTER_SCHEDULE, config_inventory, copy_config,
    file_digest, freeze_template, json_bytes, load_seal, ratio, read_json, require, seal_sequence,
    sync_dir, value_digest, write_new,
)

SCHEMA = "optic_animation_final_handoff_v1"


def defaults_inventory():
    paths = [CONFIG / name for name in CONFIG_FILES] + sorted((CONFIG / "materials").glob("*.json"))
    return {p.relative_to(CONFIG.parent).as_posix(): file_digest(p) for p in paths}


@contextmanager
def review_pair(motion, optics, *, read_only=True):
    require(motion != optics, "Select separate motion and optical reviews.")
    with review_lock(motion, read_only=read_only) as (motion_state, _, _), \
            review_lock(optics, schema=OPTICS_SCHEMA, read_only=read_only) as (optics_state, _, _):
        yield ((motion, motion_state), (optics, optics_state))


@contextmanager
def reviewed(motion, optics, *, retain=None):
    with review_pair(motion, optics, read_only=retain is None) as pair:
        motion_state, optics_state = pair[0][1], pair[1][1]
        if retain is not None:
            require(all(str(retain) not in state["handoffs"] for _, state in pair),
                    "This handoff path still has registered preview dependencies.")
        require(motion_state["accepted"] and optics_state["accepted"],
                "Accept the motion clip and an optical comparison before preparing final output.")
        m = retained_result(motion, motion_state["accepted"])
        o = optics_result(optics, optics_state["accepted"])
        require(not m["stale"] and not o["stale"], "Saved scene changed since a review was accepted.")
        a, b = read_json(Path(m["receipt"])), read_json(Path(o["receipt"]))
        require(a["plan_sha256"] == b["family"]["motion_plan_sha256"],
                "Accepted optical checks use a different motion range or plan. Review the same plan again.")
        yield a, b, {"motion": {"job_id": m["job_id"], "receipt_sha256": file_digest(Path(m["receipt"]))},
                     "optics": {"job_id": o["job_id"], "receipt_sha256": file_digest(Path(o["receipt"]))}}
        if retain is not None:
            for root, state in pair:
                change(root, state, handoffs={**state["handoffs"], str(retain): state["accepted"]})


def shot_spans(document, first, last):
    author = document["extensions"]["ray_tracing"]["authoring"]
    rig = author.get("camera_rig")
    if not rig:
        return [{"first": first, "last": last, "camera_id": None, "shot_id": None}]
    origin = rig["range"]["start_frame"]
    shots = []
    for s in rig["shots"]:
        start = origin + s["start_frame"]
        a, b = max(start, first), min(start + s["frame_count"] - 1, last)
        if a <= b:
            shots.append(dict(first=a, last=b, camera_id=s["camera_id"], shot_id=s["id"]))
    require(sum(s["last"] - s["first"] + 1 for s in shots) == last - first + 1, "Shot edit no longer covers the range.")
    return shots


def describe(a, b, evidence, settings, *, expected_scene=None):
    plan = current_plan(a["plan"])
    require(expected_scene is None or Path(plan["scene"]) == expected_scene,
            "Accepted reviews belong to another saved scene.")
    configs = defaults_inventory()
    config_hash = value_digest(configs)
    require(config_hash == a["configuration_sha256"] == b["configuration_sha256"],
            "Renderer configuration differs from the accepted reviews.")
    allowed = {"mode", "width", "height", "off_spp", "strata", "spp", "duration",
               "alignment", "first", "last"}
    require(type(settings) is dict and set(settings) <= allowed, "Invalid final render settings.")
    mode = settings.get("mode")
    require(mode in ("off", "physical") and mode in b["modes"],
            "Choose Shutter Off or Physical from the accepted optical comparison.")
    first, last = plan["first"], plan["last"]
    require(all(value is None or type(value) is int and value == accepted_frame
                for value, accepted_frame in ((settings.get("first"), first), (settings.get("last"), last))),
            "Intended final range differs from the accepted motion range.")
    width, height = settings.get("width"), settings.get("height")
    if width is not None or height is not None:
        require(type(width) is int and type(height) is int and min(width, height) > 0 and
                width * plan["height"] == height * plan["width"],
                "Final dimensions need the same aspect ratio as the accepted motion clip.")
    family = b["family"]
    shutter = {"mode": mode}
    if mode == "physical":
        duration, alignment = family["duration_s"], family["alignment"]
        if settings.get("duration"):
            require(Fraction(settings["duration"]) == ratio(duration),
                    "Intended shutter duration differs from the accepted optical comparison.")
        require(settings.get("alignment") in (None, "", alignment),
                "Intended shutter alignment differs from the accepted optical comparison.")
        shutter.update(duration_s=duration, alignment=alignment, response="normalized")
    doc = read_json(Path(plan["scene"]))
    require(file_digest(Path(plan["scene"])) == plan["scene_sha256"], "Saved scene changed during preparation.")
    surface = doc["extensions"]["ray_tracing"]["spectral_transport_v1"]["surface_path_v1"]
    checked = [r["frame"] for r in b["rows"] if mode in r]
    shots = shot_spans(doc, first, last)
    author = doc["extensions"]["ray_tracing"]["authoring"]
    cameras = {shot["camera_id"] or "camera/main" for shot in shots}
    focus_tracks = [{"camera_id": t["target_id"], "track_id": t["id"],
                     "key_count": len(t["keys"])} for t in author["scene_timeline"]["tracks"]
                    if t["target_id"] in cameras and t["enabled"] and t["property_id"] == "camera/focus_distance"]
    result = {"schema": SCHEMA, "scene": plan["scene"], "scene_sha256": plan["scene_sha256"],
              "motion_plan_sha256": a["plan_sha256"], "accepted": evidence, "configuration_sha256": config_hash,
              "first": first, "last": last, "frame_count": plan["frame_count"], "rate": plan["rate"],
              "aspect": str(Fraction(plan["width"], plan["height"])),
              "shots": shots, "shutter": shutter, "focus_tracks": focus_tracks,
              "lens": surface.get("camera_lens", {"mode": "off"}),
              "reviewed_frames": checked, "unreviewed_marks": sorted(set(plan["pins"]) - set(checked)),
              "width": width, "height": height}
    if mode == "off":
        result["off_spp"] = settings.get("off_spp")
        require(result["off_spp"] is None or type(result["off_spp"]) is int and 1 <= result["off_spp"] <= 8192,
                "Shutter Off needs a valid final camera sample count.")
    else:
        result["strata"], result["spp"] = settings.get("strata"), settings.get("spp")
        require(all(n is None or type(n) is int and 1 <= n <= limit
                    for n, limit in ((result["strata"], 128), (result["spp"], 8192))),
                "Physical needs a valid final strata and camera sample count.")
    return result


def bind(motion, optics, settings, *, expected_scene=None):
    with reviewed(motion, optics) as (a, b, evidence):
        return describe(a, b, evidence, settings, expected_scene=expected_scene)


def physical_schedules(draft):
    for s in draft["shots"]:
        for first in range(s["first"], s["last"] + 1, MAX_FRAMES):
            require(s["camera_id"], "Physical schedules need a saved explicit shot camera.")
            count = min(MAX_FRAMES, s["last"] - first + 1)
            yield {"schema": SHUTTER_SCHEDULE, "first_frame": first, "frame_count": count,
                   "rate": draft["rate"], "still_template": {
                       "schema": "optic_v3_shutter_capture_v1",
                       "scene": {"runtime_scene_path": "scene.json"},
                       "capture": {"domain": "simulation", "camera_id": s["camera_id"]},
                       "shutter": draft["shutter"],
                       "sampling": {"time_strata": draft["strata"], "camera_spp_per_stratum": draft["spp"],
                                    "replicates": 1, "seed": 8191},
                       "render": {"width": draft["width"], "height": draft["height"]}}}


def request_files(draft, scene):
    if draft["shutter"]["mode"] == "physical":
        require(draft["strata"] and draft["spp"], "Set final Physical strata and samples explicitly.")
        return {f"shutter-{i:04d}.json": request
                for i, request in enumerate(physical_schedules(draft), 1)}
    template = {"schema_version": "ray_tracing_agent_render_request_v2",
                "scene": {"runtime_scene_path": "scene.json"},
                "render": {"width": draft["width"], "height": draft["height"],
                           "frame_count": 1, "temporal_frames": 1, "integrator_3d": "disney_v3_spectral",
                           "denoise_enabled": False, "use_tiled_renderer": False},
                "output": {"root": "output", "overwrite": False}}
    if draft["off_spp"] is not None:
        template["spectral"] = copy.deepcopy(scene["extensions"]["ray_tracing"]["spectral_transport_v1"])
        template["spectral"]["surface_path_v1"]["samples"] = draft["off_spp"]
    return {"off-template.json": template}


def export(motion, optics, settings, output):
    require(not any(output.is_relative_to(root) for root in (motion, optics)),
            "Save the final handoff outside the disposable preview reviews.")
    with reviewed(motion, optics, retain=output) as (a, b, evidence):
        draft = describe(a, b, evidence, settings)
        require(draft["width"] is not None, "Set the final output dimensions explicitly.")
        requests = request_files(draft, read_json(Path(draft["scene"])))
        output.mkdir(mode=0o700)
        try:
            shutil.copyfile(draft["scene"], output / "scene.json")
            require(file_digest(output / "scene.json") == draft["scene_sha256"], "Saved scene changed during export.")
            with (output / "scene.json").open("rb") as file:
                os.fsync(file.fileno())
            copy_config(CONFIG, output / "config")
            configs = config_inventory(output, durable=True)
            require(value_digest(configs) == draft["configuration_sha256"], "Renderer configuration changed during export.")
            for name, request in requests.items():
                write_new(output / name, request)
            packet = {"draft": draft, "settings": settings, "motion_review": str(motion),
                      "optical_review": str(optics), "requests": {name: file_digest(output / name) for name in requests}}
            write_new(output / "handoff.json", packet)
            sync_dir(output)
            sync_dir(output.parent)
        except BaseException:
            shutil.rmtree(output)
            raise
    return {"handoff": str(output / "handoff.json"), "sha256": file_digest(output / "handoff.json"),
            "draft": draft, "requests": list(requests)}


def release(bundle):
    packet = read_json(bundle / "handoff.json")
    released = []
    with review_pair(Path(packet["motion_review"]), Path(packet["optical_review"]), read_only=False) as pair:
        for (root, state), kind in zip(pair, ("motion", "optics")):
            references = state["handoffs"]
            job = references.get(str(bundle))
            if job is None:
                continue
            require(job == packet["draft"]["accepted"][kind]["job_id"], "Handoff dependency identity changed.")
            change(root, state, handoffs={path: target for path, target in references.items() if path != str(bundle)})
            released.append(job)
    return {"handoff": str(bundle / "handoff.json"), "released_jobs": released}


@contextmanager
def checked(bundle):
    packet = read_json(bundle / "handoff.json")
    with reviewed(Path(packet["motion_review"]), Path(packet["optical_review"])) as (a, b, evidence):
        draft = describe(a, b, evidence, packet["settings"])
        require(draft == packet["draft"], "Accepted review or intended final plan changed. Prepare a new handoff.")
        require(file_digest(bundle / "scene.json") == draft["scene_sha256"] and
                value_digest(config_inventory(bundle)) == draft["configuration_sha256"],
                "Handoff scene or configuration changed.")
        requests = request_files(draft, read_json(bundle / "scene.json"))
        require(set(packet["requests"]) == set(requests), "Handoff native request inventory changed.")
        for name, request in requests.items():
            require(file_digest(bundle / name) == packet["requests"][name] and read_json(bundle / name) == request,
                    f"Handoff native request changed: {name}")
        yield draft, requests


def request_for(bundle, frame):
    with checked(bundle) as (draft, requests):
        require("off-template.json" in requests, "Use the Physical schedule seal for shutter-on delivery.")
        require(draft["first"] <= frame <= draft["last"], "Frame is outside the reviewed range.")
        request = requests["off-template.json"]
        request["scene"]["runtime_scene_path"] = str(bundle / "scene.json")
        shot = next(s for s in draft["shots"] if s["first"] <= frame <= s["last"])
        if shot["camera_id"]:
            request["scene"]["camera_id"] = shot["camera_id"]
        request["render"]["start_frame"] = frame
        request["output"]["root"] = str(bundle / "output" / f"frame-{frame}")
        return request


def seal(bundle, output, cli):
    manifest = bundle / "handoff.json"
    handoff_hash = file_digest(manifest)
    packet = read_json(manifest)
    review_roots = [Path(packet[name]) for name in ("motion_review", "optical_review")]
    require(not any(output.is_relative_to(root) for root in [bundle, *review_roots]),
            "Use a separate fresh seal root outside the handoff and reviews.")
    with checked(bundle) as (draft, requests):
        require(draft["shutter"]["mode"] == "physical", "Physical schedule sealing requires Shutter Physical.")
        output.mkdir(mode=0o700)
        # Native seal owns individual preflight receipts and detects unsupported
        # cuts, exposure bounds, settings, and source/header drift.
        try:
            result = {}
            for name, request in requests.items():
                directory = output / Path(name).stem
                result[name] = seal_sequence(directory, bundle / name, cli, bundle / "config", 180)
                sealed = load_seal(directory, cli)
                require(sealed["scene_sha256"] == draft["scene_sha256"] and
                        value_digest(sealed["config_files"]) == draft["configuration_sha256"] and
                        sealed["still_template"] == freeze_template(request) and
                        all(sealed[key] == request[key] for key in ("first_frame", "frame_count", "rate")),
                        f"Native seal differs from the reviewed handoff: {name}")
            require(file_digest(manifest) == handoff_hash, "Handoff changed during native sealing.")
            write_new(output / "handoff-seals.json", {"handoff_sha256": handoff_hash, "seals": result})
            sync_dir(output)
        except BaseException:
            shutil.rmtree(output)
            raise
    return {"root": str(output), "seals": result}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    for action in ("check", "export", "verify", "frame", "seal", "release"):
        cmd = actions.add_parser(action)
        if action in ("check", "export"):
            cmd.add_argument("--motion-review", type=Path, required=True)
            cmd.add_argument("--optical-review", type=Path, required=True)
            cmd.add_argument("--mode", choices=("off", "physical"), required=True)
            for name in ("width", "height", "off-spp", "strata", "spp", "first", "last"):
                cmd.add_argument("--" + name, type=int)
            cmd.add_argument("--duration")
            cmd.add_argument("--alignment", choices=("center", "open"))
        else:
            cmd.add_argument("--handoff", type=Path, required=True)
        if action in ("export", "seal"):
            cmd.add_argument("--output", type=Path, required=True)
        if action == "frame":
            cmd.add_argument("--frame", type=int, required=True)
        if action == "seal":
            cmd.add_argument("--cli", type=Path, required=True)
    a = parser.parse_args()
    try:
        if a.action in ("check", "export"):
            motion, optics = a.motion_review.resolve(), a.optical_review.resolve()
            fields = ("mode", "width", "height", "off_spp", "strata", "spp", "duration", "alignment", "first", "last")
            settings = {key: getattr(a, key) for key in fields}
            if a.action == "check":
                result = bind(motion, optics, settings)
            else:
                require(not a.output.is_symlink(), "Final handoff output is a symlink.")
                result = export(motion, optics, settings, a.output.resolve())
        elif a.action == "frame":
            result = request_for(a.handoff.resolve(), a.frame)
        elif a.action == "seal":
            require(not a.output.is_symlink(), "Seal root is a symlink.")
            result = seal(a.handoff.resolve(), a.output.resolve(), a.cli.resolve(strict=True))
        elif a.action == "release":
            result = release(a.handoff.resolve(strict=True))
        else:
            with checked(a.handoff.resolve()) as (draft, _requests):
                result = draft
        sys.stdout.buffer.write(json_bytes(result))
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"Final preview handoff {a.action}: {exc}\n")


if __name__ == "__main__":
    main()
