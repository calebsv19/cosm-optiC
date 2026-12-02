#!/usr/bin/env python3
"""Measure native optiC blur circles against an independent thin-lens oracle."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from copy import deepcopy
import csv
import json
import math
from pathlib import Path
import tempfile

from test_headless_spectral_native import run
import test_headless_shutter_optics as shutter
from test_headless_spectral_shutter import check_plan, invocation, scene, sha
from spectral_room_testbench import material, plane
from optical_comparison_artifacts import bmp_rgba, png_bytes
from spectral_components import read


W, H, FOV = 192, 112, 32
FOCAL_PX = H / (2 * math.tan(math.radians(FOV / 2)))
SPP = 384
TARGETS = (("near", 0.4, 42), ("middle", 0.8, 96), ("far", 1.6, 150))
APERTURES = (0.028, 0.056)
MAX_ERROR_PX = 0.45
MAX_CENTER_SHIFT_PX = 0.24
BMP = "output/frames/frame_0000.bmp"
FILM = BMP + ".components.npy"


def fixture():
    saved = scene()
    rt = saved["extensions"]["ray_tracing"]
    rig = rt["authoring"]["camera_rig"]["cameras"][0]
    rig["fov_y"] = FOV
    path = rt["spectral_transport_v1"]["surface_path_v1"]
    path.update(samples=SPP, materials=[material(name, 0.8) for name, _, _ in TARGETS])
    saved["objects"] = []
    for name, depth, x in TARGETS:
        # Frontal square with the same four-pixel pinhole width at each depth.
        x_m = ((W - 1) / 2 - x) * depth / FOCAL_PX
        side_m = 4 * depth / FOCAL_PX
        saved["objects"].append(plane(name, (x_m, -4 + depth, 0), (1, 0, 0),
                                      (0, 0, 1), (0, -1, 0), side_m, side_m))
    request = {"schema_version": "ray_tracing_agent_render_request_v2",
               "render": {"integrator_3d": "disney_v3_spectral", "width": W, "height": H}}
    return request, saved


def profile(saved):
    return saved["extensions"]["ray_tracing"]["spectral_transport_v1"]


def set_lens(saved, lens):
    configured = deepcopy(saved)
    profile(configured)["surface_path_v1"]["camera_lens"] = lens
    return configured


def moments(directory, target_x):
    width, height, data = read(directory / FILM)
    assert (width, height) == (W, H)
    points = [(x, y, data[(y * W + x) * 33 + 1])
              for y in range(H) for x in range(target_x - 25, target_x + 26)]
    assert all(math.isfinite(w) and w >= 0 for _, _, w in points)
    flux = sum(w for _, _, w in points)
    assert flux > 0
    cx = sum(x * w for x, _, w in points) / flux
    cy = sum(y * w for _, y, w in points) / flux
    vx = sum((x - cx)**2 * w for x, _, w in points) / flux
    vy = sum((y - cy)**2 * w for _, y, w in points) / flux
    return (flux, cx, cy, vx, vy)


def render(root, cli, name, q, saved):
    summary, _ = run(root, cli, name, q, saved)
    directory = root / name
    width, height, pixels = bmp_rgba(directory / BMP)
    (directory / "still.png").write_bytes(png_bytes(width, height, pixels))
    camera = summary["evaluated_camera"]
    assert camera["valid"] and camera["fov_y"] == FOV and camera["position"] == [0, -4, 0]
    report = summary["spectral_transport"]
    assert report["status"] == "completed"
    assert report["linear_components"]["sha256"] == sha(directory / FILM)
    assert report["termination"]["all_started_paths_classified"]
    return report


def qualify_shutter(root, cli):
    moving = scene(object_speed=2)
    lens = {"mode": "thin_lens", "focus_distance_m": 4.0, "aperture_diameter_m": 0.4}
    motions = {"target": ((-2, 0, 0.35), (2, 0, 0.35))}
    capture = shutter.q(4, 64)
    _, receipt, joint, slices = shutter.exact_reference(
        root, cli, "thin-lens-shutter", set_lens(moving, lens), motions, capture)
    check_plan(receipt, object_speed=2)
    assert receipt["photograph"]["camera_lens"] == lens
    assert all(sample["prepared"]["camera_lens"] == lens for sample in receipt["samples"])
    assert all(report["quality"]["camera_lens"] == lens for _, _, report, _ in slices)

    _, plan = invocation(root, cli, "pinhole-shutter-plan", moving, capture, preflight=True)
    capture["sampling"]["seed"] ^= plan["samples"][0]["camera_seeds"][0]
    capture["sampling"]["seed"] ^= receipt["samples"][0]["camera_seeds"][0]
    directory, pinhole = invocation(root, cli, "pinhole-shutter", moving, capture)
    assert pinhole["photograph_sha256"] != receipt["photograph_sha256"]
    assert "camera_lens" not in pinhole["photograph"]
    for a, b in zip(receipt["samples"], pinhole["samples"]):
        assert a["camera_seeds"] == b["camera_seeds"]
    pinhole_film = read(directory / "output/still.bmp.components.npy")[2]
    assert pinhole_film.tobytes() != joint.tobytes()
    return dict(strata=4, matches_weighted_ordinary_v3_xyz_byte_for_byte=True,
                lens_pinned_in_exposure_and_prepared_state=True, matched_seed_pinhole_is_distinct=True)


def qualify(root, cli, baseline, jobs):
    q, saved = fixture()
    pinhole = render(root, cli, "pinhole", q, saved)
    off = render(root, cli, "off", q, set_lens(saved, {"mode": "off"}))
    for name in (BMP, FILM):
        assert (root / "off" / name).read_bytes() == (root / "pinhole" / name).read_bytes()
    assert pinhole == off
    parity = {
        "bmp_sha256": sha(root / "off" / BMP),
        "linear_xyz_sha256": sha(root / "off" / FILM),
        "explicit_off_matches_candidate_pinhole": True,
        "pre_change_pinhole_verified": baseline is not None,
    }
    if baseline:
        render(root, baseline, "pre-change-pinhole", q, saved)
        for name in (BMP, FILM):
            assert (root / "off" / name).read_bytes() == (root / "pre-change-pinhole" / name).read_bytes()
        parity["pre_change_binary_sha256"] = sha(baseline)
    expected = {name: moments(root / "off", x) for name, _, x in TARGETS}

    def measure(focus_target, focus_m, diameter_m):
        name = f"focus-{focus_target}-{round(1000 * diameter_m)}mm"
        lens = {"mode": "thin_lens", "focus_distance_m": focus_m, "aperture_diameter_m": diameter_m}
        report = render(root, cli, name, q, set_lens(saved, lens))
        assert report["quality"]["camera_lens"] == lens
        rows = []
        for target, depth, x in TARGETS:
            flux, cx, cy, vx, vy = moments(root / name, x)
            base_flux, base_cx, base_cy, base_vx, base_vy = expected[target]
            # The uniform disk adds R²/4 to each axis. Subtract the pinhole
            # footprint, including pixel integration, from the measured variance.
            measured = math.sqrt(max(0, 8 * ((vx + vy) - (base_vx + base_vy))))
            predicted = diameter_m * FOCAL_PX * abs(1 / depth - 1 / focus_m)
            shift = math.hypot(cx - base_cx, cy - base_cy)
            assert abs(measured - predicted) <= MAX_ERROR_PX, (name, target, measured, predicted)
            assert shift <= MAX_CENTER_SHIFT_PX, (name, target, shift)
            assert abs(flux / base_flux - 1) < 0.04, (name, target, flux / base_flux)
            rows.append(dict(render=name, focus_target=focus_target, focus_distance_m=focus_m,
                             aperture_diameter_m=diameter_m, target=target, target_depth_m=depth,
                             expected_diameter_px=predicted, measured_diameter_px=measured,
                             error_px=measured - predicted, center_shift_px=shift,
                             flux_relative_to_pinhole=flux / base_flux))
        return rows

    with ThreadPoolExecutor(max_workers=jobs) as pool:
        tasks = [pool.submit(measure, name, depth, aperture)
                 for name, depth, _ in TARGETS for aperture in APERTURES]
        rows = [row for task in tasks for row in task.result()]

    lens = {"mode": "thin_lens", "focus_distance_m": 0.8, "aperture_diameter_m": APERTURES[-1]}
    explicit = deepcopy(q)
    sc = deepcopy(saved)
    explicit["spectral"] = sc["extensions"]["ray_tracing"].pop("spectral_transport_v1")
    explicit["spectral"]["surface_path_v1"]["camera_lens"] = lens
    render(root, cli, "explicit-request", explicit, sc)
    assert all((root / "explicit-request" / f).read_bytes() ==
               (root / "focus-middle-56mm" / f).read_bytes() for f in (BMP, FILM))

    invalid = (("mode", {**lens, "mode": "other"}),
               ("off-with-aperture", {**lens, "mode": "off"}),
               ("missing-focus", {"mode": "thin_lens", "aperture_diameter_m": 0.01}),
               ("zero-focus", {**lens, "focus_distance_m": 0}),
               ("negative-aperture", {**lens, "aperture_diameter_m": -1}),
               ("zero-aperture", {**lens, "aperture_diameter_m": 0}),
               ("typed-distance", {**lens, "focus_distance_m": "0.8"}),
               ("unknown-field", {**lens, "f_number": 2}),
               ("null-object", None))
    for name, bad_lens in invalid:
        run(root, cli, f"reject-{name}", q, set_lens(saved, bad_lens), render=False, valid=False)
        assert not (root / f"reject-{name}" / "output").exists()
    joint = qualify_shutter(root, cli)

    result = dict(candidate_renderer_sha256=sha(cli), resolution=[W, H], samples_per_pixel=SPP,
                  fov_y_degrees=FOV, effective_focal_length_px=FOCAL_PX, pinhole_parity=parity,
                  measured_targets=rows, max_absolute_error_px=max(abs(r["error_px"]) for r in rows),
                  max_center_shift_px=max(r["center_shift_px"] for r in rows), rejected_inputs=len(invalid),
                  explicit_request_matches_saved_profile=True, shutter=joint)
    (root / "measurements.json").write_text(json.dumps(result, indent=2) + "\n")
    with (root / "measurements.csv").open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    print(f"Thin-lens matrix passed. {len(rows)} measurements, "
          f"maximum error {result['max_absolute_error_px']:.3f} px. Lens Off BMP and linear XYZ exact.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", required=True, type=Path)
    parser.add_argument("--baseline", type=Path, help="Optional pre-change native renderer")
    parser.add_argument("--output-root", type=Path, help="Fresh directory for retained fixture output")
    parser.add_argument("--jobs", type=int, default=3)
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    baseline = args.baseline.resolve(strict=True) if args.baseline else None
    if args.output_root:
        root = args.output_root.resolve()
        root.mkdir()
        qualify(root, cli, baseline, args.jobs)
    else:
        with tempfile.TemporaryDirectory(prefix="optic-v3-thin-lens-") as work:
            qualify(Path(work), cli, baseline, args.jobs)


if __name__ == "__main__":
    main()
