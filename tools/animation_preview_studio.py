"""Portable mesh snapshots and native studio readback for authored motion."""

from pathlib import Path
import shutil
import studio_rotation

from scene_workflow_bundle import contained, references
from shutter_sequence import file_digest, read_json, require

CONTROLS = {"studio_environment", "studio_exposure_ev", "studio_card_gain",
            "studio_shadow_mode", "studio_spheres", "studio_pixel_budget"}
MESH = "mesh_asset_instance"


def studio_inputs(scene, doc, profile):
    profile = profile.absolute()
    digest = file_digest(profile)
    settings = read_json(profile)
    studio_rotation.validate(settings)
    require(type(settings) is dict and settings.keys() <= CONTROLS,
            "studio profile accepts only glass_studio controls")
    require(file_digest(profile) == digest, "studio profile changed while planning")
    dependencies = {}
    paths = []
    for obj in doc["objects"]:
        if obj["object_type"] != MESH:
            continue
        ext = obj.get("extensions", {})
        drawing = ext.get("line_drawing") if isinstance(ext, dict) else None
        name = drawing.get("runtime_mesh_path") if isinstance(drawing, dict) else None
        require(type(name) is str and name.startswith("assets/") and str(Path(name)) == name,
                f"{obj.get('object_id')}: use a relative runtime_mesh_path under assets/")
        paths.append(name)
        if name in dependencies:
            continue
        path = contained(scene.parent, name)
        sha = file_digest(path)
        mesh = read_json(path)
        require(type(mesh) is dict and mesh.get("schema_family") == "codework_geometry" and
                mesh.get("schema_variant") == "mesh_asset_runtime_v1" and not any(references(mesh)),
                f"expected self-contained runtime mesh: {name}")
        require(file_digest(path) == sha, f"mesh changed while planning: {name}")
        dependencies[name] = sha
    require(sorted(paths) == sorted(references(doc)), "unsupported external studio dependency")
    return {"profile": str(profile), "profile_sha256": digest, "settings": settings,
            "meshes": dependencies}


def verify_meshes(plan, workspace, *, snapshot=False):
    for name, sha in plan["studio"]["meshes"].items():
        target = contained(workspace, name)
        if snapshot:
            target.parent.mkdir(parents=True, exist_ok=True)
            require(not target.exists(), f"mesh snapshot path collision: {name}")
            shutil.copyfile(contained(Path(plan["scene"]).parent, name), target)
        require(file_digest(target) == sha, f"studio mesh changed: {name}")


def studio_readback(plan, summary, frame):
    inspection = summary["inspection"]
    budget = inspection.get("glass_studio")
    render = summary["render"]
    require(summary["schema_version"] == "ray_tracing_headless_summary_v1" and
            summary["integrator_3d"] == "direct_light" and summary["route_native_3d"] is True and
            summary["evaluated_scene_bound"] is True and summary["evaluated_camera"]["valid"] is True and
            summary["evaluated_scene_first_frame"] == summary["evaluated_scene_last_frame"] == frame and
            summary["evaluated_cache"]["valid"] is False and render["start_frame"] == frame and
            render["frame_count"] == 1 and (render["width"], render["height"]) == (plan["width"], plan["height"]),
            f"unverified studio frame {frame}")
    require(inspection.get("preset") == "glass_studio" and budget and budget.get("approximation") and
            budget.get("camera_samples") == plan["width"] * plan["height"] * plan["temporal_passes"] and
            render.get("temporal_frames") == plan["temporal_passes"] and render.get("denoise_enabled") is False and
            not any(inspection.get(f"has_camera_{key}_override") for key in ("position", "look_at", "zoom")),
            f"native studio sampling or camera mismatch at frame {frame}")
    for key, value in studio_rotation.evaluate(plan["studio"]["settings"], frame).items():
        actual = budget if key in ("studio_exposure_ev", "studio_card_gain", "studio_pixel_budget") else inspection
        require(key in actual and actual[key] == value, f"native CLI did not confirm {key}")
    audit = summary["object_audit_summary"]
    require(audit["enabled"] and summary["evaluated_scene_timeline_revision"],
            f"missing authored evaluation or audit at frame {frame}")
    return {"evaluated_scene_source": summary["evaluated_scene_source"],
            "light_id": summary["evaluated_scene_light_id"],
            "timeline_revision": summary["evaluated_scene_timeline_revision"],
            "objects": summary["evaluated_objects"], "light": summary["evaluated_light"],
            "orientation": summary["evaluated_camera_orientation"], "audit": audit,
            "hits": [{k: obj[k] for k in ("object_id", "center", "primary_hit_pixels")}
                     for obj in summary["object_audit"]],
            "studio": {key: inspection[key] for key in ("glass_studio", "studio_shadow_model",
                       "studio_environment_model", "studio_receiver_model", "studio_environment") if key in inspection}}
