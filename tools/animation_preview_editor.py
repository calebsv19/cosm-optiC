#!/usr/bin/env python3
"""Private request adapter for optiC's native Preview Range panel and MCP."""

import os
from pathlib import Path
import subprocess
import sys

from animation_preview import PreviewCanceled, make_plan, render, review_action
from shutter_sequence import file_digest, json_bytes, read_json, require, value_digest


def review_root(scene):
    # The file name is stable across reopen and directory moves, and separates
    # different scene files sharing a directory.
    return scene.parent / (".optic-preview-" + value_digest(scene.name)[:24])


def read_review(root):
    if not os.path.lexists(root):
        return {"accepted": None, "candidate": None}
    return review_action(root, "status", None)


def handle(request, directory):
    scene = Path(request["scene"]).resolve(strict=True)
    root = review_root(scene)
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

    if action in ("status", "results"):
        review = read_review(root)
        if action == "status":
            return {"review": review}
        result = next((row for row in (review["candidate"], review["accepted"])
                       if row and row["job_id"] == request["job_id"]), None)
        require(result is not None, "Preview job is not a retained result.")
        return {"review": review, "result": result}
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
        result = render(root, plan, Path(request["renderer"]), "libx264",
                        progress=progress, cancel=cancel)
    elif action in ("accept", "discard"):
        if action == "accept":
            check_scene()
        result = review_action(root, action, request["job_id"])
    else:
        raise ValueError("Unknown editor preview action.")
    return {"result": result, "review": read_review(root)}


if __name__ == "__main__":
    path = Path(sys.argv[1])
    try:
        answer = handle(read_json(path), path.parent)
    except PreviewCanceled as exc:
        answer = {"canceled": True, "diagnostic": str(exc)}
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as exc:
        answer = {"diagnostic": str(exc)}
    sys.stdout.buffer.write(json_bytes(answer))
