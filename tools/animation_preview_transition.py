#!/usr/bin/env python3
"""Render and retain a short V3 clip around a marked authored frame."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

from animation_preview import current_plan, encode_preview_slots, make_plan, publish_preview, review_action
from animation_preview_optics import MODES, capture_rows, optical_workspace, options_for, verified_optical_inputs
from animation_preview_review import RETENTION_ACTIONS, job_path, tree_bytes
from sequence_encoder import preflight_encoder
from shutter_sequence import file_digest, json_bytes, ratio, read_json, require, sync_dir, value_digest, write_new

SCHEMA = "optic_animation_preview_transition_review_v1"
RESULT = "optic_animation_preview_transition_v1"


def span_for(plan, mark, before, after, step):
    plan = current_plan(plan)
    require(type(mark) is int and mark in plan["pins"], "Select a marked transition frame.")
    require(type(before) is int and type(after) is int and min(before, after) >= 0,
            "Transition extent requires nonnegative whole frames.")
    first, last = max(plan["first"], mark - before), min(plan["last"], mark + after)
    return make_plan(Path(plan["scene"]), first, last, step, [mark], plan["width"], plan["height"], plan["ambient"])


def transition_result(root, job, *, fresh=False):
    if job is None:
        return None
    directory = job_path(root, job)
    require(directory.is_dir() and not directory.is_symlink(), "Transition result directory is missing.")
    record, movie = directory / "preview.json", directory / "transition.mp4"
    receipt = read_json(record)
    require(receipt["schema"] == RESULT and receipt["job_id"] == job and
            receipt["family"]["motion_plan_sha256"] == value_digest(receipt["plan"]) and
            receipt["span_sha256"] == value_digest(receipt["span"]) and
            file_digest(movie) == receipt["video_sha256"], "Transition clip or receipt changed.")
    plan, span = receipt["plan"], receipt["span"]
    if fresh:
        current_plan(plan)
        require(span == span_for(plan, receipt["mark"], receipt["before"], receipt["after"], span["step"]),
                "Transition source span changed.")
    try:
        stale = file_digest(Path(plan["scene"])) != plan["scene_sha256"]
    except (OSError, ValueError):
        stale = True
    return {"job_id": job, "video": str(movie), "receipt": str(record), "stale": stale,
            "mark": receipt["mark"], "first": span["first"], "last": span["last"], "rate": span["rate"],
            "frame_count": span["frame_count"], "render_count": span["render_count"],
            "duration_s": span["duration_s"], "modes": receipt["modes"],
            "bytes": movie.stat().st_size + record.stat().st_size,
            "working_bytes_retired": receipt["working_bytes_retired"]}


def transition_action(root, action, job=None):
    return review_action(root, action, job, reader=transition_result, schema=SCHEMA)


def render_transition(root, plan, cli, options, *, progress=lambda *_: None, cancel=lambda: None):
    options = dict(options)
    mark = options.pop("mark")
    before, after, step = options.pop("before", 2), options.pop("after", 2), options.pop("step", 1)
    span = span_for(plan, mark, before, after, step)
    frames = [row["frame"] for row in span["frame_map"]]
    plan, _, profile, cameras, family, quality = options_for(plan, options, selected_frames=frames)
    _, _, width, height = family["crop"]
    modes = MODES[family["mode"]]
    require(width % 2 == height % 2 == 0, "Transition clip needs an even crop size.")
    require(not Path(plan["scene"]).is_relative_to(root), "Save the scene outside the transition review.")
    cli = cli.resolve(strict=True)
    require(os.access(cli, os.X_OK) and cli.is_file(), "Native renderer is not executable.")
    cancel()
    progress("checking encoder", 0, len(frames))
    encoder = preflight_encoder(encoder="libx264")
    cancel()

    def build(directory, lock, _state):
        work, configs, renderer = optical_workspace(directory, plan, cli)
        rows = capture_rows(work, plan, frames, profile, cameras, family, quality, cli, renderer,
                            encoder["ffmpeg"], progress, cancel, lock)
        stage = work / "slots"
        stage.mkdir()
        slot = 0
        for sample in span["frame_map"]:
            for index in range(slot, slot + sample["hold_frames"]):
                (stage / f"slot_{index:010d}.png").symlink_to(rows[sample["frame"]][0])
            slot += sample["hold_frames"]
        movie = directory / "transition.mp4"
        stream = encode_preview_slots(stage, movie, ratio(span["rate"]), span["frame_count"],
                                      (width * len(modes), height), encoder, len(frames), lock,
                                      progress, cancel, extension="png")
        verified_optical_inputs(work, plan, cli, configs, renderer)
        with movie.open("rb") as file:
            os.fsync(file.fileno())
        receipt = {"schema": RESULT, "job_id": directory.name.removeprefix("run-"),
                   "plan": plan, "family": family, "span": span, "span_sha256": value_digest(span),
                   "modes": list(modes), "mark": mark, "before": before, "after": after, "stream": stream,
                   "encoder": encoder, "renderer_sha256": renderer, "configuration_sha256": value_digest(configs),
                   "frames": [rows[f][1] for f in frames], "video_sha256": file_digest(movie),
                   "working_bytes_retired": tree_bytes(work)}
        write_new(directory / "preview.json", receipt)
        shutil.rmtree(work)
        sync_dir(directory)

    estimate = len(frames) * plan["width"] * plan["height"] * (272 if "physical" in modes else 8)
    return publish_preview(root, estimate, build, transition_result, cancel, schema=SCHEMA)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="action", required=True)
    for action in ("render", "status", "accept", "discard", "results", *RETENTION_ACTIONS):
        command = actions.add_parser(action)
        command.add_argument("--review", type=Path, required=True)
        if action == "render":
            command.add_argument("--plan", type=Path, required=True)
            command.add_argument("--cli", type=Path, required=True)
            command.add_argument("--mark", type=int, required=True)
            command.add_argument("--before", type=int, default=2)
            command.add_argument("--after", type=int, default=2)
            command.add_argument("--step", type=int, default=1)
            command.add_argument("--mode", choices=MODES, default="both")
            command.add_argument("--quality", choices=("quick", "fine"), default="quick")
            command.add_argument("--duration")
            command.add_argument("--alignment", choices=("saved", "center", "open"), default="saved")
            command.add_argument("--crop", nargs=4, type=int)
        elif action not in ("status", "inventory"):
            command.add_argument("--job", required=True)
    args = parser.parse_args()
    try:
        require(not args.review.is_symlink(), "Transition review is a symlink.")
        root = args.review.resolve()
        if args.action == "render":
            options = {key: getattr(args, key) for key in
                       ("mark", "before", "after", "step", "mode", "quality", "duration", "alignment", "crop")}
            answer = render_transition(root, read_json(args.plan), args.cli, options)
        else:
            answer = transition_action(root, args.action, getattr(args, "job", None))
        sys.stdout.buffer.write(json_bytes(answer))
    except (OSError, ValueError, KeyError, TypeError, ArithmeticError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"Transition preview {args.action}: {exc}\n")


if __name__ == "__main__":
    main()
