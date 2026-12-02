#!/usr/bin/env python3
"""Run the native compact Preview Range and stdio MCP acceptance workflow."""
import argparse
import json
import os
from pathlib import Path
import subprocess

from test_animation_preview import fixture, REPO
from test_animation_preview_optics import optical_scene


def run(binary, root, optics):
    root.mkdir()
    scene = root / "scene.json"
    (optical_scene if optics else fixture)(scene)
    source = scene.read_bytes()
    saved_runtime = root / "data/runtime"
    saved_runtime.mkdir(parents=True)
    (saved_runtime / "animation_config.json").write_text(json.dumps({
        "editorMode": 1, "spaceMode": 1, "windowWidth": 1280, "windowHeight": 800,
        "inputRoot": str(REPO / "config"), "outputRoot": str(saved_runtime),
        "videoOutputRoot": str(root / "videos")}))
    (saved_runtime / "scene_config.json").write_text(json.dumps({"window": {"width": 1280, "height": 800}}))
    launcher_tools = root / "launcher-tools"
    launcher_tools.mkdir()
    env = dict(os.environ, RAY_TRACING_PROGRAM_ROOT=str(REPO),
               PATH=str(launcher_tools) + os.pathsep + os.environ["PATH"],
               RAY_TRACING_ANIMATION_PREVIEW_HELPER=str(REPO / "tools/animation_preview_editor.py"),
               OPTIC_PREVIEW_MCP_TEST=str(REPO / "tests/integration/check_preview_range_mcp.py"))
    name = "preview-optics" if optics else "preview-range"
    for mode in (name, name + "-reopen"):
        with (root / (mode + ".log")).open("w") as log:
            subprocess.run([str(binary), str(root), str(scene), "--" + mode], env=env,
                           stdout=log, stderr=subprocess.STDOUT, check=True, timeout=120)
    assert scene.read_bytes() == source
    reviews = list(root.glob(".optic-preview-*"))
    assert len(reviews) == (3 if optics else 1)
    for review in reviews:
        state = json.loads((review / "review.json").read_text())
        assert not any(state[slot] for slot in ("candidate", "working", "retiring"))
        accepted = review / ("run-" + state["accepted"])
        assert list(review.glob("run-*")) == [accepted]
        media = "preview.mp4"
        if review.name.startswith(".optic-preview-optics-"):
            media = "comparison.png"
        elif review.name.startswith(".optic-preview-transition-"):
            media = "transition.mp4"
        assert {p.name for p in accepted.iterdir()} == {media, "preview.json"}
    assert not (root / ".optic-renders").exists()
    print("Preview Range native compact layout, MCP parity, reopen, saved/final isolation and preview retirement PASS")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--output-root", required=True, type=Path)
    parser.add_argument("--optics", action="store_true")
    args = parser.parse_args()
    run(args.binary.resolve(), args.output_root.resolve(), args.optics)
