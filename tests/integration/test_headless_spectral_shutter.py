#!/usr/bin/env python3
"""Native Stage 1 shutter proof against an independent moving-rectangle oracle."""
import argparse
from copy import deepcopy
from fractions import Fraction
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools"))
from optical_comparison_artifacts import bmp_rgba, png_bytes
import spectral_components as film
from spectral_room_testbench import material, plane, scene_root, v

W, H = 96, 64
FOV = 45
FOCAL = H / (2 * math.tan(math.radians(FOV / 2)))
R = 24
SPP = 64
SEED = 8191
OPEN, CLOSE = Fraction(3, 4), Fraction(5, 4)
CAMERA_ID = "camera/main"


def rat(n, d=1):
    f = Fraction(n, d)
    return {"numerator": f.numerator, "denominator": f.denominator}


def number(value):
    return Fraction(value["numerator"], value["denominator"])


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def track(name, target, prop, values, vector=False):
    handle = {"frame_offset": 0, "value_offset": 0}
    return {
        "id": name, "target_id": target, "property_id": prop,
        "value_type": "vec3" if vector else "scalar", "unit": "world_distance",
        "source": "authored", "enabled": True,
        "keys": [
            {"frame": address, "value": value, "interpolation": "linear",
             "incoming_handle": handle, "outgoing_handle": handle}
            for address, value in zip((0, 2*R), values)
        ],
    }


def scene(object_speed=0, camera_speed=0, clock=Fraction(1)):
    # Face the camera from the near plane and keep a rear marker on a separate
    # band of rows so the two independently measured outlines never occlude.
    front = plane("target", (0, 0, .35), (1, 0, 0), (0, 0, 1), (0, -1, 0), .5, .55)
    rear = plane("back", (0, 2, -.75), (1, 0, 0), (0, 0, 1), (0, -1, 0), .7, .55)
    out = scene_root([front, rear])
    tracks = []
    if object_speed:
        for axis, start, end in (("x", -object_speed, object_speed), ("y", 0, 0), ("z", .35, .35)):
            tracks.append(track("object-" + axis, "object/target",
                                "object/transform/position_" + axis, (start, end)))
    if camera_speed:
        offset = camera_speed * float(clock)
        tracks.append(track("camera-x", CAMERA_ID, "camera/position",
                            ([-offset, -4, 0], [2*camera_speed-offset, -4, 0]), vector=True))
    rate = rat(R)
    extent = {"start_frame": 0, "frame_count": 2*R+1}
    profile = {
        "exposure": 3, "surface_path_v1": {
            "samples": SPP, "seed": SEED, "max_depth": 1,
            "materials": [material("target", .8), material("back", .55)],
            "light": {"type": "sky_cap", "axis": [0, -1, 0], "half_angle_deg": 90,
                      "spectrum": {"lines": [[555, 1]]}},
        }
    }
    out["extensions"] = {"ray_tracing": {
        "spectral_transport_v1": profile,
        "authoring": {
            "scene_timeline": {"version": 1, "rate": rate, "range": extent, "tracks": tracks},
            "camera_rig": {
                "schema": "ray_camera_rig_v1", "version": 1,
                "rate": rate, "range": extent,
                "cameras": [{"id": CAMERA_ID, "position": [0, -4, 0], "yaw": math.pi,
                             "pitch": 0, "fov_y": FOV, "zoom": 1,
                             "clock": {"mode": "continuous", "offset": rat(0), "speed": rat(clock),
                                       "duration_frames": extent["frame_count"], "end_behavior": "hold"}}],
                "shots": [{"id": "shot", "camera_id": CAMERA_ID, "start_frame": 0,
                           "frame_count": extent["frame_count"], "clip_start": rat(0)}],
            }
        }
    }}
    return out


def request(strata=16, spp=SPP, replicates=1):
    return {
        "schema": "optic_v3_shutter_capture_v1", "scene": {"runtime_scene_path": "scene.json"},
        "capture": {"domain": "simulation", "timestamp_s": rat(1), "camera_id": CAMERA_ID},
        "shutter": {"mode": "physical", "duration_s": rat(1, 2), "alignment": "center",
                    "response": "normalized"},
        "sampling": {"time_strata": strata, "camera_spp_per_stratum": spp,
                     "replicates": replicates, "seed": SEED},
        "render": {"width": W, "height": H}, "output": {"root": "output"},
    }


def invocation(root, cli, name, sc, q, *, preflight=False, error=None, legacy=False,
               via_path=False, setup=None):
    directory = root / name
    directory.mkdir()
    (directory / "config").symlink_to(REPO / "config", target_is_directory=True)
    if setup:
        setup(directory)
    (directory / "scene.json").write_text(json.dumps(sc) + "\n")
    (directory / "request.json").write_text(json.dumps(q) + "\n")
    flag = "--request" if legacy else "--shutter-request"
    env = dict(os.environ)
    if via_path:
        env["PATH"] = str(cli.parent) + os.pathsep + env.get("PATH", os.defpath)
    args = [cli.name if via_path else str(cli), flag, "request.json", "--preflight" if preflight else "--render"]
    result = subprocess.run(args, cwd=directory, env=env, capture_output=True, text=True, timeout=150)
    (directory / "log.txt").write_text(result.stdout + result.stderr)
    output = directory / "output"
    if error:
        assert result.returncode != 0 and error in result.stderr and not output.exists(), (
            name, result.returncode, result.stdout[-2000:], result.stderr)
        return directory, None
    assert result.returncode == 0, (name, result.stdout[-2000:], result.stderr)
    if legacy:
        return directory, None
    receipt = json.loads(result.stdout.splitlines()[-1])
    assert receipt["complete"] is not preflight
    assert receipt["request_sha256"] == sha(directory / "request.json")
    assert receipt["photograph"]["scene_sha256"] == sha(directory / "scene.json")
    assert receipt["renderer_sha256"] == sha(cli)
    if preflight:
        assert not output.exists()
    else:
        assert json.loads((output / "exposure.json").read_text()) == receipt
        for role in ("image", "linear_components"):
            assert sha(output / receipt[role]["file"]) == receipt[role]["sha256"]
    return directory, receipt


def image_profile(directory, y0, y1):
    w, h, data = film.read(directory / "output/still.bmp.components.npy")
    assert (w, h) == (W, H) and all(math.isfinite(x) for x in data)
    for i in range(w*h):
        at = i*33
        assert all(data[at+k] == data[at+3+k] + data[at+6+k] for k in range(3))
        assert not any(data[at+9:at+33])
    return [sum(data[(y*w+x)*33+1] for y in range(y0, y1)) for x in range(w)]


def rectangle_profile(relative_speed, depth, width, opening=OPEN, closing=CLOSE):
    """Exact pixel coverage for a rectangle translating at a constant rate."""
    # The pinhole intersection at this depth is affine in pixel coordinates.
    # Integrate its pixel-width overlap over a uniformly distributed time.
    half = width/2 * FOCAL/depth
    travel = abs(relative_speed) * float(closing-opening) * FOCAL/depth
    center = W/2 - .5 - relative_speed * float((opening+closing)/2 - 1)*FOCAL/depth
    profile = []
    for pixel in range(W):
        a, b = pixel-.5, pixel+.5

        def overlap(position):
            return max(0, min(b, position+half)-max(a, position-half))

        if travel == 0:
            profile.append(overlap(center))
            continue
        lo, hi = center-travel/2, center+travel/2
        breaks = [lo, *sorted(x for x in (a-half, a+half, b-half, b+half) if lo < x < hi), hi]
        profile.append(sum((q-p)*(overlap(q)+overlap(p))/2
                           for p, q in zip(breaks, breaks[1:]))/travel)
    return profile


def normalized(profile):
    scale = sum(profile)
    assert scale > 0
    return [x/scale for x in profile]


def moments(profile):
    p = normalized(profile)
    center = sum(i*x for i, x in enumerate(p))
    variance = sum((i-center)**2*x for i, x in enumerate(p))
    return center, math.sqrt(12*variance)


def compare(directory, relative_speed, depth=4, plate_width=.5, rows=(23, 27),
            opening=OPEN, closing=CLOSE):
    actual = image_profile(directory, *rows)
    expected = rectangle_profile(relative_speed, depth, plate_width, opening, closing)
    center, extent = moments(actual)
    ref_center, ref_extent = moments(expected)
    rmse = math.sqrt(sum((p-q)**2 for p, q in zip(normalized(actual), normalized(expected)))/W)
    return {"center_px": center, "reference_center_px": ref_center, "extent_px": extent,
            "reference_extent_px": ref_extent, "profile_rmse": rmse, "linear_energy": sum(actual)}


def check_moments(results):
    assert abs(results["center_px"] - results["reference_center_px"]) <= 1, results
    assert abs(results["extent_px"] - results["reference_extent_px"]) <= 1, results


def check_plan(receipt, clock=Fraction(1), object_speed=0, camera_speed=0):
    p = receipt["photograph"]
    assert (number(p["open_s"]), number(p["close_s"])) == (OPEN, CLOSE)
    count = len(receipt["samples"])
    reps = receipt["replicates"]
    seeds = []
    for i, sample in enumerate(receipt["samples"]):
        t = OPEN+(CLOSE-OPEN)*Fraction(2*i+1, 2*count)
        assert number(sample["simulation_time_s"]) == t
        assert number(sample["camera_time_s"]) == t*clock
        address = sample["timeline_address"]
        assert Fraction(address["frame"]) + number(address["subframe"]) == t*R
        assert number(sample["temporal_weight"]) == Fraction(1, count)
        assert number(sample["film_weight_per_sample"]) == Fraction(1, count*reps)
        base = receipt["master_seed"] ^ (int(receipt["photograph_sha256"][:8], 16) & 0x7fffffff)
        assert sample["camera_seeds"] == [
            (base + 0x1e3779b9*(b*128+i)) & 0x7fffffff for b in range(reps)]
        seeds.extend(sample["camera_seeds"])
        prepared = sample["prepared"]
        assert abs(prepared["origin_m"][0] - float((t-1)*clock*camera_speed)) < 1e-12
        origins = {o["object_id"]: o["origin_m"] for o in prepared["primitives"]}
        assert abs(origins["target"][0] - float((t-1)*object_speed)) < 1e-12
        assert abs(prepared["forward"][1]-1) < 1e-12
        assert abs(prepared["tan_half_fov_y"] - math.tan(math.radians(FOV/2))) < 1e-12
    assert len(seeds) == len(set(seeds)) == count*reps


def examples(root, cli):
    static_scene = scene()
    moving_scene = scene(object_speed=4)
    camera_scene = scene(camera_speed=8, clock=Fraction(1, 2))
    follow_scene = scene(object_speed=4, camera_speed=8, clock=Fraction(1, 2))
    metrics = {}
    for name, source, world, camera_speed, rate in (
        ("static", static_scene, 0, 0, Fraction(1)),
        ("moving-object", moving_scene, 4, 0, Fraction(1)),
        ("moving-camera", camera_scene, 0, 8, Fraction(1, 2)),
        ("tracking-camera", follow_scene, 4, 8, Fraction(1, 2)),
    ):
        directory, receipt = invocation(root, cli, name, source, request(replicates=2))
        check_plan(receipt, rate, world, camera_speed)
        metrics[name] = compare(directory, world-camera_speed*float(rate))
        check_moments(metrics[name])
        image = directory / "output/still.bmp"
        w, h, rgba = bmp_rgba(image)
        (directory / "output/still.png").write_bytes(png_bytes(w, h, rgba))
        if name == "tracking-camera":
            metrics["tracking-background"] = compare(directory, -4, 6, .7, (39, 44))
            check_moments(metrics["tracking-background"])
    assert abs(metrics["static"]["linear_energy"]/metrics["moving-object"]["linear_energy"]-1) < .04
    assert metrics["tracking-background"]["extent_px"] > 2*metrics["tracking-camera"]["extent_px"]
    for name in ("moving-object", "moving-camera", "tracking-camera"):
        assert metrics[name]["profile_rmse"] < .002

    # Matched streams give a bit-exact comparison to the untouched native v2 route.
    legacy = {"schema_version": "ray_tracing_agent_render_request_v2",
              "scene": {"runtime_scene_path": "scene.json"},
              "render": {"integrator_3d": "disney_v3_spectral", "width": W, "height": H},
              "output": {"root": "output", "overwrite": False}}
    one, instantaneous = invocation(root, cli, "static-single", static_scene, request(1))
    matched = deepcopy(static_scene)
    seed = instantaneous["samples"][0]["camera_seeds"][0]
    matched["extensions"]["ray_tracing"]["spectral_transport_v1"]["surface_path_v1"]["seed"] = seed
    off, _ = invocation(root, cli, "off-v2", matched, legacy, legacy=True)
    for suffix in ("", ".components.npy"):
        a = off / ("output/frames/frame_0000.bmp"+suffix)
        b = one / ("output/still.bmp"+suffix)
        assert a.read_bytes() == b.read_bytes(), suffix
    metrics["legacy_exact"] = True
    short = request(1)
    short["shutter"]["duration_s"] = rat(1, 50)
    _, short_plan = invocation(root, cli, "static-short-plan", static_scene, short, preflight=True)
    short["sampling"]["seed"] ^= short_plan["samples"][0]["camera_seeds"][0] ^ seed
    shorter, _ = invocation(root, cli, "static-short", static_scene, short)
    assert sha(shorter/"output/still.bmp.components.npy") == sha(one/"output/still.bmp.components.npy")

    # Time refinement at fixed per-stratum spatial spp. The analytic oracle
    # has no temporal or camera sampling noise.
    refinement = {}
    for strata in (4, 8, 16, 64):
        d, _ = invocation(root, cli, f"refine-{strata}", moving_scene, request(strata, 128))
        refinement[strata] = compare(d, 4)["profile_rmse"]
    assert refinement[4] > refinement[8] > refinement[16] > refinement[64], refinement
    metrics["temporal_profile_rmse"] = refinement

    _, planned = invocation(root, cli, "planning", moving_scene, request(16, replicates=2),
                            preflight=True, via_path=True)
    first = json.loads((root/"moving-object/output/exposure.json").read_text())
    _, replay = invocation(root, cli, "replay", moving_scene, request(16, replicates=2))
    assert first == replay
    assert first["render_plan_sha256"] == planned["render_plan_sha256"]
    assert first["samples"] == planned["samples"]
    metrics["fresh_process_exact"] = True

    opening = request(1)
    opening["capture"]["timestamp_s"] = rat(0)
    opening["shutter"]["alignment"] = "open"
    _, opened = invocation(root, cli, "opening-at-source-start", static_scene, opening)
    assert number(opened["photograph"]["open_s"]) == 0
    assert number(opened["samples"][0]["simulation_time_s"]) == Fraction(1,4)
    shorter_motion = request(16)
    shorter_motion["shutter"].update(duration_s=rat(1, 4), alignment="open")
    d, result = invocation(root, cli, "shorter-opening-motion", moving_scene, shorter_motion)
    assert number(result["photograph"]["open_s"]) == 1
    assert number(result["photograph"]["close_s"]) == Fraction(5,4)
    metrics["shorter-opening-motion"] = compare(d, 4, opening=Fraction(1), closing=Fraction(5,4))
    check_moments(metrics["shorter-opening-motion"])
    assert metrics["shorter-opening-motion"]["extent_px"] < metrics["moving-object"]["extent_px"] - 10

    bad = (
        ("zero-duration", lambda q: q["shutter"].update(duration_s=rat(0)), "positive rational duration"),
        ("zero-denominator", lambda q: q["capture"].update(timestamp_s={"numerator": 1, "denominator": 0}),
         "exact simulation timestamp"),
        ("pre-roll", lambda q: q["capture"].update(timestamp_s=rat(0)), "shutter interval"),
        ("end", lambda q: q["capture"].update(timestamp_s=rat(2)), "shutter interval"),
        ("huge-budget", lambda q: q["sampling"].update(time_strata=128, camera_spp_per_stratum=8192),
         "aggregate shutter work budget"),
        ("unknown-camera", lambda q: q["capture"].update(camera_id="camera/missing"), "selected continuous camera"),
        ("held-mode", lambda q: q["shutter"].update(mode="held_world"), "physical mode"),
    )
    for name, mutate, error in bad:
        q = request()
        mutate(q)
        invocation(root, cli, name, static_scene, q, error=error)
    recorded = deepcopy(static_scene)
    recorded["extensions"]["ray_tracing"]["authoring"]["sequence"] = {}
    invocation(root, cli, "recorded-source", recorded, request(), error="recorded and attached sources")
    cut = deepcopy(static_scene)
    shots = cut["extensions"]["ray_tracing"]["authoring"]["camera_rig"]["shots"]
    shots[0]["frame_count"] = R
    shots.append({**shots[0], "id": "incoming", "start_frame": R, "frame_count": R+1})
    invocation(root, cli, "cut", cut, request(), error="crosses a cut")
    stepped = deepcopy(moving_scene)
    t = stepped["extensions"]["ray_tracing"]["authoring"]["scene_timeline"]["tracks"][0]
    t["keys"][0]["interpolation"] = "step"
    t["keys"].insert(1, {**t["keys"][1], "frame": R, "value": 0})
    invocation(root, cli, "stepped-motion", stepped, request(), error="stepped animation key")

    rendered = root / "moving-object"
    rerender = subprocess.run([str(cli), "--shutter-request", "request.json", "--render"],
                              cwd=rendered, capture_output=True, text=True, timeout=30)
    assert rerender.returncode != 0 and "fresh" in rerender.stderr
    assert sha(rendered/"output/still.bmp.components.npy") == first["linear_components"]["sha256"]
    metrics["refusals"] = len(bad)+4
    (root/"verification.json").write_text(json.dumps(metrics, indent=2)+"\n")
    print(json.dumps(metrics, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-root", type=Path)
    args = parser.parse_args()
    if args.output_root:
        args.output_root.mkdir()
        examples(args.output_root.resolve(), args.cli.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="optic-shutter-test-") as temporary:
            examples(Path(temporary), args.cli.resolve())
