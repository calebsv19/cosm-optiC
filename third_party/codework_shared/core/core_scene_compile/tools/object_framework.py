"""Bind an admitted object catalog to compiled scene rows and contained package assets."""
import hashlib
import json
import math
from pathlib import Path


def local_matrix(pose):
    """Row-major affine matrix, metres, intrinsic scale then X/Y/Z rotation."""
    x, y, z = (math.radians(angle) for angle in pose["rotation_deg"])
    cx, cy, cz = math.cos(x), math.cos(y), math.cos(z)
    sx, sy, sz = math.sin(x), math.sin(y), math.sin(z)
    axes = [(cz*cy, cz*sy*sx-sz*cx, cz*sy*cx+sz*sx),
            (sz*cy, sz*sy*sx+cz*cx, sz*sy*cx-cz*sx),
            (-sy, cy*sx, cy*cx)]
    scale = pose["scale"]
    return [[scale*v for v in row]+[t] for row, t in zip(axes, pose["translation_m"], strict=True)] + [[0, 0, 0, 1]]


def compose(a, b):
    return [[sum(x*y for x, y in zip(row, column)) for column in zip(*b)] for row in a]


def world_matrices(catalog):
    result = {}
    for placement_id, placement in sorted(catalog["placements"].items()):
        parts = catalog["definitions"][placement["definition"]]["parts"]
        pending = set(parts)
        while pending:
            ready = sorted(k for k in pending if "parent" not in parts[k] or
                           (placement_id, parts[k]["parent"]) in result)
            if not ready:
                raise ValueError("Unresolved parent or part cycle")
            for key in ready:
                parent = parts[key].get("parent")
                base = result[placement_id, parent] if parent else local_matrix(placement)
                result[placement_id, key] = compose(base, local_matrix(parts[key]))
                pending.remove(key)
    return result


def world_pose(matrix):
    scale = math.hypot(*(row[0] for row in matrix[:3]))
    horizontal = math.hypot(matrix[0][0], matrix[1][0])
    if scale <= 0 or not math.isfinite(scale):
        raise ValueError("Unrepresentable placement scale")
    if horizontal < scale * 1e-10:
        x, z = 0, math.atan2(-matrix[0][1], matrix[1][1])
    else:
        x, z = math.atan2(matrix[2][1], matrix[2][2]), math.atan2(matrix[1][0], matrix[0][0])
    return dict(translation_m=[row[3] for row in matrix[:3]],
                rotation_deg=list(map(math.degrees, (x, math.atan2(-matrix[2][0], horizontal), z))),
                scale=scale)


def placed_bounds(matrix, samples, bounds):
    """Union transformed mesh vertices or spherical curve point envelopes in metres."""
    scale = math.hypot(*(row[0] for row in matrix[:3]))
    for point, radius in samples:
        local = [point[k] for k in "xyz"] + [1]
        for axis in range(3):
            center = sum(v*w for v,w in zip(matrix[axis], local))
            extent = radius*scale
            bounds[0][axis] = min(bounds[0][axis], center-extent)
            bounds[1][axis] = max(bounds[1][axis], center+extent)


def bind_objects(scene, package_root):
    snapshot = scene.get("extensions", {}).get("line_drawing", {}).get("layout_snapshot", {})
    catalog = snapshot.get("objectFramework")
    if catalog is None:
        return
    root = Path(package_root).resolve(strict=True)
    objects = {row["object_id"]: row for row in scene["objects"]}
    meshes = {row["persistentId"]: row for row in snapshot.get("objects3d", [])}
    if len(objects) != len(scene["objects"]) or len(meshes) != len(snapshot.get("objects3d", [])):
        raise ValueError("Duplicate runtime or editable object identity")
    matrices = world_matrices(catalog)
    reverse = {}
    placement_bounds = {}
    samples = {}
    assets = {}

    def retain(name, expected=None):
        if not isinstance(name, str) or Path(name).is_absolute() or ".." in Path(name).parts:
            raise ValueError(f"Invalid package asset path {name!r}")
        path = (root / name).resolve(strict=True)
        if not path.is_relative_to(root) or not path.is_file():
            raise ValueError(f"Asset outside package: {name}")
        if name not in assets:
            assets[name] = hashlib.sha256(path.read_bytes()).hexdigest()
        if expected is not None and expected != assets[name]:
            raise ValueError(f"Asset digest mismatch: {name}")

    for definition in catalog["definitions"].values():
        for part in definition["parts"].values():
            defaults = part.get("graph_defaults", {})
            if not isinstance(defaults, dict) or defaults.keys() - {"namedGraph", "graphBindings"}:
                raise ValueError("Unsupported default material assignment")
            bindings = defaults.get("graphBindings", {})
            if not isinstance(bindings, dict) or bindings.keys() - {"appearance", "behavior"}:
                raise ValueError("Unsupported graph role")
            names = list(bindings.values())
            if "namedGraph" in defaults:
                names.append(defaults["namedGraph"])
            if any(not isinstance(name, str) or name not in snapshot.get("namedGraphs", {}) for name in names):
                raise ValueError("Missing default named graph")
    for placement_id, placement in sorted(catalog["placements"].items()):
        bounds = [[math.inf]*3, [-math.inf]*3]
        definition_id = placement["definition"]
        definition = catalog["definitions"][definition_id]
        if placement["revision"] != definition["revision"] or set(placement["members"]) != set(definition["parts"]):
            raise ValueError(f"Stale or incomplete placement {placement_id}")
        for part_id, draw_id in sorted(placement["members"].items()):
            if draw_id in reverse or draw_id not in objects:
                raise ValueError(f"Duplicate or missing draw ID {draw_id}")
            obj = objects[draw_id]
            world = scene.get("world_scale", 1)
            t = obj["transform"]
            scales = [t["scale"][axis] for axis in "xyz"]
            if any(v != scales[0] for v in scales):
                raise ValueError(f"Nonuniform framework member scale: {draw_id}")
            actual = local_matrix(dict(translation_m=[t["position"][axis]*world for axis in "xyz"],
                                       rotation_deg=[t["rotation"][axis] for axis in "xyz"], scale=scales[0]*world))
            target = matrices[placement_id, part_id]
            if any(not math.isclose(a, b, rel_tol=2e-6, abs_tol=1e-7)
                   for r, q in zip(actual, target) for a, b in zip(r, q)):
                raise ValueError(f"Compiled pose differs from authored placement: {draw_id}")
            geometry = obj["geometry_ref"]
            line = obj.get("extensions", {}).get("line_drawing", {})
            source = line.get("surface_field_source")
            if definition["parts"][part_id]["geometry_id"] != (source["id"] if source else geometry["id"]):
                raise ValueError(f"Different source geometry for {draw_id}")
            if geometry["kind"] == "curve_asset":
                retain(geometry["runtime_path"], geometry["sha256"])
                path = geometry["runtime_path"]
                if assets[path] != definition["parts"][part_id]["source_sha256"]:
                    raise ValueError(f"Changed pinned curve resource: {draw_id}")
                parent = definition["parts"][part_id].get("parent")
                if not parent:
                    raise ValueError(f"Rooted curves require an editable carrier part: {draw_id}")
                carrier = meshes[placement["members"][parent]]["meshAssetInstance"]
                retain(carrier["runtimePath"])
                groom = json.loads((root / geometry["runtime_path"]).read_bytes())
                if path not in samples:
                    samples[path] = [(point["position"], point["radius"]) for strand in groom["strands"]
                                     for point in strand["points"]]
                binding = groom["source_binding"]
                if (binding["source_asset_id"] != carrier["assetId"] or
                        binding["source_file_sha256"] != assets[carrier["runtimePath"]]):
                    raise ValueError(f"Unresolved strand roots after carrier revision change: {draw_id}")
            elif geometry["kind"] == "mesh_asset":
                mesh = meshes.get(draw_id)
                if not mesh or mesh.get("meshAssetInstance", {}).get("assetId") != definition["parts"][part_id]["geometry_id"]:
                    raise ValueError(f"Editable mesh binding differs from definition: {draw_id}")
                authored = mesh["transform"]
                if any(abs(authored["scale"][axis] - scales[0]) > 1e-6 for axis in "xyz"):
                    raise ValueError(f"Editable mesh scale differs from placement: {draw_id}")
                pose = local_matrix(dict(translation_m=[authored["position"][axis]*world for axis in "xyz"],
                                         rotation_deg=[authored["rotationDeg"][axis] for axis in "xyz"], scale=scales[0]*world))
                if any(not math.isclose(a, b, rel_tol=2e-6, abs_tol=1e-7)
                       for r, q in zip(pose, target) for a, b in zip(r, q)):
                    raise ValueError(f"Editable mesh pose differs from placement: {draw_id}")
                if mesh["meshAssetInstance"]["runtimePath"] != (source["path"] if source else line["runtime_mesh_path"]):
                    raise ValueError(f"Editable mesh path differs from compiled source: {draw_id}")
                retain(line["runtime_mesh_path"])
                path = line["runtime_mesh_path"]
                if path not in samples:
                    mesh_data = json.loads((root / path).read_bytes())
                    samples[path] = [(point, 0) for point in mesh_data["mesh"]["vertices"]]
                if source:
                    retain(source["path"])
                if assets[source["path"] if source else path] != definition["parts"][part_id]["source_sha256"]:
                    raise ValueError(f"Changed pinned source geometry: {draw_id}")
                sampling = obj.get("extensions", {}).get("ray_tracing", {}).get("surface_sampling", {})
                for channel in sampling.get("channels", {}).values():
                    retain(channel["path"], channel["sha256"])
            else:
                raise ValueError(f"Unsupported compiled representation for {draw_id}")
            if obj.get("flags", {}).get("visible", True):
                placed_bounds(target, samples[path], bounds)
            reverse[draw_id] = dict(placement=placement_id, part=part_id, definition=definition_id,
                                    revision=definition["revision"], geometry_id=geometry["id"])
        placement_bounds[placement_id] = None if math.isinf(bounds[0][0]) else [
            [float(format(v, ".12g")) for v in corner] for corner in bounds]
    scene["extensions"]["shared_objects"] = dict(schema="shared_object_index_v1", bounds_m=placement_bounds,
                                                draws=reverse, assets=dict(sorted(assets.items())))


def resolve_native_hit(scene, audit, hit):
    """Resolve one primary hit using the audit produced by that exact render."""
    if hit.get("stage") != "shade":
        raise ValueError("Expected a primary shade sample")
    rows = [r for r in audit if r["scene_object_index"] == hit["object"]]
    if len(rows) != 1:
        raise ValueError("Native object index is missing or ambiguous")
    draw = rows[0]["object_id"]
    member = scene["extensions"]["shared_objects"]["draws"].get(draw)
    if member is None:
        return None
    obj = next(o for o in scene["objects"] if o["object_id"] == draw)
    geometry = obj["geometry_ref"]
    if geometry["id"] != member["geometry_id"]:
        raise ValueError("Stale geometry binding for native hit")
    if geometry["kind"] == "curve_asset":
        payload = dict(kind="curve", strand=hit["strand_index"], segment=hit["segment_index"],
                       curve_u=hit["curve_u"], radius=hit["curve_radius"], asset_sha256=geometry["sha256"])
        if min(payload["strand"], payload["segment"]) < 0:
            raise ValueError("Native curve hit lacks a strand or segment address")
    else:
        payload = dict(kind="mesh", triangle=hit["triangle"], local_triangle=hit["local_triangle"],
                       barycentric=hit["barycentric"])
        if payload["triangle"] < 0 or not math.isclose(sum(payload["barycentric"]), 1, abs_tol=1e-8):
            raise ValueError("Native mesh hit lacks a triangle address")
    return dict(member, draw=draw, pixel=[hit["x"], hit["y"]], payload=payload)
