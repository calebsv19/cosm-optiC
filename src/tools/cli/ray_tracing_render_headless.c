#include "render/runtime_mesh_blas_cache_3d.h"
#include "render/runtime_native_3d_prepare_cache.h"
#include "import/particle_recording.h"
#include "import/runtime_mesh_asset_loader.h"
#include "render/runtime_spectral_transport.h"
#include "tools/ray_tracing_headless_spectral.h"
#include "tools/ray_tracing_headless_shutter.h"
#include "render/runtime_surface_graph.h"
#include "animation/sequence_frame_receipt.h"
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "render/runtime_spectral_rows.h"
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app/agent_render_request_internal.h"

#include "app/evaluated_scene_service.h"
#include "app/scene_atmosphere_runtime.h"
#include "app/ray_tracing_sha256.h"
#include "app/ray_tracing_temporal_checkpoint.h"
#include "config/config_file_io.h"
#include "app/animation.h"
#include "config/config_manager.h"
#include "material/material_manager.h"
#include "import/runtime_scene_bridge.h"
#include "render/integrators/integrator_common.h"
#include "render/pipeline/ray_tracing2_native3d_overlay.h"
#include "render/ray_tracing_mode_backend.h"
#include "render/runtime_native_3d_adaptive_sampling.h"
#include "render/runtime_native_3d_render.h"
#include "render/runtime_native_3d_tile_scheduler.h"
#include "render/runtime_disney_v2_caustic_sidecar_3d.h"
#include "render/runtime_caustic_bootstrap_3d.h"
#include "render/runtime_caustic_transport_3d.h"
#include "render/runtime_caustic_transport_debug_3d.h"
#include "render/runtime_render_trace_cost_ledger_3d.h"
#include "render/runtime_light_radiometry_3d.h"
#include "render/runtime_volume_3d_debug.h"
#include "render/runtime_volume_3d_integrate.h"
#include "render/runtime_volume_3d_scatter.h"
#include "tools/ray_tracing_render_headless_internal.h"
#include "tools/ray_tracing_render_headless_photon_capture.h"

static bool studio_preview(RuntimeScene3D *scene,void *data,char *diag,size_t size) {
    const RayTracingAgentRenderRequest *request=data;
    if (!request || request->has_compound_scene_ingestion_path) {
        snprintf(diag,size,"glass_studio requires a single native scene");
        return false;
    }
    if (request->studio_spheres_json[0]) {
        json_object *spheres=json_tokener_parse(request->studio_spheres_json);
        if (!spheres) return false;
        json_object_object_foreach(spheres,id,radius) {
            int matches=0;
            for (int i=0;i<scene->primitiveCount;++i) {
                RuntimePrimitive3D *p=&scene->primitives[i];
                if (strcmp(p->source.objectId,id) || p->kind!=RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH) continue;
                p->shape.meshTransform.studioRadius=json_object_get_double(radius);
                ++matches;
            }
            if (matches!=1) {
                snprintf(diag,size,"studio_spheres: %s requires exactly one mesh instance",id);
                json_object_put(spheres);
                return false;
            }
        }
        json_object_put(spheres);
    }
    scene->studioGlassPreview=true;
    scene->studioEnvironment=request->studio_environment;
    scene->studioShadowMode=request->studio_shadow_mode;
    scene->studioExposureEV=request->studio_exposure_ev;
    scene->studioCardGain=request->studio_card_gain;
    return true;
}

static void ray_tracing_headless_note_registered_lights(
    RayTracingHeadlessPreflight *preflight,
    const RuntimeNative3DPreparedFrame *frame) {
    if (!preflight || !frame) return;
    preflight->registered_light_count = frame->scene.lightSet.lightCount;
    preflight->registered_enabled_light_count = frame->scene.lightSet.enabledCount;
    for (int i = 0; i < frame->scene.lightSet.lightCount; ++i) {
        const RuntimeLightSource3D* source = &frame->scene.lightSet.lights[i];
        RuntimeLightRadiometry3DEvaluation radiometry = {0};
        const bool physical_radiometry =
            RuntimeLightRadiometry3D_Evaluate(source, &radiometry);
        if (i == 0) {
            preflight->registered_light_first_position_x = source->position.x;
            preflight->registered_light_first_position_y = source->position.y;
            preflight->registered_light_first_position_z = source->position.z;
            preflight->registered_light_first_radius = source->radius;
            preflight->registered_light_first_intensity = source->intensity;
            preflight->registered_light_first_radiance = source->radiance;
            preflight->registered_light_first_total_power_r =
                radiometry.totalEmittedPower.x;
            preflight->registered_light_first_total_power_g =
                radiometry.totalEmittedPower.y;
            preflight->registered_light_first_total_power_b =
                radiometry.totalEmittedPower.z;
            preflight->registered_light_first_color_r = source->color.x;
            preflight->registered_light_first_color_g = source->color.y;
            preflight->registered_light_first_color_b = source->color.z;
        }
        switch (source->kind) {
            case RUNTIME_LIGHT_SOURCE_3D_KIND_SPHERE:
                preflight->registered_light_sphere_count += 1;
                break;
            case RUNTIME_LIGHT_SOURCE_3D_KIND_DISK:
                preflight->registered_light_disk_count += 1;
                break;
            case RUNTIME_LIGHT_SOURCE_3D_KIND_RECT:
                preflight->registered_light_rect_count += 1;
                break;
            case RUNTIME_LIGHT_SOURCE_3D_KIND_MESH_EMISSIVE:
                preflight->registered_light_mesh_emissive_count += 1;
                break;
            case RUNTIME_LIGHT_SOURCE_3D_KIND_POINT:
            default:
                preflight->registered_light_point_count += 1;
                break;
        }
        switch (source->origin) {
            case RUNTIME_LIGHT_SOURCE_3D_ORIGIN_COMPAT_SCENE_LIGHT:
                preflight->registered_light_compatibility_count += 1;
                break;
            case RUNTIME_LIGHT_SOURCE_3D_ORIGIN_MATERIAL_EMITTER:
                preflight->registered_light_material_emitter_count += 1;
                if (source->enabled) {
                    preflight->registered_light_material_emitter_enabled_count += 1;
                }
                break;
            case RUNTIME_LIGHT_SOURCE_3D_ORIGIN_AUTHORED_LIGHT:
            default:
                preflight->registered_light_authored_count += 1;
                break;
        }
        switch (source->emissionProfile) {
            case RUNTIME_LIGHT_SOURCE_3D_EMISSION_ONE_SIDED:
                preflight->registered_light_emission_one_sided_count += 1;
                break;
            case RUNTIME_LIGHT_SOURCE_3D_EMISSION_TWO_SIDED:
                preflight->registered_light_emission_two_sided_count += 1;
                break;
            case RUNTIME_LIGHT_SOURCE_3D_EMISSION_OMNI:
            default:
                preflight->registered_light_emission_omni_count += 1;
                break;
        }
        if (physical_radiometry) {
            preflight->registered_light_radiometry_lambertian_count += 1;
        } else {
            preflight->registered_light_radiometry_legacy_count += 1;
        }
        if (source->meshAreaSamplerOnly) {
            preflight->registered_light_mesh_area_sampler_only_count += 1;
        }
        preflight->registered_light_emissive_candidate_count +=
            source->emissiveCandidateCount;
        preflight->registered_light_emissive_area += source->emissiveArea;
        preflight->registered_light_emissive_weight += source->emissiveWeight;
        if (source->emissiveProxyRadius >
            preflight->registered_light_emissive_proxy_radius_max) {
            preflight->registered_light_emissive_proxy_radius_max =
                source->emissiveProxyRadius;
        }
    }
}

static void ray_tracing_headless_note_evaluated_scene(
    RayTracingHeadlessPreflight* preflight,
    const RayEvaluatedSceneSnapshot* snapshot,
    bool first_sample) {
    if (!preflight || !snapshot ||
        RayEvaluatedSceneSnapshotValidate(snapshot) != TIMELINE_STATUS_OK) {
        return;
    }
    preflight->evaluated_scene_bound = true;
    preflight->evaluated_camera = snapshot->camera;
    preflight->evaluated_simulation = snapshot->simulation;
    preflight->evaluated_light = snapshot->light;
    preflight->evaluated_object_count = snapshot->object_transform_count;
    memcpy(preflight->evaluated_objects,snapshot->object_transforms,snapshot->object_transform_count*sizeof(snapshot->object_transforms[0]));
    preflight->evaluated_scene_source = (int)snapshot->source;
    if (first_sample) {
        preflight->evaluated_scene_first_frame =
            snapshot->frame.sample.absolute_frame;
    }
    preflight->evaluated_scene_last_frame =
        snapshot->frame.sample.absolute_frame;
    preflight->evaluated_scene_scene_revision =
        snapshot->identity.scene_revision;
    preflight->evaluated_scene_timeline_revision =
        snapshot->identity.timeline_revision;
    snprintf(preflight->evaluated_scene_light_id,
             sizeof(preflight->evaluated_scene_light_id),
             "%s",
             snapshot->light.runtime_light_id);
}

static int run_preflight(const RayTracingAgentRenderRequest *request,
                         RayTracingHeadlessPreflight *out_preflight,
                         const char *job_status_path,
                         const char *job_id,
                         const char *request_path) {
    RuntimeNative3DPreparedFrame frame = {0};
    RayTracingHeadlessCompoundIngestion compound_ingestion;
    RayEvaluatedSceneServiceResult evaluated_scene = {0};
    TimelineSample evaluated_sample = {
        .absolute_frame = request ? request->start_frame : 0,
        .subframe_numerator = request ? request->recorded_numerator : 0,
        .subframe_denominator = request && request->recorded_denominator ? request->recorded_denominator : 1
    };
    RayTracingHeadlessPreflight preflight = {0};
    struct timespec preflight_started_at = {0};
    struct timespec stage_started_at = {0};
    char progress_diag[256] = {0};

    if (!request || !out_preflight) return 2;
    ray_tracing_headless_compound_ingestion_init(&compound_ingestion);
    (void)clock_gettime(CLOCK_MONOTONIC, &preflight_started_at);
    ray_tracing_runtime_mesh_assets_timing_reset();
    RuntimeScene3DBuilder_TimingReset();
    RuntimeDynamicGeometryAcceleration3D_ResetWaterCacheLifecycle();
    preflight.scene_acceleration_stats =
        RuntimeSceneAcceleration3DDiagnostics_Disabled();
    preflight.request_loaded = true;
    preflight.object_audit_enabled = request->object_audit_enabled;
    snprintf(preflight.diagnostics, sizeof(preflight.diagnostics), "ok");
    ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                  request,
                                  "loading_settings",
                                  request->start_frame,
                                  0,
                                  0,
                                  0,
                                  request->temporal_frames,
                                  0u,
                                  0u,
                                  0.0,
                                  -1.0,
                                  "running",
                                  "loading runtime settings",
                                  job_status_path,
                                  job_id,
                                  request_path,
                                  -1);

    const bool spectral = request->integrator_3d == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
    if (spectral && !RayTracingHeadlessSpectral_SceneSupported(
                        request->runtime_scene_path, &request->spectral)) {
        snprintf(preflight.diagnostics, sizeof(preflight.diagnostics),
                 "spectral V3 requires a meter-scale static scene with supported glass and matte receivers, and compatible material authoring");
        *out_preflight = preflight;
        return 3;
    }
    LoadAllSettings();
    const char *slots = getenv("RAY_TRACING_PINNED_MATERIAL_COUNT");
    if (slots) {
        char *end = NULL;
        long count = strtol(slots, &end, 10);
        if (*end || count < 1 || count > MAX_MATERIALS ||
            !MaterialManagerAppendPinnedSlots((int)count)) {
            snprintf(preflight.diagnostics, sizeof(preflight.diagnostics),
                     "failed to load pinned material slots");
            *out_preflight = preflight;
            return 3;
        }
        printf("INFO: Loaded %ld pinned material slots\n", count);
    }
    animSettings.spaceMode = SPACE_MODE_3D;
    animSettings.interactiveMode = false;
    animSettings.integratorMode3D = spectral ? (RayTracingHeadlessSpectral_IsOrdinary(request)?RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL:RAY_TRACING_3D_INTEGRATOR_DIRECT_LIGHT)
                                                          : (int)request->integrator_3d;
    animSettings.temporalFrames3D = request->temporal_frames;
    if (request->has_tiled_renderer_override) {
        animSettings.useTiledRenderer = request->tiled_renderer_override;
    }
    if (request->has_tile_size_override) {
        animSettings.tileSize = ClampTileSize(request->tile_size_override);
    }
    RuntimeNative3DAdaptiveSampling_SetRuntimeOverride(request->has_adaptive_sampling_override,
                                                       request->adaptive_sampling_enabled_override);
    if (request->has_denoise_enabled_override) {
        animSettings.disneyDenoiseEnabled = request->denoise_enabled_override;
    }
    preflight.denoise_enabled = animSettings.disneyDenoiseEnabled;
    sceneSettings.windowWidth = request->width;
    sceneSettings.windowHeight = request->height;
    animSettings.startFrameIndex = request->start_frame;
    animSettings.framesForTravel =
        request->start_frame > 0 &&
                request->start_frame <= INT_MAX - request->frame_count
            ? request->start_frame + request->frame_count
            : request->frame_count;

    ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                  request,
                                  "applying_runtime_scene",
                                  request->start_frame,
                                  0,
                                  0,
                                  0,
                                  request->temporal_frames,
                                  0u,
                                  0u,
                                  ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                  -1.0,
                                  "running",
                                  "applying runtime scene",
                                  job_status_path,
                                  job_id,
                                  request_path,
                                  -1);
    (void)clock_gettime(CLOCK_MONOTONIC, &stage_started_at);
    preflight.scene_applied =
        AnimationSelectSceneSource(SCENE_SOURCE_RUNTIME_SCENE,
                                   request->runtime_scene_path,
                                   true);
    runtime_scene_motion_bridge_get_last_summary(&preflight.object_motion_summary);
    preflight.light_timeline_sampled =
        RuntimeSceneLightTimelineInspectLast(
            evaluated_sample,
            &preflight.light_timeline_sample) == TIMELINE_STATUS_OK;
    preflight.runtime_scene_apply_ms = ray_tracing_elapsed_ms_since(&stage_started_at);
    ray_tracing_runtime_mesh_assets_timing_snapshot(&preflight.mesh_asset_timing_stats);
    (void)clock_gettime(CLOCK_MONOTONIC, &stage_started_at);
    bool scene_validated = runtime_scene_bridge_preflight_file(
        request->runtime_scene_path, &preflight.scene_summary);
    preflight.runtime_scene_preflight_ms = ray_tracing_elapsed_ms_since(&stage_started_at);
    if (!preflight.scene_applied || (request->recorded_denominator && !ParticleRecordingActive())) {
        snprintf(preflight.diagnostics,
                 sizeof(preflight.diagnostics),
                 "failed to apply runtime scene%s%s",
                 scene_validated ? "" : ": ",
                 scene_validated ? "" : preflight.scene_summary.diagnostics);
        ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                      request,
                                      "failed",
                                      request->start_frame,
                                      0,
                                      0,
                                      0,
                                      request->temporal_frames,
                                      0u,
                                      0u,
                                      0.0,
                                      -1.0,
                                      "failed",
                                      preflight.diagnostics,
                                      job_status_path,
                                      job_id,
                                      request_path,
                                      3);
        *out_preflight = preflight;
        return 3;
    }
    snprintf(progress_diag,
             sizeof(progress_diag),
             "runtime scene applied (%d objects, %d materials)",
             preflight.scene_summary.object_count,
             preflight.scene_summary.material_count);
    ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                  request,
                                  "runtime_scene_applied",
                                  request->start_frame,
                                  0,
                                  0,
                                  0,
                                  request->temporal_frames,
                                  0u,
                                  0u,
                                  ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                  -1.0,
                                  "running",
                                  progress_diag,
                                  job_status_path,
                                  job_id,
                                  request_path,
                                  -1);
    const SceneAtmosphereAttachment* saved_atmosphere=SceneAtmosphereRuntimeRead();
    if(saved_atmosphere->present && saved_atmosphere->optics.present &&
       (request->has_smoke_optics || request->has_volume_sampling_layout ||
        request->has_volume_density_scale_override || request->has_volume_density_gamma_override ||
        request->has_volume_absorption_gain_override || request->has_volume_opacity_clamp_override ||
        request->has_volume_scatter_gain_override || request->has_volume_tint_override || request->has_volume_albedo_override ||
        request->has_volume_step_scale_override)) {
        snprintf(preflight.diagnostics,sizeof(preflight.diagnostics),"Saved atmosphere optics own sampling and appearance; remove request optical overrides.");
        *out_preflight=preflight;return 4;
    }
    if(saved_atmosphere->present && saved_atmosphere->enabled && saved_atmosphere->visible &&
       saved_atmosphere->optics.present && saved_atmosphere->optics.physical &&
       ((request->integrator_3d!=RAY_TRACING_3D_INTEGRATOR_DIRECT_LIGHT &&
         request->integrator_3d!=RAY_TRACING_3D_INTEGRATOR_DISNEY_V2) ||
        request->caustic_settings.mode!=RUNTIME_CAUSTIC_MODE_OFF || request->caustic_sidecar_enabled ||
        request->caustic_photon_integration_settings.renderContributionEnabled)) {
        snprintf(preflight.diagnostics,sizeof(preflight.diagnostics),"Saved physical atmosphere requires direct_light or disney_v2 and caustics off.");
        *out_preflight=preflight;return 4;
    }
    ray_tracing_headless_apply_inspection_overrides(request);

    if (request->volume_enabled) {
        animSettings.volumeAffectsLighting = request->volume_affects_lighting;
        animSettings.volumeDebugOverlayEnabled = request->volume_debug_overlay;
        if (request->volume_visible) {
            ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                          request,
                                          "attaching_volume",
                                          request->start_frame,
                                          0,
                                          0,
                                          0,
                                          request->temporal_frames,
                                          0u,
                                          0u,
                                          ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                          -1.0,
                                          "running",
                                          "attaching volume source",
                                          job_status_path,
                                          job_id,
                                          request_path,
                                          -1);
            preflight.volume_attached =
                AnimationSelectVolumeSource(request->volume_source_kind,
                                            request->volume_source_path,
                                            false);
            if (!preflight.volume_attached) {
                snprintf(preflight.diagnostics,
                         sizeof(preflight.diagnostics),
                         "failed to attach volume source");
                ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                              request,
                                              "failed",
                                              request->start_frame,
                                              0,
                                              0,
                                              0,
                                              request->temporal_frames,
                                              0u,
                                              0u,
                                              0.0,
                                              -1.0,
                                              "failed",
                                              preflight.diagnostics,
                                              job_status_path,
                                              job_id,
                                              request_path,
                                              4);
                *out_preflight = preflight;
                return 4;
            }
            if (!ray_tracing_headless_populate_volume_frame_selection(&preflight, request)) {
                ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                              request,
                                              "failed",
                                              request->start_frame,
                                              0,
                                              0,
                                              0,
                                              request->temporal_frames,
                                              0u,
                                              0u,
                                              0.0,
                                              -1.0,
                                              "failed",
                                              preflight.diagnostics,
                                              job_status_path,
                                              job_id,
                                              request_path,
                                              4);
                *out_preflight = preflight;
                return 4;
            }
        } else if (ray_tracing_headless_request_has_volume_source(request)) {
            animSettings.volumeInteractionEnabled = false;
            animSettings.volumeSourceKind =
                animation_config_volume_source_kind_clamp(request->volume_source_kind);
            snprintf(animSettings.volumeSourcePath,
                     sizeof(animSettings.volumeSourcePath),
                     "%s",
                     request->volume_source_path);
            preflight.volume_attached = false;
        }
        if (!ray_tracing_headless_populate_water_surface_frame_selection(&preflight, request)) {
            ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                          request,
                                          "failed",
                                          request->start_frame,
                                          0,
                                          0,
                                          0,
                                          request->temporal_frames,
                                          0u,
                                          0u,
                                          0.0,
                                          -1.0,
                                          "failed",
                                          preflight.diagnostics,
                                          job_status_path,
                                          job_id,
                                          request_path,
                                          4);
            *out_preflight = preflight;
            return 4;
        }
    } else {
        AnimationClearVolumeSource();
        preflight.volume_attached = false;
    }

    ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                  request,
                                  "resolving_native_route",
                                  request->start_frame,
                                  0,
                                  0,
                                  0,
                                  request->temporal_frames,
                                  0u,
                                  0u,
                                  ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                  -1.0,
                                  "running",
                                  "resolving native 3D route",
                                  job_status_path,
                                  job_id,
                                  request_path,
                                  -1);
    preflight.route = RayTracingModeBackend_ResolveRoute();
    if (spectral) preflight.route.integratorMode3D = request->integrator_3d;
    preflight.route_native_3d = RayTracingModeBackend_IsNative3D(&preflight.route);
    if (!preflight.route_native_3d) {
        const char *reason = "3D mode not selected";
        if (preflight.route.requestedMode == SPACE_MODE_3D) {
            RuntimeSceneBridge3DPrimitiveSeedState seeds = {0};
            runtime_scene_bridge_get_last_3d_primitive_seed_state(&seeds);
            reason = "invalid primitive seed state";
            if (seeds.valid) {
                const char *detail = RuntimeScene3DBuilder_LastDiagnostics();
                reason = detail && detail[0] && strcmp(detail, "ok") != 0
                    ? detail : "route probe returned no renderable triangles or curves";
            }
        }
        snprintf(preflight.diagnostics, sizeof(preflight.diagnostics),
                 "native 3D route not ready: %s", reason);
        ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                      request,
                                      "failed",
                                      request->start_frame,
                                      0,
                                      0,
                                      0,
                                      request->temporal_frames,
                                      0u,
                                      0u,
                                      0.0,
                                      -1.0,
                                      "failed",
                                      preflight.diagnostics,
                                      job_status_path,
                                      job_id,
                                      request_path,
                                      5);
        *out_preflight = preflight;
        return 5;
    }

    ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                  request,
                                  "preparing_native_frame",
                                  request->start_frame,
                                  0,
                                  0,
                                  0,
                                  request->temporal_frames,
                                  0u,
                                  0u,
                                  ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                  -1.0,
                                  "running",
                                  "preparing native frame and acceleration structures",
                                  job_status_path,
                                  job_id,
                                  request_path,
                                  -1);
    RuntimeScene3DBuilder_TimingReset();
    (void)clock_gettime(CLOCK_MONOTONIC, &stage_started_at);
    if (!(request->camera_id[0]?RayEvaluatedSceneCaptureViewSample(evaluated_sample,request->camera_id,&evaluated_scene):RayEvaluatedSceneCaptureSample(evaluated_sample, &evaluated_scene)) || !RayEvaluatedSceneBindViewport(&evaluated_scene.snapshot,request->width,request->height,&evaluated_scene.snapshot)) {
        snprintf(preflight.diagnostics,
                 sizeof(preflight.diagnostics),
                 "evaluated-scene capture failed at frame %d: %.800s",
                 request->start_frame,
                 evaluated_scene.status_line);
        preflight.prepared_frame = false;
    } else if ((evaluated_scene.snapshot.has_sequence || evaluated_scene.snapshot.camera.rig_revision) && request->video_enabled) {
        snprintf(preflight.diagnostics,sizeof(preflight.diagnostics),"sequence video requires tools/sequence_video.py; disable legacy output.video");
        preflight.prepared_frame=false;
    } else if (!ray_tracing_headless_apply_inspection_evaluated_camera(
                   request, &evaluated_scene)) {
        snprintf(preflight.diagnostics,
                 sizeof(preflight.diagnostics),
                 "evaluated-scene inspection camera failed at frame %d",
                 request->start_frame);
        preflight.prepared_frame = false;
    } else {
        if (!ray_tracing_headless_compound_ingestion_prepare(
                request, &evaluated_scene.snapshot, &compound_ingestion,
                preflight.diagnostics, sizeof(preflight.diagnostics))) {
            preflight.prepared_frame = false;
        } else {
        preflight.prepared_frame = spectral && RayTracingHeadlessSpectral_IsOrdinary(request)
            ? RayTracingHeadlessSpectral_PrepareNative(request,&evaluated_scene.snapshot,&frame)
            : !spectral && !compound_ingestion.active &&
              request->inspection_preset != RAY_TRACING_AGENT_RENDER_PRESET_GLASS_STUDIO &&
              request->integrator_3d == RAY_TRACING_3D_INTEGRATOR_DIRECT_LIGHT
            ? RuntimeNative3DPrepareReadOnlyAudit(&frame, request->width, request->height,
                                                 &evaluated_scene.snapshot)
            : RuntimeNative3DPrepareFrameWithSamplingForEvaluatedSceneAndMutation(
                &frame,
                request->width,
                request->height,
                &evaluated_scene.snapshot,
                NULL,
                request->inspection_preset==RAY_TRACING_AGENT_RENDER_PRESET_GLASS_STUDIO
                    ? studio_preview : compound_ingestion.active
                    ? ray_tracing_headless_compound_ingestion_mutate : NULL,
                request->inspection_preset==RAY_TRACING_AGENT_RENDER_PRESET_GLASS_STUDIO
                    ? (void *)request : compound_ingestion.active ? &compound_ingestion : NULL);
        }
    }
    if (runtime_spectral_rows.end && preflight.prepared_frame) {
        const RuntimeSpectralSurfacePathConfig *p = frame.spectralFrame ?
            &frame.spectralFrame->profile.surface_path : NULL;
        if (!p || !p->enabled || !p->linear_components || p->sample_grid[0] ||
            p->deposited_xyz || p->caustic_passes || p->probe_count || p->sample_audit_enabled ||
            evaluated_scene.snapshot.has_sequence || !RuntimeSpectralTransport_IsSurfacePath(&frame)) {
            RuntimeNative3DPreparedFrame_Free(&frame);
            preflight.prepared_frame = false;
            snprintf(preflight.diagnostics,sizeof(preflight.diagnostics),"unsupported row film profile");
            *out_preflight=preflight;
            return 4;
        }
    }
    if (preflight.prepared_frame && spectral && frame.spectralFrame) {
        (void)RuntimeSpectralTransport_Capture(&frame,false,&preflight.spectral_transport);
    }
    preflight.native_prepare_frame_ms = ray_tracing_elapsed_ms_since(&stage_started_at);
    RuntimeScene3DBuilder_TimingSnapshot(&preflight.scene_builder_timing_stats);
    RuntimeMeshBLASCache3D_SnapshotDiagnostics(&preflight.scene_acceleration_stats);
    RuntimeSceneAcceleration3D_AppendTLASDiagnostics(&preflight.scene_acceleration_stats);
    RuntimeRay3D_SnapshotRouteStats(&preflight.ray_trace_route_stats);
    RuntimeDynamicGeometryAcceleration3D_SnapshotWaterCacheDiagnostics(
        &preflight.dynamic_water_cache_stats);
    preflight.caustic_cache_prep_ms = frame.causticCachePrepMs;
    if (preflight.prepared_frame && spectral &&
        !RayTracingHeadlessSpectral_Run(request, &frame, NULL, &preflight.spectral_readout,
                                       preflight.diagnostics, sizeof(preflight.diagnostics))) {
        RuntimeNative3DPreparedFrame_Free(&frame);
        preflight.prepared_frame = false;
    }
    if (preflight.prepared_frame) {
        if(SceneAtmosphereRuntimeRead()->present) {
            preflight.volume_attached=frame.scene.volume.enabled;
            preflight.volume_summary_built=RuntimeVolumeDebugSummary3D_Build(&frame.scene.volume,&preflight.volume_summary);
            if(!ray_tracing_headless_populate_water_surface_frame_selection(&preflight,request)) {
                RuntimeNative3DPreparedFrame_Free(&frame);*out_preflight=preflight;return 4;
            }
        }
        ray_tracing_headless_note_evaluated_scene(
            &preflight, &evaluated_scene.snapshot, true);
        bool flattened_bvh_required =
            preflight.ray_trace_route_stats.requestedRoute !=
            RUNTIME_RAY_3D_TRACE_ROUTE_TLAS_BLAS;
        bool prepared_tlas_ready =
            preflight.scene_acceleration_stats.enabled &&
            preflight.scene_acceleration_stats.tlasInstanceCount > 0u &&
            preflight.scene_acceleration_stats.tlasNodeCount > 0u;
        preflight.environment_summary = frame.scene.environment;
        preflight.environment_summary_built = true;
        for (int triangle_index = 0;
             triangle_index < frame.scene.triangleMesh.triangleCount;
             ++triangle_index) {
            const RuntimeTriangle3D* triangle =
                RUNTIME_FACE_AT(&frame.scene.triangleMesh, triangle_index);
            if (!triangle->hasRegionMaterial) continue;
            preflight.procedural_solid_material_bound_triangles += 1;
            if (triangle->regionMaterialId >= 0 &&
                triangle->regionMaterialId < 6) {
                preflight.procedural_solid_material_triangle_counts[
                    triangle->regionMaterialId] += 1;
            }
            if (triangle->hasRegionAuthoredMaterial) {
                preflight
                    .procedural_solid_authored_material_bound_triangles += 1;
            }
        }
        ray_tracing_headless_note_registered_lights(&preflight, &frame);
        if (frame.causticPhotonRenderPrepReadbackBuilt) {
            preflight.causticPhotonCallsiteReadback =
                frame.causticPhotonRenderPrepReadback;
            preflight.causticPhotonCallsiteReadbackBuilt = true;
        }
        ray_tracing_headless_probe_caustic_photon_callsite(&preflight,
                                                          &frame,
                                                          request);
        ray_tracing_headless_probe_caustic_photon_trace_callsite(&preflight,
                                                                &frame,
                                                                request);
        RuntimeTriangleMesh3D_BVHBuildStats(&frame.scene.triangleMesh,
                                            &preflight.bvh_build_stats);
        if (flattened_bvh_required &&
            (!preflight.bvh_build_stats.ready ||
             preflight.bvh_build_stats.nodeCount <= 0)) {
            snprintf(preflight.diagnostics,
                     sizeof(preflight.diagnostics),
                     "native 3D BVH unavailable after prepare: triangles=%d nodes=%d",
                     preflight.bvh_build_stats.triangleCount,
                     preflight.bvh_build_stats.nodeCount);
            RuntimeNative3DPreparedFrame_Free(&frame);
            ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                          request,
                                          "bvh_failed",
                                          request->start_frame,
                                          0,
                                          0,
                                          0,
                                          request->temporal_frames,
                                          0u,
                                          0u,
                                          ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                          -1.0,
                                          "failed",
                                          preflight.diagnostics,
                                          job_status_path,
                                          job_id,
                                          request_path,
                                          6);
            *out_preflight = preflight;
            return 6;
        }
        if (!flattened_bvh_required && !prepared_tlas_ready) {
            snprintf(preflight.diagnostics,
                     sizeof(preflight.diagnostics),
                     "native 3D TLAS unavailable after prepare: instances=%llu nodes=%llu",
                     (unsigned long long)preflight.scene_acceleration_stats.tlasInstanceCount,
                     (unsigned long long)preflight.scene_acceleration_stats.tlasNodeCount);
            RuntimeNative3DPreparedFrame_Free(&frame);
            ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                          request,
                                          "tlas_failed",
                                          request->start_frame,
                                          0,
                                          0,
                                          0,
                                          request->temporal_frames,
                                          0u,
                                          0u,
                                          ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                          -1.0,
                                          "failed",
                                          preflight.diagnostics,
                                          job_status_path,
                                          job_id,
                                          request_path,
                                          6);
            *out_preflight = preflight;
            return 6;
        }
        ray_tracing_headless_note_water_surface_mesh(&preflight, &frame);
        snprintf(progress_diag,
                 sizeof(progress_diag),
                 "BVH ready (%d triangles, %d nodes, %.3f ms build)",
                 preflight.bvh_build_stats.triangleCount,
                 preflight.bvh_build_stats.nodeCount,
                 preflight.bvh_build_stats.buildCpuMs);
        ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                      request,
                                      "bvh_ready",
                                      request->start_frame,
                                      0,
                                      0,
                                      0,
                                      request->temporal_frames,
                                      0u,
                                      0u,
                                      ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                      -1.0,
                                      "running",
                                      progress_diag,
                                      job_status_path,
                                      job_id,
                                      request_path,
                                      -1);
        snprintf(progress_diag,
                 sizeof(progress_diag),
                 "auditing objects (max dimension %d)",
                 request->object_audit_enabled ? request->object_audit_max_dimension : 0);
        ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                      request,
                                      "object_audit",
                                      request->start_frame,
                                      0,
                                      0,
                                      0,
                                      request->temporal_frames,
                                      0u,
                                      0u,
                                      ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                      -1.0,
                                      "running",
                                      progress_diag,
                                      job_status_path,
                                      job_id,
                                      request_path,
                                      -1);
        (void)clock_gettime(CLOCK_MONOTONIC, &stage_started_at);
        ray_tracing_headless_audit_prepared_frame(&preflight, &frame, request);
        preflight.object_audit_ms = ray_tracing_elapsed_ms_since(&stage_started_at);
        snprintf(progress_diag,
                 sizeof(progress_diag),
                 "object audit ready (%d samples, stride %d)",
                 preflight.object_audit_sample_count,
                 preflight.object_audit_scale_factor);
        ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                      request,
                                      "object_audit_ready",
                                      request->start_frame,
                                      0,
                                      0,
                                      0,
                                      request->temporal_frames,
                                      0u,
                                      0u,
                                      ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                      -1.0,
                                      "running",
                                      progress_diag,
                                      job_status_path,
                                      job_id,
                                      request_path,
                                      -1);
        if (!ray_tracing_headless_photon_capture_prepared(request)) {
            snprintf(preflight.diagnostics, sizeof(preflight.diagnostics),
                     "photon preparation diagnostics failed");
        }
        RuntimeNative3DPreparedFrame_Free(&frame);
        RuntimeNative3DPreparedSceneCacheStatsSnapshot(
            &preflight.prepared_scene_cache_stats);
    } else {
        if (preflight.diagnostics[0] == '\0' ||
            strcmp(preflight.diagnostics, "ok") == 0) {
            snprintf(preflight.diagnostics,
                     sizeof(preflight.diagnostics),
                     "failed to prepare native 3D frame: %s",
                     RuntimeNative3DPrepareFrameLastDiagnostics());
        }
        ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                      request,
                                      "failed",
                                      request->start_frame,
                                      0,
                                      0,
                                      0,
                                      request->temporal_frames,
                                      0u,
                                      0u,
                                      0.0,
                                      -1.0,
                                      "failed",
                                      preflight.diagnostics,
                                      job_status_path,
                                      job_id,
                                      request_path,
                                      6);
        *out_preflight = preflight;
        return 6;
    }

    ray_tracing_render_headless_write_progress_and_job_status(request->progress_path,
                                  request,
                                  "preflight_ready",
                                  request->start_frame,
                                  0,
                                  0,
                                  0,
                                  request->temporal_frames,
                                  0u,
                                  0u,
                                  ray_tracing_elapsed_seconds_since(&preflight_started_at),
                                  -1.0,
                                  "running",
                                  "preflight ready",
                                  job_status_path,
                                  job_id,
                                  request_path,
                                  -1);
    preflight.total_run_ms = ray_tracing_elapsed_ms_since(&preflight_started_at);
    ray_tracing_headless_compound_ingestion_free(&compound_ingestion);
    *out_preflight = preflight;
    return 0;
}

static int run_render(const RayTracingAgentRenderRequest *request,
                      RayTracingHeadlessPreflight *out_preflight,
                      const char *job_status_path,
                      const char *job_id,
                      const char *request_path) {
    RayTracingHeadlessPreflight *preflight = out_preflight;
    uint8_t *pixels = NULL;
    int preflight_code = 0;
    int setup_code = 0;
    struct timespec render_started_at = {0};
    struct timespec stage_started_at = {0};

    if (!request || !preflight) return 2;
    /* Reuse the caller's report. V3 snapshots carry a bounded inline grid,
       and a duplicate here would remain on the stack during scene loading. */
    memset(preflight, 0, sizeof(*preflight));
    (void)clock_gettime(CLOCK_MONOTONIC, &render_started_at);
    setup_code = ray_tracing_headless_validate_render_output_root(request, preflight);
    if (setup_code != 0) {

        return setup_code;
    }

    preflight_code = run_preflight(request, preflight, job_status_path, job_id, request_path);
    if (preflight_code != 0) {

        return preflight_code;
    }

    setup_code = ray_tracing_headless_prepare_frame_directory_and_buffer(request,
                                                                         preflight,
                                                                         &pixels);
    if (setup_code != 0) {

        return setup_code;
    }

    ray_tracing_headless_reset_render_trace_state();
    if (request->render_trace_cost_ledger_enabled) {
        RuntimeRenderTraceCostLedger3D_SetEnabled(true);
    }

    for (int i = 0; i < request->frame_count; ++i) {
        char frame_path[PATH_MAX];
        RayEvaluatedSceneServiceResult evaluated_scene = {0};
        TimelineSample evaluated_sample = {
            .absolute_frame = request->start_frame + i,
            .subframe_numerator = request ? request->recorded_numerator : 0,
            .subframe_denominator = request && request->recorded_denominator ? request->recorded_denominator : 1
        };
        RuntimeNative3DRenderStats stats = {0};
        RayTracingHeadlessCompoundIngestion compound_ingestion;
        RayTracingTemporalProgressContext temporal_progress = {0};
        RayTracingTemporalCheckpointSession checkpoint_session;
        RuntimeNative3DTileSchedulerCheckpointControl checkpoint_callbacks = {0};
        RuntimeNative3DTileSchedulerControl scheduler_control = {0};
        const RuntimeNative3DTileSchedulerControl* active_scheduler_control = NULL;
        const char* checkpoint_asset_paths[6] = {
            request->volume_source_path,
            preflight->volume_selected_first_frame_path,
            preflight->volume_selected_last_frame_path,
            preflight->water_surface_manifest_path,
            preflight->water_surface_selected_first_frame_path,
            preflight->water_surface_selected_last_frame_path
        };
        const int frame_index = request->start_frame + i;
        int frame_status = 0;

        ray_tracing_headless_compound_ingestion_init(&compound_ingestion);

        if (!(request->camera_id[0]?RayEvaluatedSceneCaptureViewSample(evaluated_sample,request->camera_id,&evaluated_scene):RayEvaluatedSceneCaptureSample(evaluated_sample, &evaluated_scene)) || !RayEvaluatedSceneBindViewport(&evaluated_scene.snapshot,request->width,request->height,&evaluated_scene.snapshot)) {
            snprintf(preflight->diagnostics,
                     sizeof(preflight->diagnostics),
                     "evaluated-scene capture failed at frame %d: %.800s",
                     frame_index,
                     evaluated_scene.status_line);
            free(pixels);

            return 13;
        }
        if (!ray_tracing_headless_apply_inspection_evaluated_camera(
                request, &evaluated_scene)) {
            snprintf(preflight->diagnostics,
                     sizeof(preflight->diagnostics),
                     "evaluated-scene inspection camera failed at frame %d",
                     frame_index);
            free(pixels);

            return 13;
        }
        if (!ray_tracing_headless_compound_ingestion_prepare(
                request, &evaluated_scene.snapshot, &compound_ingestion,
                preflight->diagnostics, sizeof(preflight->diagnostics))) {
            ray_tracing_headless_compound_ingestion_free(&compound_ingestion);
            free(pixels);

            return 6;
        }
        ray_tracing_headless_note_evaluated_scene(
            preflight, &evaluated_scene.snapshot, i == 0);

        frame_status = ray_tracing_headless_prepare_frame_output(frame_path,
                                                                 sizeof(frame_path),
                                                                 request,
                                                                 preflight,
                                                                 frame_index,
                                                                 job_status_path,
                                                                 job_id,
                                                                 request_path);
        if (frame_status != 0) {
            ray_tracing_headless_compound_ingestion_free(&compound_ingestion);
            free(pixels);

            return frame_status;
        }
        ray_tracing_headless_note_rendering_frame_started(request,
                                                          preflight,
                                                          frame_index,
                                                          job_status_path,
                                                          job_id,
                                                          request_path);

        temporal_progress.request = request;
        temporal_progress.job_status_path = job_status_path;
        temporal_progress.job_id = job_id;
        temporal_progress.request_path = request_path;
        temporal_progress.frame_index = frame_index;
        temporal_progress.frames_completed = preflight->frames_rendered;
        temporal_progress.total_subpasses = request->temporal_frames;
        (void)clock_gettime(CLOCK_MONOTONIC, &temporal_progress.frame_started_at);

        RuntimeNative3DResourceBudget resource_budget = {0};
        const RuntimeNative3DResourceBudget *active_resource_budget =
            ray_tracing_headless_request_resource_budget(request, &resource_budget);
        if (!ray_tracing_temporal_checkpoint_configure_frame(
                &checkpoint_session,
                request,
                request_path,
                frame_index,
                preflight->route.integratorMode3D,
                RuntimeNative3DTileSchedulerResolveTileSizeForScale(
                    animSettings.tileSize,
                    animSettings.renderScale3D),
                checkpoint_asset_paths,
                sizeof(checkpoint_asset_paths) / sizeof(checkpoint_asset_paths[0]))) {
            snprintf(preflight->diagnostics,
                     sizeof(preflight->diagnostics),
                     "checkpoint setup failed: %.900s",
                     checkpoint_session.diagnostics);
            ray_tracing_headless_compound_ingestion_free(&compound_ingestion);
            free(pixels);

            return 13;
        }
        /* Headless progress callbacks must not reserve a preview CPU. */
        scheduler_control.nonInteractive = true;
        active_scheduler_control = &scheduler_control;
        if (checkpoint_session.enabled) {
            checkpoint_callbacks.restore = ray_tracing_temporal_checkpoint_restore;
            checkpoint_callbacks.commit = ray_tracing_temporal_checkpoint_commit;
            checkpoint_callbacks.tileBatchSize =
                (size_t)request->checkpoint_tile_batch_size;
            checkpoint_callbacks.maxTileBatchSize =
                (size_t)request->checkpoint_max_tile_batch_size;
            checkpoint_callbacks.maxIntervalMilliseconds =
                (uint64_t)request->checkpoint_max_interval_ms;
            checkpoint_callbacks.userData = &checkpoint_session;
            scheduler_control.checkpoint = &checkpoint_callbacks;
            active_scheduler_control = &scheduler_control;
        }

        (void)clock_gettime(CLOCK_MONOTONIC, &stage_started_at);
        bool frame_ok = (request->integrator_3d == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL)
            ? RayTracingHeadlessSpectral_Render(request, frame_path, &evaluated_scene.snapshot, pixels,
                                               &preflight->spectral_readout, &preflight->spectral_transport, preflight->diagnostics,
                                               sizeof(preflight->diagnostics))
            : RuntimeNative3DRenderToPixelBufferWithSamplingTemporalDetailedProgressBudgetedControlledForEvaluatedSceneAndMutation(
                pixels,
                preflight->route.integratorMode3D,
                request->width,
                request->height,
                &evaluated_scene.snapshot,
                NULL,
                request->temporal_frames,
                ray_tracing_temporal_progress_callback,
                &temporal_progress,
                ray_tracing_tile_progress_callback,
                &temporal_progress,
                active_resource_budget,
                active_scheduler_control,
                request->inspection_preset==RAY_TRACING_AGENT_RENDER_PRESET_GLASS_STUDIO
                    ? studio_preview : compound_ingestion.active
                    ? ray_tracing_headless_compound_ingestion_mutate : NULL,
                request->inspection_preset==RAY_TRACING_AGENT_RENDER_PRESET_GLASS_STUDIO
                    ? (void *)request : compound_ingestion.active ? &compound_ingestion : NULL,
                &stats);
        if (!frame_ok) {
            frame_status = ray_tracing_headless_note_render_frame_failed(request,
                                                                        preflight,
                                                                        &temporal_progress,
                                                                        &stage_started_at,
                                                                        frame_index,
                                                                        job_status_path,
                                                                        job_id,
                                                                        request_path);
            free(pixels);
            ray_tracing_headless_compound_ingestion_free(&compound_ingestion);

            return frame_status;
        }
        if (checkpoint_session.enabled) {
            preflight->checkpoint_enabled = true;
            preflight->checkpoint_resumed =
                preflight->checkpoint_resumed || checkpoint_session.resumed;
            preflight->checkpoint_resumed_subpasses += checkpoint_session.resumedSubpasses;
            preflight->checkpoint_resumed_active_subpass =
                checkpoint_session.resumedActiveSubpass;
            preflight->checkpoint_resumed_tiles_in_subpass =
                checkpoint_session.resumedTilesInSubpass;
            preflight->checkpoints_written += checkpoint_session.checkpointsWritten;
            preflight->tile_batch_checkpoints_written +=
                checkpoint_session.tileBatchCheckpointsWritten;
            preflight->checkpoint_total_write_nanoseconds +=
                checkpoint_session.totalWriteNanoseconds;
            preflight->checkpoint_last_write_nanoseconds =
                checkpoint_session.lastWriteNanoseconds;
            if (checkpoint_session.maximumWriteNanoseconds >
                preflight->checkpoint_maximum_write_nanoseconds) {
                preflight->checkpoint_maximum_write_nanoseconds =
                    checkpoint_session.maximumWriteNanoseconds;
            }
            snprintf(preflight->checkpoint_latest_path,
                     sizeof(preflight->checkpoint_latest_path),
                     "%s",
                     checkpoint_session.latestPath);
            snprintf(preflight->checkpoint_latest_sha256,
                     sizeof(preflight->checkpoint_latest_sha256),
                     "%s",
                     checkpoint_session.latestSha256);
        }
        preflight->render_trace_ms += ray_tracing_elapsed_ms_since(&stage_started_at);
        preflight->render_frames_ms += ray_tracing_elapsed_ms_since(&stage_started_at);
        RuntimeTriangleBVH3D_SnapshotTraceStats(&preflight->bvh_trace_stats);
        RuntimeRenderTraceCostLedger3D_Snapshot(&preflight->render_trace_cost_ledger);
        if (preflight->bvh_trace_stats.flatFallbackCalls > 0u) {
            frame_status = ray_tracing_headless_note_bvh_flat_fallback_failed(request,
                                                                              preflight,
                                                                              &temporal_progress,
                                                                              frame_index,
                                                                              job_status_path,
                                                                              job_id,
                                                                              request_path);
            ray_tracing_headless_compound_ingestion_free(&compound_ingestion);
            free(pixels);

            return frame_status;
        }
        RuntimeNative3DRenderStats_Accumulate(&preflight->stats, &stats);
        RuntimeRenderTraceCostLedger3D_Snapshot(&preflight->render_trace_cost_ledger);
        frame_status = ray_tracing_headless_write_rendered_frame_output(frame_path,
                                                                        pixels,
                                                                        i,
                                                                        frame_index,
                                                                        request,
                                                                        preflight,
                                                                        &temporal_progress,
                                                                        job_status_path,
                                                                        job_id,
                                                                        request_path);
        if (frame_status != 0) {
            ray_tracing_headless_compound_ingestion_free(&compound_ingestion);
            free(pixels);

            return frame_status;
        }
        if (!SequenceFrameReceiptWrite(frame_path,&evaluated_scene.snapshot,request->runtime_scene_path,request->overwrite)) {
            snprintf(preflight->diagnostics,sizeof(preflight->diagnostics),"sequence frame receipt failed");
            ray_tracing_headless_compound_ingestion_free(&compound_ingestion);
            free(pixels);return 12;
        }
        if (!ray_tracing_headless_write_photon_surface_diagnostics(
                request, frame_index)) {
            snprintf(preflight->diagnostics,
                     sizeof(preflight->diagnostics),
                     "failed to write photon surface diagnostics");
            ray_tracing_headless_compound_ingestion_free(&compound_ingestion);
            free(pixels);

            return 12;
        }
        ray_tracing_headless_compound_ingestion_free(&compound_ingestion);
    }

    free(pixels);
    ray_tracing_headless_finalize_render_diagnostics(preflight, request);
    {
        const int video_code = ray_tracing_headless_encode_video_if_requested(
            request,
            preflight,
            job_status_path,
            job_id,
            request_path);
        if (video_code != 0) {

            return video_code;
        }
    }
    snprintf(preflight->diagnostics, sizeof(preflight->diagnostics), "ok");
    preflight->total_run_ms = ray_tracing_elapsed_ms_since(&render_started_at);
    ray_tracing_headless_write_completed_progress(request,
                                                  preflight,
                                                  job_status_path,
                                                  job_id,
                                                  request_path);

    return preflight->rendered_frames ? 0 : 9;
}

#include "render/runtime_caustic_photon_receiver_accounting_3d.h"

#include "ray_tracing_mesh_prepare.inc"
static int run_cli(int argc, char **argv, RayTracingAgentRenderRequest *request,
                   RayTracingHeadlessPreflight *preflight, const char *studio_context) {
    if (argc >= 2 && !strcmp(argv[1], "--prepare-preview-meshes"))
        return prepare_preview_meshes(argc - 2, argv + 2);
    if (argc==2 && !strcmp(argv[1],"--shutter-capabilities")) {
        char digest[65];
        if (!ray_tracing_sha256_file(argv[0],digest)) return 2;
        printf("{\"schema\":\"optic_shutter_worker_v1\","
               "\"capture\":\"optic_v3_shutter_capture_v1\","
               "\"receipt\":\"optic_v3_shutter_exposure_v1\","
               "\"renderer_sha256\":\"%s\"}\n",digest);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--surface-capabilities")) {puts(RuntimeSurfaceGraphCapabilities());return 0;}
    if(argc==3 && !strcmp(argv[1],"--validate-surface-graph")) {
        FILE *file=fopen(argv[2],"rb");if(!file)return 2;
        if(fseek(file,0,SEEK_END)){fclose(file);return 2;}long length=ftell(file);rewind(file);
        if(length<1 || length>1048576){fclose(file);return 2;}
        char *text=calloc((size_t)length+1,1);if(!text){fclose(file);return 2;}
        bool read_ok=fread(text,1,(size_t)length,file)==(size_t)length;fclose(file);
        json_object *graph=read_ok?json_tokener_parse(text):NULL;free(text);
        CoreSurfaceGraph program;char diagnostic[256];bool ok=RuntimeSurfaceGraphParse(graph,&program,diagnostic,sizeof(diagnostic));
        if(graph)json_object_put(graph);puts(diagnostic);return ok?0:2;
    }
    const char *request_path = NULL;
    const char *shutter_request_path = NULL;
    const char *summary_override = NULL;
    const char *job_id = NULL;
    const char *job_status_path = NULL;
    bool render_mode = false;
    bool photon_capture = false;
    const char* photon_path_ids = NULL;
    bool compact = false;
    bool summary_file_only = false;
    char diagnostics[256] = {0};
    int run_code = 0;

    preflight->scene_acceleration_stats =
        RuntimeSceneAcceleration3DDiagnostics_Disabled();
    RuntimeRay3D_ResetTraceRouteForTests();
    RuntimeRay3D_ResetRouteStats();
    RuntimeRay3D_SnapshotRouteStats(&preflight->ray_trace_route_stats);

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--request") == 0 && i + 1 < argc) {
            request_path = argv[++i];
        } else if (strcmp(argv[i], "--shutter-request") == 0 && i + 1 < argc && !shutter_request_path) {
            shutter_request_path = argv[++i];
        } else if (strcmp(argv[i], "--summary") == 0 && i + 1 < argc) {
            summary_override = argv[++i];
        } else if (strcmp(argv[i], "--summary-file-only") == 0) {
            summary_file_only = true;
        } else if (!strcmp(argv[i], "--film-rows") && i+2 < argc && !runtime_spectral_rows.end) {
            int edge[2];
            for (int j=0; j<2; ++j) {
                const char *v=argv[++i];
                if (!*v || strlen(v)>4 || strspn(v,"0123456789")!=strlen(v)) return 2;
                edge[j]=(int)strtol(v,NULL,10);
            }
            if (edge[0]>=edge[1]) return 2;
            runtime_spectral_rows=(RuntimeSpectralRows){edge[0],edge[1]};
        } else if (!compact && strcmp(argv[i], "--compact-geometry") == 0) {
            compact = true;
        } else if (strcmp(argv[i], "--job-id") == 0 && i + 1 < argc) {
            job_id = argv[++i];
        } else if (strcmp(argv[i], "--job-status") == 0 && i + 1 < argc) {
            job_status_path = argv[++i];
        } else if (strcmp(argv[i], "--photon-prepare-diagnostics") == 0) {
            photon_capture = true;
        } else if (strcmp(argv[i], "--photon-path-ids") == 0 && i + 1 < argc) {
            photon_path_ids = argv[++i];
        } else if (strcmp(argv[i], "--preflight") == 0) {
            render_mode = false;
        } else if (strcmp(argv[i], "--render") == 0) {
            render_mode = true;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            ray_tracing_render_headless_usage(argv[0]);
            return 0;
        } else {
            ray_tracing_render_headless_usage(argv[0]);
            return 2;
        }
    }

    if (compact && (studio_context || shutter_request_path || photon_capture)) return 2;
    if ((photon_capture && render_mode) || (photon_path_ids && !photon_capture)) {
        fprintf(stderr, "photon diagnostics require preparation-only mode\n");
        return 2;
    }
    if (runtime_spectral_rows.end && (shutter_request_path || studio_context || photon_capture)) return 2;
    if (shutter_request_path) {
        if (request_path || summary_override || summary_file_only || job_id || job_status_path || photon_capture) {
            fprintf(stderr, "shutter requests use local preflight or render and an exposure receipt\n");
            return 2;
        }
        return RayTracingHeadlessShutter_Run(shutter_request_path, argv[0], render_mode);
    }
    if (!request_path) {
        ray_tracing_render_headless_usage(argv[0]);
        return 2;
    }
    if (!ray_tracing_agent_render_request_load_file(request_path,
                                                    request,
                                                    diagnostics,
                                                    sizeof(diagnostics))) {
        fprintf(stderr, "ray_tracing_render_headless: %s\n", diagnostics);
        return 2;
    }
    if (request->integrator_3d == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL && (job_id || job_status_path || photon_capture)) {
        fprintf(stderr, "spectral pencil requires local headless execution without V2 photon capture\n");
        return 2;
    }
    {
        char executable_sha256[RAY_TRACING_SHA256_HEX_SIZE];
        char request_sha256[RAY_TRACING_SHA256_HEX_SIZE];
        if (!getenv("RAY_TRACING_RENDERER_BUILD_SHA256") &&
            ray_tracing_sha256_file(argv[0], executable_sha256)) {
            (void)setenv("RAY_TRACING_RENDERER_BUILD_SHA256",
                         executable_sha256,
                         0);
        }
        if (!getenv("RAY_TRACING_WORKER_RUNTIME_SHA256") &&
            ray_tracing_sha256_file(argv[0], executable_sha256)) {
            (void)setenv("RAY_TRACING_WORKER_RUNTIME_SHA256",
                         executable_sha256,
                         0);
        }
        if (!getenv("RAY_TRACING_REQUEST_SHA256") &&
            ray_tracing_sha256_file(request_path, request_sha256)) {
            (void)setenv("RAY_TRACING_REQUEST_SHA256", request_sha256, 0);
        }
    }
    if (runtime_spectral_rows.end && (runtime_spectral_rows.end>request->height ||
        request->integrator_3d!=RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL ||
        !RayTracingHeadlessSpectral_IsOrdinary(request) || request->frame_count!=1 ||
        request->temporal_frames!=1 || request->volume_enabled || request->overwrite || request->resource_max_workers>1 ||
        getenv("OPTIC_V3_FILM") || (request->has_denoise_enabled_override && request->denoise_enabled_override))) {
        fprintf(stderr,"unsupported film rows request\n");
        return 2;
    }
    if (summary_override && summary_override[0]) {
        snprintf(request->summary_path, sizeof(request->summary_path), "%s", summary_override);
    }
    if (summary_file_only && request->summary_path[0] == '\0') {
        fprintf(stderr,
                "ray_tracing_render_headless: --summary-file-only requires a resolved summary path\n");
        return 2;
    }
    const bool eligible_geometry = (
        !studio_context && request->frame_count == 1 && request->temporal_frames == 1 &&
        request->integrator_3d == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL &&
        RayTracingHeadlessSpectral_IsOrdinary(request));
    if (compact && (!eligible_geometry || request->volume_enabled)) {
        fprintf(stderr, "compact geometry requires one ordinary standalone spectral mesh still\n");
        return 2;
    }
    if (photon_capture &&
        !ray_tracing_headless_photon_capture_begin(request, photon_path_ids)) {
        fprintf(stderr, "failed to start photon preparation diagnostics: check "
                "direct-map population/contribution/surface diagnostics, 1-64 "
                "distinct IDs, and output overwrite permission\n");
        return 2;
    }
    RuntimePhotonReceiverAccounting3D_SetEnabled(request->caustic_photon_surface_diagnostics_enabled);
    ray_tracing_render_headless_write_process_started_status(job_status_path,
                                                             job_id,
                                                             request_path,
                                                             request,
                                                             render_mode);

    const bool previous_one_shot = ray_tracing_runtime_mesh_assets_set_one_shot(
        !studio_context && request->frame_count == 1 && request->temporal_frames == 1);
    const bool previous_geometry_mode = runtime_native_3d_set_single_frame_geometry(eligible_geometry);
    RayTracingCompactGeometry proof = {0};
    RayTracingCompactGeometry *previous_receipt = ray_tracing_compact_receipt;
    ray_tracing_compact_receipt = compact ? &proof : NULL;
    const bool previous_indexed = RuntimeMeshBLASCache3D_SetIndexed(compact);
    run_code = render_mode
                   ? run_render(request,
                                preflight,
                                job_status_path,
                                job_id,
                                request_path)
                   : run_preflight(request,
                                   preflight,
                                   job_status_path,
                                   job_id,
                                   request_path);
    RuntimeMeshBLASCache3D_SetIndexed(previous_indexed);
    if (compact && !run_code && proof.prepares != (render_mode ? 2 : 1)) {
        snprintf(preflight->diagnostics, sizeof(preflight->diagnostics), "missing compact geometry proof");
        run_code = 7;
    }
    runtime_native_3d_set_single_frame_geometry(previous_geometry_mode);
    ray_tracing_runtime_mesh_assets_set_one_shot(previous_one_shot);
    if (!ray_tracing_headless_photon_capture_end()) {
        snprintf(preflight->diagnostics, sizeof(preflight->diagnostics),
                 "photon preparation diagnostics failed");
        run_code = 7;
    }
    if (studio_context) memcpy(preflight->studio_context_sha256,studio_context,65);
    if (!summary_file_only) {
        ray_tracing_render_headless_write_summary(stdout, request, preflight);
    }
    ray_tracing_render_headless_write_process_finished_status(job_status_path,
                                                              job_id,
                                                              request_path,
                                                              request,
                                                              preflight,
                                                              run_code);
    bool saved = ray_tracing_render_headless_write_summary_file(request->summary_path, request, preflight);
    ray_tracing_compact_receipt = previous_receipt;
    if (!saved) {
        fprintf(stderr,
                "ray_tracing_render_headless: failed to write summary %s\n",
                request->summary_path);
        return 7;
    }
    return run_code;
}

#include "ray_tracing_headless_studio_batch.inc"

int main(int argc, char **argv) {
    /* The request and report both contain full spectral profiles. Keep them
       off the stack while the runtime scene applies its own bounded tables. */
    RayTracingAgentRenderRequest *request = calloc(1, sizeof(*request));
    RayTracingHeadlessPreflight *preflight = calloc(1, sizeof(*preflight));
    int code = 2;
    if (request && preflight)
        code = argc>1 && (!strcmp(argv[1],"--studio-batch") || !strcmp(argv[1],"--studio-poses"))
            ? studio_batch(argc,argv,request,preflight) : run_cli(argc, argv, request, preflight, NULL);
    else
        fprintf(stderr, "Cannot allocate headless render state.\n");
    free(preflight);
    free(request);
    return code;
}
