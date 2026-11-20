#!/usr/bin/env python3
"""Exercise the native Lens sub-panel and verify exact Off parity on both routes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

import test_headless_spectral_shutter as still


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load(path):
    return json.loads(path.read_text())


def profile(scene):
    return scene["extensions"]["ray_tracing"]["spectral_transport_v1"]["surface_path_v1"]


def workflow(root, editor, cli, source):
    root.mkdir()
    (root / "config").symlink_to(still.REPO / "config", target_is_directory=True)
    scene = root / "scene.json"
    original = root / "original-scene.json"
    original.write_text(json.dumps(source) + "\n")
    scene.write_bytes(original.read_bytes())
    env = dict(os.environ, RAY_TRACING_PROGRAM_ROOT=str(root),
               RAY_TRACING_INPUT_ROOT=str(still.REPO / "config"))
    for mode in ("lens-workflow", "lens-reopen"):
        with (root / f"{mode}.log").open("w") as log:
            subprocess.run([str(editor), str(root), str(scene), f"--{mode}"], env=env,
                           stdout=log, stderr=subprocess.STDOUT, check=True, timeout=240)

    off = {"mode": "off"}
    thin = {"mode": "thin_lens", "focus_distance_m": 5.1, "aperture_diameter_m": .1}
    saved = profile(load(scene)).copy()
    assert saved.pop("camera_lens") == thin
    assert saved == profile(source)

    jobs = {}
    for line in (root / "lens-jobs.txt").read_text().splitlines():
        name, job_id = line.split()
        jobs[name] = root / ".optic-renders" / job_id
    verify = {}
    files = {}
    for route, image, film in (
        ("still", "frame.bmp", "frame.bmp.components.npy"),
        ("physical", "capture/still.bmp", "capture/still.bmp.components.npy"),
    ):
        files[route] = dict()
        for intent in ("inherited-off", "override-off", "override-thin"):
            name = route + "-" + intent
            directory = jobs[name]
            receipt = load(directory / "job.json")
            assert receipt["state"] == "completed" and receipt["output_verified"]
            expected = thin if intent.endswith("thin") else off
            assert receipt["camera_lens"] == expected
            assert receipt["settings"].get("camera_lens_override") == (None if intent.startswith("inherited") else expected)
            assert (directory / image).is_file()
            if route == "physical":
                request = load(directory / "request.json")
                exposure = load(directory / "capture/exposure.json")
                assert exposure["photograph"]["scene_sha256"] == digest(original)
                assert exposure["photograph"].get("camera_lens", off) == expected
                assert all(sample["prepared"].get("camera_lens", off) == expected for sample in exposure["samples"])
                replay = root / f"replay-{intent}"
                replay.mkdir()
                request["scene"]["runtime_scene_path"] = str(original)
                request_path = replay / "request.json"
                request_path.write_text(json.dumps(request))
                with (replay / "render.log").open("w") as log:
                    subprocess.run([str(cli), "--shutter-request", str(request_path), "--render"],
                                   cwd=root, env=env, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=90)
                assert digest(replay / image) == digest(directory / image)
                assert digest(replay / film) == digest(directory / film)
            files[route][intent] = dict(image_sha256=digest(directory / image),
                                        linear_film_sha256=digest(directory / film) if (directory / film).is_file() else None)
        assert files[route]["inherited-off"] == files[route]["override-off"]
        assert files[route]["inherited-off"]["image_sha256"] != files[route]["override-thin"]["image_sha256"]
        verify[route] = dict(job_paths={intent: str(jobs[route + "-" + intent].relative_to(root))
                                        for intent in files[route]},
                             exact_off_parity=True, thin_lens_distinct=True, results=files[route])
    request = load(jobs["physical-override-thin"] / "request.json")
    request["scene"]["runtime_scene_path"] = str(original)
    request["camera_lens"] = {"mode": "thin_lens", "focus_distance_m": 5.1, "aperture_diameter_m": 0}
    request["output"]["root"] = "invalid-override-output"
    invalid = root / "invalid-override.json"
    invalid.write_text(json.dumps(request))
    refused = subprocess.run([str(cli), "--shutter-request", str(invalid), "--preflight"],
                             cwd=root, env=env, capture_output=True, text=True, timeout=30)
    assert refused.returncode and "invalid camera_lens override" in refused.stderr
    assert not (root / "invalid-override-output").exists()
    for intent, lens, reference in (
        ("saved-thin", thin, "override-thin"),
        ("saved-override-off", off, "inherited-off"),
    ):
        name = "still-" + intent
        receipt = load(jobs[name] / "job.json")
        assert receipt["state"] == "completed" and receipt["output_verified"]
        assert receipt["camera_lens"] == lens
        assert digest(jobs[name] / "frame.bmp") == files["still"][reference]["image_sha256"]
        verify["still"]["job_paths"][intent] = str(jobs[name].relative_to(root))
    verify["still"]["saved_thin_and_temporary_off_match_reference"] = True
    return verify


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--editor", type=Path, required=True)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    parser.add_argument("--scene", type=Path)
    args = parser.parse_args()
    source = load(args.scene) if args.scene else still.scene(object_speed=.9, camera_speed=.6)
    result = workflow(args.output_root.resolve(), args.editor.resolve(), args.cli.resolve(), source)
    (args.output_root / "lens-verification.json").write_text(json.dumps(result, indent=2) + "\n")
    print("Native Lens sub-panel, saved defaults, exact Off parity and shutter replay: PASS")


if __name__ == "__main__":
    main()
