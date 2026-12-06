"""Convert a saved single-patch ParticleSim floor motion to a native V3 observation."""

import argparse
from array import array
from fractions import Fraction
import gzip
import json
import math
import os
from pathlib import Path
import shutil
import sys
import tempfile

from particle_recording import HEADER, author_scene, digest, ratio, read_file, require

MATERIAL = "synthetic_absorbing_sphere_v1"
TICKS = 1000000
REFERENCE = 1e10
SPACING = 0.001
REVIEW_MS = (32, 41, 90, 101, 130)


def encode(obj):
    return json.dumps(obj, separators=(",", ":"), allow_nan=False).encode()


def native_poses(case, binary, motion):
    from run_population import Native

    impact = motion["recording"]
    require(digest(case.read_bytes()) == impact["source_sha256"], "different ball scenario source")
    experiment = json.loads(case.read_bytes())
    rate = int(impact["ticks_per_second"])
    require(
        impact["coordinate_system"] == "right_handed_z_up_meters"
        and impact["outward_normal"] == [0, 0, 1]
        and impact["plane_offset_m"] == 0
        and len(experiment["particles"]) == 1
        and int(impact["step_ticks"]) == 1,
        "unsupported floor frame",
    )
    body = experiment["particles"][0]
    poses = []
    with open(os.devnull, "w") as log:
        native = Native(binary, log)
        try:
            native.send("replace", {"experiment": experiment}, True)
            require(
                native.send("inspect")["scenario_id"] == impact["scenario_id"],
                "different native scenario",
            )
            end = math.ceil(motion["samples"][-1]["time_s"] * rate)
            for tick in range(end + 1):
                if tick:
                    native.send("step", {"steps": "1"}, True)
                row = native.send("particle_read", {"id": body["id"]})["particle"]
                poses.append(list(map(float, row["position"])))
        finally:
            native.close()
    for event in impact["events"]:
        tick = event["end_tick"]
        if tick >= len(poses):
            continue
        offset = event["offset_s"][1]
        remaining = 1 / rate - offset
        gravity = impact["gravity_m_s2"]
        predicted = [
            c + n * float(body["radius"]) + v * remaining + g * remaining**2 / 2
            for c, n, v, g in zip(
                event["point_m"], impact["outward_normal"], event["outgoing_m_s"], gravity
            )
        ]
        # A resting contact may be reached again within the native tick.
        predicted[2] = max(float(body["radius"]), predicted[2])
        require(
            max(abs(a - b) for a, b in zip(predicted, poses[tick])) < 1e-7,
            "native pose differs from recorded contact",
        )
    return poses, rate, float(body["radius"])


def deposit(parcels, births, origin, dims, diameter):
    nx, ny, nz = dims
    density = array("f", [0]) * math.prod(dims)
    probes = []
    for key, x, y, z, vx, vy, vz in parcels:
        born = births[key]
        weight = born["represented_grains"]
        p = [x, y, z]
        coords = [(v - o) / SPACING for v, o in zip(p, origin)]
        ix, iy, iz = map(math.floor, coords)
        require(
            0 <= ix < nx - 1 and 0 <= iy < ny - 1 and 0 <= iz < nz - 1, "parcel outside reconstruction"
        )
        fx, fy, fz = [v - math.floor(v) for v in coords]
        for dz, wz in enumerate((1 - fz, fz)):
            for dy, wy in enumerate((1 - fy, fy)):
                for dx, wx in enumerate((1 - fx, fx)):
                    k = ((iz + dz) * ny + iy + dy) * nx + ix + dx
                    density[k] += weight * wx * wy * wz / (SPACING**3 * REFERENCE)
        probes.append(
            dict(
                id=key,
                position_m=p,
                velocity_m_s=[vx, vy, vz],
                radius_m=diameter / 2,
                mass_kg=born["mass_kg"] / weight,
                optical_multiplicity=weight,
                optical_material=MATERIAL,
            )
        )
    count = math.fsum(births[row[0]]["represented_grains"] for row in parcels)
    require(
        math.isclose(math.fsum(density) * SPACING**3 * REFERENCE, count, rel_tol=2e-6),
        "field lost grains",
    )
    if sys.byteorder != "little":
        density.byteswap()
    return density.tobytes(), probes, count


def plane(object_id, origin, width, height, basis):
    def vector(x, y, z):
        return dict(x=x, y=y, z=z)

    upright = basis == "xz"
    frame = dict(
        origin=origin,
        axis_u=vector(1, 0, 0),
        axis_v=vector(0, 0, 1) if upright else vector(0, 1, 0),
        normal=vector(0, -1, 0) if upright else vector(0, 0, 1),
    )
    return dict(
        object_id=object_id,
        object_type="plane_primitive",
        space_mode_intent="2d",
        dimensional_mode="plane_locked",
        locked_plane=basis,
        transform=dict(position=origin, rotation=vector(0, 0, 0), scale=vector(1, 1, 1)),
        primitive=dict(kind="plane_primitive", width=width, height=height, frame=frame),
        flags=dict(visible=True, locked=False, selectable=True),
    )


def build(args, project):
    sys.path.insert(0, str(args.particle_tools.resolve()))
    sys.path.insert(0, str(args.particle_tools.resolve() / "cloud_optics"))
    from mie_table import mie_medium

    raw = read_file(args.motion, 64 * 1024**2, args.sha256)
    from io import BytesIO

    with gzip.GzipFile(fileobj=BytesIO(raw)) as stream:
        payload = stream.read(128 * 1024**2 + 1)
    require(len(payload) <= 128 * 1024**2, "motion size limit")
    motion = json.loads(payload)
    require(
        motion["schema"] == "particle_sim_floor_motion_v1" and len(motion["coating"]["patches"]) == 1,
        "expected one recorded coating",
    )
    patch = motion["coating"]["patches"][0]
    require(
        patch["material"] == "synthetic-powder" and patch["solid_density_kg_m3"] == 2500,
        "unknown optical material",
    )
    poses, rate, radius = native_poses(args.scenario, args.particle_binary, motion)
    assets = project / "source"
    assets.mkdir()
    (assets / "motion.json.gz").write_bytes(raw)
    pose_data = encode(
        dict(
            scenario_id=motion["recording"]["scenario_id"],
            rate_hz=rate,
            center_m=poses,
            radius_m=radius,
        )
    )
    (assets / "poses.json").write_bytes(pose_data)
    axes = motion["surface_axes"][patch["id"]]
    u, v = axes["u_edges_m"], axes["v_edges_m"]
    n = len(u) - 1
    require(1 <= n <= 32 and len(v) == n + 1 and axes["first_cell"] == 0, "unsupported patch layout")
    dx, dy = (u[-1] - u[0]) / n, (v[-1] - v[0]) / n
    require(
        all(
            math.isclose(b - a, d, rel_tol=1e-9)
            for edges, d in [(u, dx), (v, dy)]
            for a, b in zip(edges, edges[1:])
        ),
        "nonuniform patch",
    )
    initial = dx * dy * patch["loading_kg_m2"]
    cells = [initial] * (n * n)
    updates = []
    for e in motion["events"]:
        updates.extend((e["time_s"], i, delta) for i, delta in e["surface_delta_kg"])
    updates.extend(
        (e["time_s"], e["cell"], e["mass_kg"])
        for e in motion["terminals"]
        if e["status"] == "reattached"
    )
    updates.sort()
    births = {b["id"]: b for b in motion["births"]}
    require(
        len(births) == len(motion["births"])
        and all(
            math.isfinite(b["represented_grains"])
            and b["represented_grains"] > 0
            and math.isfinite(b["mass_kg"])
            and b["mass_kg"] > 0
            for b in births.values()
        ),
        "invalid parcel identities or weights",
    )
    air = [parcel[1:4] for sample in motion["samples"] for parcel in sample["airborne"]]
    origin = [
        math.floor(min([lo] + [p[a] for p in air]) / SPACING) * SPACING - SPACING
        for a, lo in enumerate((u[0], v[0], 0))
    ]
    hi = [max([h] + [p[a] for p in air]) for a, h in enumerate((u[-1], v[-1], SPACING))]
    dims = [math.ceil((h - lo) / SPACING) + 3 for h, lo in zip(hi, origin)]
    require(max(dims) <= 129, "recording exceeds metric field budget")
    bounds = [origin, [lo + (size - 1) * SPACING for lo, size in zip(origin, dims)]]
    medium, _, phase = mie_medium(
        dict(
            particles=[
                dict(
                    optical_multiplicity=REFERENCE,
                    radius_m=patch["diameter_m"] / 2,
                    optical_material=MATERIAL,
                )
            ],
            volume_m3=1,
            bounds_min_m=bounds[0],
            bounds_max_m=bounds[1],
        )
    )
    for k in ("bounds_min_m", "bounds_max_m"):
        del medium[k]
    medium.update(
        kind="vf3d_density", cell_m=SPACING, direct_single_scatter=True, reconstruction="adaptive"
    )
    (assets / "phase.txt").write_bytes(phase)
    medium["mie_phase_path"] = "source/phase.txt"
    medium["source_path"] = ""
    medium["frame_index"] = 0
    rec = dict(
        schema="optic_particle_recording_v1",
        replay_path="source/replay.json",
        phase_path="source/phase.txt",
        phase_sha256=digest(phase),
        selected_frame=0,
        material=MATERIAL,
        step_seconds=ratio(Fraction(1, TICKS)),
        bounds_m=bounds,
        probe_count=0,
        represented_count=0.0,
        frames=[],
        floor_motion_v1=dict(
            motion_path="source/motion.json.gz",
            motion_sha256=digest(raw),
            pose_path="source/poses.json",
            pose_sha256=digest(pose_data),
        ),
    )
    replay = dict(
        schema="optic_floor_replay_index_v1",
        motion_sha256=digest(raw),
        pose_sha256=digest(pose_data),
        phase_sha256=digest(phase),
        scenario_id=motion["recording"]["scenario_id"],
        frames=[],
    )
    samples = {}
    for s in motion["samples"]:
        t = s["time_s"]
        ms = round(t * 1000)
        if s["phase"] == "sample":
            if ms % 4 and ms not in REVIEW_MS and s is not motion["samples"][-1]:
                continue
            step = round(t * TICKS)
            require(abs(t - step / TICKS) < 1e-12, "unsupported sample clock")
            center = poses[round(t * rate)]
            require(abs(t * rate - round(t * rate)) < 1e-9, "sample outside native pose clock")
        else:
            step = math.ceil(t * TICKS) - (s["phase"] == "pre_release")
            contact = next(
                e
                for e in motion["recording"]["events"]
                if abs(t - (e["end_tick"] - 1) / rate - e["offset_s"][1]) < 1e-9
            )
            center = list(contact["point_m"])
            center[2] += radius
        samples[step] = (s, center)
    require(2 <= len(samples) <= 128, "timeline sample limit")
    j = 0
    for step, (s, center) in sorted(samples.items()):
        t = s["time_s"]
        while j < len(updates) and (
            updates[j][0] < t or (updates[j][0] == t and s["phase"] != "pre_release")
        ):
            _, idx, delta = updates[j]
            cells[idx] += delta
            j += 1
        require(
            math.isclose(sum(cells), s["mass"]["attached_kg"], abs_tol=1e-17), "surface ledger differs"
        )
        require(
            len({row[0] for row in s["airborne"]}) == len(s["airborne"])
            and math.isclose(
                math.fsum(births[row[0]]["mass_kg"] for row in s["airborne"]),
                s["mass"]["airborne_kg"],
                abs_tol=1e-17,
            ),
            "airborne ledger differs",
        )
        data, probes, count = deposit(s["airborne"], births, origin, dims, patch["diameter_m"])
        blob = (
            HEADER.pack(
                0x56463344,
                1,
                *dims,
                step / TICKS,
                step,
                1 / TICKS,
                *origin,
                SPACING,
                0,
                0,
                1,
                0,
                0,
                0,
                0,
            )
            + data
            + bytes(math.prod(dims) * 17)
        )
        state = dict(
            center_m=center,
            radius_m=radius,
            side=n,
            x_m=u[0],
            y_m=v[0],
            dx_m=dx,
            dy_m=dy,
            relative_loading=[max(0, m / initial) for m in cells],
            mass=s["mass"],
            patch=patch["id"],
            phase=s["phase"],
            physical_seconds=t,
        )
        pop = encode(
            dict(
                particles=probes,
                represented_count=count,
                represented_mass_kg=s["mass"]["airborne_kg"],
                optical_material=MATERIAL,
                bounds_min_m=bounds[0],
                bounds_max_m=bounds[1],
                floor_state=state,
                grid=dict(
                    reference_number_density_per_m3=REFERENCE,
                    dimensions=dims,
                    origin_m=origin,
                    spacing_m=SPACING,
                ),
            )
        )
        checkpoint = digest(encode([digest(raw), step, center, s["mass"]]))
        row = dict(step=step, checkpoint_sha256=checkpoint)
        manifest = dict(files={"phase.txt": digest(phase)})
        for key, name, content in [
            ("field", "density.vf3d", blob),
            ("population", "population.json", pop),
        ]:
            file = assets / f"{step}-{name}"
            file.write_bytes(content)
            row[key + "_path"] = str(file.relative_to(project))
            row[key + "_sha256"] = manifest["files"][name] = digest(content)
        m = encode(manifest)
        file = assets / f"{step}-manifest.json"
        file.write_bytes(m)
        row.update(manifest_path=str(file.relative_to(project)), manifest_sha256=digest(m))
        rec["frames"].append(row)
        replay["frames"].append(
            dict(
                step=step,
                checkpoint_sha256=checkpoint,
                physical_seconds=step / TICKS,
                manifest_sha256=digest(m),
            )
        )
    require(
        all(math.isclose(a, b, abs_tol=1e-18) for a, b in zip(cells, motion["final_cell_mass_kg"])),
        "settled grid differs",
    )
    index = encode(replay)
    (assets / "replay.json").write_bytes(index)
    rec["replay_sha256"] = digest(index)
    # All lengths, including the grazing camera height, are metres.
    floor = plane("receiver_floor", dict(x=0.0, y=0.0, z=0.0), 0.35, 0.35, "xy")
    panels = [
        plane(f"target_{column+6}", dict(x=column * 0.013, y=0.072, z=0.025), 0.0091, 0.05, "xz")
        for column in range(-6, 7)
    ]
    scene = dict(
        schema_family="codework_scene",
        schema_variant="scene_runtime_v1",
        schema_version=1,
        scene_id="recorded_coated_floor",
        space_mode_default="3d",
        unit_system="meters",
        world_scale=1.0,
        objects=[floor, *panels],
        lights=[],
        extensions={},
    )
    pos = dict(x=0.025, y=-0.122, z=0.008)
    target = dict(x=0.025, y=0, z=0.004)
    scene["cameras"] = [
        dict(
            camera_id="overview",
            kind="perspective",
            position=pos,
            target=target,
            yaw=math.pi,
            look_pitch=-0.033,
            zoom=4,
        )
    ]
    req = dict(
        inspection=dict(camera_position=pos, camera_look_at=target, camera_zoom=4),
        spectral=dict(
            receiver_id=floor["object_id"],
            receiver_radius_m=0.003,
            exposure=3,
            surface_map=dict(
                enabled=True,
                photons_per_source=16384,
                bins=16,
                seed=19,
                absorption_per_m=0,
                sources=[
                    dict(
                        origin_m=[0.025, -0.12, 0.036],
                        direction=[0, 0.970142500145, -0.242535625036],
                        aperture_m=0.095,
                        spectrum=dict(type="blackbody", kelvin=5778, visible_watts=0.23),
                    )
                ],
            ),
            participating_volume_v1=medium,
        ),
    )
    scene = author_scene(scene, req, rec, 200, Fraction(1, TICKS))
    (project / "scene.json").write_bytes(encode(scene))
    req.pop("spectral")
    req.update(
        schema_version="ray_tracing_agent_render_request_v2",
        scene=dict(runtime_scene_path="scene.json"),
        render=dict(
            width=401,
            height=181,
            integrator_3d="disney_v3_spectral",
            start_frame=8,
            recorded_subframe=[1, 5],
        ),
        output=dict(root="review-41ms", overwrite=False),
    )
    (project / "request.json").write_bytes(encode(req))


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ["motion", "scenario", "particle-tools", "particle-binary", "parent"]:
        p.add_argument("--" + arg, type=Path, required=True)
    p.add_argument("--sha256", required=True)
    args = p.parse_args()
    project = Path(tempfile.mkdtemp(dir=args.parent, prefix="floor-shot-"))
    try:
        build(args, project)
    except BaseException:
        shutil.rmtree(project)
        raise
    print(project / "scene.json")
