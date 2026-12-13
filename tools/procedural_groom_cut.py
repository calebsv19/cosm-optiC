"""Transfer whole-surface groom roots across a face-deletion cut in carrier-local space."""
import hashlib
import json
import math


def digest(data):
    return hashlib.sha256(data).hexdigest()


def whole_binding(mesh, raw, canonical):
    weights = [1.0] * len(mesh["mesh"]["vertices"])
    region = dict(region_id="whole_surface", carrier_mode="whole_surface_v1", vertex_weights=weights)
    return dict(source_asset_id=mesh["asset_id"], source_file_sha256=digest(raw),
                source_mesh_digest_sha256=digest(canonical(mesh["mesh"])),
                region_id=region["region_id"], carrier_mode=region["carrier_mode"],
                carrier_file_sha256=digest(canonical(region)), carrier_value_digest_sha256=digest(canonical(weights)))


def repair_cut(groom_raw, old_raw, new_raw, canonical, drop_removed=False):
    """Return an audit and optionally a deployable curve. Native strand indices are dense."""
    groom, old, new = map(json.loads, (groom_raw, old_raw, new_raw))
    if groom.get("schema_variant") != "curve_asset_runtime_v1" or groom["source_binding"] != whole_binding(old, old_raw, canonical):
        raise ValueError("Groom does not match the original whole-surface carrier")
    for mesh in (old, new):
        g = mesh["mesh"]
        if (mesh.get("schema_variant") != "mesh_asset_runtime_v1" or
                g["vertex_count"] != len(g["vertices"]) or g["triangle_count"] != len(g["triangles"])):
            raise ValueError("Invalid carrier format or mesh counts")
    if (old["asset_id"] != new["asset_id"] or old["source_asset_id"] != new["source_asset_id"] or
            old.get("extensions") != new.get("extensions") or
            old["mesh"]["vertices"] != new["mesh"]["vertices"]):
        raise ValueError("Cut repair requires the same carrier and unchanged indexed vertices")

    def faces(mesh):
        # Include oriented corners and surface attributes. A duplicate is ambiguous.
        index = {}
        for i, face in enumerate(mesh["mesh"]["triangles"]):
            corners = [face[k] for k in "abc"]
            if (any(type(v) is not int or not 0 <= v < mesh["mesh"]["vertex_count"] for v in corners)
                    or len(set(corners)) != 3):
                raise ValueError("Invalid indexed triangle")
            key = canonical(face)
            if key in index:
                raise ValueError("Ambiguous duplicate carrier face")
            index[key] = i
        return index

    before, after = faces(old), faces(new)
    if not after.keys() <= before.keys():
        raise ValueError("Cut introduced a new or reoriented face")
    transfer = {i: after.get(face) for face, i in before.items()}
    histogram = [0] * groom["groom_summary"]["guide_count"]
    original_histogram = histogram.copy()
    retained, removed, mapping = [], [], []
    for i, strand in enumerate(groom["strands"]):
        face, guide, bary = (strand[k] for k in ("source_triangle_index", "guide_index", "root_barycentrics"))
        if (strand["strand_index"] != i or type(face) is not int or face not in transfer or
                type(guide) is not int or not 0 <= guide < len(histogram) or len(bary) != 3 or
                any(not math.isfinite(x) or not 0 <= x <= 1 for x in bary) or abs(sum(bary)-1) > 1e-8):
            raise ValueError("Invalid strand root address or guide")
        original_histogram[guide] += 1
        target = transfer[face]
        if target is None:
            removed.append(i)
            mapping.append(None)
            continue
        mapping.append(len(retained))
        retained.append(dict(strand, strand_index=len(retained), source_triangle_index=target))
        histogram[guide] += 1
    if original_histogram != groom["groom_summary"]["clump_histogram"]:
        raise ValueError("Invalid source clump histogram")
    receipt = dict(schema="groom_face_deletion_repair_v1", source_groom_sha256=digest(groom_raw),
                   before_carrier_sha256=digest(old_raw), after_carrier_sha256=digest(new_raw),
                   old_to_new_strand=mapping, removed_root_strands=removed, retained_count=len(retained))
    if not retained or (removed and not drop_removed):
        return receipt, None
    repaired = groom
    repaired.update(strands=retained, source_binding=whole_binding(new, new_raw, canonical))
    repaired["groom_summary"]["clump_histogram"] = histogram
    repaired["asset_id"] = "strands_" + digest(canonical([receipt["source_groom_sha256"], digest(new_raw)]))[:24]
    receipt["repaired_groom_sha256"] = digest(canonical(repaired))
    return receipt, repaired
