#!/usr/bin/env python3
"""Private request adapter for optiC's native Preview Range panel and MCP."""

import os
from pathlib import Path
import subprocess
import sys

from animation_preview import PreviewCanceled, make_plan, render, review_action
from animation_preview_optics import optics_action, render_optics
from animation_preview_transition import render_transition, transition_action
from animation_preview_handoff import bind
from animation_preview_review import RETENTION_ACTIONS
from shutter_sequence import file_digest, json_bytes, read_json, require, value_digest


def review_root(scene, kind="motion"):
    # The file name is stable across reopen and directory moves, and separates
    # different scene files sharing a directory.
    name = {"motion": ".optic-preview-", "optics": ".optic-preview-optics-",
            "transition": ".optic-preview-transition-"}[kind]
    return scene.parent / (name + value_digest(scene.name)[:24])


def read_review(root, review_action):
    if not os.path.lexists(root):
        return {"accepted": None, "candidate": None,
                "inventory": {"jobs": [], "retained_bytes": 0, "untracked_entries": []}}
    return review_action(root, "status", None)


def handle(request, directory):
    scene = Path(request["scene"]).resolve(strict=True)
    kind = request.get("kind", "motion")
    root = review_root(scene, kind)
    review = {"motion": review_action, "optics": optics_action, "transition": transition_action}[kind]
    action = request["action"]

    def check_scene():
        require(file_digest(scene) == request["scene_sha256"],
                "Saved scene changed. Reopen it or save the current scene and plan again.")

    def cancel():
        if (directory / "cancel").exists():
            raise PreviewCanceled("Preview canceled.")

    def progress(phase, completed, total):
        stage = directory / "progress.tmp"
        stage.write_bytes(json_bytes(dict(phase=phase, completed=completed, total=total)))
        os.replace(stage, directory / "progress.json")

    if action == "final_check":
        check_scene()
        result = bind(review_root(scene), review_root(scene, "optics"), request["options"], expected_scene=scene)
        check_scene()
        return {"result": result}
    if action in ("status", "results"):
        snapshot = read_review(root, review)
        if action == "results":
            return {"review": snapshot, "result": review(root, "results", request["job_id"])}
        return {"review": snapshot}
    if action == "storage":
        operation = request["operation"]
        require(operation in RETENTION_ACTIONS, "Unknown preview storage operation.")
        if operation == "inventory" and not os.path.lexists(root):
            return {"result": read_review(root, review)["inventory"]}
        result = review(root, operation, request.get("job_id"))
        # A dry run must not trigger working-directory recovery.
        if operation in ("inventory", "prune-plan"):
            return {"result": result}
        return {"result": result, "review": read_review(root, review)}
    if action == "plan":
        check_scene()
        plan = make_plan(scene, **request["settings"])
        require(plan["scene_sha256"] == request["scene_sha256"], "Saved scene changed during planning.")
        return {"plan": plan, "plan_id": value_digest(plan)}
    if action == "render":
        check_scene()
        plan = request["plan"]
        require(plan["scene"] == str(scene) and plan["scene_sha256"] == request["scene_sha256"],
                "Preview plan belongs to an earlier saved scene.")
        cli = Path(request["renderer"])
        if kind != "motion":
            renderer = render_optics if kind == "optics" else render_transition
            result = renderer(root, plan, cli, request["options"], progress=progress, cancel=cancel)
        else:
            result = render(root, plan, cli, "libx264", progress=progress, cancel=cancel)
    elif action in ("accept", "discard"):
        if action == "accept":
            check_scene()
        result = review(root, action, request["job_id"])
    else:
        raise ValueError("Unknown editor preview action.")
    return {"result": result, "review": read_review(root, review)}


if __name__ == "__main__":
    path = Path(sys.argv[1])
    try:
        answer = handle(read_json(path), path.parent)
    except PreviewCanceled as exc:
        answer = {"canceled": True, "diagnostic": str(exc)}
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError, subprocess.SubprocessError) as exc:
        answer = {"diagnostic": str(exc)}
    sys.stdout.buffer.write(json_bytes(answer))
