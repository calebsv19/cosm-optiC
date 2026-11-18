"""Native exact and contact-bounded shutter verification over a retained rigid result."""
import argparse
from array import array
from copy import deepcopy
from fractions import Fraction
import json
import math
from pathlib import Path
import shutil
import struct

import test_headless_spectral_shutter as still
from test_headless_shutter_sequence import bytes_of, command, identity
from test_headless_shutter_optics import verify_film
from spectral_components import read
from spectral_room_testbench import material, v
import shutter_sequence as scheduler


def ray(doc):
    return doc["extensions"]["ray_tracing"]


def load_fixture(base, root):
    doc = json.loads((base / "scene_runtime.json").read_text())
    doc["extensions"].pop("scene_iteration", None)
    doc["lights"] = []
    bundle = Path(ray(doc)["rigid_result"]["bundle_path"])
    shutil.copytree(base / bundle, root / bundle)
    for obj in doc["objects"]:
        path = Path(obj["extensions"]["line_drawing"]["runtime_mesh_path"])
        target = root / path
        if not target.exists():
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(base / path, target)
        obj["extensions"] = {"line_drawing": {"runtime_mesh_path": str(path),
                                              "runtime_mesh_sha256": still.sha(target)}}
    template = ray(still.scene())
    ray(doc)["authoring"] = author = template["authoring"]
    extent = {"start_frame": 0, "frame_count": 581}
    rate = still.rat(240)
    author["scene_timeline"].update(rate=rate, range=extent)
    rig = author["camera_rig"]
    rig.update(rate=rate, range=extent)
    rig["cameras"][0].update(position=[1.8, -4, 5.2], yaw=math.atan2(1.8, -4),
                            pitch=math.atan2(-3.2, math.hypot(1.8, 4)), fov_y=42)
    rig["cameras"][0]["clock"]["duration_frames"] = extent["frame_count"]
    rig["shots"][0]["frame_count"] = extent["frame_count"]
    ray(doc)["spectral_transport_v1"] = template["spectral_transport_v1"]
    profile(doc).update(materials=[material(o["object_id"], .2+.1*i)
                                   for i,o in enumerate(doc["objects"])
                                   if o.get("flags", {}).get("visible", True)], max_depth=3)
    pack = (root / bundle / "poses.pack").read_bytes()
    assert pack[:12] == b"KAPC\x01\x00\x00\x00RPOS"
    size, = struct.unpack_from("<Q", pack, 16)
    result = json.loads(pack[24:24+size])
    return doc, result


def profile(doc):
    return ray(doc)["spectral_transport_v1"]["surface_path_v1"]


def assets(doc, root, target, bundle=False):
    if bundle:
        path = Path(ray(doc)["rigid_result"]["bundle_path"])
        shutil.copytree(root / path, target / path)
    for obj in doc["objects"]:
        path = Path(obj["extensions"]["line_drawing"]["runtime_mesh_path"])
        if not (target / path).is_file():
            (target / path).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(root / path, target / path)


def request(tick=67, duration=6, strata=3):
    req = still.request(strata, 24)
    req["render"] = {"width": 64, "height": 48}
    req["capture"]["timestamp_s"] = still.rat(tick, 240)
    req["shutter"]["duration_s"] = still.rat(duration, 240)
    return req


def affine(pose, binding):
    w, x, y, z = pose["orientation_wxyz"]
    r = [[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
         [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
         [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]]
    p = binding["principal_to_source"]
    m = [[sum(r[i][j]*p[k*3+j] for j in range(3)) for k in range(3)] for i in range(3)]
    origin = [pose["position_m"][i]-sum(m[i][k]*binding["source_center_m"][k] for k in range(3))
              for i in range(3)]
    angles = [math.atan2(m[2][1], m[2][2]), math.atan2(-m[2][0], math.hypot(m[0][0], m[1][0])),
              math.atan2(m[1][0], m[0][0])]
    return origin, angles


def baked(doc, frame, seed, camera=None):
    result = deepcopy(doc)
    bindings = {b["object_id"]: b for b in result["extensions"].pop("rigid_scene")["bindings"]}
    ray(result).pop("rigid_result")
    rig = ray(result)["authoring"]["camera_rig"]
    if camera:
        rig["cameras"][0]["position"] = camera
        ray(result)["authoring"]["scene_timeline"]["tracks"] = []
    profile(result).update(samples=24, seed=seed)
    poses = {b["object_id"]: b for b in frame["bodies"]}
    for obj in result["objects"]:
        name = obj["object_id"]
        if name in poses:
            origin, angles = affine(poses[name], bindings[name])
            obj["transform"] = {"position": v(*origin), "rotation": v(*map(math.degrees, angles)),
                                "scale": v(1, 1, 1), "pivot_policy": "authored_origin"}
    return result


def check_pose(sample, history, tick, doc):
    result = sample["prepared"]["recorded_bodies"]
    expected = {b["body_id"]: b for b in history["frames"][tick]["bodies"]}
    bindings = {b["object_id"]: b for b in doc["extensions"]["rigid_scene"]["bindings"]}
    prim = {p["object_id"]:p for p in sample["prepared"]["primitives"]}
    assert len(result) == len(expected)
    for body in result:
        old = expected[body["body_id"]]
        assert (body["source_tick"], body["center_of_mass_m"], body["orientation_wxyz"]) == (
            tick, old["position_m"], old["orientation_wxyz"])
        visible = prim.get(body["object_id"])
        if visible:
            origin, _ = affine(old, bindings[body["object_id"]])
            assert max(abs(a-b) for a,b in zip(origin, visible["origin_m"])) < 2e-12


def compare_stills(root, cli, tag, scene, receipt, frames, camera_positions, limit=2e-12):
    q = {"schema_version": "ray_tracing_agent_render_request_v2",
         "scene": {"runtime_scene_path": "scene.json"},
         "render": {"integrator_3d": "disney_v3_spectral", "width": 64, "height": 48},
         "output": {"root": "output", "overwrite": False}}
    mean = array("d", [0.] * (64*48*33))
    weight = 1/len(frames)
    for i, (frame, shot, camera) in enumerate(zip(frames, receipt["samples"], camera_positions)):
        source = baked(scene, frame, shot["camera_seeds"][0], camera)
        d, _ = still.invocation(root, cli, f"{tag}-ref-{i}", source, q, legacy=True,
                                setup=lambda dest: assets(scene, root, dest))
        _, _, data = read(d/"output/frames/frame_0000.bmp.components.npy")
        for j,x in enumerate(data):
            mean[j] += x*weight
    _, _, actual = read(root/tag/"output/still.bmp.components.npy")
    for pixel in range(64*48):
        for component in range(3):
            i=pixel*33+component
            mean[i]=((mean[i+3]+mean[i+6])+mean[i+9])+(mean[i+12]+mean[i+15])
    residual = max(abs(a-b) for a,b in zip(actual,mean))
    assert residual < limit, residual
    verify_film(root/tag, receipt, actual)
    return residual


def reconstruct(history, time):
    low = time.numerator//time.denominator
    high = low+(time.denominator!=1)
    a, b = history["frames"][low], history["frames"][high]
    weight = float(time-low)
    state = deepcopy(a)
    for result, start, end in zip(state["bodies"], a["bodies"], b["bodies"]):
        result["position_m"] = [(1-weight)*u+weight*v
                                 for u,v in zip(start["position_m"],end["position_m"])]
        q0, q1 = start["orientation_wxyz"], end["orientation_wxyz"]
        dot = sum(u*v for u,v in zip(q0,q1))
        if dot < 0:
            q1 = [-v for v in q1]
        angle = math.acos(min(abs(dot),1))
        # The analytic oracle uses the exact spherical formula even for
        # small nonzero angles. Production uses normalized linear there.
        coefficients = ((1-weight,weight) if angle<1e-12 else
                        (math.sin((1-weight)*angle)/math.sin(angle),math.sin(weight*angle)/math.sin(angle)))
        q = [coefficients[0]*u+coefficients[1]*v for u,v in zip(q0,q1)]
        result["orientation_wxyz"] = [v/math.sqrt(sum(x*x for x in q)) for v in q]
    return state


def subtick(root, cli, doc, history):
    q = request(duration=2)
    q["capture"]["rigid_reconstruction"] = "linear_slerp"
    setup = lambda dest: assets(doc, root, dest, bundle=True)
    _, receipt = still.invocation(root, cli, "subtick", doc, q, setup=setup)
    times = [Fraction(199,3), Fraction(67), Fraction(203,3)]
    refs = [reconstruct(history,t) for t in times]
    for when, ref, sample in zip(times, refs, receipt["samples"]):
        for expected, actual in zip(ref["bodies"],sample["prepared"]["recorded_bodies"]):
            assert actual["body_id"] == expected["body_id"]
            tick = actual["source_tick"] + still.number(actual.get("source_tick_fraction",still.rat(0)))
            assert tick == when
            assert max(abs(a-b) for a,b in zip(actual["center_of_mass_m"],expected["position_m"])) < 4e-14
            assert max(abs(a-b) for a,b in zip(actual["orientation_wxyz"],expected["orientation_wxyz"])) < 1e-8
    film_residual=compare_stills(root,cli,"subtick",doc,receipt,refs,[None]*3,limit=1e-8)
    # Compare a coarse bracket reconstruction with an independently recorded
    # intermediate tick in the same free-flight interval.
    q0 = reconstruct(history,Fraction(67))
    coarse = deepcopy(history)
    coarse["frames"][67] = history["frames"][68]
    predicted = reconstruct(coarse,Fraction(133,2))
    residual = max(abs(a-b) for expected,actual in zip(q0["bodies"],predicted["bodies"])
                   for a,b in zip(expected["position_m"],actual["position_m"]))
    assert residual < 1.5e-4, residual
    first_contact = next(row["tick"] for row in history["frames"] if row["contacts"])
    q["capture"]["timestamp_s"] = still.rat(first_contact,240)
    still.invocation(root, cli, "contact-crossing", doc, q, setup=setup,
                     error="contact-free aperture", preflight=True)
    after = request(first_contact)
    _, exact = still.invocation(root, cli, "contact-exact", doc, after, setup=setup, preflight=True)
    assert exact["photograph"]["rigid_reconstruction"] == "exact_tick"
    assert exact["samples"][1]["prepared"]["recorded_bodies"][0]["source_tick"]==first_contact
    return {"ticks": [str(t) for t in times], "coarse_com_error_against_saved_tick_m": residual,
            "first_contact_tick": first_contact, "contact_bracket_refused": True,
            "independent_baked_xyz_max_residual": film_residual}

def sequence(root, cli, doc):
    q = request(67)
    q.pop("output")
    q["capture"].pop("timestamp_s")
    spec = {"schema": scheduler.SCHEMA, "first_frame": 66, "frame_count": 3,
            "rate": still.rat(240), "still_template": q}
    (root / "scene.json").write_text(json.dumps(doc))
    schedule = root / "schedule.json"
    schedule.write_text(json.dumps(spec))
    sparse, ordered = root/"sparse", root/"ordered"
    for dest in (sparse, ordered):
        assert command("seal", "--root", dest, "--schedule", schedule, "--cli", cli)["planned"] == 3
    command("render", "--root", sparse, "--cli", cli, "--frames", 68)
    frame = sparse/"frames"/scheduler.frame_name(68)
    original = identity(frame)
    filled = command("render", "--root", sparse, "--cli", cli, "--frames", 67, 68, 66)
    assert filled["rendered"] == [67, 66] and filled["reused"] == [68]
    assert identity(frame) == original
    command("render", "--root", ordered, "--cli", cli)
    assert bytes_of(sparse/"frames") == bytes_of(ordered/"frames")
    pack = sparse/ray(doc)["rigid_result"]["bundle_path"]/"poses.pack"
    content = pack.read_bytes()
    pack.write_bytes(content+b"x")
    command("verify", "--root", sparse, error="artifact digest/size mismatch")
    pack.write_bytes(content)
    assert command("verify", "--root", sparse)["missing"] == []


def run(root, cli, fixture, *, exact_only):
    document, history = load_fixture(fixture, root)
    setup = lambda dest: assets(document, root, dest, bundle=True)
    _, exposure = still.invocation(root, cli, "exact", document, request(), setup=setup)
    ticks = [65, 67, 69]
    for tick, sample in zip(ticks, exposure["samples"]):
        check_pose(sample, history, tick, document)
    exact_residual = compare_stills(root, cli, "exact", document, exposure, [history["frames"][t] for t in ticks],
                   [None]*len(ticks))

    held_doc = deepcopy(document)
    track = still.track("orbit-phase", "camera/main", "camera/position",
                       ([1.8, -4, 5.2], [3.8, -4, 5.2]), vector=True)
    track["keys"][1]["frame"] = 100
    ray(held_doc)["authoring"]["scene_timeline"]["tracks"] = [track]
    q = request()
    q["capture"].update(domain="presentation", held_simulation_time_s=still.rat(67, 240))
    q["shutter"]["mode"] = "held_world"
    q["shutter"]["duration_s"] = still.rat(2, 240)
    _, held = still.invocation(root, cli, "held", held_doc, q, setup=setup)
    positions = [s["prepared"]["origin_m"] for s in held["samples"]]
    assert positions[0][0] < positions[1][0] < positions[2][0]
    for sample in held["samples"]:
        check_pose(sample, history, 67, document)
    held_residual = compare_stills(root, cli, "held", held_doc, held, [history["frames"][67]]*3, positions)
    still.invocation(root, cli, "fraction-refusal", document, request(duration=2), setup=setup,
                     error="shutter evaluated camera or scene sample refused")
    sequence(root, cli, document)
    metrics = {"exact_ticks": ticks, "exact_baked_xyz_max_residual": exact_residual, "held_baked_xyz_max_residual": held_residual,
               "held_tick": 67, "held_camera_travel_m": positions[-1][0]-positions[0][0],
               "sparse_and_ascending_exact": True, "tampered_bundle_refused": True}
    if not exact_only:
        metrics["subtick"] = subtick(root, cli, document, history)
    (root/"verification.json").write_text(json.dumps(metrics, indent=2)+"\n")
    print(json.dumps(metrics, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--fixture", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--exact-only", action="store_true")
    args = parser.parse_args()
    args.out.mkdir()
    run(args.out.resolve(), args.cli.resolve(), args.fixture.resolve(), exact_only=args.exact_only)
