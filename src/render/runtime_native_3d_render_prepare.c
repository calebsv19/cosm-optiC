#include "render/runtime_spectral_film.h"
#include "render/runtime_spectral_transport.h"
#include "runtime_studio_preview.h"
#include "import/runtime_mesh_asset_loader.h"
#include "app/agent_render_request_internal.h"
#include "app/evaluated_scene_service.h"
#include "render/runtime_volume_3d_integrate.h"
#include "render/runtime_native_3d_render_internal.h"

#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include "config/config_manager.h"
#include "import/fluid_volume_import_3d.h"
#include "app/scene_atmosphere_runtime.h"
#include "import/runtime_scene_bridge.h"
#include "import/runtime_scene_light_timeline_bridge.h"
#include "import/runtime_scene_light_timeline_io.h"
#include "import/water_surface_import.h"
#include "material/material.h"
#include "render/runtime_caustic_beam_map_3d.h"
#include "render/runtime_caustic_photon_map_3d.h"
#include "render/runtime_caustic_photon_map_store_3d.h"
#include "render/runtime_caustic_photon_scene_descriptor_3d.h"
#include "render/runtime_volume_3d_sampling.h"
#include "render/runtime_volume_3d_transform.h"
#include "render/runtime_dynamic_geometry_accel_3d.h"
#include "render/runtime_evaluated_scene_3d.h"
#include "render/runtime_scene_3d_builder.h"
#include "render/runtime_scene_3d_samples.h"
#include "render/runtime_ray_3d.h"
#include "render/runtime_triangle_bvh_3d.h"
#include "render/runtime_water_material_3d.h"
#include "render/runtime_water_body_prepare_3d.h"
#include "render/runtime_surface_sampling.h"
#include "render/runtime_native_3d_prepare_diagnostics.h"
#include "render/runtime_native_3d_prepared_scene_cache_internal.h"
#include "render/runtime_native_3d_render_photon_prepare.h"
#include "render/runtime_scene_accel_3d.h"
#include "scene/object_manager.h"

static const double kRuntimeNative3DWaterSurfaceReflectivity = 0.12;
static const double kRuntimeNative3DWaterSurfaceRoughness = 0.02;

static double runtime_native_3d_water_material_or_default(double value, double fallback) {
    return isfinite(value) && value >= 0.0 ? value : fallback;
}

static bool gRuntimeNative3DInspectionCameraPositionEnabled = false;
static bool gRuntimeNative3DInspectionCameraLookAtEnabled = false;
static Vec3 gRuntimeNative3DInspectionCameraPosition = {0};
static Vec3 gRuntimeNative3DInspectionCameraLookAt = {0};
static const char* kRuntimeNative3DFrameBVHSkipOnTLASEnv =
    "RAY_TRACING_NATIVE3D_SKIP_FLATTENED_BVH_ON_TLAS";
static const char* kRuntimeNative3DFrameBVHSkipDefaultDisableEnv =
    "RAY_TRACING_NATIVE3D_DISABLE_DEFAULT_TLAS_BVH_SKIP";

static bool runtime_native_3d_env_truthy(const char* name) {
    const char* value = name ? getenv(name) : NULL;
    if (!value || value[0] == '\0') return false;
    if (strcmp(value, "0") == 0 ||
        strcmp(value, "false") == 0 ||
        strcmp(value, "FALSE") == 0 ||
        strcmp(value, "off") == 0 ||
        strcmp(value, "OFF") == 0 ||
        strcmp(value, "no") == 0 ||
        strcmp(value, "NO") == 0) {
        return false;
    }
    return true;
}

void runtime_native_3d_prepare_frame_set_diag(const char* message) {
    RuntimeNative3DPrepareDiagnostics_Set(message);
}

void runtime_native_3d_prepare_frame_set_diagf(const char* format, ...) {
    va_list args;
    char message[4096];
    if (!format) {
        runtime_native_3d_prepare_frame_set_diag("unknown");
        return;
    }
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    runtime_native_3d_prepare_frame_set_diag(message);
}

const char* RuntimeNative3DPrepareFrameLastDiagnostics(void) {
    return RuntimeNative3DPrepareDiagnostics_Get();
}

void RuntimeNative3DRender_ResetInspectionCameraOverrides(void) {
    gRuntimeNative3DInspectionCameraPositionEnabled = false;
    gRuntimeNative3DInspectionCameraLookAtEnabled = false;
    gRuntimeNative3DInspectionCameraPosition = vec3(0.0, 0.0, 0.0);
    gRuntimeNative3DInspectionCameraLookAt = vec3(0.0, 0.0, 0.0);
}

void RuntimeNative3DRender_SetInspectionCameraPosition(Vec3 position) {
    gRuntimeNative3DInspectionCameraPositionEnabled = true;
    gRuntimeNative3DInspectionCameraPosition = position;
}

void RuntimeNative3DRender_SetInspectionCameraLookAt(Vec3 target) {
    gRuntimeNative3DInspectionCameraLookAtEnabled = true;
    gRuntimeNative3DInspectionCameraLookAt = target;
}

static double runtime_native_3d_render_resolve_default_light_radius(
    const RuntimeScene3D* scene) {
    double min_x = 0.0;
    double min_y = 0.0;
    double min_z = 0.0;
    double max_x = 0.0;
    double max_y = 0.0;
    double max_z = 0.0;
    bool seeded = false;
    double span_max = 0.0;
    double radius = 0.0;

    if (!scene || scene->triangleMesh.triangleCount <= 0) {
        return 0.12;
    }

    for (int i = 0; i < scene->triangleMesh.triangleCount; ++i) {
        const RuntimeTriangle3D* tri = RUNTIME_FACE_AT(&scene->triangleMesh, i);
        const Vec3 points[3] = {tri->p0, tri->p1, tri->p2};

        for (int p = 0; p < 3; ++p) {
            const Vec3 point = points[p];
            if (!seeded) {
                min_x = max_x = point.x;
                min_y = max_y = point.y;
                min_z = max_z = point.z;
                seeded = true;
            } else {
                if (point.x < min_x) min_x = point.x;
                if (point.x > max_x) max_x = point.x;
                if (point.y < min_y) min_y = point.y;
                if (point.y > max_y) max_y = point.y;
                if (point.z < min_z) min_z = point.z;
                if (point.z > max_z) max_z = point.z;
            }
        }
    }

    if (!seeded) {
        return 0.12;
    }

    span_max = fmax(max_x - min_x, fmax(max_y - min_y, max_z - min_z));
    if (!(span_max > 0.0) || !isfinite(span_max)) {
        return 0.12;
    }

    radius = span_max * 0.015;
    if (radius < 0.05) radius = 0.05;
    if (radius > 0.25) radius = 0.25;
    return radius;
}

static bool runtime_native_3d_render_scene_center(const RuntimeScene3D* scene, Vec3* out_center) {
    double min_x = 0.0;
    double min_y = 0.0;
    double min_z = 0.0;
    double max_x = 0.0;
    double max_y = 0.0;
    double max_z = 0.0;
    bool seeded = false;

    if (out_center) *out_center = vec3(0.0, 0.0, 0.0);
    if (!scene || !out_center || scene->triangleMesh.triangleCount <= 0) {
        return false;
    }

    for (int i = 0; i < scene->triangleMesh.triangleCount; ++i) {
        const RuntimeTriangle3D* tri = RUNTIME_FACE_AT(&scene->triangleMesh, i);
        const Vec3 points[3] = {tri->p0, tri->p1, tri->p2};
        for (int p = 0; p < 3; ++p) {
            const Vec3 point = points[p];
            if (!seeded) {
                min_x = max_x = point.x;
                min_y = max_y = point.y;
                min_z = max_z = point.z;
                seeded = true;
            } else {
                if (point.x < min_x) min_x = point.x;
                if (point.x > max_x) max_x = point.x;
                if (point.y < min_y) min_y = point.y;
                if (point.y > max_y) max_y = point.y;
                if (point.z < min_z) min_z = point.z;
                if (point.z > max_z) max_z = point.z;
            }
        }
    }

    if (!seeded) {
        return false;
    }

    *out_center = vec3((min_x + max_x) * 0.5,
                       (min_y + max_y) * 0.5,
                       (min_z + max_z) * 0.5);
    return true;
}

static bool runtime_native_3d_render_should_sample_authored_motion(void) {
    return !animSettings.interactiveMode || animSettings.deepRenderMode;
}

static bool runtime_native_3d_render_camera_path_has_authored_rotation(void) {
    for (int i = 0; i < sceneSettings.cameraPath.numPoints && i < MAX_BEZIER_POINTS; ++i) {
        if (sceneSettings.cameraPath.rotationSet[i]) {
            return true;
        }
    }
    return false;
}

static bool runtime_native_3d_render_camera_path_has_authored_pitch(void) {
    for (int i = 0; i < sceneSettings.cameraPath.numPoints && i < MAX_BEZIER_POINTS; ++i) {
        if (fabs(sceneSettings.cameraPath3D.point_pitch[i]) > 1e-9) {
            return true;
        }
    }
    return false;
}

static void runtime_native_3d_render_apply_focus_target(RuntimeCamera3D* io_camera, Vec3 target) {
    Vec3 to_target = vec3(0.0, 0.0, 0.0);
    double horizontal = 0.0;
    double pitch = 0.0;
    const double max_pitch = 89.0 * M_PI / 180.0;

    if (!io_camera) return;
    to_target = vec3_sub(target, io_camera->position);
    horizontal = hypot(to_target.x, to_target.y);
    if (!(horizontal > 1e-9) && !(fabs(to_target.z) > 1e-9)) {
        return;
    }

    if (horizontal > 1e-9) {
        io_camera->rotation = atan2(to_target.x, -to_target.y);
    }
    pitch = atan2(to_target.z, horizontal);
    if (pitch > max_pitch) pitch = max_pitch;
    if (pitch < -max_pitch) pitch = -max_pitch;
    io_camera->lookPitch = pitch;
}

static void runtime_native_3d_render_apply_auto_look_at_scene(const RuntimeScene3D* scene,
                                                               RuntimeCamera3D* io_camera) {
    Vec3 target = vec3(0.0, 0.0, 0.0);

    if (!scene || !io_camera) return;
    if (!runtime_native_3d_render_scene_center(scene, &target)) return;
    runtime_native_3d_render_apply_focus_target(io_camera, target);
}

static void runtime_native_3d_render_apply_inspection_camera_overrides(
    const RuntimeScene3D* scene,
    RuntimeCamera3D* io_camera,
    bool has_authored_rotation,
    bool has_authored_pitch) {
    if (!io_camera) return;

    if (gRuntimeNative3DInspectionCameraPositionEnabled) {
        io_camera->position = gRuntimeNative3DInspectionCameraPosition;
    }

    if (gRuntimeNative3DInspectionCameraLookAtEnabled) {
        runtime_native_3d_render_apply_focus_target(io_camera,
                                                    gRuntimeNative3DInspectionCameraLookAt);
        return;
    }

    if (gRuntimeNative3DInspectionCameraPositionEnabled &&
        !has_authored_rotation &&
        !has_authored_pitch) {
        runtime_native_3d_render_apply_auto_look_at_scene(scene, io_camera);
    }
}

static void runtime_native_3d_render_apply_live_light(RuntimeScene3D* scene,
                                                      double live_light_x,
                                                      double live_light_y,
                                                      double normalized_t) {
    RuntimeLight3D light = {0};
    RuntimeLight3D sampled_light = {0};
    bool has_authored_light = false;
    if (!scene) return;

    if (scene->lightSet.lightCount > 0) {
        RuntimeSceneBridge3DScaffoldState scaffold = {0};
        const RuntimeLightSource3D* first_enabled =
            RuntimeLightSet3D_GetEnabled(&scene->lightSet, 0);
        if (!first_enabled) first_enabled = &scene->lightSet.lights[0];
        const double live_radius =
            (first_enabled->radius > 0.0 ||
             first_enabled->origin == RUNTIME_LIGHT_SOURCE_3D_ORIGIN_AUTHORED_LIGHT)
                ? first_enabled->radius
                : runtime_native_3d_render_resolve_default_light_radius(scene);
        runtime_scene_bridge_get_last_3d_scaffold_state(&scaffold);
        if (runtime_native_3d_render_should_sample_authored_motion() &&
            scaffold.has_light_path &&
            RuntimeScene3DSampleAuthoredLight(normalized_t, &sampled_light)) {
            /* Preserve the authored source shape while sampling its motion path.
             * A point light intentionally has radius zero; replacing that with a
             * scene-scaled fallback silently promotes it to a visible sphere. */
            sampled_light.radius = live_radius;
            sampled_light.intensity = animSettings.lightIntensity;
            sampled_light.falloffDistance = animSettings.forwardDecay;
            sampled_light.falloffMode = animSettings.forwardFalloffMode;
            scene->light = sampled_light;
            scene->hasLight = true;
            (void)RuntimeLightSet3D_UpdateFirstEnabledFromCompatibilityLight(&scene->lightSet,
                                                                             &scene->light);
            return;
        }
        scene->light.position = first_enabled->position;
        scene->light.radius = live_radius;
        scene->light.intensity = first_enabled->intensity;
        scene->light.falloffDistance = first_enabled->falloffDistance;
        scene->light.falloffMode = first_enabled->falloffMode;
        scene->hasLight = first_enabled->enabled;
        if (scene->hasLight) {
            (void)RuntimeLightSet3D_UpdateFirstEnabledFromCompatibilityLight(&scene->lightSet,
                                                                             &scene->light);
        }
        return;
    }

    if (runtime_native_3d_render_should_sample_authored_motion() &&
        RuntimeScene3DSampleAuthoredLight(normalized_t, &sampled_light)) {
        light = sampled_light;
        has_authored_light = true;
    } else if (scene->hasLight) {
        light = scene->light;
        has_authored_light = true;
    }
    if (!has_authored_light) {
        light.position = vec3(live_light_x, live_light_y, animSettings.lightHeight);
    }
    light.radius = (light.radius > 0.0) ? light.radius
                                        : runtime_native_3d_render_resolve_default_light_radius(scene);
    light.intensity = animSettings.lightIntensity;
    light.falloffDistance = animSettings.forwardDecay;
    light.falloffMode = animSettings.forwardFalloffMode;
    scene->light = light;
    scene->hasLight = true;
    (void)RuntimeLightSet3D_BuildFromCompatibilityLight(&scene->lightSet,
                                                        &scene->light,
                                                        scene->hasLight);
}

static bool runtime_native_3d_render_apply_light_timeline(
    RuntimeScene3D* scene,
    int frame_index) {
    TimelineLightMotionSample motion = {0};
    RuntimeSceneLightTimelineTarget target = {0};
    const RuntimeLightSource3D* first_enabled = NULL;
    size_t first_enabled_index = 0u;
    bool target_is_compatibility_light = false;
    TimelineStatus status;

    if (!scene) return false;
    status = RuntimeSceneLightTimelineInspectLast(
        (TimelineSample){frame_index, 0u, 1u}, &motion);
    if (status == TIMELINE_STATUS_TARGET_NOT_FOUND) return true;
    if (status != TIMELINE_STATUS_OK) return false;

    first_enabled = RuntimeLightSet3D_GetEnabled(&scene->lightSet, 0);
    if (first_enabled) {
        first_enabled_index = (size_t)(first_enabled - scene->lightSet.lights);
    }
    status = RuntimeSceneLightTimelineApplyMotion(
        scene->lightSet.lights,
        (size_t)scene->lightSet.lightCount,
        &motion,
        &target);
    if (status != TIMELINE_STATUS_OK) return false;

    target_is_compatibility_light = first_enabled &&
        target.light_index == first_enabled_index;
    if (target_is_compatibility_light) {
        const RuntimeLightSource3D* source =
            &scene->lightSet.lights[target.light_index];
        scene->light.position = source->position;
        scene->light.radius = source->radius;
        scene->light.intensity = source->intensity;
        scene->light.falloffDistance = source->falloffDistance;
        scene->light.falloffMode = source->falloffMode;
        scene->hasLight = source->enabled;
    }
    return true;
}

static void runtime_native_3d_render_apply_live_camera(RuntimeScene3D* scene,
                                                       double normalized_t) {
    RuntimeCamera3D camera = {0};
    RuntimeCamera3D sampled = {0};
    RuntimeSceneBridge3DScaffoldState scaffold = {0};
    bool has_authored_rotation = false;
    bool has_authored_pitch = false;
    if (!scene) return;

    if (scene->hasCamera) {
        camera = scene->camera;
    }
    camera.position = vec3(sceneSettings.camera.x, sceneSettings.camera.y, sceneSettings.cameraZ);
    camera.rotation = sceneSettings.camera.rotation;
    camera.zoom = (sceneSettings.camera.zoom > 0.0) ? sceneSettings.camera.zoom : 1.0;
    camera.nearPlane = (camera.nearPlane > 0.0) ? camera.nearPlane : 0.1;
    camera.lookPitch = 0.0;
    if (runtime_native_3d_render_should_sample_authored_motion()) {
        if (RuntimeScene3DSampleAuthoredCamera(normalized_t, &sampled)) {
            camera = sampled;
            camera.nearPlane = (camera.nearPlane > 0.0) ? camera.nearPlane : 0.1;
        }
        runtime_scene_bridge_get_last_3d_scaffold_state(&scaffold);
        has_authored_rotation = scaffold.has_camera_rotation_seed ||
                                runtime_native_3d_render_camera_path_has_authored_rotation();
        has_authored_pitch = scaffold.has_camera_pitch_seed ||
                             runtime_native_3d_render_camera_path_has_authored_pitch();
        runtime_native_3d_render_apply_inspection_camera_overrides(scene,
                                                                   &camera,
                                                                   has_authored_rotation,
                                                                   has_authored_pitch);
        if (!has_authored_rotation &&
            !has_authored_pitch &&
            !gRuntimeNative3DInspectionCameraLookAtEnabled &&
            !gRuntimeNative3DInspectionCameraPositionEnabled) {
            runtime_native_3d_render_apply_auto_look_at_scene(scene, &camera);
        }
    }

    scene->camera = camera;
    scene->hasCamera = true;
}

static bool runtime_native_3d_render_build_live_scene(RuntimeScene3D* scene,
                                                      int width,
                                                      int height,
                                                      double normalized_t,
                                                      int frame_index,
                                                      double live_light_x,
                                                      double live_light_y,
                                                      const RayEvaluatedSceneSnapshot *snapshot,
                                                      bool deferred_spectral_lighting,
                                                      bool read_only_audit) {
    RuntimeNative3DPreparedSceneCacheStats* stats =
        runtime_native_3d_prepared_scene_dataflow_stats();
    if (!scene) return false;
    const RayEvaluatedSceneSnapshot *rigid_shutter = snapshot && snapshot->rigid_shutter ? snapshot : NULL;
    if (!runtime_native_3d_prepared_scene_prepare_geometry(
            scene, normalized_t, rigid_shutter, read_only_audit)) {
        return false;
    }

    runtime_native_3d_render_apply_live_light(scene,
                                             live_light_x,
                                             live_light_y,
                                             normalized_t);
    if (!runtime_native_3d_render_apply_light_timeline(scene, frame_index)) {
        return false;
    }
    (void)width;
    (void)height;
    runtime_native_3d_render_apply_live_camera(scene, normalized_t);
    if (((scene->primitiveCount > 0 &&
          scene->triangleMesh.triangleCount > 0) ||
         scene->curveInstanceCount > 0) &&
        (scene->hasLight || deferred_spectral_lighting) &&
        scene->hasCamera) {
        if (stats->dataflowStatsEnabled) {
            stats->lastPrepareValid = true;
        }
        return true;
    }
    return false;
}

static RuntimeVolume3DSourceKind runtime_native_3d_render_map_volume_source_kind(
    int config_kind) {
    switch (config_kind) {
        case VOLUME_SOURCE_MANIFEST:
            return RUNTIME_VOLUME_3D_SOURCE_MANIFEST;
        case VOLUME_SOURCE_RAW_VF3D:
            return RUNTIME_VOLUME_3D_SOURCE_RAW_VF3D;
        case VOLUME_SOURCE_PACK:
            return RUNTIME_VOLUME_3D_SOURCE_PACK;
        case VOLUME_SOURCE_NONE:
        default:
            return RUNTIME_VOLUME_3D_SOURCE_NONE;
    }
}

static bool runtime_native_3d_render_attach_configured_volume(RuntimeScene3D* scene,
                                                              int frame_index,
                                                              const RayEvaluatedSceneSnapshot* evaluated) {
    RuntimeVolume3DSourceKind source_kind = RUNTIME_VOLUME_3D_SOURCE_NONE;
    char diagnostics[1024] = {0};

    if (!scene) return false;
    int attached=SceneAtmosphereRuntimeAttach(&scene->volume,animSettings.runtimeScenePath,
        frame_index,evaluated?&evaluated->frame:NULL,evaluated?&evaluated->simulation:NULL,diagnostics,sizeof(diagnostics));
    if(attached<0) {runtime_native_3d_prepare_frame_set_diag(diagnostics);return false;}
    if(attached>0) {scene->volume.grid.cellCentered=RuntimeVolume3DMaterial_GetTuning().cell_centered;return true;}

    scene->volume.affectsLighting = animSettings.volumeAffectsLighting;
    scene->volume.debugOverlayEnabled = animSettings.volumeDebugOverlayEnabled;
    if (!animSettings.volumeInteractionEnabled) {
        return true;
    }

    source_kind = runtime_native_3d_render_map_volume_source_kind(animSettings.volumeSourceKind);
    if (source_kind == RUNTIME_VOLUME_3D_SOURCE_NONE ||
        animSettings.volumeSourcePath[0] == '\0') {
        return false;
    }

    if (!fluid_volume_import_3d_load_source_at_frame(animSettings.volumeSourcePath,
                                                     source_kind,
                                                     frame_index,
                                                     &scene->volume,
                                                     diagnostics,
                                                     sizeof(diagnostics))) {
        runtime_native_3d_prepare_frame_set_diag(diagnostics[0] ? diagnostics
                                                                : "volume import failed");
        RuntimeVolumeAttachment3D_Reset(&scene->volume);
        return false;
    }

    scene->volume.grid.cellCentered = RuntimeVolume3DMaterial_GetTuning().cell_centered;
    scene->volume.affectsLighting = animSettings.volumeAffectsLighting;
    scene->volume.debugOverlayEnabled = animSettings.volumeDebugOverlayEnabled;
    return true;
}

static void runtime_native_3d_render_configure_water_surface_object(
    SceneObject* object,
    const RuntimeWaterSurfaceFrame* water) {
    /* Clear water has no surface color filter or implicit opaque mixture. */
    double water_transparency = 1.0;
    double water_ior = 1.333;
    double water_absorption_distance = 4.0;
    if (!object || !water) return;

    water_transparency = runtime_native_3d_render_clamp01(water_transparency);
    if (water->material.valid) {
        water_ior = fmax(1.0, fmin(4.0, water->material.ior));
        water_absorption_distance = fmax(water->material.absorption_distance_m, 1e-6);
    }

    snprintf(object->type, sizeof(object->type), "%s", "water_surface");
    object->x = water->sample_origin_x +
                (((double)water->grid_w - 1.0) * water->sample_spacing_x * 0.5);
    object->y = water->sample_origin_z +
                (((double)water->grid_d - 1.0) * water->sample_spacing_z * 0.5);
    object->z = water->surface_avg_y;
    object->scale = 1.0;
    object->color = SceneObjectPackRGBBytes(255u, 255u, 255u);
    object->opacity = 1.0;
    object->alpha = water_transparency;
    object->reflectivity = runtime_native_3d_water_material_or_default(
        water->material.reflectivity,
        kRuntimeNative3DWaterSurfaceReflectivity);
    object->roughness =
        water->material.valid && water->material.roughness_authored
            ? runtime_native_3d_water_material_or_default(
                  water->material.roughness,
                  kRuntimeNative3DWaterSurfaceRoughness)
            : kRuntimeNative3DWaterSurfaceRoughness;
    object->material_id = MATERIAL_PRESET_TRANSPARENT;
    SceneObjectSeedGlassTransportOverrideFromMaterial(object);
    object->glassTransmission = water_transparency;
    object->glassIor = water_ior;
    object->glassAbsorptionDistance = water_absorption_distance;
    object->glassThinWalled = false;
    object->dirty = false;
    object->guideOnly = false;
}

bool runtime_native_3d_render_object_id_is_water_volume(const char* object_id) {
    if (!object_id) return false;
    return strcmp(object_id, "water_surface") == 0 ||
           strcmp(object_id, "water_surface_placeholder") == 0;
}

static int runtime_native_3d_render_ensure_water_surface_object(
    const RuntimeWaterSurfaceFrame* water) {
    SceneObject* object = NULL;
    if (!water) return -1;
    if (water->closed_volume_boundary && !water->dynamic_volume_boundary &&
        water->boundary_shell_object_id[0]) {
        for (int i = 0; i < sceneSettings.objectCount && i < MAX_OBJECTS; ++i) {
            char object_id[RUNTIME_SCENE_3D_MAX_OBJECT_ID] = {0};
            if (runtime_scene_bridge_get_last_object_id_for_scene_index(
                    i,
                    object_id,
                    sizeof(object_id)) &&
                strcmp(object_id, water->boundary_shell_object_id) == 0) {
                runtime_native_3d_render_configure_water_surface_object(
                    &sceneSettings.sceneObjects[i],
                    water);
                return i;
            }
        }
        return -1;
    }
    for (int i = 0; i < sceneSettings.objectCount && i < MAX_OBJECTS; ++i) {
        if (strcmp(sceneSettings.sceneObjects[i].type, "water_surface") == 0) {
            runtime_native_3d_render_configure_water_surface_object(&sceneSettings.sceneObjects[i],
                                                                    water);
            return i;
        }
    }
    for (int i = 0; i < sceneSettings.objectCount && i < MAX_OBJECTS; ++i) {
        char object_id[RUNTIME_SCENE_3D_MAX_OBJECT_ID] = {0};
        if (runtime_scene_bridge_get_last_object_id_for_scene_index(
                i,
                object_id,
                sizeof(object_id)) &&
            runtime_native_3d_render_object_id_is_water_volume(object_id)) {
            runtime_native_3d_render_configure_water_surface_object(
                &sceneSettings.sceneObjects[i],
                water);
            return i;
        }
    }
    if (sceneSettings.objectCount < 0 || sceneSettings.objectCount >= MAX_OBJECTS) {
        return -1;
    }

    object = &sceneSettings.sceneObjects[sceneSettings.objectCount];
    memset(object, 0, sizeof(*object));
    runtime_native_3d_render_configure_water_surface_object(object, water);
    sceneSettings.objectCount += 1;
    return sceneSettings.objectCount - 1;
}

static bool runtime_native_3d_render_closed_water_shell_matches(
    const RuntimeScene3D* scene,
    int scene_object_index,
    const RuntimeWaterSurfaceFrame* water) {
    Vec3 bounds_min = vec3(0.0, 0.0, 0.0);
    Vec3 bounds_max = vec3(0.0, 0.0, 0.0);
    bool found = false;
    const double tolerance = 1.0e-5;
    double expected_max_x;
    double expected_max_y;

    if (!scene || !water || scene_object_index < 0 ||
        !water->closed_volume_boundary) {
        return false;
    }
    for (int i = 0; i < scene->triangleMesh.triangleCount; ++i) {
        const RuntimeTriangle3D* triangle = RUNTIME_FACE_AT(&scene->triangleMesh, i);
        const Vec3 points[3] = {triangle->p0, triangle->p1, triangle->p2};
        if (triangle->sceneObjectIndex != scene_object_index) continue;
        for (int point_i = 0; point_i < 3; ++point_i) {
            const Vec3 point = points[point_i];
            if (!found) {
                bounds_min = point;
                bounds_max = point;
                found = true;
            } else {
                bounds_min.x = fmin(bounds_min.x, point.x);
                bounds_min.y = fmin(bounds_min.y, point.y);
                bounds_min.z = fmin(bounds_min.z, point.z);
                bounds_max.x = fmax(bounds_max.x, point.x);
                bounds_max.y = fmax(bounds_max.y, point.y);
                bounds_max.z = fmax(bounds_max.z, point.z);
            }
        }
    }
    expected_max_x = water->sample_origin_x +
                     ((double)water->grid_w - 1.0) *
                         water->sample_spacing_x;
    expected_max_y = water->sample_origin_z +
                     ((double)water->grid_d - 1.0) *
                         water->sample_spacing_z;
    return found &&
           fabs(bounds_min.x - water->sample_origin_x) <= tolerance &&
           fabs(bounds_max.x - expected_max_x) <= tolerance &&
           fabs(bounds_min.y - water->sample_origin_z) <= tolerance &&
           fabs(bounds_max.y - expected_max_y) <= tolerance &&
           fabs(bounds_max.z - water->boundary_height_y) <= tolerance &&
           bounds_min.z < water->boundary_height_y - tolerance;
}

static bool runtime_native_3d_render_apply_water_surface_material(
    int scene_object_index,
    const RuntimeWaterSurfaceFrame* water) {
    RuntimeWaterMaterial3DOverride override = {0};
    if (scene_object_index < 0 || !water) {
        return false;
    }

    override.valid = true;
    override.ior = water->material.valid ? water->material.ior : 1.333;
    override.absorptionDistance =
        water->material.valid ? water->material.absorption_distance_m : 4.0;
    override.absorptionR = water->material.valid ? water->material.absorption_rgb[0]
                                                 : 0.10;
    override.absorptionG = water->material.valid ? water->material.absorption_rgb[1]
                                                 : 0.035;
    override.absorptionB = water->material.valid ? water->material.absorption_rgb[2]
                                                 : 0.015;
    override.reflectivity = runtime_native_3d_water_material_or_default(
        water->material.reflectivity,
        kRuntimeNative3DWaterSurfaceReflectivity);
    override.roughness =
        water->material.valid && water->material.roughness_authored
            ? runtime_native_3d_water_material_or_default(
                  water->material.roughness,
                  kRuntimeNative3DWaterSurfaceRoughness)
            : kRuntimeNative3DWaterSurfaceRoughness;
    return RuntimeWaterMaterial3D_Set(scene_object_index, &override);
}

static void runtime_native_3d_record_water_surface_accel_lifecycle(
    const RuntimeWaterSurfaceFrame* water,
    const RuntimeScene3D* scene,
    int first_triangle_index,
    int appended_triangle_count) {
    RuntimeDynamicGeometryAcceleration3DInput input = {0};
    RuntimeDynamicGeometryAcceleration3DClassification classification = {0};

    if (!water) return;
    input.water_surface_source_found = true;
    input.water_surface_loaded = water->valid;
    input.water_surface_frame_selection_built = true;
    input.water_surface_frame_selection_dynamic = false;
    input.water_surface_mesh_attached = appended_triangle_count > 0;
    input.water_surface_first_frame_index = water->frame_index;
    input.water_surface_last_frame_index = water->frame_index;
    input.water_surface_first_grid_w = water->grid_w;
    input.water_surface_first_grid_d = water->grid_d;
    input.water_surface_first_sample_count = water->sample_count;
    input.water_surface_last_grid_w = water->grid_w;
    input.water_surface_last_grid_d = water->grid_d;
    input.water_surface_last_sample_count = water->sample_count;
    input.water_surface_triangle_count = appended_triangle_count;

    RuntimeDynamicGeometryAcceleration3D_Classify(&input, &classification);
    (void)RuntimeDynamicGeometryAcceleration3D_RecordWaterSurfaceFrame(
        &classification,
        water->frame_index,
        appended_triangle_count);
    (void)RuntimeDynamicGeometryAcceleration3D_StoreWaterSurfaceMeshFromScene(
        scene,
        first_triangle_index,
        appended_triangle_count);
}

static bool runtime_native_3d_render_attach_configured_water_surface(RuntimeScene3D* scene,
                                                                     int frame_index,
                                                                     const TimelineEvaluationContext* context) {
    RuntimeWaterSurfaceFrame water = {0};
    RuntimeWaterBodyPrepare3DReport body_report = {0};
    RuntimeScene3DHeightfieldSurfaceDesc desc = {0};
    bool found = false;
    char diagnostics[1024] = {0};
    int scene_object_index = -1;
    int first_water_triangle_index = 0;
    int appended_triangle_count = 0;

    if (!scene) return false;
    RuntimeWaterBodyPrepare3D_ResetLastReport();
    char retained_path[4096];
    int retained=SceneAtmosphereRuntimeWater(animSettings.runtimeScenePath,context,retained_path,
        sizeof(retained_path),&frame_index,diagnostics,sizeof(diagnostics));
    if(retained<0) {runtime_native_3d_prepare_frame_set_diag(diagnostics);return false;}
    if(retained && !retained_path[0]) return true;
    if (!retained && (animSettings.volumeSourceKind != VOLUME_SOURCE_MANIFEST ||
        animSettings.volumeSourcePath[0] == '\0')) {
        return true;
    }

    RuntimeWaterSurfaceFrame_Init(&water);
    if (!RuntimeWaterSurfaceImport_LoadSourceAtFrame(retained?retained_path:animSettings.volumeSourcePath,
                                                     frame_index,
                                                     &water,
                                                     &found,
                                                     diagnostics,
                                                     sizeof(diagnostics))) {
        runtime_native_3d_prepare_frame_set_diag(diagnostics[0] ? diagnostics
                                                                : "water surface import failed");
        RuntimeWaterSurfaceFrame_Free(&water);
        return false;
    }
    if (!found) {
        RuntimeWaterSurfaceFrame_Free(&water);
        return true;
    }
    if(retained && water.frame_index!=(uint64_t)frame_index) {
        runtime_native_3d_prepare_frame_set_diag("Water manifest frame ID does not match the selected sidecar payload.");
        RuntimeWaterSurfaceFrame_Free(&water);return false;
    }

    scene_object_index = runtime_native_3d_render_ensure_water_surface_object(&water);
    if (scene_object_index < 0) {
        runtime_native_3d_prepare_frame_set_diag("water surface scene object unavailable");
        RuntimeWaterSurfaceFrame_Free(&water);
        return false;
    }
    if (!runtime_native_3d_render_apply_water_surface_material(scene_object_index, &water)) {
        runtime_native_3d_prepare_frame_set_diag("water surface material payload unavailable");
        RuntimeWaterSurfaceFrame_Free(&water);
        return false;
    }
    if (water.closed_volume_boundary && !water.dynamic_volume_boundary &&
        !water.water_body_boundary.present &&
        !runtime_native_3d_render_closed_water_shell_matches(
            scene, scene_object_index, &water)) {
        runtime_native_3d_prepare_frame_set_diag(
            "closed water surface shell bounds or identity mismatch");
        RuntimeWaterSurfaceFrame_Free(&water);
        return false;
    }

    if (!RuntimeTriangleMesh3D_MakeWritable(&scene->triangleMesh)) {
        RuntimeWaterSurfaceFrame_Free(&water);
        runtime_native_3d_prepare_frame_set_diag("cannot detach triangle storage for water");
        return false;
    }
    first_water_triangle_index = scene->triangleMesh.triangleCount;
    if (water.water_body_boundary.present) {
        if (!RuntimeWaterBodyPrepare3D_Append(scene,
                                             &water,
                                             scene_object_index,
                                             &body_report,
                                             diagnostics,
                                             sizeof(diagnostics))) {
            runtime_native_3d_prepare_frame_set_diag(
                diagnostics[0] ? diagnostics : "unified water body prepare failed");
            RuntimeWaterSurfaceFrame_Free(&water);
            return false;
        }
        appended_triangle_count = body_report.geometry.total_triangle_count;
        first_water_triangle_index = scene->triangleMesh.triangleCount - appended_triangle_count;
        runtime_native_3d_record_water_surface_accel_lifecycle(&water,
                                                               scene,
                                                               first_water_triangle_index,
                                                               appended_triangle_count);
        if (RuntimeRay3D_CurrentTraceRoute() == RUNTIME_RAY_3D_TRACE_ROUTE_TLAS_BLAS &&
            !RuntimeSceneAcceleration3D_RebuildTLASFromScene(scene)) {
            runtime_native_3d_prepare_frame_set_diagf(
                "unified water body TLAS rebuild failed: %s",
                RuntimeSceneAcceleration3D_LastDiagnostics());
            RuntimeWaterSurfaceFrame_Free(&water);
            return false;
        }
        RuntimeWaterSurfaceFrame_Free(&water);
        return true;
    }

    desc.object_id = "water_surface";
    desc.scene_object_index = scene_object_index;
    desc.grid_w = water.grid_w;
    desc.grid_d = water.grid_d;
    desc.heights_y = water.heights_y;
    desc.sample_origin_x = water.sample_origin_x;
    desc.sample_origin_z = water.sample_origin_z;
    desc.sample_spacing_x = water.sample_spacing_x;
    desc.sample_spacing_z = water.sample_spacing_z;
    desc.dry_height = water.surface_min_y;
    desc.dry_height_epsilon = 1e-6;
    desc.skip_dry_quads = true;
    desc.close_dry_perimeter =
        water.closed_volume_boundary && !water.dynamic_volume_boundary;
    desc.closed_perimeter_height = water.boundary_height_y;
    desc.extend_dry_perimeter_from_interior = water.dynamic_volume_boundary;
    desc.close_volume_to_bottom = water.dynamic_volume_boundary;
    desc.closed_volume_bottom_height = water.boundary_bottom_height_y;
    desc.two_sided = !water.closed_volume_boundary;
    desc.map_y_height_to_scene_z = true;

    if (!RuntimeScene3DBuilder_AppendHeightfieldSurface(scene,
                                                        &desc,
                                                        &appended_triangle_count)) {
        runtime_native_3d_prepare_frame_set_diag("water surface mesh append failed");
        RuntimeWaterSurfaceFrame_Free(&water);
        return false;
    }
    runtime_native_3d_record_water_surface_accel_lifecycle(&water,
                                                           scene,
                                                           first_water_triangle_index,
                                                           appended_triangle_count);

    RuntimeWaterSurfaceFrame_Free(&water);
    return true;
}

static bool runtime_native_3d_render_ensure_ready_bvh(RuntimeScene3D* scene) {
    RuntimeTriangleBVH3DBuildStats stats = {0};
    if (!scene || scene->triangleMesh.triangleCount <= 0) return false;
    if (!RuntimeTriangleMesh3D_HasReadyBVH(&scene->triangleMesh)) {
        if (!RuntimeTriangleMesh3D_BuildBVH(&scene->triangleMesh)) {
            runtime_native_3d_prepare_frame_set_diagf(
                "triangle BVH build failed: triangle_count=%d lower=%s",
                scene->triangleMesh.triangleCount,
                RuntimeTriangleMesh3D_BVHLastDiagnostics());
            return false;
        }
    }
    if (!RuntimeTriangleMesh3D_BVHBuildStats(&scene->triangleMesh, &stats) ||
        !stats.ready ||
        stats.nodeCount <= 0) {
        runtime_native_3d_prepare_frame_set_diagf(
            "triangle BVH unavailable after build: triangle_count=%d node_count=%d",
            stats.triangleCount,
            stats.nodeCount);
        return false;
    }
    return true;
}

static void runtime_native_3d_prepare_record_frame_bvh_stats(
    const RuntimeScene3D* scene,
    bool ready) {
    RuntimeNative3DPreparedSceneCacheStats* stats =
        runtime_native_3d_prepared_scene_dataflow_stats();
    RuntimeTriangleBVH3DBuildStats bvh_stats = {0};
    if (!stats || !stats->dataflowStatsEnabled) return;
    stats->lastFrameBVHReady = ready;
    stats->lastFrameBVHTriangleCount =
        scene ? scene->triangleMesh.triangleCount : 0;
    stats->lastFrameBVHNodeCount = 0;
    stats->lastFrameBVHTotalBytes = 0u;
    if (scene &&
        RuntimeTriangleMesh3D_BVHBuildStats(&scene->triangleMesh, &bvh_stats)) {
        stats->lastFrameBVHTriangleCount = bvh_stats.triangleCount;
        stats->lastFrameBVHNodeCount = bvh_stats.nodeCount;
        stats->lastFrameBVHTotalBytes = bvh_stats.totalBytes;
        stats->lastFrameBVHReady = bvh_stats.ready;
    }
}

static bool runtime_native_3d_prepare_try_skip_frame_bvh_for_tlas(
    const RuntimeScene3D* scene) {
    struct timespec bind_started_at = {0};
    RuntimeNative3DPreparedSceneCacheStats* stats =
        runtime_native_3d_prepared_scene_dataflow_stats();
    RuntimeRay3DTraceRoute route = RuntimeRay3D_CurrentTraceRoute();
    bool force_enabled = runtime_native_3d_env_truthy(
        kRuntimeNative3DFrameBVHSkipOnTLASEnv);
    bool default_disabled = runtime_native_3d_env_truthy(
        kRuntimeNative3DFrameBVHSkipDefaultDisableEnv);
    bool default_enabled =
        route == RUNTIME_RAY_3D_TRACE_ROUTE_TLAS_BLAS && !default_disabled;
    bool skip_enabled = force_enabled || default_enabled;
    bool tlas_ready = false;

    if (stats && stats->dataflowStatsEnabled) {
        stats->flattenedBVHSkipOnTLASEnabled = skip_enabled;
        stats->flattenedBVHSkipOnTLASDefaultEnabled = default_enabled;
        stats->flattenedBVHSkipOnTLASForceEnabled = force_enabled;
        stats->flattenedBVHSkipOnTLASDefaultDisabled = default_disabled;
        stats->lastFrameBVHRequired = true;
        stats->lastFrameBVHSkippedForTLAS = false;
        stats->lastTLASReadyForFrameBVHSkip = false;
        stats->lastFrameBVHSkipDecision =
            RUNTIME_NATIVE_3D_FRAME_BVH_SKIP_DECISION_NOT_REQUESTED;
    }
    if (route != RUNTIME_RAY_3D_TRACE_ROUTE_TLAS_BLAS) {
        if (stats && stats->dataflowStatsEnabled) {
            stats->lastFrameBVHSkipDecision =
                RUNTIME_NATIVE_3D_FRAME_BVH_SKIP_DECISION_ROUTE_REQUIRES_FLATTENED_BVH;
        }
        return false;
    }
    if (default_disabled && !force_enabled) {
        if (stats && stats->dataflowStatsEnabled) {
            stats->lastFrameBVHSkipDecision =
                RUNTIME_NATIVE_3D_FRAME_BVH_SKIP_DECISION_DISABLED_BY_ENV;
        }
        return false;
    }
    if (!skip_enabled) {
        return false;
    }

    (void)clock_gettime(CLOCK_MONOTONIC, &bind_started_at);
    tlas_ready = RuntimeSceneAcceleration3D_BindPreparedSceneForTracing(scene);
    if (stats && stats->dataflowStatsEnabled) {
        const double bind_ms =
            runtime_native_3d_prepare_elapsed_ms_since(&bind_started_at);
        stats->frameBVHTLASReadinessChecks += 1u;
        stats->frameBVHTLASReadinessBindMsTotal += bind_ms;
        stats->lastFrameBVHTLASReadinessBindMs = bind_ms;
        stats->lastTLASReadyForFrameBVHSkip = tlas_ready;
    }
    if (!tlas_ready) {
        if (stats && stats->dataflowStatsEnabled) {
            stats->lastFrameBVHSkipDecision =
                RUNTIME_NATIVE_3D_FRAME_BVH_SKIP_DECISION_TLAS_BIND_NOT_READY;
        }
        return false;
    }

    if (stats && stats->dataflowStatsEnabled) {
        stats->frameBVHSkipForTLASCalls += 1u;
        stats->lastFrameBVHRequired = false;
        stats->lastFrameBVHSkippedForTLAS = true;
        stats->lastFrameBVHSkipDecision =
            RUNTIME_NATIVE_3D_FRAME_BVH_SKIP_DECISION_SKIPPED_TLAS_READY;
        runtime_native_3d_prepare_record_frame_bvh_stats(scene, false);
    }
    return true;
}

static bool runtime_native_3d_prepare_ensure_frame_bvh(RuntimeScene3D* scene) {
    struct timespec ensure_started_at = {0};
    RuntimeNative3DPreparedSceneCacheStats* stats =
        runtime_native_3d_prepared_scene_dataflow_stats();
    bool had_ready_bvh = scene && RuntimeTriangleMesh3D_HasReadyBVH(&scene->triangleMesh);
    bool ok = false;

    (void)clock_gettime(CLOCK_MONOTONIC, &ensure_started_at);
    ok = runtime_native_3d_render_ensure_ready_bvh(scene);
    if (stats && stats->dataflowStatsEnabled) {
        const double ensure_ms =
            runtime_native_3d_prepare_elapsed_ms_since(&ensure_started_at);
        stats->frameBVHEnsureCalls += 1u;
        stats->frameBVHEnsureMsTotal += ensure_ms;
        stats->lastFrameBVHEnsureMs = ensure_ms;
        stats->lastFrameBVHRequired = true;
        if (had_ready_bvh) {
            stats->frameBVHAlreadyReadyCalls += 1u;
        } else if (ok) {
            stats->frameBVHBuildCalls += 1u;
        }
        runtime_native_3d_prepare_record_frame_bvh_stats(scene, ok);
    }
    return ok;
}

static bool runtime_native_3d_prepare_frame_internal(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    double normalized_t,
    int frame_index,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    RuntimeNative3DSceneMutationFn mutation,
    void* mutation_user_data, const RuntimeSpectralPencil *profile, bool read_only_audit);

bool RuntimeNative3DPrepareFrame(RuntimeNative3DPreparedFrame* out_frame,
                                 int width,
                                 int height,
                                 double normalized_t,
                                 double live_light_x,
                                 double live_light_y) {
    return RuntimeNative3DPrepareFrameWithSamplingAtFrameIndex(out_frame,
                                                               width,
                                                               height,
                                                               normalized_t,
                                                               0,
                                                               live_light_x,
                                                               live_light_y,
                                                               NULL);
}

bool RuntimeNative3DPrepareFrameAtFrameIndex(RuntimeNative3DPreparedFrame* out_frame,
                                             int width,
                                             int height,
                                             double normalized_t,
                                             int frame_index,
                                             double live_light_x,
                                             double live_light_y) {
    return RuntimeNative3DPrepareFrameWithSamplingAtFrameIndex(out_frame,
                                                               width,
                                                               height,
                                                               normalized_t,
                                                               frame_index,
                                                               live_light_x,
                                                               live_light_y,
                                                               NULL);
}

bool RuntimeNative3DPrepareFrameWithSampling(RuntimeNative3DPreparedFrame* out_frame,
                                             int width,
                                             int height,
                                             double normalized_t,
                                             double live_light_x,
                                             double live_light_y,
                                             const RuntimeNative3DSamplingContext* sampling) {
    return RuntimeNative3DPrepareFrameWithSamplingAtFrameIndex(out_frame,
                                                               width,
                                                               height,
                                                               normalized_t,
                                                               0,
                                                               live_light_x,
                                                               live_light_y,
                                                               sampling);
}

bool RuntimeNative3DPrepareFrameWithSamplingAtFrameIndex(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    double normalized_t,
    int frame_index,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling) {
    return runtime_native_3d_prepare_frame_internal(
        out_frame, width, height, normalized_t, frame_index,
        live_light_x, live_light_y, sampling, NULL, NULL, NULL, NULL, false);
}

bool RuntimeNative3DPrepareFrameWithSamplingForEvaluatedScene(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    const RuntimeNative3DSamplingContext* sampling) {
    int64_t frame_index = 0;
    if (!evaluated_scene ||
        RayEvaluatedSceneSnapshotValidate(evaluated_scene) !=
            TIMELINE_STATUS_OK) {
        runtime_native_3d_prepare_frame_set_diag(
            "evaluated scene snapshot is invalid");
        return false;
    }
    frame_index = evaluated_scene->frame.sample.absolute_frame;
    if (frame_index < 0 || frame_index > INT_MAX) {
        runtime_native_3d_prepare_frame_set_diag(
            "evaluated scene frame index is out of native range");
        return false;
    }
    return RuntimeNative3DPrepareFrameWithSamplingForEvaluatedSceneAndMutation(
        out_frame, width, height, evaluated_scene, sampling, NULL, NULL);
}

bool RuntimeNative3DPrepareFrameWithSamplingForEvaluatedSceneAndMutation(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    const RuntimeNative3DSamplingContext* sampling,
    RuntimeNative3DSceneMutationFn mutation,
    void* mutation_user_data) {
    return RuntimeNative3DPrepareEvaluatedFrameWithProfile(out_frame,width,height,evaluated_scene,
        sampling,mutation,mutation_user_data,NULL);
}

static bool prepare_evaluated_frame(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    const RuntimeNative3DSamplingContext* sampling,
    RuntimeNative3DSceneMutationFn mutation,
    void* mutation_user_data, const RuntimeSpectralPencil *profile, bool read_only_audit) {
    int64_t frame_index = 0;
    if (!evaluated_scene ||
        RayEvaluatedSceneSnapshotValidate(evaluated_scene) !=
            TIMELINE_STATUS_OK) {
        runtime_native_3d_prepare_frame_set_diag(
            "evaluated scene snapshot is invalid");
        return false;
    }
    RayEvaluatedSceneSnapshot viewport_snapshot;
    if(!RayEvaluatedSceneBindViewport(evaluated_scene,width,height,&viewport_snapshot)) {
        runtime_native_3d_prepare_frame_set_diag("evaluated event camera viewport is invalid or narrower than its framing contract");return false;
    }
    evaluated_scene=&viewport_snapshot;
    frame_index = evaluated_scene->frame.sample.absolute_frame;
    if (frame_index < 0 || frame_index > INT_MAX) {
        runtime_native_3d_prepare_frame_set_diag(
            "evaluated scene frame index is out of native range");
        return false;
    }
    return runtime_native_3d_prepare_frame_internal(
        out_frame, width, height, evaluated_scene->frame.normalized_t,
        (int)frame_index, evaluated_scene->light.position.x,
        evaluated_scene->light.position.y, sampling, evaluated_scene,
        mutation, mutation_user_data, profile, read_only_audit);
}

bool RuntimeNative3DPrepareEvaluatedFrameWithProfile(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    const RuntimeNative3DSamplingContext* sampling,
    RuntimeNative3DSceneMutationFn mutation,
    void* mutation_user_data, const RuntimeSpectralPencil *profile) {
    return prepare_evaluated_frame(out_frame, width, height, evaluated_scene, sampling,
                                   mutation, mutation_user_data, profile, false);
}

bool RuntimeNative3DPrepareReadOnlyAudit(
    RuntimeNative3DPreparedFrame* out_frame, int width, int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene) {
    return prepare_evaluated_frame(out_frame, width, height, evaluated_scene, NULL,
                                   NULL, NULL, NULL, true);
}

static bool runtime_native_3d_prepare_frame_internal(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    double normalized_t,
    int frame_index,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    RuntimeNative3DSceneMutationFn mutation,
    void* mutation_user_data, const RuntimeSpectralPencil *profile, bool read_only_audit) {
    RuntimeNative3DPreparedFrame frame = {0};
    struct timespec caustic_prep_started_at = {0};
    const bool spectral = animSettings.integratorMode3D == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;

    runtime_native_3d_prepare_frame_set_diag("ok");
    if (!out_frame || width <= 0 || height <= 0) return false;
    RuntimeWaterMaterial3D_ClearAll();

    RuntimeNative3DTileOccupancy_Init(&frame.tileOccupancy);
    RuntimeScene3D_Init(&frame.scene);
    RuntimeCausticVolumeCache3D_Init(&frame.causticVolumeCache);
    RuntimeCausticSurfaceCache3D_Init(&frame.causticSurfaceCache);
    if (!runtime_native_3d_render_build_live_scene(&frame.scene,
                                                   width,
                                                   height,
                                                   normalized_t,
                                                   frame_index,
                                                   live_light_x,
                                                   live_light_y, evaluated_scene, spectral,
                                                   read_only_audit && !mutation && !spectral &&
                                                   !evaluated_scene->rigid_shutter &&
                                                   animSettings.integratorMode3D == RAY_TRACING_3D_INTEGRATOR_DIRECT_LIGHT &&
                                                   RuntimeRay3D_CurrentTraceRoute() == RUNTIME_RAY_3D_TRACE_ROUTE_TLAS_BLAS)) {
        runtime_native_3d_prepare_frame_set_diagf(
            "build_live_scene failed: primitive_count=%d triangle_count=%d has_light=%s has_camera=%s builder=%s",
            frame.scene.primitiveCount,
            frame.scene.triangleMesh.triangleCount,
            frame.scene.hasLight ? "true" : "false",
            frame.scene.hasCamera ? "true" : "false",
            RuntimeScene3DBuilder_LastDiagnostics());
        RuntimeScene3D_Free(&frame.scene);
        return false;
    }
    if (mutation) {
        char mutation_diagnostics[1024] = {0};
        if (!mutation(&frame.scene, mutation_user_data, mutation_diagnostics,
                      sizeof(mutation_diagnostics))) {
            runtime_native_3d_prepare_frame_set_diagf(
                "request-local scene mutation failed: %s",
                mutation_diagnostics[0] ? mutation_diagnostics : "unknown");
            RuntimeScene3D_Free(&frame.scene);
            return false;
        }
    }
    if (evaluated_scene &&
        !RuntimeEvaluatedScene3DApplyWithDeferredLighting(&frame.scene, evaluated_scene, spectral)) {
        runtime_native_3d_prepare_frame_set_diag(
            "evaluated scene application failed");
        RuntimeScene3D_Free(&frame.scene);
        return false;
    }
    if (!read_only_audit) {
        RuntimeCameraProjector3D detail_view;
        if(RuntimeCameraProjector3D_Build(&frame.scene.camera,width,height,&detail_view))
            RuntimeSurfaceCameraDetailProject(&detail_view,frame.scene.camera.zoom);
    }
    if (!runtime_native_3d_render_attach_configured_volume(&frame.scene, frame_index,
        evaluated_scene)) {
        char previous_diagnostics[4096];
        snprintf(previous_diagnostics,
                 sizeof(previous_diagnostics),
                 "%s",
                 RuntimeNative3DPrepareFrameLastDiagnostics());
        runtime_native_3d_prepare_frame_set_diagf(
            "attach_configured_volume failed: %s | volume_enabled=%s source_kind=%d source_path=%s frame_index=%d",
            previous_diagnostics,
            animSettings.volumeInteractionEnabled ? "true" : "false",
            animSettings.volumeSourceKind,
            animSettings.volumeSourcePath,
            frame_index);
        RuntimeScene3D_Free(&frame.scene);
        return false;
    }
    if (!runtime_native_3d_render_attach_configured_water_surface(&frame.scene, frame_index,
        evaluated_scene?&evaluated_scene->frame:NULL)) {
        char previous_diagnostics[4096];
        snprintf(previous_diagnostics,
                 sizeof(previous_diagnostics),
                 "%s",
                 RuntimeNative3DPrepareFrameLastDiagnostics());
        runtime_native_3d_prepare_frame_set_diagf(
            "attach_configured_water_surface failed: %s | volume_enabled=%s source_kind=%d source_path=%s frame_index=%d",
            previous_diagnostics,
            animSettings.volumeInteractionEnabled ? "true" : "false",
            animSettings.volumeSourceKind,
            animSettings.volumeSourcePath,
            frame_index);
        RuntimeScene3D_Free(&frame.scene);
        return false;
    }
    char cache_diagnostics[512];
    if(!SceneAtmosphereRuntimeSnapshotMatches(animSettings.runtimeScenePath,evaluated_scene,cache_diagnostics,sizeof(cache_diagnostics))) {
        runtime_native_3d_prepare_frame_set_diag(cache_diagnostics);RuntimeScene3D_Free(&frame.scene);return false;
    }
    RuntimeVolume3D_CaptureOptics(&frame.scene.volume);
    frame.physicalAtmosphere=frame.scene.volume.enabled && frame.scene.volume.affectsLighting &&
        frame.scene.volume.optics.material.physical_smoke;
    if(frame.physicalAtmosphere &&
       (RuntimeCausticBootstrap3D_RequestState().mode!=RUNTIME_CAUSTIC_MODE_OFF ||
        RuntimeCausticTransport3D_RequestState().mode!=RUNTIME_CAUSTIC_MODE_OFF ||
        runtime_native_3d_prepare_photon_volume_requested())) {
        runtime_native_3d_prepare_frame_set_diag("Saved physical atmosphere requires caustics off.");
        RuntimeNative3DPreparedFrame_Free(&frame);return false;
    }
    if(frame.scene.volume.enabled && !RuntimeVolume3D_PlacementIsIdentity(&frame.scene.volume) &&
       runtime_native_3d_prepare_photon_volume_requested()) {
        runtime_native_3d_prepare_frame_set_diag("Moved/scaled atmosphere supports regular volume rendering and bootstrap/lens-transport caches; photon-volume caches require identity placement. Disable photon-volume caustics or restore volume placement.");
        RuntimeScene3D_Free(&frame.scene);return false;
    }
    if (frame.scene.studioGlassPreview) {
        /* Empty tiles still see the direction-dependent studio environment.
         * The scheduler's flat background clear cannot represent these rays. */
        frame.tileOccupancyConservativeAllTiles = true;
        char reason[512]={0};
        if (!RuntimeStudioPreview_Admit(&frame.scene,reason,sizeof(reason))) {
            runtime_native_3d_prepare_frame_set_diagf("glass_studio: %s",reason);
            RuntimeScene3D_Free(&frame.scene);
            return false;
        }
        for (int i=0;i<frame.scene.primitiveCount;++i) {
            const RuntimePrimitive3D *p=&frame.scene.primitives[i];
            if (p->kind!=RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH || !(p->shape.meshTransform.studioRadius>0)) continue;
            if (RuntimeRay3D_CurrentTraceRoute()!=RUNTIME_RAY_3D_TRACE_ROUTE_TLAS_BLAS ||
                !RuntimeSceneAcceleration3D_RebuildPreparedFromSceneAndMeshAssets(
                    &frame.scene,ray_tracing_runtime_mesh_assets_last()) ||
                !RuntimeSceneAcceleration3D_BindPreparedSceneForTracing(&frame.scene)) {
                runtime_native_3d_prepare_frame_set_diag("studio_spheres requires native TLAS tracing, omit sphere overrides");
                RuntimeScene3D_Free(&frame.scene);
                return false;
            }
            break;
        }
    }
    if (!runtime_native_3d_prepare_try_skip_frame_bvh_for_tlas(&frame.scene) &&
        !runtime_native_3d_prepare_ensure_frame_bvh(&frame.scene)) {
        runtime_native_3d_prepare_frame_set_diagf(
            "frame BVH preparation failed: %s",
            RuntimeTriangleMesh3D_BVHLastDiagnostics());
        RuntimeScene3D_Free(&frame.scene);
        return false;
    }
    RuntimeScene3D_RefreshCapabilities(&frame.scene);
    (void)clock_gettime(CLOCK_MONOTONIC, &caustic_prep_started_at);
    if (animSettings.integratorMode3D != RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL) {
        frame.causticSidecarProbeValid =
            RuntimeDisneyV2_3D_BuildCausticSidecarProbe(&frame.scene,
                                                        &frame.causticSidecarProbe);
        if (!RuntimeCausticTransport3D_PopulateCaches(&frame.scene,
                                                      &frame.causticVolumeCache,
                                                      &frame.causticSurfaceCache,
                                                      &frame.causticTransportDiagnostics)) {
            (void)RuntimeCausticBootstrap3D_PopulateAnalyticVolumeCache(
                &frame.scene,
                &frame.causticVolumeCache,
                &frame.causticBootstrapDiagnostics);
        }
        runtime_native_3d_prepare_populate_photon_render_prep(&frame);
    }
    frame.causticCachePrepMs =
        runtime_native_3d_prepare_elapsed_ms_since(&caustic_prep_started_at);

    if (!RuntimeCameraProjector3D_Build(&frame.scene.camera, width, height, &frame.projector)) {
        runtime_native_3d_prepare_frame_set_diagf(
            "camera_projector_build failed: camera_pos=(%.6f,%.6f,%.6f) rotation=%.6f lookPitch=%.6f zoom=%.6f near=%.6f viewport=%dx%d",
            frame.scene.camera.position.x,
            frame.scene.camera.position.y,
            frame.scene.camera.position.z,
            frame.scene.camera.rotation,
            frame.scene.camera.lookPitch,
            frame.scene.camera.zoom,
            frame.scene.camera.nearPlane,
            width,
            height);
        RuntimeCausticVolumeCache3D_Free(&frame.causticVolumeCache);
        RuntimeCausticSurfaceCache3D_Free(&frame.causticSurfaceCache);
        RuntimeScene3D_Free(&frame.scene);
        return false;
    }

    frame.width = width;
    frame.height = height;
    if (sampling) {
        frame.sampling = *sampling;
    }
    frame.sampling.cameraSequenceSeed = frame.sampling.sampleSequence - frame.sampling.temporalSubpassIndex;
    frame.sampling.cameraPixelSampler = RuntimeNative3DSampling_ResolveCameraSampler(
        frame.sampling.cameraPixelSampler);
    if (evaluated_scene) {
        frame.evaluatedSceneBound = true;
        frame.evaluatedScene = *evaluated_scene;
    }
    frame.valid = true;
    *out_frame = frame;
    out_frame->traceScene = &out_frame->scene;
    runtime_native_3d_prepare_bind_scene_for_frame(&out_frame->scene, true);
    if (spectral) {
        char diag[256]="V3 transport preparation failed";
        bool ok=RuntimeSpectralTransport_Prepare(out_frame,profile,
            animSettings.sceneSource==SCENE_SOURCE_RUNTIME_SCENE?animSettings.runtimeScenePath:NULL,
            animSettings.interactiveMode && !animSettings.deepRenderMode?RUNTIME_SPECTRAL_PREVIEW:RUNTIME_SPECTRAL_FINAL,diag,sizeof(diag));
        if (!ok) {
            runtime_native_3d_prepare_frame_set_diag(diag);
            RuntimeNative3DPreparedFrame_Free(out_frame);
            return false;
        }
    }
    return true;
}
