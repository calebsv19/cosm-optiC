"""Read sealed metre-scale placement observations for native timeline authoring."""

from copy import deepcopy
from fractions import Fraction
import math

from pinned_render_context import PRESETS
from placement_rotation import check_origin
from scene_workflow_bundle import contained
from shutter_sequence import file_digest, json_bytes, read_json, require
from spectral_scene_inputs import Observations


class Placements(Observations):
    """Require portable file names even for unselected files in the sealed inventory."""
    def path(self, name):
        require(contained(self.root, name).relative_to(self.root).as_posix() == name,
                f"noncanonical sealed path {name}")
        return super().path(name)


def vector(point):
    require(set(point) == set("xyz") and all(type(v) in (int, float) and math.isfinite(v)
            for v in point.values()), "invalid xyz coordinate")
    return [point[k] for k in "xyz"]


def source_time(report, obs):
    origin = report["origin"]
    hz, start, step, count = origin["clock"]
    channels = obs["channels"]
    require(channels, "missing placement channels")
    index = channels[0]["sample_index"]
    samples = origin["states"] if "states" in origin else origin["samples"]
    require(type(index) is int and 0 <= index < count == len(samples) and hz > 0 and step > 0,
            "invalid placement clock")
    tick = start + index * step
    seconds = Fraction(tick, hz)
    require(Fraction(*obs["seconds"]) == seconds, "placement clock differs from simulation time")
    targets = set()
    for c in channels:
        require(c["clock"] == origin["clock"] and c["rate"] == hz and c["tick"] == tick and
                c["sample_index"] == index and c["pin"] == report["recording"] and
                c["revision"] == report["revision"] and c["inputs"] == report["parent"] and
                c["domain"] == "placement" and c["profile"] == "world_pose_xyz" and
                c["unit"] == "m,deg,scale" and c["shape"] == [9], "unsupported or mismatched placement")
        targets.add(tuple(c["target"]))
    expected = {(o["placement"], o["part"], "placement_origin") for o in obs["objects"].values()}
    require(len(channels) == len(targets) == len(obs["objects"]) and targets == expected,
            "expected one placement channel per mesh")
    if "states" in origin:
        return index
    native = origin["samples"][index]
    t = seconds * origin["rate"]
    require(origin["rate"] > 0 and ((native["method"] == "native_tick" and native["tick"] == t) or
            (native["method"] == "piecewise_linear" and t.denominator != 1 and
             native["ticks"] == [math.floor(t), math.ceil(t)])), "invalid native tick mapping")
    return index


def placement_pose(scene, obs, mapping, euler):
    """Remove only the varying fields for exact equality of everything else."""
    require(scene["unit_system"] == "meters" and scene["world_scale"] == 1,
            "baking requires metres at world_scale 1")
    normalized = deepcopy(scene)
    ext = normalized["extensions"]
    require(set(ext) == {"shared_objects", "ray_tracing"} and set(ext["ray_tracing"]) == {"authoring"}
            and set(ext["ray_tracing"]["authoring"]) <= {"environment", "object_materials"},
            "expected flat authored placements without existing motion or simulation")
    index = ext["shared_objects"]
    ids = set(mapping.values())
    require(len(mapping) == len(ids) and ids == set(index["draws"]) == set(obs["objects"]) and
            index.pop("bounds_m") == obs["bounds_m"] and index["schema"] == "shared_object_index_v1",
            "ambiguous draw mapping or bounds")
    objects = {o["object_id"]: o for o in normalized["objects"]}
    require(len(objects) == len(normalized["objects"]) and ids <= objects.keys(), "duplicate or missing object")
    materials = ext["ray_tracing"]["authoring"]["object_materials"]
    require(len(materials) == len(objects) and {m["object_id"] for m in materials} == objects.keys() and
            all(type(m["material_id"]) is int and 0 <= m["material_id"] < len(PRESETS) for m in materials),
            "bake needs one stock-slot binding per object, extra presets require pinned rendering")
    positions, angles = {}, {}
    bindings = deepcopy(obs["objects"])
    for name, binding in bindings.items():
        obj = objects[name]
        draw = index["draws"][name]
        require(obj["object_type"] == "mesh_asset_instance" and
                binding.pop("transform") == obj["transform"] and
                all(draw[k] == binding[k] for k in ("placement", "part", "definition", "geometry_id", "revision"))
                and obj["geometry_ref"]["id"] == binding["geometry_id"] and
                obj["geometry_ref"]["sha256"] == binding["support"] == binding["evaluated"] and
                index["assets"][obj["extensions"]["line_drawing"]["runtime_mesh_path"]] == binding["evaluated"] and
                obj["flags"] == binding["flags"], f"{name}: changed geometry or placement binding")
        positions[name] = vector(obj["transform"].pop("position"))
        if euler:
            angles[name] = vector(obj["transform"].pop("rotation"))
    return positions, angles, json_bytes([normalized, bindings])


def read_poses(root, pin, rate, euler=False):
    source = Placements(root, pin, file_digest)
    r = source.report
    provenance = r.get("origin")
    require(isinstance(provenance, dict),
            "requires rigid placement origin, use pinned rendering for deforming geometry")
    if "states" in provenance:
        require(euler and "samples" not in provenance and "draw_for_body" not in provenance,
                "single-body principal-frame placements require --euler-xyz and one pose authority")
        body = provenance["binding"]
        mapping = {str(body["body_id"]): body["object_id"]}
    else:
        mapping = provenance["draw_for_body"]
    require(1 <= len(r["frames"]) <= 128, "native dense tracks support 1–128 samples")
    edit = r.get("presentation")
    if edit is not None:
        require(rate is None and edit["camera_unit"] == "m", "preserve the sealed presentation rate and metres")
        rate = Fraction(*edit["rate"])
    require(rate and rate > 0, "supply --rate for a range without a presentation clock")
    poses, views = [], {}
    for i, row in enumerate(r["frames"]):
        path, inspection_fields, origin = source.frame(i, rgb=True)
        camera = {k: v for k, v in inspection_fields.items() if k.startswith("camera_")}
        obs = r["observations"][row["observation"]]
        index = source_time(r, obs)
        scene = read_json(path)
        positions, angles, fixed = placement_pose(scene, obs, mapping, euler)
        if "states" in provenance:
            check_origin(provenance, index, obs["channels"][0]["tick"], scene, positions, angles)
        if angles:
            origin["rotation_degrees"] = angles
        overrides = {k: v for k, v in inspection_fields.items() if k not in camera}
        origin.pop("replaced_inspection")
        if not i:
            base, reference, inspection = scene, fixed, overrides
            assets = {name: contained(path.parent, name) for name in base["extensions"]["shared_objects"]["assets"]}
        require(fixed == reference, f"frame {i}: geometry, material, rotation, scale, order or scene changed")
        require(overrides == inspection, f"frame {i}: varying inspection overrides cannot be baked")
        for name, sha in scene["extensions"]["shared_objects"]["assets"].items():
            asset = contained(path.parent, name)
            require(name.startswith("assets/") and asset == assets[name] and
                    file_digest(asset) == sha == r["files"][asset.relative_to(root).as_posix()],
                    f"unsealed or changed asset {name}")
        shot = origin.get("presentation")
        if shot is not None:
            info = edit["cameras"][shot["camera_id"]]
            key = shot["camera_id"], shot["camera_sample"]
            view = shot["sample_sha256"], origin["camera"]
            require(views.setdefault(key, view) == view, f"frame {i}: conflicting camera hold")
            require(Fraction(*shot["camera_s"]) == Fraction(shot["camera_sample"], info["fps"]),
                    f"frame {i}: wrong camera clock")
        origin.update(observation=row["observation"], sample_index=index, state=obs["state"],
                      positions=positions, view=camera)
        poses.append(origin)
    if euler:
        moving = {name for name in mapping.values()
                  if any(p["rotation_degrees"][name] != poses[0]["rotation_degrees"][name] for p in poses)}
        for p in poses:
            angles = p.pop("rotation_degrees")
            if moving:
                p["rotation_degrees"] = {name: angles[name] for name in sorted(moving)}
    source.verify()
    return source, rate, base, assets, inspection, poses
