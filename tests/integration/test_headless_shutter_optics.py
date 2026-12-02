#!/usr/bin/env python3
"""Native shutter optics against separately baked ordinary V3 stills."""
import argparse
from array import array
from copy import deepcopy
from fractions import Fraction
import json
import math
from pathlib import Path
import shutil
import subprocess
import tempfile

import test_headless_spectral_shutter as still
from test_headless_shutter_sequence import bytes_of, command, identity
import shutter_sequence as scheduler
from spectral_components import display, read, verify
from spectral_room_testbench import material, plane, v
from optical_comparison_artifacts import bmp_rgba, png_bytes

W, H = 64, 48
ASSET = "asset_sphere_64x32"
MESH = Path(f"assets/mesh_assets/{ASSET}.runtime.json")
MESH_FIXTURE = still.REPO / "tests/fixtures/mesh_asset_runtime_spheres" / MESH


def ray(scene):
    return scene["extensions"]["ray_tracing"]


def profile(scene):
    return ray(scene)["spectral_transport_v1"]["surface_path_v1"]


def copy_mesh(directory, source=MESH_FIXTURE):
    (directory / MESH.parent).mkdir(parents=True)
    shutil.copyfile(source, directory / MESH)


def fixture(objects, materials, light, motions, *, camera=None, caustics=None):
    scene = still.scene()
    scene["objects"] = objects
    author = ray(scene)["authoring"]
    rig = author["camera_rig"]["cameras"][0]
    if camera:
        origin, target = camera
        dx, dy, dz = (b-a for a, b in zip(origin, target))
        rig.update(position=origin, yaw=math.atan2(dx, -dy) % (2*math.pi),
                   pitch=math.atan2(dz, math.hypot(dx, dy)), zoom=2)
    for target, (start, end) in motions.items():
        for axis, a, b in zip("xyz", start, end):
            author["scene_timeline"]["tracks"].append(
                still.track(f"{target}-{axis}", "object/"+target,
                            "object/transform/position_"+axis, (a, b)))
    ray(scene)["spectral_transport_v1"].update(exposure=.4 if caustics is not None else 2)
    p = profile(scene)
    p.update(materials=materials, light=light, max_depth=10 if caustics is not None else 4)
    if caustics is not None:
        p["caustics"] = caustics
    return scene


def mirror_scene(move_mirror, move_subject):
    mirror = plane("mirror", (0, 0, 0), (1, 0, 0), (0, 0, 1), (0, -1, 0), 11, 7)
    marker = plane("marker", (2, -5, 0), (-1, 0, 0), (0, 0, 1), (0, 1, 0), .65, 1)
    motions = {}
    if move_mirror:
        motions["mirror"] = ((0, -4, 0), (0, 4, 0))
    if move_subject:
        motions["marker"] = ((-2, -5, 0), (6, -5, 0))
    light = {"type": "sky_cap", "axis": [0, 1, 0], "half_angle_deg": 90,
             "spectrum": {"lines": [[460, 1], [550, 1], [640, 1]]}}
    return fixture([mirror, marker], [material("mirror", .88, "mirror"), material("marker", 1)],
                   light, motions), motions


def glass_scene(move_lens=True, move_receiver=True, mapped=True):
    lens = {
        "object_id": "lens", "object_type": "mesh_asset_instance", "dimensional_mode": "full_3d",
        "space_mode_intent": "3d",
        "transform": {"position": v(0, 0, .28125), "rotation": v(0, 0, 0), "scale": v(.183, .183, .183)},
        "geometry_ref": {"kind": "mesh_asset", "id": ASSET, "variant": "runtime_default"},
        "extensions": {"line_drawing": {"runtime_mesh_path": str(MESH),
                                        "runtime_mesh_sha256": still.sha(MESH_FIXTURE)}},
        "flags": {"visible": True, "locked": False, "selectable": True},
    }
    floor = plane("floor", (0, .125, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1), 1.8, 1.8)
    wall = plane("wall", (0, .4375, .37), (1, 0, 0), (0, 0, 1), (0, -1, 0), 1.55, .74)
    stripe = plane("stripe", (0, .40625, .37), (1, 0, 0), (0, 0, 1), (0, -1, 0), .105, .74)
    light = {"type": "area", "origin_m": [-.17, -.18, .88], "axis_u": [1, 0, 0],
             "axis_v": [0, -1, 0], "width_m": .19, "height_m": .25,
             "spectrum": {"lines": [[450, 1], [550, 1], [650, 1]]}}
    motions = {}
    if move_lens:
        motions["lens"] = ((-.875, 0, .28125), (.875, 0, .28125))
    if move_receiver:
        motions["stripe"] = ((.75, .40625, .37), (-.75, .40625, .37))
    return fixture(
        [floor, wall, stripe, lens],
        [material("floor", .72), material("wall", .48),
         material("stripe", [[380, .01], [550, .02], [650, .95], [780, .95]]),
         {"object_id": "lens", "model": "smooth_glass", "absorption_per_m": .07}],
        light, motions, camera=((.52, -1.28, .51), (0, .06, .225)),
        caustics={"passes": 4 if mapped else 0, "photons_per_pass": 4096,
                  "photon_launch": "glass_guided", "camera_fresnel": "split_first", "radius_m": .033},
    ), motions


def q(strata=8, spp=48, replicates=1):
    request = still.request(strata, spp, replicates)
    request["render"] = {"width": W, "height": H}
    return request


def bake(scene, motions, t):
    result = deepcopy(scene)
    ray(result)["authoring"]["scene_timeline"]["tracks"] = []
    for obj in result["objects"]:
        if obj["object_id"] not in motions:
            continue
        a, b = motions[obj["object_id"]]
        pos = v(*(x+(y-x)*(float(t)/2) for x, y in zip(a, b)))
        obj["transform"]["position"] = pos
        if "primitive" in obj:
            obj["primitive"]["frame"]["origin"] = pos
    return result


def ordinary(root, cli, name, scene, spp, camera_seed, map_seed=None):
    directory = root / name
    directory.mkdir()
    (directory / "config").symlink_to(still.REPO / "config", target_is_directory=True)
    scene = deepcopy(scene)
    p = profile(scene)
    p.update(samples=spp, seed=camera_seed)
    if "caustics" in p:
        copy_mesh(directory)
        if map_seed is not None:
            p["caustics"]["seed"] = map_seed
    (directory / "scene.json").write_text(json.dumps(scene))
    request = {"schema_version": "ray_tracing_agent_render_request_v2", "run_id": name,
               "scene": {"runtime_scene_path": "scene.json"},
               "render": {"integrator_3d": "disney_v3_spectral", "width": W, "height": H},
               "output": {"root": "output", "overwrite": False}}
    (directory / "request.json").write_text(json.dumps(request))
    result = subprocess.run([str(cli), "--request", "request.json", "--render", "--summary", "summary.json",
                             "--summary-file-only"], cwd=directory, capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, (name, result.stderr, (directory/"summary.json").read_text()[-4000:])
    report = json.loads((directory/"summary.json").read_text())["spectral_transport"]
    image = directory / "output/frames/frame_0000.bmp"
    verify(report, image)
    return read(Path(str(image)+".components.npy"))[2], report, image


def verify_film(directory, receipt, expected, *, volume=False):
    image = directory / "output/still.bmp"
    w, h, actual = read(Path(str(image)+".components.npy"))
    assert (w, h) == (W, H)
    _, _, rgba = bmp_rgba(image)
    for i in range(w*h):
        k = i*33
        for c in range(3):
            a = k+c
            expected[a] = ((expected[a+3]+expected[a+6])+expected[a+9])+(expected[a+12]+expected[a+15])
            if volume:
                assert math.isclose(actual[a+9],sum(actual[a+j] for j in (18,21,24,27,30)),
                                    rel_tol=2e-12,abs_tol=1e-12)
            else:
                assert not any(actual[a+j] for j in (9, 18, 21, 24, 27, 30))
        assert rgba[i*4:i*4+4] == display(actual[k:k+3], receipt["display_exposure"], receipt["soft_display"])
    assert all(math.isfinite(x) for x in actual)
    assert actual.tobytes() == expected.tobytes(), max(abs(a-b) for a,b in zip(actual, expected))
    (directory / "output/still.png").write_bytes(png_bytes(w, h, rgba))
    return actual


def moment(data, component):
    offset = component*3 + 1
    ys = data[offset::33]
    energy = sum(ys)
    if energy <= 0:
        return 0., 0., 0.
    center = sum((i % W + .5)*val for i, val in enumerate(ys))/energy
    width = math.sqrt(sum((i % W + .5-center)**2*val for i, val in enumerate(ys))/energy)
    return energy, center, width


def exact_reference(root, cli, name, scene, motions, request, *, glass=False):
    directory, receipt = still.invocation(root, cli, name, scene, request,
                                         setup=copy_mesh if glass else None)
    count = receipt["time_strata"] * receipt["replicates"]
    volume = "medium" in profile(scene)
    expected = array("d", [0.] * (W*H*33))
    slices = []
    for b in range(receipt["replicates"]):
        for j, sample in enumerate(receipt["samples"]):
            t = still.number(sample["simulation_time_s"])
            assert t == Fraction(3, 4)+Fraction(2*j+1, 4*receipt["time_strata"])
            map_plan = sample["photon_maps"][b] if "photon_maps" in sample else {}
            data, report, image = ordinary(root, cli, f"{name}-b{b}-t{j}", bake(scene, motions, t),
                                           receipt["camera_spp_per_stratum"], sample["camera_seeds"][b],
                                           map_plan.get("seed"))
            for i, value in enumerate(data):
                expected[i] += value/count
            if glass:
                optical = receipt["smooth_glass_readouts"][len(slices)]
                assert (optical["replicate"], optical["stratum"]) == (b, j)
                assert {k: v for k, v in optical.items() if k not in ("replicate", "stratum")} == report["smooth_glass"]
                assert optical["camera_reflections"] > 0 and optical["camera_transmissions"] > 0
                if map_plan:
                    assert optical["map_key"] == map_plan["map_key"]
                    assert optical["seed"] == map_plan["seed"]
                    assert optical["deposits"] > 0
                    for band in optical["bands"]:
                        terms = ("all_receiver_w", "escaped_w", "glass_absorbed_w", "depth_limited_w", "optical_loss_w")
                        if volume:
                            terms += ("medium_absorbed_w","medium_scattered_w")
                        assert math.isclose(band["launched_w"], sum(band[key] for key in terms),
                                            rel_tol=1e-9, abs_tol=1e-11)
                else:
                    assert optical["launched"] == 0
            slices.append((t, data, report, image))
    actual = verify_film(directory, receipt, expected, volume=volume)
    if count == 1:
        assert (directory / "output/still.bmp").read_bytes() == slices[0][3].read_bytes()
    return directory, receipt, actual, slices


def mirrors(root, cli):
    out = {}
    for name, moving_mirror, moving_marker in (("mirror-moving", True, False),
                                               ("mirror-subject", False, True)):
        scene, motions = mirror_scene(moving_mirror, moving_marker)
        _, _, actual, slices = exact_reference(root, cli, name, scene, motions, q(spp=80))
        errors = []
        centers = []
        for t, data, _, _ in slices:
            world = {obj["object_id"]: obj["transform"]["position"] for obj in bake(scene, motions, t)["objects"]}
            marker, mirror = world["marker"], world["mirror"]
            focal = H/(2*math.tan(math.radians(still.FOV/2)))
            virtual_depth = 2*mirror["y"]-marker["y"]+4
            projected = W/2 - focal*marker["x"]/virtual_depth
            energy, centroid, _ = moment(data, 0)
            assert energy > 0 and moment(data, 2)[0] > 0
            errors.append(abs(centroid-projected))
            centers.append(centroid)
        assert max(errors) < .65 and max(centers)-min(centers) > 3, (name, errors, centers)
        out[name] = {"max_centroid_error_px": max(errors), "centroid_sweep_px": max(centers)-min(centers),
                     "integrated_y_centroid_width": moment(actual, 0)}
    scene, motions = mirror_scene(False, False)
    exact_reference(root, cli, "mirror-static", scene, motions, q(1, 80))
    blocker = plane("blocker", (1.875, -4.5, 0), (-1, 0, 0), (0, 0, 1), (0, 1, 0), 1.2, 1.45)
    motion = {"blocker": ((-1.625, -4.5, 0), (6.375, -4.5, 0))}
    occluded = fixture(scene["objects"] + [blocker],
                       profile(scene)["materials"] + [material("blocker", 0)],
                       profile(scene)["light"], motion)
    _, _, _, slices = exact_reference(root, cli, "mirror-occlusion", occluded, motion, q(2, 48))
    energy = [moment(s[1], 0)[0] for s in slices]
    assert energy[1] > 0 and energy[0] < .01*energy[1], energy
    out["moving_blocker_first_to_second_y"] = energy[0]/energy[1]
    return out


def optics(root, cli):
    scene, motions = glass_scene()
    _, receipt, data, slices = exact_reference(root, cli, "glass-caustics", scene, motions,
                                              q(8, 48), glass=True)
    assert receipt["photon_map_builds"] == 8 and receipt["photon_launches"] == 8*16384
    readouts = receipt["smooth_glass_readouts"]
    assert len({s["map_key"] for s in readouts}) == 8
    assert len({s["seed"] for s in readouts}) == 8
    _, replicated, _, _ = exact_reference(root, cli, "glass-replicates", scene, motions,
                                           q(2, 16, 2), glass=True)
    assert replicated["photon_map_builds"] == 4
    assert len({r["seed"] for r in replicated["smooth_glass_readouts"]}) == 4
    deposits = [next(b for b in s["bands"] if b["vacuum_nm"] == 550) for s in readouts]
    centroid_x = [b["deposit_centroid_m"][0] for b in deposits]
    assert centroid_x[-1]-centroid_x[0] > .25, centroid_x
    caustics = moment(data, 4)
    bounce = moment(data, 5)
    assert caustics[0] > 0 and bounce[0] > 0
    spot = [moment(s[1], 4) for s in slices]
    assert max(s[1] for s in spot)-min(s[1] for s in spot) > 5, spot
    # Hold seed/policy fixed and independently perturb each launch dependency.
    t, _, first, _ = slices[0]
    base_map = first["smooth_glass"]
    baked = bake(scene, motions, t)
    for dependency in ("lens", "receiver", "emitter"):
        changed = deepcopy(baked)
        if dependency == "emitter":
            profile(changed)["light"]["origin_m"][0] += .125
        else:
            obj = next(o for o in changed["objects"] if o["object_id"] ==
                       ("lens" if dependency == "lens" else "floor"))
            obj["transform"]["position"]["y"] += .125
            if "primitive" in obj:
                obj["primitive"]["frame"]["origin"]["y"] += .125
        _, report, _ = ordinary(root, cli, f"changed-{dependency}", changed, 48,
                                receipt["samples"][0]["camera_seeds"][0], base_map["seed"])
        assert report["smooth_glass"]["map_key"] != base_map["map_key"]
        if dependency != "receiver":
            assert report["smooth_glass"]["bands"] != base_map["bands"]

    fixed, target = glass_scene(move_lens=False, mapped=False)
    _, camera, refracted, _ = exact_reference(root, cli, "fixed-glass-moving-target", fixed, target,
                                              q(4, 48), glass=True)
    assert camera["photon_map_builds"] == 0 and moment(refracted, 4)[0] == moment(refracted, 5)[0] == 0
    static, stationary = glass_scene(False, False, mapped=False)
    _, static_receipt, _, static_refs = exact_reference(root, cli, "glass-static", static, stationary,
                                                       q(1, 96), glass=True)
    matched = deepcopy(static)
    profile(matched)["materials"][-1].update(glass="constant", ior=1.0001, absorption_per_m=0)
    near, report, _ = ordinary(root, cli, "ior-matched-control", matched, 96,
                               static_receipt["samples"][0]["camera_seeds"][0])
    actual = static_refs[0][1]
    normal = static_refs[0][2]["smooth_glass"]
    assert report["smooth_glass"]["camera_reflections"] < normal["camera_reflections"]
    difference = sum(abs(a-b) for a,b in zip(actual[1::33], near[1::33]))/sum(actual[1::33])
    assert difference > .025, difference
    return {"deposit_centroid_x_m": centroid_x, "deposited_w_550nm": [b["deposited_w"] for b in deposits],
            "replicated_maps_distinct": 4,
            "surface_caustic_y_centroid_width": caustics, "surface_bounce_y_centroid_width": bounce,
            "slice_caustic_y_centroid_width": spot, "ior_matched_luminance_relative_l1": difference}


def continuation(root, cli):
    scene, _ = glass_scene()
    copy_mesh(root)
    (root / "sequence-source.json").write_text(json.dumps(scene))
    template = q(2, 12)
    template.pop("output")
    template["scene"]["runtime_scene_path"] = "sequence-source.json"
    template["capture"].pop("timestamp_s")
    schedule = {"schema": scheduler.SCHEMA, "first_frame": 22, "frame_count": 3,
                "rate": still.rat(24), "still_template": template}
    spec = root / "schedule.json"
    spec.write_text(json.dumps(schedule))
    sparse, ordered = root / "sparse-glass", root / "ordered-glass"
    for directory in (sparse, ordered):
        assert command("seal", "--root", directory, "--schedule", spec, "--cli", cli)["planned"] == 3
    assert command("render", "--root", sparse, "--cli", cli, "--frames", 24)["rendered"] == [24]
    frame = sparse / "frames" / scheduler.frame_name(24)
    before = identity(frame)
    assert command("render", "--root", sparse, "--cli", cli, "--frames", 23, 24, 22) == {
        "completed": [22, 23, 24], "rendered": [23, 22], "reused": [24],
        "seal_sha256": json.loads((sparse/"sequence.json").read_text())["seal_sha256"]}
    assert identity(frame) == before
    command("render", "--root", ordered, "--cli", cli)
    assert bytes_of(sparse/"frames") == bytes_of(ordered/"frames")
    mesh = sparse / MESH
    original = mesh.read_bytes()
    mesh.write_bytes(original+b"\n")
    command("verify", "--root", sparse, error="sealed smooth-glass asset changed")
    mesh.write_bytes(original)
    assert command("verify", "--root", sparse)["completed"] == [22, 23, 24]
    still.invocation(root, cli, "missing-glass", scene, q(), preflight=True,
                     error="digest-matched scene-relative")
    too_many = q(128, 1, 4)
    profile(scene)["caustics"]["passes"] = 8
    still.invocation(root, cli, "photon-budget", scene, too_many, preflight=True,
                     setup=copy_mesh, error="aggregate shutter photon budget")
    return {"same_bytes_as_ascending_order": True, "original_frame_untouched": True,
            "digest_and_budget_refusals": True}


def run(root, cli):
    metrics = {"mirrors": mirrors(root, cli), "optics": optics(root, cli),
               "sequence": continuation(root, cli)}
    (root/"verification.json").write_text(json.dumps(metrics, indent=2)+"\n")
    print(json.dumps(metrics, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--output-root", type=Path)
    args = parser.parse_args()
    if args.output_root:
        args.output_root.mkdir()
        run(args.output_root.resolve(), args.cli.resolve())
    else:
        with tempfile.TemporaryDirectory(prefix="optic-shutter-optics-") as temporary:
            run(Path(temporary), args.cli.resolve())
