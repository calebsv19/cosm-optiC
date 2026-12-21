#include "render/runtime_spectral_rows.h"
#include "tools/ray_tracing_headless_spectral.h"
#include "tools/ray_tracing_render_headless_internal.h"

#include "app/ray_tracing_request_utils.h"
#include "app/agent_render_request_internal.h"
#include "app/scene_atmosphere_runtime.h"
#include "app/ray_tracing_temporal_checkpoint.h"
#include "import/runtime_mesh_asset_loader.h"

#include <stdio.h>
#include <string.h>

static const char *route_family_label(RayTracingRouteFamily family) {
    switch (family) {
        case RAY_TRACING_ROUTE_NATIVE_3D:
            return "native_3d";
        case RAY_TRACING_ROUTE_COMPAT_3D_FALLBACK:
            return "compat_3d_fallback";
        case RAY_TRACING_ROUTE_CANONICAL_2D:
        default:
            return "canonical_2d";
    }
}

static const char *environment_light_mode_label(EnvironmentLightMode mode) {
    switch (animation_config_environment_light_mode_clamp(mode)) {
        case ENVIRONMENT_LIGHT_MODE_TOP_FILL:
            return "top_fill";
        case ENVIRONMENT_LIGHT_MODE_AMBIENT:
            return "ambient";
        case ENVIRONMENT_LIGHT_MODE_OFF:
        default:
            return "off";
    }
}

static const char* ray_tracing_headless_mesh_asset_persistent_cache_mode_label(int mode) {
    switch ((RayTracingRuntimeMeshAssetPersistentCacheMode)mode) {
        case RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_DISABLED:
            return "disabled";
        case RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_READ_ONLY:
            return "read_only";
        case RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_REFRESH:
            return "refresh";
        case RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_READ_WRITE:
        default:
            return "read_write";
    }
}

static void ray_tracing_headless_write_named_surface_selector_readback(FILE *file) {
    const RayTracingRuntimeMeshAssetSet *assets =
        ray_tracing_runtime_mesh_assets_last();
    bool first = true;
    fprintf(file, "[");
    if (assets) {
        for (int asset_index = 0; asset_index < assets->asset_count; ++asset_index) {
            const RayTracingRuntimeMeshAsset *asset = &assets->assets[asset_index];
            for (size_t selector_index = 0u;
                 selector_index < asset->procedural_named_surface_selector_count;
                 ++selector_index) {
                const RayTracingRuntimeMeshAssetFileDependency *dependency =
                    &asset->procedural_named_surface_selector_dependencies[selector_index];
                if (!first) fprintf(file, ",");
                fprintf(file, "{\"asset_id\":");
                RayTracingJsonWriteString(file, asset->asset_id);
                fprintf(file, ",\"name\":");
                RayTracingJsonWriteString(
                    file, asset->procedural_named_surface_selector_names[selector_index]);
                fprintf(file, ",\"surface_region_path\":");
                RayTracingJsonWriteString(
                    file, asset->procedural_named_surface_selector_paths[selector_index]);
                fprintf(file, ",\"dependency_stamp\":{\"valid\":%s,\"size_bytes\":%lld,\"mtime_sec\":%lld,\"mtime_nsec\":%lld}}",
                        dependency->stamp_valid ? "true" : "false",
                        dependency->size_bytes, dependency->mtime_sec,
                        dependency->mtime_nsec);
                first = false;
            }
        }
    }
    fprintf(file, "]");
}

void ray_tracing_render_headless_write_summary(
    FILE *file,
    const RayTracingAgentRenderRequest *request,
    const RayTracingHeadlessPreflight *preflight) {
    if (!file || !request || !preflight) return;
    fprintf(file, "{\n");
    if (runtime_spectral_rows.end) {
        fprintf(file,"  \"schema_version\":\"optic_film_rows_v1\",\n"
                     "  \"film_rows\":{\"width\":%d,\"height\":%d,\"begin\":%d,\"end\":%d,"
                     "\"frame\":%d,\"origin\":\"top_left\",\"samples\":\"all\"},\n",
                     request->width,request->height,runtime_spectral_rows.begin,
                     runtime_spectral_rows.end,request->start_frame);
    } else
        fprintf(file, "  \"schema_version\": \"ray_tracing_headless_summary_v1\",\n");
    const RayTracingCompactGeometry *proof = ray_tracing_compact_receipt;
    if (proof) {
        fprintf(file, "  \"compact_geometry\":{\"policy\":\"indexed_world_v1\","
                      "\"verified_prepares\":%d,\"indexed_instances\":%d,\"world_faces\":%d},\n",
                proof->prepares, proof->indexed_instances, proof->world_faces);
    }
    if (preflight->studio_context_sha256[0]) {
        fprintf(file, "  \"context_sha256\": ");
        RayTracingJsonWriteString(file,preflight->studio_context_sha256);
        fprintf(file, ",\n");
    }
    fprintf(file, "  \"run_id\": ");
    RayTracingJsonWriteString(file, request->run_id);
    fprintf(file, ",\n");
    fprintf(file, "  \"request_loaded\": %s,\n", preflight->request_loaded ? "true" : "false");
    fprintf(file, "  \"scene_applied\": %s,\n", preflight->scene_applied ? "true" : "false");
    fprintf(file, "  \"volume_attached\": %s,\n", preflight->volume_attached ? "true" : "false");
    fprintf(file, "  \"volume_summary_built\": %s,\n",
            preflight->volume_summary_built ? "true" : "false");
    fprintf(file, "  \"water_surface_source_found\": %s,\n",
            preflight->water_surface_source_found ? "true" : "false");
    fprintf(file, "  \"water_surface_loaded\": %s,\n",
            preflight->water_surface_loaded ? "true" : "false");
    fprintf(file, "  \"water_surface_mesh_attached\": %s,\n",
            preflight->water_surface_mesh_attached ? "true" : "false");
    fprintf(file, "  \"route_family\": ");
    RayTracingJsonWriteString(file, route_family_label(preflight->route.routeFamily));
    fprintf(file, ",\n");
    fprintf(file, "  \"route_native_3d\": %s,\n", preflight->route_native_3d ? "true" : "false");
    fprintf(file, "  \"prepared_frame\": %s,\n", preflight->prepared_frame ? "true" : "false");
    fprintf(file,
            "  \"evaluated_scene_bound\": %s,\n",
            preflight->evaluated_scene_bound ? "true" : "false");
    fprintf(file,
            "  \"evaluated_scene_source\": %d,\n",
            preflight->evaluated_scene_source);
    fprintf(file,
            "  \"evaluated_scene_first_frame\": %lld,\n",
            (long long)preflight->evaluated_scene_first_frame);
    fprintf(file,
            "  \"evaluated_scene_last_frame\": %lld,\n",
            (long long)preflight->evaluated_scene_last_frame);
    fprintf(file,
            "  \"evaluated_scene_scene_revision\": %llu,\n",
            (unsigned long long)preflight->evaluated_scene_scene_revision);
    fprintf(file,
            "  \"evaluated_scene_timeline_revision\": %llu,\n",
            (unsigned long long)preflight->evaluated_scene_timeline_revision);
    fprintf(file, "  \"evaluated_scene_light_id\": ");
    RayTracingJsonWriteString(file, preflight->evaluated_scene_light_id);
    fprintf(file, ",\n");
    /* Values belong to evaluated_scene_last_frame and the bound snapshot. */
    const RayEvaluatedCamera* camera = &preflight->evaluated_camera;
    const RayEvaluatedSimulationIdentity* cache=&preflight->evaluated_simulation;
    fprintf(file,"  \"evaluated_cache\": {\"valid\":%s,\"cache_id\":",cache->valid?"true":"false");
    RayTracingJsonWriteString(file,cache->cache_id);
    fprintf(file,",\"source_frame_index\":%lld,\"rate_numerator\":%u,\"rate_denominator\":%u,\"content_sha256\":",
        (long long)cache->source_frame_index,cache->source_rate.frames_per_second_numerator,
        cache->source_rate.frames_per_second_denominator);
    RayTracingJsonWriteString(file,cache->content_digest);fprintf(file,"},\n");
    const RayEvaluatedLight* light = &preflight->evaluated_light;
    fprintf(file, "  \"evaluated_camera\": {\"valid\": %s, \"position\": [%.17g, %.17g, %.17g], \"yaw\": %.17g, \"pitch\": %.17g, \"fov_y\": %.17g, \"zoom\": %.17g},\n",
            camera->valid ? "true" : "false", camera->position.x, camera->position.y,
            camera->position.z, camera->yaw_radians, camera->pitch_radians, camera->fov_y_degrees, camera->zoom);
    fprintf(file, "  \"evaluated_light\": {\"valid\": %s, \"position\": [%.17g, %.17g, %.17g], \"progress\": %.17g, \"intensity\": %.17g},\n",
            light->valid ? "true" : "false", light->position.x, light->position.y,
            light->position.z, light->progress, light->intensity);
    fprintf(file,"  \"evaluated_camera_orientation\": {\"enabled\":%s,\"fallback\":%s,\"forward\":[%.17g,%.17g,%.17g],\"up\":[%.17g,%.17g,%.17g]},\n",
        camera->has_orientation_frame?"true":"false",camera->orientation_fallback?"true":"false",
        camera->orientation_frame.forward[0],camera->orientation_frame.forward[1],camera->orientation_frame.forward[2],
        camera->orientation_frame.up[0],camera->orientation_frame.up[1],camera->orientation_frame.up[2]);
    fprintf(file,"  \"evaluated_objects\": [");
    for(size_t i=0;i<preflight->evaluated_object_count;++i) {
        const RayEvaluatedObjectTransform* object=&preflight->evaluated_objects[i];
        fprintf(file,"%s{\"object_id\":",i?",":"");RayTracingJsonWriteString(file,object->target_id);
        fprintf(file,",\"position\":[%.17g,%.17g,%.17g],\"has_rotation\":%s,\"rotation_radians\":[%.17g,%.17g,%.17g],\"source\":%d",object->position.x,object->position.y,object->position.z,object->has_rotation?"true":"false",object->rotation_radians.x,object->rotation_radians.y,object->rotation_radians.z,(int)object->source);
        if(object->source==RAY_EVALUATED_OBJECT_TRANSFORM_RIGID_RESULT) {
            fprintf(file,",\"source_tick\":%llu,\"body_id\":%u,\"orientation_wxyz\":[%.17g,%.17g,%.17g,%.17g],\"result_revision\":",(unsigned long long)object->source_tick,object->rigid_body_id,object->orientation_quaternion.w,object->orientation_quaternion.x,object->orientation_quaternion.y,object->orientation_quaternion.z);
            RayTracingJsonWriteString(file,object->rigid_result_revision);
            fprintf(file,",\"physical_input_sha256\":");RayTracingJsonWriteString(file,object->rigid_physical_input_sha256);
        }
        fprintf(file,"}");
    }
    fprintf(file,"],\n");
    fprintf(file, "  \"rendered_frames\": %s,\n", preflight->rendered_frames ? "true" : "false");
    fprintf(file, "  \"frames_rendered\": %d,\n", preflight->frames_rendered);
    fprintf(file, "  \"checkpoint\": {\n");
    fprintf(file,
            "    \"schema_version\": %d,\n",
            preflight->checkpoint_enabled
                ? RAY_TRACING_TEMPORAL_CHECKPOINT_SCHEMA_VERSION
                : 0);
    fprintf(file,
            "    \"enabled\": %s,\n",
            preflight->checkpoint_enabled ? "true" : "false");
    fprintf(file,
            "    \"resumed\": %s,\n",
            preflight->checkpoint_resumed ? "true" : "false");
    fprintf(file,
            "    \"resumed_subpasses\": %d,\n",
            preflight->checkpoint_resumed_subpasses);
    fprintf(file,
            "    \"resumed_active_subpass\": %d,\n",
            preflight->checkpoint_resumed_active_subpass);
    fprintf(file,
            "    \"resumed_tiles_in_subpass\": %zu,\n",
            preflight->checkpoint_resumed_tiles_in_subpass);
    fprintf(file,
            "    \"generations_written\": %d,\n",
            preflight->checkpoints_written);
    fprintf(file,
            "    \"tile_batch_generations_written\": %d,\n",
            preflight->tile_batch_checkpoints_written);
    fprintf(file,
            "    \"tile_batch_size\": %d,\n",
            request->checkpoint_tile_batch_size);
    fprintf(file,
            "    \"max_tile_batch_size\": %d,\n",
            request->checkpoint_max_tile_batch_size);
    fprintf(file,
            "    \"max_interval_ms\": %d,\n",
            request->checkpoint_max_interval_ms);
    fprintf(file,
            "    \"total_write_ms\": %.3f,\n",
            (double)preflight->checkpoint_total_write_nanoseconds / 1000000.0);
    fprintf(file,
            "    \"last_write_ms\": %.3f,\n",
            (double)preflight->checkpoint_last_write_nanoseconds / 1000000.0);
    fprintf(file,
            "    \"maximum_write_ms\": %.3f,\n",
            (double)preflight->checkpoint_maximum_write_nanoseconds / 1000000.0);
    fprintf(file, "    \"latest_path\": ");
    RayTracingJsonWriteString(file, preflight->checkpoint_latest_path);
    fprintf(file, ",\n");
    fprintf(file, "    \"latest_sha256\": ");
    RayTracingJsonWriteString(file, preflight->checkpoint_latest_sha256);
    fprintf(file, "\n  },\n");
    fprintf(file, "  \"runtime_scene_path\": ");
    RayTracingJsonWriteString(file, request->runtime_scene_path);
    fprintf(file, ",\n");
    fprintf(file, "  \"volume_source_path\": ");
    RayTracingJsonWriteString(file, request->volume_source_path);
    fprintf(file, ",\n");
    fprintf(file, "  \"volume_source_kind\": ");
    RayTracingJsonWriteString(file,
                      ray_tracing_agent_render_request_volume_kind_label(
                          request->volume_source_kind));
    fprintf(file, ",\n");
    fprintf(file, "  \"volume_visible\": %s,\n",
            request->volume_visible ? "true" : "false");
    if ((request->integrator_3d == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL) && preflight->prepared_frame)
    {
        RayTracingAgentRenderRequest effective=*request;
        if(preflight->spectral_transport.valid)effective.spectral=preflight->spectral_transport.profile;
        RayTracingHeadlessSpectral_Write(file,&effective,&preflight->spectral_readout,preflight->rendered_frames);
        RuntimeSpectralTransportSnapshot fallback={.valid=true,.terminal=preflight->rendered_frames,.profile=effective.spectral};
        json_object *transport=RuntimeSpectralTransportSnapshot_JSON(preflight->spectral_transport.valid?&preflight->spectral_transport:&fallback,true);
        if(transport) {fprintf(file,"  \"spectral_transport\":%s,\n",json_object_to_json_string_ext(transport,JSON_C_TO_STRING_PLAIN));json_object_put(transport);}
    }
    fprintf(file, "  \"integrator_3d\": ");
    RayTracingJsonWriteString(file,
                      ray_tracing_agent_render_request_integrator_label(
                          request->integrator_3d));
    fprintf(file, ",\n");
    fprintf(file, "  \"render\": {\n");
    fprintf(file, "    \"start_frame\": %d,\n", request->start_frame);
    fprintf(file, "    \"frame_count\": %d,\n", request->frame_count);
    fprintf(file, "    \"width\": %d,\n", request->width);
    fprintf(file, "    \"height\": %d,\n", request->height);
    fprintf(file, "    \"normalized_t\": %.9f,\n", request->normalized_t);
    fprintf(file, "    \"temporal_frames\": %d,\n", request->temporal_frames);
    {
        const RuntimeCameraPixelSampler3D sampler = RuntimeNative3DSampling_ResolveCameraSampler(RUNTIME_CAMERA_PIXEL_AUTO);
        fprintf(file, "    \"camera_pixel_sampler\": \"%s\",\n",
            (preflight->spectral_transport.valid?preflight->spectral_transport.profile.surface_path.enabled:request->spectral.surface_path.enabled) ? "jittered" :
            request->temporal_frames <= 1 || sampler == RUNTIME_CAMERA_PIXEL_CENTER ? "center" :
            sampler == RUNTIME_CAMERA_PIXEL_STRATIFIED ? "stratified" : "progressive_sobol_owen_v1");
    }
    fprintf(file, "    \"has_denoise_enabled_override\": %s,\n",
            request->has_denoise_enabled_override ? "true" : "false");
    fprintf(file, "    \"denoise_enabled\": %s\n",
            preflight->denoise_enabled ? "true" : "false");
    fprintf(file, "  },\n");
    fprintf(file, "  \"resources\": {\n");
    fprintf(file, "    \"has_budget\": %s,\n",
            request->has_resource_budget ? "true" : "false");
    fprintf(file, "    \"cpu_percent\": %d,\n", request->resource_cpu_percent);
    fprintf(file, "    \"max_workers\": %d,\n", request->resource_max_workers);
    fprintf(file, "    \"reserve_cpu_count\": %d\n", request->resource_reserve_cpu_count);
    fprintf(file, "  },\n");
    fprintf(file, "  \"denoise\": {\n");
    fprintf(file, "    \"has_request_override\": %s,\n",
            request->has_denoise_enabled_override ? "true" : "false");
    fprintf(file, "    \"enabled\": %s,\n",
            preflight->denoise_enabled ? "true" : "false");
    fprintf(file, "    \"applied\": %s\n",
            preflight->stats.denoiseRawPixelCount > 0 ? "true" : "false");
    fprintf(file, "  },\n");
    fprintf(file, "  \"inspection\": {\n");
    if (request->studio_shadow_mode) {
        bool chord=request->studio_shadow_mode==STUDIO_SHADOW_STABLE_CHORD;
        fprintf(file,"    \"studio_shadow_mode\": \"%s\", \"studio_shadow_model\": \""
                     "Fixed projected disk quadrature for sphere lamps only, %d samples per pass, "
                     "other light samplers unchanged. Straight visibility with %s, no refracted focusing\",\n",
                     chord?"stable_chord":"stable_disk",request->temporal_frames>1?4:8,
                     chord?"measured solid chords for all lights":"legacy one metre absorption floor");
    }
    if (request->studio_environment.receiverCount)
        fprintf(file,"    \"studio_receiver_model\": \"linear mix, one ideal opaque reflection per path, depth 8, 20 secondary rays per sample\",\n");
    if (request->studio_environment.enabled)
        fprintf(file,"    \"studio_environment\": %s,\n"
                     "    \"studio_environment_model\": \"World gradient on camera and glass misses, "
                     "additive distant cards on secondary misses by last event, opaque RGB multiplier, "
                     "no card illumination or shadow sampling\",\n",request->studio_environment_json);
    if (request->studio_spheres_json[0])
        fprintf(file,"    \"studio_spheres\": %s,\n"
                     "    \"studio_geometry\": \"analytic glass spheres about mesh pivots, no face attributes\",\n",
                     request->studio_spheres_json);
    if (request->inspection_preset==RAY_TRACING_AGENT_RENDER_PRESET_GLASS_STUDIO)
        fprintf(file,"    \"glass_studio\": {\"approximation\":\"sharp RGB direct receivers, environment reflection cards, no indirect or caustics\","
                     "\"max_interface_depth\":8,\"max_secondary_rays_per_sample\":20,\"throughput_cutoff\":0.002,"
                     "\"studio_exposure_ev\":%.17g,\"studio_card_gain\":%.17g,\"studio_pixel_budget\":%d,"
                     "\"camera_samples\":%lld,\"secondary_ray_ceiling\":%lld},\n",
                     request->studio_exposure_ev,request->studio_card_gain,request->studio_pixel_budget,
                     (long long)request->width*request->height*request->temporal_frames,
                     20LL*request->width*request->height*request->temporal_frames);
    fprintf(file, "    \"preset\": ");
    RayTracingJsonWriteString(file,
                      ray_tracing_agent_render_request_inspection_preset_label(
                          request->inspection_preset));
    fprintf(file, ",\n");
    fprintf(file, "    \"has_camera_zoom_override\": %s,\n",
            request->has_camera_zoom_override ? "true" : "false");
    fprintf(file, "    \"camera_zoom\": %.9f,\n", request->camera_zoom_override);
    fprintf(file, "    \"has_camera_position_override\": %s,\n",
            request->has_camera_position_override ? "true" : "false");
    fprintf(file, "    \"camera_position\": { \"x\": %.9f, \"y\": %.9f, \"z\": %.9f },\n",
            request->camera_position_x,
            request->camera_position_y,
            request->camera_position_z);
    fprintf(file, "    \"has_camera_look_at_override\": %s,\n",
            request->has_camera_look_at_override ? "true" : "false");
    fprintf(file, "    \"camera_look_at\": { \"x\": %.9f, \"y\": %.9f, \"z\": %.9f },\n",
            request->camera_look_at_x,
            request->camera_look_at_y,
            request->camera_look_at_z);
    fprintf(file, "    \"has_environment_brightness_override\": %s,\n",
            request->has_environment_brightness_override ? "true" : "false");
    fprintf(file, "    \"environment_brightness\": %.9f,\n",
            request->environment_brightness_override);
    fprintf(file, "    \"has_ambient_strength_override\": %s,\n",
            request->has_ambient_strength_override ? "true" : "false");
    fprintf(file, "    \"ambient_strength\": %.9f,\n", request->ambient_strength_override);
    fprintf(file, "    \"has_environment_light_mode_override\": %s,\n",
            request->has_environment_light_mode_override ? "true" : "false");
    fprintf(file, "    \"environment_light_mode\": ");
    RayTracingJsonWriteString(file, environment_light_mode_label(request->environment_light_mode_override));
    fprintf(file, ",\n");
    fprintf(file, "    \"has_environment_preset_override\": %s,\n",
            request->has_environment_preset_override ? "true" : "false");
    fprintf(file, "    \"environment_preset\": ");
    RayTracingJsonWriteString(file,
                      RuntimeEnvironment3DPresetLabel(
                          (EnvironmentPreset)request->environment_preset_override));
    fprintf(file, ",\n");
    fprintf(file, "    \"has_background_brightness_override\": %s,\n",
            request->has_background_brightness_override ? "true" : "false");
    fprintf(file, "    \"background_brightness\": %.9f,\n",
            request->background_brightness_override);
    fprintf(file, "    \"has_background_color_override\": %s,\n",
            request->has_background_color_override ? "true" : "false");
    fprintf(file, "    \"background_color\": { \"r\": %.9f, \"g\": %.9f, \"b\": %.9f },\n",
            request->background_color_r,
            request->background_color_g,
            request->background_color_b);
    fprintf(file, "    \"has_top_fill_strength_override\": %s,\n",
            request->has_top_fill_strength_override ? "true" : "false");
    fprintf(file, "    \"top_fill_strength\": %.9f,\n", request->top_fill_strength_override);
    fprintf(file, "    \"has_light_intensity_override\": %s,\n",
            request->has_light_intensity_override ? "true" : "false");
    fprintf(file, "    \"light_intensity\": %.9f,\n", request->light_intensity_override);
    fprintf(file, "    \"has_light_radius_override\": %s,\n",
            request->has_light_radius_override ? "true" : "false");
    fprintf(file, "    \"light_radius\": %.9f,\n", request->light_radius_override);
    fprintf(file, "    \"has_forward_decay_override\": %s,\n",
            request->has_forward_decay_override ? "true" : "false");
    fprintf(file, "    \"forward_decay\": %.9f,\n", request->forward_decay_override);
    const SceneAtmosphereAttachment* retained=SceneAtmosphereRuntimeRead();
    json_object* optics=retained->present?SceneAtmosphereOpticsToJson(&retained->optics):NULL;
    fprintf(file,"    \"saved_atmosphere_optics\": %s,\n",optics?json_object_to_json_string_ext(optics,JSON_C_TO_STRING_PLAIN):"null");
    if(optics) json_object_put(optics);
    fprintf(file, "    \"volume_sampling_layout\": \"%s\",\n", (retained->present && retained->optics.present ? retained->optics.physical && retained->optics.cell_centered : request->volume_cell_centered) ? "cell_centered" : "legacy_node");
    fprintf(file, "    \"smoke_sky_error_budget\": %.12g,\n",request->smoke_sky_error_budget);
    fprintf(file, "    \"physical_smoke_optics\": %s,\n",request->has_smoke_optics ? "true" : "false");
    fprintf(file, "    \"smoke_reference_concentration_kg_m3\": %.12g,\n    \"smoke_mass_extinction_m2_kg\": %.12g,\n    \"smoke_scattering_albedo\": %.12g,\n    \"smoke_anisotropy\": %.12g,\n    \"smoke_sky_illumination\": %s,\n",request->smoke_reference_concentration,request->smoke_mass_extinction,request->smoke_albedo,request->smoke_anisotropy,request->smoke_sky_illumination ? "true" : "false");
    fprintf(file, "    \"has_volume_scatter_gain_override\": %s,\n",
            request->has_volume_scatter_gain_override ? "true" : "false");
    fprintf(file, "    \"volume_scatter_gain\": %.9f,\n",
            request->volume_scatter_gain_override);
    fprintf(file, "    \"has_caustic_volume_scatter_gain_override\": %s,\n",
            request->has_caustic_volume_scatter_gain_override ? "true" : "false");
    fprintf(file, "    \"caustic_volume_scatter_gain\": %.9f,\n",
            request->caustic_volume_scatter_gain_override);
    fprintf(file, "    \"has_volume_density_scale_override\": %s,\n",
            request->has_volume_density_scale_override ? "true" : "false");
    fprintf(file, "    \"volume_density_scale\": %.9f,\n",
            request->volume_density_scale_override);
    fprintf(file, "    \"has_volume_density_gamma_override\": %s,\n",
            request->has_volume_density_gamma_override ? "true" : "false");
    fprintf(file, "    \"volume_density_gamma\": %.9f,\n",
            request->volume_density_gamma_override);
    fprintf(file, "    \"has_volume_absorption_gain_override\": %s,\n",
            request->has_volume_absorption_gain_override ? "true" : "false");
    fprintf(file, "    \"volume_absorption_gain\": %.9f,\n",
            request->volume_absorption_gain_override);
    fprintf(file, "    \"has_volume_opacity_clamp_override\": %s,\n",
            request->has_volume_opacity_clamp_override ? "true" : "false");
    fprintf(file, "    \"volume_opacity_clamp\": %.9f,\n",
            request->volume_opacity_clamp_override);
    fprintf(file, "    \"has_volume_step_scale_override\": %s,\n",
            request->has_volume_step_scale_override ? "true" : "false");
    fprintf(file, "    \"volume_step_scale\": %.9f,\n",
            request->volume_step_scale_override);
    fprintf(file, "    \"has_secondary_diffuse_samples_3d_override\": %s,\n",
            request->has_secondary_diffuse_samples_3d_override ? "true" : "false");
    fprintf(file, "    \"secondary_diffuse_samples_3d\": %d,\n",
            request->secondary_diffuse_samples_3d_override);
    fprintf(file, "    \"has_transmission_samples_3d_override\": %s,\n",
            request->has_transmission_samples_3d_override ? "true" : "false");
    fprintf(file, "    \"transmission_samples_3d\": %d,\n",
            request->transmission_samples_3d_override);
    fprintf(file, "    \"has_trace_route_override\": %s,\n",
            request->has_trace_route_override ? "true" : "false");
    fprintf(file, "    \"trace_route\": ");
    RayTracingJsonWriteString(file, RuntimeRay3DTraceRouteLabel(request->trace_route));
    fprintf(file, ",\n");
    fprintf(file, "    \"has_caustic_mode_override\": %s,\n",
            request->has_caustic_mode_override ? "true" : "false");
    fprintf(file, "    \"caustic_mode\": \"%s\",\n",
            RuntimeDisneyV2_3D_CausticModeLabel(request->caustic_mode));
    fprintf(file, "    \"has_caustic_product_mode_override\": %s,\n",
            request->has_caustic_product_mode_override ? "true" : "false");
    fprintf(file, "    \"caustic_product_mode\": \"%s\",\n",
            RuntimeCausticProductMode3D_Label(
                request->caustic_photon_integration_settings.productMode));
    fprintf(file, "    \"caustic_photon_quality\": \"%s\",\n",
            RuntimeCausticPhotonBudgetTier3D_Label(
                request->caustic_photon_integration_settings.qualityTier));
    fprintf(file, "    \"caustic_photon_consumer\": \"%s\",\n",
            RuntimeCausticPhotonConsumer3D_Label(
                request->caustic_photon_integration_settings.consumer));
    fprintf(file, "    \"caustic_photon_surface_estimator\": \"%s\",\n",
            RuntimeCausticPhotonEstimator3D_Label(
                request->caustic_photon_integration_settings.surfaceEstimator));
    fprintf(file,
            "    \"caustic_photon_surface_gather_neighbors\": %llu,\n",
            (unsigned long long)request->caustic_photon_integration_settings
                .surfaceGatherNeighborCount);
    fprintf(file,
            "    \"caustic_photon_surface_gather_max_radius\": %.9f,\n",
            request->caustic_photon_integration_settings.surfaceGatherMaxRadius);
    fprintf(file, "    \"caustic_photon_volume_cache_backend\": \"%s\",\n",
            RuntimeCausticDistributedBeamStorageBackend3D_Label(
                request->caustic_photon_integration_settings
                    .volumeCacheStorageBackend));
    fprintf(file, "    \"caustic_render_contribution_enabled\": %s,\n",
            request->caustic_photon_integration_settings.renderContributionEnabled
                ? "true"
                : "false");
    fprintf(file,
            "    \"caustic_photon_surface_path_filter\": \"%s\",\n",
            RuntimeCausticPhotonSurfacePathFilter3D_Label(
                request->caustic_photon_integration_settings
                    .surfacePathFilter));
    fprintf(file,
            "    \"caustic_photon_surface_receiver_scene_object_index\": %d,\n",
            request->caustic_photon_integration_settings
                .surfaceReceiverSceneObjectIndex);
    fprintf(file,
            "    \"caustic_photon_surface_allow_active_medium_receiver\": %s,\n",
            request->caustic_photon_integration_settings
                    .surfaceAllowActiveMediumReceiver
                ? "true"
                : "false");
    fprintf(file, "    \"caustic_photon_render_prep_population_enabled\": %s,\n",
            request->caustic_photon_render_prep_population_enabled ? "true"
                                                                   : "false");
    fprintf(file, "    \"caustic_photon_surface_diagnostics_enabled\": %s,\n",
            request->caustic_photon_surface_diagnostics_enabled ? "true"
                                                                 : "false");
    fprintf(file, "    \"caustic_photon_populated_callsite_readback_enabled\": %s,\n",
            request->caustic_photon_populated_callsite_readback_enabled ? "true"
                                                                        : "false");
    fprintf(file,
            "    \"caustic_photon_trace_populated_callsite_readback_enabled\": %s,\n",
            request->caustic_photon_trace_populated_callsite_readback_enabled
                ? "true"
                : "false");
    ray_tracing_headless_write_caustic_state_summary(file, request, preflight);
    fprintf(file, "    \"has_caustic_sidecar_enabled_override\": %s,\n",
            request->has_caustic_sidecar_enabled_override ? "true" : "false");
    fprintf(file, "    \"caustic_sidecar_enabled\": %s,\n",
            request->caustic_sidecar_enabled ? "true" : "false");
    fprintf(file, "    \"has_caustic_sidecar_strength_override\": %s,\n",
            request->has_caustic_sidecar_strength_override ? "true" : "false");
    fprintf(file, "    \"caustic_sidecar_strength\": %.9f,\n",
            request->caustic_sidecar_strength);
    fprintf(file, "    \"has_volume_tint_override\": %s,\n",
            request->has_volume_tint_override ? "true" : "false");
    fprintf(file, "    \"volume_tint\": { \"r\": %.9f, \"g\": %.9f, \"b\": %.9f },\n",
            request->volume_tint_r,
            request->volume_tint_g,
            request->volume_tint_b);
    fprintf(file, "    \"has_volume_albedo_override\": %s,\n",
            request->has_volume_albedo_override ? "true" : "false");
    fprintf(file, "    \"volume_albedo\": { \"r\": %.9f, \"g\": %.9f, \"b\": %.9f }\n",
            request->volume_albedo_r,
            request->volume_albedo_g,
            request->volume_albedo_b);
    fprintf(file, "  },\n");
    {
        const RuntimeEnvironment3D *environment = &preflight->environment_summary;
        const double ambient_strength =
            RuntimeEnvironment3D_AmbientStrength(environment);
        const double background_brightness =
            RuntimeEnvironment3D_BackgroundBrightness(environment);
        const bool ambient_contributes =
            preflight->environment_summary_built &&
            environment->lightMode == ENVIRONMENT_LIGHT_MODE_AMBIENT &&
            ambient_strength > 0.0;
        const bool background_contributes =
            preflight->environment_summary_built &&
            environment->lightMode == ENVIRONMENT_LIGHT_MODE_AMBIENT &&
            background_brightness > 0.0;
        const bool top_fill_contributes =
            preflight->environment_summary_built &&
            environment->lightMode == ENVIRONMENT_LIGHT_MODE_TOP_FILL &&
            environment->topFillIntensity > 0.0;
        fprintf(file, "  \"environment_lighting\": {\n");
        fprintf(file, "    \"built\": %s,\n",
                preflight->environment_summary_built ? "true" : "false");
        fprintf(file, "    \"mode\": ");
        RayTracingJsonWriteString(file, environment_light_mode_label(environment->lightMode));
        fprintf(file, ",\n");
        fprintf(file, "    \"preset\": ");
        RayTracingJsonWriteString(file, RuntimeEnvironment3DPresetLabel(environment->preset));
        fprintf(file, ",\n");
        fprintf(file, "    \"ambient_strength\": %.9f,\n", ambient_strength);
        fprintf(file, "    \"ambient_color\": [%.9f, %.9f, %.9f],\n",
                environment->ambientColor.x,
                environment->ambientColor.y,
                environment->ambientColor.z);
        fprintf(file, "    \"background_brightness\": %.9f,\n", background_brightness);
        fprintf(file, "    \"background_brightness_source\": ");
        RayTracingJsonWriteString(file,
                          environment->backgroundIntensityDerivedFromAmbient
                              ? "ambient_strength_compat"
                              : "background_brightness");
        fprintf(file, ",\n");
        fprintf(file, "    \"background_color\": [%.9f, %.9f, %.9f],\n",
                environment->backgroundColor.x,
                environment->backgroundColor.y,
                environment->backgroundColor.z);
        fprintf(file, "    \"background_top_color\": [%.9f, %.9f, %.9f],\n",
                environment->backgroundTopColor.x,
                environment->backgroundTopColor.y,
                environment->backgroundTopColor.z);
        fprintf(file, "    \"background_bottom_color\": [%.9f, %.9f, %.9f],\n",
                environment->backgroundBottomColor.x,
                environment->backgroundBottomColor.y,
                environment->backgroundBottomColor.z);
        fprintf(file, "    \"top_fill_strength\": %.9f,\n",
                environment->topFillIntensity);
        fprintf(file, "    \"ambient_surface_fill_contributes\": %s,\n",
                ambient_contributes ? "true" : "false");
        fprintf(file, "    \"background_miss_contributes\": %s,\n",
                background_contributes ? "true" : "false");
        fprintf(file, "    \"top_fill_contributes\": %s,\n",
                top_fill_contributes ? "true" : "false");
        fprintf(file, "    \"authored_direct_light_count\": %d\n",
                preflight->scene_summary.light_count);
        fprintf(file, "  },\n");
    }
    fprintf(file, "  \"registered_lights\": {\n");
    fprintf(file, "    \"light_count\": %d,\n", preflight->registered_light_count);
    fprintf(file, "    \"enabled_count\": %d,\n", preflight->registered_enabled_light_count);
    fprintf(file, "    \"shape_counts\": { \"point\": %d, \"sphere\": %d, \"disk\": %d, \"rect\": %d, \"mesh_emissive\": %d },\n",
            preflight->registered_light_point_count,
            preflight->registered_light_sphere_count,
            preflight->registered_light_disk_count,
            preflight->registered_light_rect_count,
            preflight->registered_light_mesh_emissive_count);
    fprintf(file, "    \"source_counts\": { \"authored\": %d, \"compatibility\": %d, \"material_emitter\": %d },\n",
            preflight->registered_light_authored_count,
            preflight->registered_light_compatibility_count,
            preflight->registered_light_material_emitter_count);
    fprintf(file, "    \"material_emitter_enabled_count\": %d,\n",
            preflight->registered_light_material_emitter_enabled_count);
    fprintf(file, "    \"mesh_area_sampler_only_count\": %d,\n",
            preflight->registered_light_mesh_area_sampler_only_count);
    fprintf(file, "    \"emission_profile_counts\": { \"omni\": %d, \"one_sided\": %d, \"two_sided\": %d },\n",
            preflight->registered_light_emission_omni_count,
            preflight->registered_light_emission_one_sided_count,
            preflight->registered_light_emission_two_sided_count);
    fprintf(file, "    \"radiometry_counts\": { \"legacy_intensity\": %d, \"lambertian_radiance\": %d },\n",
            preflight->registered_light_radiometry_legacy_count,
            preflight->registered_light_radiometry_lambertian_count);
    fprintf(file, "    \"emissive_candidate_count\": %d,\n",
            preflight->registered_light_emissive_candidate_count);
    fprintf(file, "    \"emissive_area\": %.9f,\n",
            preflight->registered_light_emissive_area);
    fprintf(file, "    \"emissive_weight\": %.9f,\n",
            preflight->registered_light_emissive_weight);
    fprintf(file, "    \"emissive_proxy_radius_max\": %.9f,\n",
            preflight->registered_light_emissive_proxy_radius_max);
    fprintf(file, "    \"first_position\": [%.9f, %.9f, %.9f],\n",
            preflight->registered_light_first_position_x,
            preflight->registered_light_first_position_y,
            preflight->registered_light_first_position_z);
    fprintf(file, "    \"first_radius\": %.9f,\n",
            preflight->registered_light_first_radius);
    fprintf(file, "    \"first_intensity\": %.9f,\n",
            preflight->registered_light_first_intensity);
    fprintf(file, "    \"first_radiance\": %.9f,\n",
            preflight->registered_light_first_radiance);
    fprintf(file, "    \"first_total_emitted_power\": [%.9f, %.9f, %.9f],\n",
            preflight->registered_light_first_total_power_r,
            preflight->registered_light_first_total_power_g,
            preflight->registered_light_first_total_power_b);
    fprintf(file, "    \"first_color\": [%.9f, %.9f, %.9f]\n",
            preflight->registered_light_first_color_r,
            preflight->registered_light_first_color_g,
            preflight->registered_light_first_color_b);
    fprintf(file, "  },\n");
    fprintf(file, "  \"light_timeline\": {\n");
    fprintf(file, "    \"sampled\": %s,\n",
            preflight->light_timeline_sampled ? "true" : "false");
    fprintf(file, "    \"frame\": %d,\n", request->start_frame);
    fprintf(file, "    \"target_id\": ");
    RayTracingJsonWriteString(file,
        preflight->light_timeline_sampled
            ? preflight->light_timeline_sample.target_id : "");
    fprintf(file, ",\n");
    fprintf(file, "    \"progress\": %.9f,\n",
            preflight->light_timeline_sample.progress);
    fprintf(file, "    \"position\": [%.9f, %.9f, %.9f],\n",
            preflight->light_timeline_sample.position.x,
            preflight->light_timeline_sample.position.y,
            preflight->light_timeline_sample.position.z);
    fprintf(file, "    \"world_speed_per_second\": %.9f,\n",
            preflight->light_timeline_sample.world_speed_per_second);
    fprintf(file, "    \"speed_valid\": %s\n",
            preflight->light_timeline_sample.speed_valid ? "true" : "false");
    fprintf(file, "  },\n");
    fprintf(file, "  \"object_audit_summary\": {\n");
    fprintf(file, "    \"enabled\": %s,\n", preflight->object_audit_enabled ? "true" : "false");
    fprintf(file, "    \"requested_max_dimension\": %d,\n", request->object_audit_max_dimension);
    fprintf(file, "    \"width\": %d,\n", preflight->object_audit_width);
    fprintf(file, "    \"height\": %d,\n", preflight->object_audit_height);
    fprintf(file, "    \"stride_x\": %d,\n", preflight->object_audit_stride_x);
    fprintf(file, "    \"stride_y\": %d,\n", preflight->object_audit_stride_y);
    fprintf(file, "    \"scale_factor\": %d,\n", preflight->object_audit_scale_factor);
    fprintf(file, "    \"sample_count\": %d,\n", preflight->object_audit_sample_count);
    fprintf(file, "    \"full_resolution_pixel_count\": %llu\n",
            (unsigned long long)((request->width > 0 && request->height > 0)
                                     ? ((unsigned long long)request->width *
                                        (unsigned long long)request->height)
                                     : 0ull));
    fprintf(file, "  },\n");
    fprintf(file, "  \"outputs\": {\n");
    fprintf(file, "    \"root\": ");
    RayTracingJsonWriteString(file, request->output_root);
    fprintf(file, ",\n");
    fprintf(file, "    \"frame_dir\": ");
    RayTracingJsonWriteString(file, preflight->frame_dir);
    fprintf(file, ",\n");
    fprintf(file, "    \"first_frame_path\": ");
    RayTracingJsonWriteString(file, preflight->first_frame_path);
    fprintf(file, ",\n");
    fprintf(file, "    \"last_frame_path\": ");
    RayTracingJsonWriteString(file, preflight->last_frame_path);
    fprintf(file, ",\n");
    fprintf(file, "    \"video_enabled\": %s,\n", request->video_enabled ? "true" : "false");
    fprintf(file, "    \"video_path\": ");
    RayTracingJsonWriteString(file, request->video_path);
    fprintf(file, ",\n");
    fprintf(file, "    \"video_fps\": %d", request->video_fps);
    fprintf(file, "\n");
    fprintf(file, "  },\n");
    fprintf(file, "  \"scene_summary\": {\n");
    fprintf(file, "    \"valid_contract\": %s,\n",
            preflight->scene_summary.valid_contract ? "true" : "false");
    fprintf(file, "    \"scene_id\": ");
    RayTracingJsonWriteString(file, preflight->scene_summary.scene_id);
    fprintf(file, ",\n");
    fprintf(file, "    \"object_count\": %d,\n", preflight->scene_summary.object_count);
    fprintf(file, "    \"material_count\": %d,\n", preflight->scene_summary.material_count);
    fprintf(file, "    \"light_count\": %d,\n", preflight->scene_summary.light_count);
    fprintf(file, "    \"camera_count\": %d\n", preflight->scene_summary.camera_count);
    fprintf(file, "  },\n");
    fprintf(file, "  \"object_motion\": {\n");
    fprintf(file, "    \"valid\": %s,\n",
            preflight->object_motion_summary.valid ? "true" : "false");
    fprintf(file, "    \"has_object_motion_tracks\": %s,\n",
            preflight->object_motion_summary.has_object_motion_tracks ? "true" : "false");
    fprintf(file, "    \"total_tracks\": %d,\n", preflight->object_motion_summary.total_tracks);
    fprintf(file, "    \"stored_tracks\": %d,\n", preflight->object_motion_summary.stored_tracks);
    fprintf(file, "    \"enabled_tracks\": %d,\n", preflight->object_motion_summary.enabled_tracks);
    fprintf(file, "    \"disabled_tracks\": %d,\n", preflight->object_motion_summary.disabled_tracks);
    fprintf(file, "    \"matched_tracks\": %d,\n", preflight->object_motion_summary.matched_tracks);
    fprintf(file, "    \"unmatched_tracks\": %d,\n", preflight->object_motion_summary.unmatched_tracks);
    fprintf(file, "    \"unsupported_tracks\": %d,\n",
            preflight->object_motion_summary.unsupported_tracks);
    fprintf(file, "    \"duplicate_tracks\": %d,\n",
            preflight->object_motion_summary.duplicate_tracks);
    fprintf(file, "    \"authored_path_tracks\": %d,\n",
            preflight->object_motion_summary.authored_path_tracks);
    fprintf(file, "    \"physics_tracks\": %d,\n", preflight->object_motion_summary.physics_tracks);
    fprintf(file, "    \"position_path_tracks\": %d,\n",
            preflight->object_motion_summary.position_path_tracks);
    fprintf(file, "    \"rotation_keyframe_tracks\": %d,\n",
            preflight->object_motion_summary.rotation_keyframe_tracks);
    fprintf(file, "    \"sampled_tracks\": %d,\n",
            preflight->object_motion_summary.sampled_tracks);
    fprintf(file, "    \"has_executable_motion\": %s,\n",
            preflight->object_motion_summary.has_executable_motion ? "true" : "false");
    fprintf(file, "    \"first_object_id\": ");
    RayTracingJsonWriteString(file, preflight->object_motion_summary.first_object_id);
    fprintf(file, ",\n");
    fprintf(file, "    \"first_unmatched_object_id\": ");
    RayTracingJsonWriteString(file, preflight->object_motion_summary.first_unmatched_object_id);
    fprintf(file, ",\n");
    fprintf(file, "    \"first_unsupported_object_id\": ");
    RayTracingJsonWriteString(file, preflight->object_motion_summary.first_unsupported_object_id);
    fprintf(file, ",\n");
    fprintf(file, "    \"diagnostics\": ");
    RayTracingJsonWriteString(file, preflight->object_motion_summary.diagnostics);
    fprintf(file, "\n");
    fprintf(file, "  },\n");
    fprintf(file, "  \"volume_summary\": {\n");
    fprintf(file, "    \"enabled\": %s,\n", preflight->volume_summary.enabled ? "true" : "false");
    fprintf(file, "    \"debug_overlay_enabled\": %s,\n",
            preflight->volume_summary.debugOverlayEnabled ? "true" : "false");
    fprintf(file, "    \"has_data\": %s,\n", preflight->volume_summary.hasData ? "true" : "false");
    fprintf(file, "    \"layout_valid\": %s,\n",
            preflight->volume_summary.layoutValid ? "true" : "false");
    fprintf(file, "    \"has_density\": %s,\n",
            preflight->volume_summary.hasDensity ? "true" : "false");
    fprintf(file, "    \"has_velocity\": %s,\n",
            preflight->volume_summary.hasVelocity ? "true" : "false");
    fprintf(file, "    \"has_pressure\": %s,\n",
            preflight->volume_summary.hasPressure ? "true" : "false");
    fprintf(file, "    \"has_solid_mask\": %s,\n",
            preflight->volume_summary.hasSolidMask ? "true" : "false");
    fprintf(file, "    \"grid_w\": %u,\n", preflight->volume_summary.gridW);
    fprintf(file, "    \"grid_h\": %u,\n", preflight->volume_summary.gridH);
    fprintf(file, "    \"grid_d\": %u,\n", preflight->volume_summary.gridD);
    fprintf(file, "    \"cell_count\": %llu,\n",
            (unsigned long long)preflight->volume_summary.cellCount);
    fprintf(file, "    \"density_non_zero_cell_count\": %llu,\n",
            (unsigned long long)preflight->volume_summary.densityNonZeroCellCount);
    fprintf(file, "    \"density_min\": %.9f,\n", preflight->volume_summary.densityMin);
    fprintf(file, "    \"density_max\": %.9f\n", preflight->volume_summary.densityMax);
    fprintf(file, "  },\n");
    fprintf(file, "  \"volume_frame_selection\": {\n");
    fprintf(file, "    \"built\": %s,\n",
            preflight->volume_frame_selection_built ? "true" : "false");
    fprintf(file, "    \"dynamic\": %s,\n",
            preflight->volume_frame_selection_dynamic ? "true" : "false");
    fprintf(file, "    \"requested_first_frame_index\": %d,\n",
            preflight->volume_requested_first_frame_index);
    fprintf(file, "    \"requested_last_frame_index\": %d,\n",
            preflight->volume_requested_last_frame_index);
    fprintf(file, "    \"loaded_first_frame_index\": %llu,\n",
            (unsigned long long)preflight->volume_loaded_first_frame_index);
    fprintf(file, "    \"loaded_last_frame_index\": %llu,\n",
            (unsigned long long)preflight->volume_loaded_last_frame_index);
    fprintf(file, "    \"selected_first_frame_path\": ");
    RayTracingJsonWriteString(file, preflight->volume_selected_first_frame_path);
    fprintf(file, ",\n");
    fprintf(file, "    \"selected_last_frame_path\": ");
    RayTracingJsonWriteString(file, preflight->volume_selected_last_frame_path);
    fprintf(file, "\n");
    fprintf(file, "  },\n");
    fprintf(file, "  \"water_surface\": {\n");
    fprintf(file, "    \"source_found\": %s,\n",
            preflight->water_surface_source_found ? "true" : "false");
    fprintf(file, "    \"loaded\": %s,\n",
            preflight->water_surface_loaded ? "true" : "false");
    fprintf(file, "    \"frame_selection_built\": %s,\n",
            preflight->water_surface_frame_selection_built ? "true" : "false");
    fprintf(file, "    \"dynamic\": %s,\n",
            preflight->water_surface_frame_selection_dynamic ? "true" : "false");
    fprintf(file, "    \"mesh_attached\": %s,\n",
            preflight->water_surface_mesh_attached ? "true" : "false");
    fprintf(file, "    \"triangle_count\": %d,\n",
            preflight->water_surface_triangle_count);
    fprintf(file, "    \"requested_first_frame_index\": %d,\n",
            preflight->water_surface_requested_first_frame_index);
    fprintf(file, "    \"requested_last_frame_index\": %d,\n",
            preflight->water_surface_requested_last_frame_index);
    fprintf(file, "    \"loaded_first_frame_index\": %llu,\n",
            (unsigned long long)preflight->water_surface_loaded_first_frame_index);
    fprintf(file, "    \"loaded_last_frame_index\": %llu,\n",
            (unsigned long long)preflight->water_surface_loaded_last_frame_index);
    fprintf(file, "    \"manifest_path\": ");
    RayTracingJsonWriteString(file, preflight->water_surface_manifest_path);
    fprintf(file, ",\n");
    fprintf(file, "    \"selected_first_frame_path\": ");
    RayTracingJsonWriteString(file, preflight->water_surface_selected_first_frame_path);
    fprintf(file, ",\n");
    fprintf(file, "    \"selected_last_frame_path\": ");
    RayTracingJsonWriteString(file, preflight->water_surface_selected_last_frame_path);
    fprintf(file, ",\n");
    fprintf(file, "    \"surface_axis\": ");
    RayTracingJsonWriteString(file, preflight->water_surface_axis);
    fprintf(file, ",\n");
    fprintf(file, "    \"grid_w\": %u,\n", preflight->water_surface_grid_w);
    fprintf(file, "    \"grid_d\": %u,\n", preflight->water_surface_grid_d);
    fprintf(file, "    \"sample_count\": %llu,\n",
            (unsigned long long)preflight->water_surface_sample_count);
    fprintf(file, "    \"wet_columns\": %u,\n", preflight->water_surface_wet_columns);
    fprintf(file, "    \"dry_columns\": %u,\n", preflight->water_surface_dry_columns);
    fprintf(file, "    \"solid_columns\": %u,\n", preflight->water_surface_solid_columns);
    fprintf(file, "    \"water_cells\": %u,\n", preflight->water_surface_water_cells);
    fprintf(file, "    \"surface_min_y\": %.9f,\n", preflight->water_surface_min_y);
    fprintf(file, "    \"surface_max_y\": %.9f,\n", preflight->water_surface_max_y);
    fprintf(file, "    \"surface_avg_y\": %.9f,\n", preflight->water_surface_avg_y);
    fprintf(file, "    \"max_slope\": %.9f,\n", preflight->water_surface_max_slope);
    fprintf(file, "    \"finite_normals\": %s,\n",
            preflight->water_surface_finite_normals ? "true" : "false");
    fprintf(file, "    \"water_body\": {\n");
    fprintf(file, "      \"boundary_contract_present\": %s,\n",
            preflight->water_body_boundary_present ? "true" : "false");
    fprintf(file, "      \"active\": %s,\n",
            preflight->water_body_active ? "true" : "false");
    fprintf(file, "      \"closure_mode\": ");
    RayTracingJsonWriteString(file, preflight->water_body_closure_mode);
    fprintf(file, ",\n      \"body_id\": ");
    RayTracingJsonWriteString(file, preflight->water_body_id);
    fprintf(file, ",\n      \"container_id\": ");
    RayTracingJsonWriteString(file, preflight->water_body_container_id);
    fprintf(file, ",\n      \"material_id\": ");
    RayTracingJsonWriteString(file, preflight->water_body_material_id);
    fprintf(file, ",\n      \"medium_id\": ");
    RayTracingJsonWriteString(file, preflight->water_body_medium_id);
    fprintf(file,
            ",\n      \"container_inner_bounds_m\": {\"min_x\": %.9f, "
            "\"max_x\": %.9f, \"min_y\": %.9f, \"max_y\": %.9f, "
            "\"min_z\": %.9f, \"max_z\": %.9f},\n",
            preflight->water_body_min_x, preflight->water_body_max_x,
            preflight->water_body_min_y, preflight->water_body_max_y,
            preflight->water_body_min_z, preflight->water_body_max_z);
    fprintf(file,
            "      \"sample_classification\": {\"wet\": %u, "
            "\"dry_container\": %u, \"solid_occluder\": %u},\n",
            preflight->water_body_wet_samples,
            preflight->water_body_dry_container_samples,
            preflight->water_body_solid_occluder_samples);
    fprintf(file, "      \"optical_contact\": \"%s\",\n",
            preflight->water_body_wet_container_contact ? "wet_container" : "separated");
    fprintf(file, "      \"generated_contact_bounds_scene_m\": [%.9f, %.9f, %.9f, %.9f, %.9f],\n",
            preflight->water_body_contact_bounds[0], preflight->water_body_contact_bounds[1],
            preflight->water_body_contact_bounds[2], preflight->water_body_contact_bounds[3],
            preflight->water_body_contact_bounds[4]);
    fprintf(file, "      \"legacy_shell_suppressed\": %s,\n",
            preflight->water_body_legacy_shell_suppressed ? "true" : "false");
    fprintf(file, "      \"material_parity_valid\": %s,\n",
            preflight->water_body_material_parity_valid ? "true" : "false");
    fprintf(file,
            "      \"topology\": {\"components\": %d, \"boundary_edges\": %d, "
            "\"nonmanifold_edges\": %d, \"top_triangles\": %d, "
            "\"side_triangles\": %d, \"bottom_triangles\": %d, "
            "\"signed_volume\": %.12g, \"max_seam_error_m\": %.12g, "
            "\"valid\": %s}\n",
            preflight->water_body_component_count,
            preflight->water_body_boundary_edge_count,
            preflight->water_body_nonmanifold_edge_count,
            preflight->water_body_top_triangle_count,
            preflight->water_body_side_triangle_count,
            preflight->water_body_bottom_triangle_count,
            preflight->water_body_signed_volume,
            preflight->water_body_max_seam_error_m,
            preflight->water_body_topology_valid ? "true" : "false");
    fprintf(file, "    },\n");
    fprintf(file, "    \"material\": {\n");
    fprintf(file, "      \"ior\": %.9f,\n", preflight->water_surface_material_ior);
    fprintf(file, "      \"absorption_distance_m\": %.9f,\n",
            preflight->water_surface_absorption_distance_m);
    fprintf(file, "      \"absorption_rgb\": [%.9f, %.9f, %.9f],\n",
            preflight->water_surface_absorption_r,
            preflight->water_surface_absorption_g,
            preflight->water_surface_absorption_b);
    fprintf(file, "      \"reflectivity\": %.9f,\n",
            preflight->water_surface_material_reflectivity);
    fprintf(file, "      \"roughness\": %.9f\n",
            preflight->water_surface_material_roughness);
    fprintf(file, "    },\n");
    fprintf(file, "    \"payload\": {\n");
    fprintf(file, "      \"applied\": %s,\n",
            preflight->water_surface_material_payload_applied ? "true" : "false");
    fprintf(file, "      \"ior\": %.9f,\n", preflight->water_surface_payload_ior);
    fprintf(file, "      \"absorption_distance_m\": %.9f,\n",
            preflight->water_surface_payload_absorption_distance_m);
    fprintf(file, "      \"transparency\": %.9f,\n",
            preflight->water_surface_payload_transparency);
    fprintf(file, "      \"reflectivity\": %.9f,\n",
            preflight->water_surface_payload_reflectivity);
    fprintf(file, "      \"roughness\": %.9f,\n",
            preflight->water_surface_payload_roughness);
    fprintf(file, "      \"tint_rgb\": [%.9f, %.9f, %.9f],\n",
            preflight->water_surface_payload_tint_r,
            preflight->water_surface_payload_tint_g,
            preflight->water_surface_payload_tint_b);
    fprintf(file, "      \"absorption_transmittance_rgb\": [%.9f, %.9f, %.9f],\n",
            preflight->water_surface_payload_absorption_rgb[0],
            preflight->water_surface_payload_absorption_rgb[1],
            preflight->water_surface_payload_absorption_rgb[2]);
    fprintf(file, "      \"diffuse_weight\": %.9f\n", preflight->water_surface_payload_diffuse_weight);
    fprintf(file, "    }\n");
    fprintf(file, "  },\n");
    ray_tracing_headless_write_render_stats_summary(file, preflight);
    ray_tracing_headless_write_mirror_recursive_fidelity_summary(file, preflight);
    fprintf(file, "  \"procedural_surface_runtime\": {\n");
    fprintf(file, "    \"loaded\": %s,\n",
            preflight->mesh_asset_timing_stats.procedural_surface_assets > 0
                ? "true"
                : "false");
    fprintf(file, "    \"asset_count\": %d,\n",
            preflight->mesh_asset_timing_stats.procedural_surface_assets);
    fprintf(file, "    \"vertex_count\": %llu,\n",
            preflight->mesh_asset_timing_stats.procedural_surface_vertices);
    fprintf(file, "    \"semantic_cage_retained\": %s,\n",
            preflight->mesh_asset_timing_stats.procedural_surface_assets > 0
                ? "true"
                : "false");
    fprintf(file, "    \"derived_shell_replaceable\": %s,\n",
            preflight->mesh_asset_timing_stats.procedural_surface_assets > 0
                ? "true"
                : "false");
    fprintf(file, "    \"collision_owner\": ");
    RayTracingJsonWriteString(
        file,
        preflight->mesh_asset_timing_stats.procedural_surface_collision_owner);
    fprintf(file, ",\n");
    fprintf(file, "    \"cache_identity_sha256\": ");
    RayTracingJsonWriteString(
        file,
        preflight->mesh_asset_timing_stats
            .procedural_surface_cache_identity_sha256);
    fprintf(file, ",\n");
    fprintf(file, "    \"cage_digest_sha256\": ");
    RayTracingJsonWriteString(
        file,
        preflight->mesh_asset_timing_stats
            .procedural_surface_cage_digest_sha256);
    fprintf(file, ",\n");
    fprintf(file, "    \"shell_digest_sha256\": ");
    RayTracingJsonWriteString(
        file,
        preflight->mesh_asset_timing_stats
            .procedural_surface_shell_digest_sha256);
    fprintf(file, ",\n");
    fprintf(file, "    \"material_digest_sha256\": ");
    RayTracingJsonWriteString(
        file,
        preflight->mesh_asset_timing_stats
            .procedural_surface_material_digest_sha256);
    fprintf(file, "\n  },\n");
    fprintf(file, "  \"procedural_solid_material_runtime\": {\n");
    fprintf(file, "    \"loaded\": %s,\n",
            preflight->mesh_asset_timing_stats
                        .procedural_solid_material_assets > 0
                ? "true"
                : "false");
    fprintf(file, "    \"asset_count\": %d,\n",
            preflight->mesh_asset_timing_stats
                .procedural_solid_material_assets);
    fprintf(file, "    \"region_count\": %llu,\n",
            preflight->mesh_asset_timing_stats
                .procedural_solid_material_regions);
    fprintf(file, "    \"bound_triangle_count\": %d,\n",
            preflight->procedural_solid_material_bound_triangles);
    fprintf(file, "    \"material_triangle_counts\": {\n");
    fprintf(file, "      \"default\": %d,\n",
            preflight->procedural_solid_material_triangle_counts[0]);
    fprintf(file, "      \"mirror\": %d,\n",
            preflight->procedural_solid_material_triangle_counts[1]);
    fprintf(file, "      \"rough_metal\": %d,\n",
            preflight->procedural_solid_material_triangle_counts[2]);
    fprintf(file, "      \"glossy\": %d,\n",
            preflight->procedural_solid_material_triangle_counts[3]);
    fprintf(file, "      \"emissive\": %d,\n",
            preflight->procedural_solid_material_triangle_counts[4]);
    fprintf(file, "      \"transparent\": %d\n",
            preflight->procedural_solid_material_triangle_counts[5]);
    fprintf(file, "    },\n");
    fprintf(file, "    \"binding_digest_sha256\": ");
    RayTracingJsonWriteString(
        file,
        preflight->mesh_asset_timing_stats
            .procedural_solid_material_binding_digest_sha256);
    fprintf(file, ",\n");
    fprintf(file, "    \"mesh_digest_sha256\": ");
    RayTracingJsonWriteString(
        file,
        preflight->mesh_asset_timing_stats
            .procedural_solid_material_mesh_digest_sha256);
    fprintf(file, ",\n");
    fprintf(file, "    \"region_digest_sha256\": ");
    RayTracingJsonWriteString(
        file,
        preflight->mesh_asset_timing_stats
            .procedural_solid_material_region_digest_sha256);
    fprintf(file, ",\n");
    fprintf(file, "    \"named_surface_selectors\": ");
    ray_tracing_headless_write_named_surface_selector_readback(file);
    fprintf(file, ",\n");
    fprintf(file, "    \"authored_materials\": {\n");
    fprintf(file, "      \"loaded\": %s,\n",
            preflight->mesh_asset_timing_stats
                        .procedural_solid_authored_material_assets > 0
                ? "true"
                : "false");
    fprintf(file, "      \"asset_count\": %d,\n",
            preflight->mesh_asset_timing_stats
                .procedural_solid_authored_material_assets);
    fprintf(file, "      \"region_count\": %llu,\n",
            preflight->mesh_asset_timing_stats
                .procedural_solid_authored_material_regions);
    fprintf(file, "      \"bound_triangle_count\": %d,\n",
            preflight->procedural_solid_authored_material_bound_triangles);
    fprintf(file, "      \"binding_digest_sha256\": ");
    RayTracingJsonWriteString(
        file,
        preflight->mesh_asset_timing_stats
            .procedural_solid_authored_binding_digest_sha256);
    fprintf(file, "\n");
    fprintf(file, "    }\n");
    fprintf(file, "  },\n");
    fprintf(file, "  \"timing_breakdown\": {\n");
    fprintf(file, "    \"runtime_scene_apply_ms\": %.6f,\n",
            preflight->runtime_scene_apply_ms);
    fprintf(file, "    \"runtime_scene_preflight_ms\": %.6f,\n",
            preflight->runtime_scene_preflight_ms);
    fprintf(file, "    \"native_prepare_frame_ms\": %.6f,\n",
            preflight->native_prepare_frame_ms);
    fprintf(file, "    \"object_audit_ms\": %.6f,\n", preflight->object_audit_ms);
    fprintf(file, "    \"render_frames_ms\": %.6f,\n", preflight->render_frames_ms);
    fprintf(file, "    \"render_trace_ms\": %.6f,\n", preflight->render_trace_ms);
    fprintf(file, "    \"frame_analysis_ms\": %.6f,\n", preflight->frame_analysis_ms);
    fprintf(file, "    \"frame_write_ms\": %.6f,\n", preflight->frame_write_ms);
    fprintf(file, "    \"video_encode_ms\": %.6f,\n", preflight->video_encode_ms);
    fprintf(file, "    \"total_run_ms\": %.6f,\n", preflight->total_run_ms);
    fprintf(file, "    \"mesh_asset_loader\": {\n");
    fprintf(file, "      \"total_ms\": %.6f,\n",
            preflight->mesh_asset_timing_stats.total_ms);
    fprintf(file, "      \"scene_read_ms\": %.6f,\n",
            preflight->mesh_asset_timing_stats.scene_read_ms);
    fprintf(file, "      \"scene_parse_ms\": %.6f,\n",
            preflight->mesh_asset_timing_stats.scene_parse_ms);
    fprintf(file, "      \"sidecar_path_resolution_ms\": %.6f,\n",
            preflight->mesh_asset_timing_stats.sidecar_path_resolution_ms);
    fprintf(file, "      \"asset_load_total_ms\": %.6f,\n",
            preflight->mesh_asset_timing_stats.asset_load_total_ms);
    fprintf(file, "      \"asset_runtime_document_load_ms\": %.6f,\n",
            preflight->mesh_asset_timing_stats.asset_runtime_document_load_ms);
    fprintf(file, "      \"asset_persistent_cache_mode\": ");
    RayTracingJsonWriteString(
        file,
        ray_tracing_headless_mesh_asset_persistent_cache_mode_label(
            preflight->mesh_asset_timing_stats.asset_persistent_cache_mode));
    fprintf(file, ",\n");
    fprintf(file, "      \"asset_persistent_cache_read_ms\": %.6f,\n",
            preflight->mesh_asset_timing_stats.asset_persistent_cache_read_ms);
    fprintf(file, "      \"asset_persistent_cache_write_ms\": %.6f,\n",
            preflight->mesh_asset_timing_stats.asset_persistent_cache_write_ms);
    fprintf(file, "      \"asset_document_copy_ms\": %.6f,\n",
            preflight->mesh_asset_timing_stats.asset_document_copy_ms);
    fprintf(file, "      \"asset_load_calls\": %d,\n",
            preflight->mesh_asset_timing_stats.asset_load_calls);
    fprintf(file, "      \"asset_cache_hits\": %d,\n",
            preflight->mesh_asset_timing_stats.asset_cache_hits);
    fprintf(file, "      \"asset_cache_misses\": %d,\n",
            preflight->mesh_asset_timing_stats.asset_cache_misses);
    fprintf(file, "      \"asset_persistent_cache_hits\": %d,\n",
            preflight->mesh_asset_timing_stats.asset_persistent_cache_hits);
    fprintf(file, "      \"asset_persistent_cache_misses\": %d,\n",
            preflight->mesh_asset_timing_stats.asset_persistent_cache_misses);
    fprintf(file, "      \"asset_persistent_cache_writes\": %d,\n",
            preflight->mesh_asset_timing_stats.asset_persistent_cache_writes);
    fprintf(file, "      \"asset_persistent_cache_invalidations\": %d,\n",
            preflight->mesh_asset_timing_stats.asset_persistent_cache_invalidations);
    fprintf(file, "      \"asset_persistent_cache_refreshes\": %d,\n",
            preflight->mesh_asset_timing_stats.asset_persistent_cache_refreshes);
    fprintf(file, "      \"loaded_assets\": %d,\n",
            preflight->mesh_asset_timing_stats.loaded_assets);
    fprintf(file, "      \"loaded_instances\": %d,\n",
            preflight->mesh_asset_timing_stats.loaded_instances);
    fprintf(file, "      \"loaded_asset_bytes\": %llu,\n",
            preflight->mesh_asset_timing_stats.loaded_asset_bytes);
    fprintf(file, "      \"loaded_vertices\": %llu,\n",
            preflight->mesh_asset_timing_stats.loaded_vertices);
    fprintf(file, "      \"loaded_triangles\": %llu\n",
            preflight->mesh_asset_timing_stats.loaded_triangles);
    fprintf(file, "    },\n");
    fprintf(file, "    \"scene_builder\": {\n");
    fprintf(file, "      \"total_ms\": %.6f,\n",
            preflight->scene_builder_timing_stats.total_ms);
    fprintf(file, "      \"primitive_seed_ms\": %.6f,\n",
            preflight->scene_builder_timing_stats.primitive_seed_ms);
    fprintf(file, "      \"mesh_append_total_ms\": %.6f,\n",
            preflight->scene_builder_timing_stats.mesh_append_total_ms);
    fprintf(file, "      \"mesh_append_reserve_ms\": %.6f,\n",
            preflight->scene_builder_timing_stats.mesh_append_reserve_ms);
    fprintf(file, "      \"mesh_append_expand_ms\": %.6f,\n",
            preflight->scene_builder_timing_stats.mesh_append_expand_ms);
    fprintf(file, "      \"bvh_rebuild_wall_ms\": %.6f,\n",
            preflight->scene_builder_timing_stats.bvh_rebuild_wall_ms);
    fprintf(file, "      \"mesh_append_calls\": %d,\n",
            preflight->scene_builder_timing_stats.mesh_append_calls);
    fprintf(file, "      \"mesh_append_assets\": %d,\n",
            preflight->scene_builder_timing_stats.mesh_append_assets);
    fprintf(file, "      \"mesh_append_instances\": %d,\n",
            preflight->scene_builder_timing_stats.mesh_append_instances);
    fprintf(file, "      \"mesh_append_triangles_expected\": %d,\n",
            preflight->scene_builder_timing_stats.mesh_append_triangles_expected);
    fprintf(file, "      \"mesh_append_triangles_appended\": %d\n",
            preflight->scene_builder_timing_stats.mesh_append_triangles_appended);
    fprintf(file, "    }\n");
    fprintf(file, "  },\n");
    ray_tracing_headless_write_startup_load_timing_matrix(file, preflight);
    fprintf(file, "  \"prepared_scene_cache\": {\n");
    fprintf(file, "    \"valid\": %s,\n",
            preflight->prepared_scene_cache_stats.valid ? "true" : "false");
    fprintf(file, "    \"generation\": %llu,\n",
            (unsigned long long)preflight->prepared_scene_cache_stats.generation);
    fprintf(file, "    \"cached_generation\": %llu,\n",
            (unsigned long long)preflight->prepared_scene_cache_stats.cachedGeneration);
    fprintf(file, "    \"hits\": %llu,\n",
            (unsigned long long)preflight->prepared_scene_cache_stats.hits);
    fprintf(file, "    \"misses\": %llu,\n",
            (unsigned long long)preflight->prepared_scene_cache_stats.misses);
    fprintf(file, "    \"stores\": %llu,\n",
            (unsigned long long)preflight->prepared_scene_cache_stats.stores);
    fprintf(file, "    \"single_frame_transfers\": %llu,\n",
            (unsigned long long)preflight->prepared_scene_cache_stats.singleFrameTransfers);
    fprintf(file, "    \"invalidations\": %llu,\n",
            (unsigned long long)preflight->prepared_scene_cache_stats.invalidations);
    fprintf(file, "    \"static_geometry_reuse_enabled\": %s,\n",
            preflight->prepared_scene_cache_stats.staticGeometryReuseEnabled ? "true"
                                                                             : "false");
    fprintf(file, "    \"time_independent_hits\": %llu,\n",
            (unsigned long long)preflight->prepared_scene_cache_stats.timeIndependentHits);
    fprintf(file, "    \"cached_normalized_t\": %.9f,\n",
            preflight->prepared_scene_cache_stats.cachedNormalizedT);
    fprintf(file, "    \"last_requested_normalized_t\": %.9f,\n",
            preflight->prepared_scene_cache_stats.lastRequestedNormalizedT);
    fprintf(file, "    \"cached_primitive_count\": %d,\n",
            preflight->prepared_scene_cache_stats.cachedPrimitiveCount);
    fprintf(file, "    \"cached_triangle_count\": %d,\n",
            preflight->prepared_scene_cache_stats.cachedTriangleCount);
    fprintf(file, "    \"cached_bvh_node_count\": %d,\n",
            preflight->prepared_scene_cache_stats.cachedBVHNodeCount);
    fprintf(file, "    \"cached_bvh_leaf_count\": %d\n",
            preflight->prepared_scene_cache_stats.cachedBVHLeafCount);
    fprintf(file, "  },\n");
    fprintf(file, "  \"prepared_acceleration\": {\n");
    fprintf(file, "    \"enabled\": %s,\n",
            preflight->scene_acceleration_stats.enabled ? "true" : "false");
    fprintf(file, "    \"prepared_accel_reuse_status\": ");
    RayTracingJsonWriteString(
        file,
        RuntimeSceneAcceleration3DReuseStatusLabel(
            preflight->scene_acceleration_stats.reuseStatus));
    fprintf(file, ",\n");
    fprintf(file, "    \"blas_prepare_calls\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasPrepareCalls);
    fprintf(file, "    \"blas_cache_hits\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasCacheHits);
    fprintf(file, "    \"blas_cache_misses\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasCacheMisses);
    fprintf(file, "    \"blas_cache_invalidations\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasCacheInvalidations);
    fprintf(file, "    \"blas_full_rebuilds\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasFullRebuilds);
    fprintf(file, "    \"blas_cached_asset_count\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasCachedAssetCount);
    fprintf(file, "    \"blas_persistent_cache_hits\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasPersistentCacheHits);
    fprintf(file, "    \"blas_persistent_cache_misses\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasPersistentCacheMisses);
    fprintf(file, "    \"blas_persistent_cache_writes\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasPersistentCacheWrites);
    fprintf(file, "    \"blas_persistent_cache_invalidations\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasPersistentCacheInvalidations);
    fprintf(file, "    \"blas_persistent_cache_refreshes\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.blasPersistentCacheRefreshes);
    fprintf(file, "    \"blas_build_ms\": %.6f,\n",
            preflight->scene_acceleration_stats.blasBuildMs);
    fprintf(file, "    \"blas_persistent_cache_read_ms\": %.6f,\n",
            preflight->scene_acceleration_stats.blasPersistentCacheReadMs);
    fprintf(file, "    \"blas_persistent_cache_write_ms\": %.6f,\n",
            preflight->scene_acceleration_stats.blasPersistentCacheWriteMs);
    fprintf(file, "    \"tlas_node_count\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.tlasNodeCount);
    fprintf(file, "    \"tlas_instance_count\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.tlasInstanceCount);
    fprintf(file, "    \"tlas_rebuilds\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.tlasRebuilds);
    fprintf(file, "    \"tlas_refits\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_stats.tlasRefits);
    fprintf(file, "    \"tlas_build_ms\": %.6f,\n",
            preflight->scene_acceleration_stats.tlasBuildMs);
    fprintf(file, "    \"tlas_bind_ms\": %.6f,\n",
            preflight->scene_acceleration_stats.tlasBindMs);
    fprintf(file, "    \"active_trace_route\": ");
    RayTracingJsonWriteString(
        file,
        RuntimeRay3DTraceRouteLabel(preflight->ray_trace_route_stats.activeRoute));
    fprintf(file, ",\n");
    fprintf(file, "    \"requested_trace_route\": ");
    RayTracingJsonWriteString(
        file,
        RuntimeRay3DTraceRouteLabel(preflight->ray_trace_route_stats.requestedRoute));
    fprintf(file, ",\n");
    fprintf(file, "    \"trace_context_stats_owned\": %s,\n",
            preflight->ray_trace_route_stats.traceContextStatsOwned ? "true" : "false");
    fprintf(file, "    \"trace_context_callback_bound\": %s,\n",
            preflight->ray_trace_route_stats.sceneAccelerationTraceCallbackBound ? "true" : "false");
    fprintf(file, "    \"route_trace_calls\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.traceCalls);
    fprintf(file, "    \"route_flattened_trace_calls\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.flattenedTraceCalls);
    fprintf(file, "    \"route_tlas_trace_calls\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.tlasTraceCalls);
    fprintf(file, "    \"route_tlas_trace_hits\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.tlasTraceHits);
    fprintf(file, "    \"route_tlas_trace_misses\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.tlasTraceMisses);
    fprintf(file, "    \"route_tlas_trace_unready\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.tlasTraceUnready);
    fprintf(file, "    \"route_tlas_trace_unsupported\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.tlasTraceUnsupported);
    fprintf(file, "    \"route_tlas_trace_errors\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.tlasTraceErrors);
    fprintf(file, "    \"route_acceleration_failure_calls\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.accelerationFailureCalls);
    fprintf(file, "    \"route_flattened_fallback_calls\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.flattenedFallbackCalls);
    fprintf(file, "    \"last_acceleration_failure_status\": ");
    RayTracingJsonWriteString(
        file,
        preflight->ray_trace_route_stats.lastAccelerationFailureStatus);
    fprintf(file, ",\n");
    fprintf(file, "    \"route_parity_checked_rays\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.parityCheckedRays);
    fprintf(file, "    \"route_parity_mismatches\": %llu,\n",
            (unsigned long long)preflight->ray_trace_route_stats.parityMismatches);
    fprintf(file, "    \"last_parity_mismatch_reason\": ");
    RayTracingJsonWriteString(
        file,
        preflight->ray_trace_route_stats.lastParityMismatchReason);
    fprintf(file, "\n");
    fprintf(file, "  },\n");
    fprintf(file, "  \"scene_acceleration_trace_summary\": {\n");
    fprintf(file, "    \"trace_calls\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_trace_stats.traceCalls);
    if (request->inspection_preset==RAY_TRACING_AGENT_RENDER_PRESET_GLASS_STUDIO) {
        const RuntimeSceneAcceleration3DTraceStats *s=&preflight->scene_acceleration_trace_stats;
        fprintf(file,"    \"studio_sphere_tests\": %llu, \"studio_sphere_hits\": %llu, \"blas_calls\": %llu,\n",
                (unsigned long long)s->studioSphereTests,(unsigned long long)s->studioSphereHits,
                (unsigned long long)s->blasTraceCalls);
    }
    fprintf(file, "    \"trace_unready\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_trace_stats.traceUnready);
    fprintf(file, "    \"trace_unsupported\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_trace_stats.traceUnsupported);
    fprintf(file, "    \"trace_errors\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_trace_stats.traceErrors);
    fprintf(file, "    \"remap_failures\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_trace_stats.identityRemapFailures);
    fprintf(file, "    \"remap_triangle_lookup_failures\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_trace_stats.identityRemapTriangleLookupFailures);
    fprintf(file, "    \"remap_ray_direction_failures\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_trace_stats.identityRemapRayDirectionFailures);
    fprintf(file, "    \"remap_range_failures\": %llu,\n",
            (unsigned long long)preflight->scene_acceleration_trace_stats.identityRemapRangeFailures);
    fprintf(file, "    \"remap_range_tolerance_clamps\": %llu\n",
            (unsigned long long)preflight->scene_acceleration_trace_stats.identityRemapRangeToleranceClamps);
    fprintf(file, "  },\n");
    ray_tracing_headless_write_object_motion_acceleration_summary(file, request, preflight);
    ray_tracing_headless_write_dynamic_geometry_acceleration_summary(file, preflight);
    ray_tracing_headless_write_dynamic_water_acceleration_cache_summary(file, preflight);
    ray_tracing_headless_write_render_trace_cost_ledger(file, preflight);
    ray_tracing_headless_write_frame_dataflow_state_ledger(file, request, preflight);
    fprintf(file, "  \"bvh_summary\": {\n");
    fprintf(file, "    \"ready\": %s,\n",
            preflight->bvh_build_stats.ready ? "true" : "false");
    fprintf(file, "    \"triangle_count\": %d,\n",
            preflight->bvh_build_stats.triangleCount);
    fprintf(file, "    \"node_count\": %d,\n", preflight->bvh_build_stats.nodeCount);
    fprintf(file, "    \"leaf_count\": %d,\n", preflight->bvh_build_stats.leafCount);
    fprintf(file, "    \"max_depth\": %d,\n", preflight->bvh_build_stats.maxDepth);
    fprintf(file, "    \"leaf_size\": %d,\n", preflight->bvh_build_stats.leafSize);
    fprintf(file, "    \"max_leaf_triangle_count\": %d,\n",
            preflight->bvh_build_stats.maxLeafTriangleCount);
    fprintf(file, "    \"build_cpu_ms\": %.6f,\n",
            preflight->bvh_build_stats.buildCpuMs);
    fprintf(file, "    \"allocation_cpu_ms\": %.6f,\n",
            preflight->bvh_build_stats.allocationCpuMs);
    fprintf(file, "    \"centroid_build_cpu_ms\": %.6f,\n",
            preflight->bvh_build_stats.centroidBuildCpuMs);
    fprintf(file, "    \"tree_build_cpu_ms\": %.6f,\n",
            preflight->bvh_build_stats.treeBuildCpuMs);
    fprintf(file, "    \"range_bounds_cpu_ms\": %.6f,\n",
            preflight->bvh_build_stats.rangeBoundsCpuMs);
    fprintf(file, "    \"sort_cpu_ms\": %.6f,\n",
            preflight->bvh_build_stats.sortCpuMs);
    fprintf(file, "    \"node_append_cpu_ms\": %.6f,\n",
            preflight->bvh_build_stats.nodeAppendCpuMs);
    fprintf(file, "    \"final_stats_cpu_ms\": %.6f,\n",
            preflight->bvh_build_stats.finalStatsCpuMs);
    fprintf(file, "    \"build_unaccounted_cpu_ms\": %.6f,\n",
            preflight->bvh_build_stats.buildUnaccountedCpuMs);
    fprintf(file, "    \"range_bounds_calls\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.rangeBoundsCalls);
    fprintf(file, "    \"sort_calls\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.sortCalls);
    fprintf(file, "    \"node_append_calls\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.nodeAppendCalls);
    fprintf(file, "    \"max_range_bounds_count\": %d,\n",
            preflight->bvh_build_stats.maxRangeBoundsCount);
    fprintf(file, "    \"max_sort_count\": %d,\n",
            preflight->bvh_build_stats.maxSortCount);
    fprintf(file, "    \"node_bytes\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.nodeBytes);
    fprintf(file, "    \"index_bytes\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.indexBytes);
    fprintf(file, "    \"centroid_bytes\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.centroidBytes);
    fprintf(file, "    \"triangle_bounds_min_bytes\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.triangleBoundsMinBytes);
    fprintf(file, "    \"triangle_bounds_max_bytes\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.triangleBoundsMaxBytes);
    fprintf(file, "    \"sort_scratch_bytes\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.sortScratchBytes);
    fprintf(file, "    \"build_scratch_bytes\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.buildScratchBytes);
    fprintf(file, "    \"total_bytes\": %llu,\n",
            (unsigned long long)preflight->bvh_build_stats.totalBytes);
    fprintf(file, "    \"trace_stats_enabled\": %s,\n",
            preflight->bvh_trace_stats.enabled ? "true" : "false");
    fprintf(file, "    \"trace_calls\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.traceCalls);
    fprintf(file, "    \"trace_hits\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.traceHits);
    fprintf(file, "    \"trace_misses\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.traceMisses);
    fprintf(file, "    \"trace_overflows\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.traceOverflows);
    fprintf(file, "    \"flat_fallback_calls\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.flatFallbackCalls);
    fprintf(file, "    \"overflow_fallback_calls\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.overflowFallbackCalls);
    fprintf(file, "    \"node_visits\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.nodeVisits);
    fprintf(file, "    \"leaf_visits\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.leafVisits);
    fprintf(file, "    \"aabb_tests\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.aabbTests);
    fprintf(file, "    \"aabb_hits\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.aabbHits);
    fprintf(file, "    \"triangle_tests\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.triangleTests);
    fprintf(file, "    \"triangle_hits\": %llu,\n",
            (unsigned long long)preflight->bvh_trace_stats.triangleHits);
    fprintf(file, "    \"max_stack_depth\": %llu\n",
            (unsigned long long)preflight->bvh_trace_stats.maxStackDepth);
    fprintf(file, "  },\n");
    ray_tracing_headless_write_object_audit(file, preflight);
    fprintf(file, "  \"diagnostics\": ");
    RayTracingJsonWriteString(file, preflight->diagnostics);
    fprintf(file, "\n");
    fprintf(file, "}\n");
}

bool ray_tracing_render_headless_write_summary_file(
    const char *path,
    const RayTracingAgentRenderRequest *request,
    const RayTracingHeadlessPreflight *preflight) {
    FILE *file = NULL;
    if (!path || !path[0]) return true;
    file = fopen(path, "wb");
    if (!file) return false;
    ray_tracing_render_headless_write_summary(file, request, preflight);
    fclose(file);
    return true;
}
