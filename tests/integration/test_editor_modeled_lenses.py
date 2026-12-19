"""Native V3 camera selection, live focus, iris, cancellation and preset replay."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess

import test_headless_spectral_shutter as shutter


def run(editor, root, scene, modes, definition=None, assets=None):
    root.mkdir()
    shutil.copytree(shutter.REPO / "config", root / "config")
    if assets:
        shutil.copytree(assets, root / "assets")
    if definition:
        shutil.copyfile(definition, root / ".optic-lens-A-v1.json")
    path = root / "scene.json"
    path.write_text(json.dumps(scene))
    env = dict(os.environ, RAY_TRACING_PROGRAM_ROOT=str(root),
               RAY_TRACING_INPUT_ROOT=str(root / "config"), TMPDIR=str(root),
               RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT=str(root),
               RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT=str(root))
    for mode in modes:
        with (root / (mode + ".log")).open("w") as out:
            subprocess.run([editor, root, path, "--" + mode], cwd=root,
                           env=env, stdout=out, stderr=subprocess.STDOUT,
                           check=True, timeout=420 if mode.startswith("live-design-") else 240)
        assert not list((root / ".optic-renders").glob("live-*"))


def controls(editor, root):
    run(editor, root, shutter.scene(object_speed=.9, camera_speed=.6),
        ["solar-workflow", "solar-reopen"])
    frames = {}
    for receipt in ("solar.txt", "reopen.txt"):
        for row in (root / receipt).read_text().splitlines():
            name, key = row.split()
            directory = root / ".optic-renders" / key
            job = json.loads((directory / "job.json").read_text())
            expected = "solar_pair" if name == "original" else "solar_iii"
            assert job["output_verified"] and job["camera_lens"]["mode"] == expected
            frames[name] = (directory / "frame.bmp").read_bytes()
    assert frames["original"] != frames["solar-iii"] == frames["reopened"]


def live(editor, root):
    scene = shutter.scene()
    rig = scene["extensions"]["ray_tracing"]["authoring"]["camera_rig"]
    rig["cameras"][0]["position"] = [0, -.6, 0]
    scene["objects"] = [
        shutter.plane(name, (x, y, z), (1, 0, 0), (0, 0, 1), (0, -1, 0), .13, .09)
        for name, x, y, z in [("target", -.055, 0, .065), ("back", .06, .26, -.07)]
    ]
    run(editor, root, scene, ["live-lens", "live-reopen"])
    frames = {(root / (name + suffix + ".bmp")).read_bytes()
              for name in ("original", "solar") for suffix in ("", "-focus", "-iris")}
    assert len(frames) == 6
    assert (root / "editable.bmp").read_bytes() == (root / "original.bmp").read_bytes()
    for name, filename in (("original", "original"), ("solar", "solar_iii")):
        asset = shutter.REPO / "assets/lenses" / (filename + ".json")
        output = root / filename
        run(editor, output, scene, ["live-definition"], asset)
        assert json.loads((output / ".optic-lens-B-v1.json").read_text()) == json.loads(asset.read_text())
        for suffix in ("", "-focus", "-iris", "-recalled"):
            saved = output / ("definition" + suffix + ".bmp")
            expected = root / (name + ("" if suffix == "-recalled" else suffix) + ".bmp")
            assert saved.read_bytes() == expected.read_bytes(), (name, suffix)
    reference = (root / "solar.bmp").read_bytes()
    for name in ("restored.bmp", "recalled.bmp"):
        assert (root / name).read_bytes() == reference


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--editor", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    args = parser.parse_args()
    folder = args.output_root.resolve()
    folder.mkdir(parents=True)
    controls(args.editor.resolve(), folder / "controls")
    live(args.editor.resolve(), folder / "live")
    print("PASS native modeled lenses, live changes, cancellation and restart")
