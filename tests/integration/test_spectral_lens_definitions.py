"""Native camera_lens assets, shutter samples, saved defaults and invalid input."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import subprocess
import sys

import test_headless_spectral_shutter as shutter


def hashes(receipt):
    return tuple(receipt[key]["sha256"] for key in ("image", "linear_components"))


def matched(root, cli, name, scene, request, reference):
    # A different scene or lens JSON changes the photograph digest. Match the
    # actual native streams while retaining distinct provenance in receipts.
    _, plan = shutter.invocation(root, cli, name + "-plan", scene, request, preflight=True)
    key = int(reference["photograph_sha256"][:8], 16) ^ int(plan["photograph_sha256"][:8], 16)
    capture = deepcopy(request)
    capture["sampling"]["seed"] ^= key & 0x7fffffff
    _, result = shutter.invocation(root, cli, name, scene, capture)
    assert result["photograph_sha256"] == plan["photograph_sha256"]
    assert [s["camera_seeds"] for s in result["samples"]] == [s["camera_seeds"] for s in reference["samples"]]
    return result


def check(root, cli):
    subprocess.run([sys.executable, shutter.REPO / "tools/compile_lens_presets.py", "--check"], check=True)
    scene = shutter.scene(object_speed=.9, camera_speed=.6)
    request = shutter.request(4, 4)
    for name, mode in (("original", "solar_pair"), ("solar_iii", "solar_iii")):
        lens = json.loads((shutter.REPO / "assets/lenses" / (name + ".json")).read_text())
        lens["focus_distance_m"] = 4
        named = dict(mode=mode, focus_distance_m=4, aperture_diameter_m=.028)
        _, reference = shutter.invocation(root, cli, name, scene, dict(request, camera_lens=named))
        copy = matched(root, cli, name + "-copy", scene, dict(request, camera_lens=lens), reference)
        saved = deepcopy(scene)
        saved["extensions"]["ray_tracing"]["spectral_transport_v1"]["surface_path_v1"]["camera_lens"] = lens
        default = matched(root, cli, name + "-saved", saved, request, reference)
        for result in (copy, default):
            assert hashes(result) == hashes(reference)
            assert result["photograph"]["camera_lens"] == lens
            assert all(s["prepared"]["camera_lens"] == lens for s in result["samples"])
        film = deepcopy(lens)
        film["definition"]["sensor_mm"] = [36, 24]
        physical = matched(root, cli, name + "-sensor", scene, dict(request, camera_lens=film), reference)
        assert physical["photograph"]["camera_lens"] == film
        assert hashes(physical) != hashes(reference)
        for wave in (450, 510.5, 546, 650):
            focused = deepcopy(lens)
            focused["definition"]["focus_nm"] = wave
            result = matched(root, cli, name + "-nm-" + str(wave), scene, dict(request, camera_lens=focused), reference)
            assert result["photograph"]["camera_lens"] == focused
            assert all(s["prepared"]["camera_lens"] == focused for s in result["samples"])
            assert (hashes(result) == hashes(reference)) == (wave == 546)
        altered = deepcopy(lens)
        altered["definition"]["elements"][0]["ior_546"] += .04
        changed = matched(root, cli, name + "-edit", saved, dict(request, camera_lens=altered), reference)
        assert all(x != y for x, y in zip(hashes(changed), hashes(reference)))
        assert changed["render_plan_sha256"] != copy["render_plan_sha256"]
        print(name, *hashes(reference), "changed", *hashes(changed))

    for i, wave in enumerate((None, "450", 0, 449, 651, True)):
        bad = deepcopy(lens)
        bad["definition"]["focus_nm"] = wave
        shutter.invocation(root, cli, "bad-focus-nm-" + str(i), scene, dict(request, camera_lens=bad),
                           preflight=True, error="invalid camera_lens override")
    for i, size in enumerate((None, [], [36], [36, 24, 0], [0, 0], [36, 201], ["36", 24])):
        bad = deepcopy(lens)
        bad["definition"]["sensor_mm"] = size
        shutter.invocation(root, cli, "bad-size-" + str(i), scene, dict(request, camera_lens=bad),
                           preflight=True, error="invalid camera_lens override")

    for key in ("version", "empty", "overflow", "stop", "overlap", "sphere", "unknown", "mixed",
                "dispersion", "power", "type", "missing", "ambiguous"):
        bad = deepcopy(lens)
        definition = bad["definition"]
        elements = definition["elements"]
        front = elements[0]["front"]
        if key == "version":
            definition["version"] = 2
        elif key == "empty":
            elements.clear()
        elif key == "overflow":
            elements *= 3
        elif key == "stop":
            definition["stop_z_mm"] = 0
        elif key == "overlap":
            elements[0]["back"]["vertex_mm"] = .1
        elif key == "sphere":
            del front["sag_mm"]
            front["sphere_radius_mm"] = 12
        elif key == "unknown":
            elements[1]["coating"] = True
        elif key == "mixed":
            bad["mode"] = "solar_iii"
        elif key == "dispersion":
            elements[0]["dispersion_scale"] = -1
        elif key == "power":
            front["sag_mm"] = [2, 3]
        elif key == "type":
            elements[1]["ior_546"] = "1.5"
        elif key == "missing":
            del bad["definition"]
        else:
            front["sphere_radius_mm"] = 200
        shutter.invocation(root, cli, "invalid-" + key, scene, dict(request, camera_lens=bad),
                           preflight=True, error="invalid camera_lens override")
    print("PASS definition parity, saved defaults, edited glass, rejected invalid assets")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-root", type=Path, required=True)
    args = parser.parse_args()
    args.output_root.mkdir(parents=True)
    check(args.output_root.resolve(), args.cli.resolve())
