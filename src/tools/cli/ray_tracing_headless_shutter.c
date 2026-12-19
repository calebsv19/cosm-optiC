#include "tools/ray_tracing_headless_shutter.h"

#include "app/animation.h"
#include "app/evaluated_scene_service.h"
#include "app/ray_tracing_durable_io.h"
#include "app/ray_tracing_request_utils.h"
#include "app/ray_tracing_sha256.h"
#include "config/config_manager.h"
#include "import/runtime_mesh_asset_loader.h"
#include "import/runtime_rigid_result.h"
#include "import/runtime_scene_timeline.h"
#include "ray_tracing_headless_shutter_request.h"
#include "ray_tracing_headless_shutter_volume.h"
#include "render/runtime_native_3d_prepare_cache.h"
#include "render/runtime_spectral_shutter_film.h"
#include "render/runtime_spectral_transport.h"
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

static json_object *time_json(SequenceTime t) {
    json_object *o = json_object_new_object();
    json_object_object_add(o, "numerator", json_object_new_uint64(t.numerator));
    json_object_object_add(o, "denominator", json_object_new_uint64(t.denominator));
    return o;
}

static json_object *address_json(TimelineSample s) {
    json_object *o = json_object_new_object();
    json_object_object_add(o, "frame", json_object_new_int64(s.absolute_frame));
    json_object_object_add(o, "subframe", time_json((SequenceTime){s.subframe_numerator, s.subframe_denominator}));
    return o;
}

static json_object *vec_json(Vec3 v) {
    json_object *a = json_object_new_array();
    json_object_array_add(a, json_object_new_double(v.x));
    json_object_array_add(a, json_object_new_double(v.y));
    json_object_array_add(a, json_object_new_double(v.z));
    return a;
}

static bool renderer_path_for_process(const char *argv0, char path[PATH_MAX]) {
#if defined(__APPLE__)
    (void)argv0;
    uint32_t capacity = PATH_MAX;
    return _NSGetExecutablePath(path, &capacity) == 0;
#elif defined(__linux__)
    (void)argv0;
    return RayTracingCopyString(path, PATH_MAX, "/proc/self/exe");
#else
    return RayTracingCopyString(path, PATH_MAX, argv0);
#endif
}

static bool digest_matches(const char *path, const char *expected) {
    char digest[65];
    return ray_tracing_sha256_file(path, digest) && !strcmp(digest, expected);
}

static bool digest_json(json_object *o, char digest[65]) {
    const char *bytes = json_object_to_json_string_ext(o, JSON_C_TO_STRING_PLAIN);
    return bytes && ray_tracing_sha256_bytes(bytes, strlen(bytes), digest);
}

static Vec3 primitive_origin(const RuntimePrimitive3D *p) {
    if (p->kind == RUNTIME_PRIMITIVE_3D_KIND_PLANE) return p->shape.plane.origin;
    if (p->kind == RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH) return p->shape.meshTransform.position;
    return p->shape.rectPrism.origin;
}

static bool same_coordinate(double actual, double expected) {
    /* The native geometry builder reconstructs authored time from normalized
       time. Permit only floating-point roundoff in that conversion. */
    return fabs(actual - expected) <= 1e-12 * fmax(1, fabs(expected));
}

static bool prepared_positions_match(const RuntimeNative3DPreparedFrame *frame,
                                     const RayEvaluatedSceneSnapshot *evaluated) {
    const RuntimeScene3D *scene = frame->traceScene ? frame->traceScene : &frame->scene;
    for (size_t i = 0; i < evaluated->object_transform_count; ++i) {
        const RayEvaluatedObjectTransform *t = &evaluated->object_transforms[i];
        bool found = false;
        for (int j = 0; j < scene->primitiveCount; ++j) {
            const RuntimePrimitive3D *p = &scene->primitives[j];
            if (strcmp(t->target_id, p->source.objectId)) continue;
            Vec3 origin = primitive_origin(p);
            if (t->source == RAY_EVALUATED_OBJECT_TRANSFORM_RIGID_RESULT) {
                RayTracingRuntimeMeshAssetInstance expected = {0};
                snprintf(expected.object_id, sizeof(expected.object_id), "%s", t->target_id);
                found = p->kind == RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH &&
                    RuntimeRigidResultInstanceForShutter(&expected, evaluated) &&
                    same_coordinate(origin.x, expected.position_x) &&
                    same_coordinate(origin.y, expected.position_y) &&
                    same_coordinate(origin.z, expected.position_z) &&
                    same_coordinate(p->shape.meshTransform.rotation.x, expected.rotation_x) &&
                    same_coordinate(p->shape.meshTransform.rotation.y, expected.rotation_y) &&
                    same_coordinate(p->shape.meshTransform.rotation.z, expected.rotation_z);
            } else {
                found = t->has_position && same_coordinate(origin.x, t->position.x) &&
                        same_coordinate(origin.y, t->position.y) && same_coordinate(origin.z, t->position.z);
            }
            break;
        }
        if (!found) return false;
    }
    return true;
}

#include "import/particle_recording.h"

static bool prepared_glass_asset_matches(const ShutterStillRequest *q) {
    if (!q->glass_asset_path[0]) return true;
    const RayTracingRuntimeMeshAssetSet *set = ray_tracing_runtime_mesh_assets_last();
    char resolved[PATH_MAX];
    return set && set->asset_count == 1 && set->instance_count == 1 &&
           !strcmp(ray_tracing_mesh_instances(set)[0].object_id, q->profile.glass_id) &&
           set->assets[0].document.contract.topology_closed_volume &&
           realpath(set->assets[0].path, resolved) && !strcmp(resolved, q->glass_asset_path);
}

static bool prepare(const ShutterStillRequest *q, const ShutterExposurePlan *plan,
                    unsigned stratum, const CameraSequenceSample *mapped, unsigned seed, unsigned map_seed,
                    RuntimeNative3DPreparedFrame *frame, char *diag, size_t size) {
    RayEvaluatedSceneServiceResult evaluated;
    TimelineSample presentation = plan->samples[stratum];
    bool captured = q->rigid_subtick
        ? RayEvaluatedSceneCaptureRigidSubtickView(presentation, q->camera_id, &evaluated)
        : q->settings.held_world
        ? RayEvaluatedSceneCaptureHeldViewSample(plan->held_sample, presentation, q->camera_id, &evaluated)
        : RayEvaluatedSceneCaptureViewSample(presentation, q->camera_id, &evaluated);
    if (!captured) {
        snprintf(diag, size, "shutter evaluated camera or scene sample refused");
        return false;
    }
    evaluated.snapshot.rigid_shutter = q->rigid;
    bool particles = ParticleRecordingBinding(q->scene) != NULL;
    if (evaluated.snapshot.has_sequence != particles || evaluated.snapshot.simulation.valid ||
        q->rigid != RuntimeRigidResultActive() ||
        !evaluated.snapshot.camera.selected ||
        SequenceTimeCompare(evaluated.snapshot.camera.motion_time, mapped->motion_time)) {
        snprintf(diag, size, "sample does not match the admitted camera or world clock");
        return false;
    }
    RuntimeSpectralPencil profile = q->profile;
    profile.surface_path.samples = (int)q->settings.spp;
    profile.surface_path.seed = (int)seed;
    profile.surface_path.caustic_seed = (int)map_seed;
    ShutterRecordedVolume_Select(q,stratum,&profile);
    /* Keep geometry and transport preparation independent at each sample. */
    RuntimeNative3DPreparedSceneMarkDirty("shutter sample");
    if (!RuntimeNative3DPrepareEvaluatedFrameWithProfile(frame, q->width, q->height,
             &evaluated.snapshot, NULL, NULL, NULL, &profile)) {
        snprintf(diag, size, "%s", RuntimeNative3DPrepareFrameLastDiagnostics());
        return false;
    }
    const RuntimeScene3D *scene = frame->traceScene ? frame->traceScene : &frame->scene;
    bool route_ok = q->recorded_volume
        ? frame->spectralFrame && RuntimeSpectralFilm_Supported(scene,&frame->spectralFrame->profile)
        : RuntimeSpectralTransport_IsSurfacePath(frame);
    if (!route_ok || frame->physicalAtmosphere ||
        !prepared_glass_asset_matches(q)) {
        RuntimeNative3DPreparedFrame_Free(frame);
        snprintf(diag, size, "shutter sample did not prepare ordinary V3 with the admitted geometry");
        return false;
    }
    const RuntimeSpectralSurfacePathConfig *prepared_profile = &frame->spectralFrame->profile.surface_path;
    if (prepared_profile->lens_model != profile.surface_path.lens_model ||
        !SpectralPrescriptionEqual(&prepared_profile->lens_definition, &profile.surface_path.lens_definition) ||
        prepared_profile->lens_aperture_diameter_m != profile.surface_path.lens_aperture_diameter_m ||
        prepared_profile->lens_focus_distance_m != RuntimeSpectralTransport_FocusDistance(
            &profile.surface_path, &evaluated.snapshot.camera)) {
        RuntimeNative3DPreparedFrame_Free(frame);
        snprintf(diag, size, "prepared shutter lens differs from the admitted camera lens");
        return false;
    }
    if (!prepared_positions_match(frame, &evaluated.snapshot)) {
        RuntimeNative3DPreparedFrame_Free(frame);
        snprintf(diag, size, "prepared geometry differs from authored shutter transforms");
        return false;
    }
    return true;
}

static json_object *sample_state(const RuntimeNative3DPreparedFrame *frame) {
    const RuntimeCameraProjector3D *p = &frame->projector;
    json_object *o = json_object_new_object();
    if (!o) return NULL;
    if (!RuntimeSpectralSurfacePath_AddCameraLensJSON(o, &frame->spectralFrame->profile.surface_path)) {
        json_object_put(o);
        return NULL;
    }
    json_object_object_add(o, "shot_id", json_object_new_string(frame->evaluatedScene.camera.shot_id));
    json_object_object_add(o, "origin_m", vec_json(p->origin));
    json_object_object_add(o, "forward", vec_json(p->forward));
    json_object_object_add(o, "right", vec_json(p->right));
    json_object_object_add(o, "up", vec_json(p->up));
    json_object_object_add(o, "tan_half_fov_x", json_object_new_double(p->tanHalfFovX));
    json_object_object_add(o, "tan_half_fov_y", json_object_new_double(p->tanHalfFovY));
    json_object *objects = json_object_new_array();
    json_object_object_add(o, "primitives", objects);
    const RuntimeScene3D *scene = frame->traceScene ? frame->traceScene : &frame->scene;
    for (int i = 0; i < scene->primitiveCount; ++i) {
        const RuntimePrimitive3D *primitive = &scene->primitives[i];
        json_object *object = json_object_new_object();
        json_object_object_add(object, "object_id", json_object_new_string(primitive->source.objectId));
        json_object_object_add(object, "origin_m", vec_json(primitive_origin(primitive)));
        if (primitive->kind == RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH) {
            json_object_object_add(object, "rotation_radians", vec_json(primitive->shape.meshTransform.rotation));
            json_object_object_add(object, "scale", vec_json(primitive->shape.meshTransform.scale));
        }
        json_object_array_add(objects, object);
    }
    if (frame->evaluatedScene.rigid_shutter) {
        json_object *bodies = json_object_new_array();
        json_object_object_add(o, "recorded_bodies", bodies);
        for (size_t i=0; i<frame->evaluatedScene.object_transform_count; ++i) {
            const RayEvaluatedObjectTransform *t = &frame->evaluatedScene.object_transforms[i];
            if (t->source != RAY_EVALUATED_OBJECT_TRANSFORM_RIGID_RESULT) continue;
            json_object *body = json_object_new_object();
            json_object_object_add(body, "object_id", json_object_new_string(t->target_id));
            json_object_object_add(body, "body_id", json_object_new_uint64(t->rigid_body_id));
            json_object_object_add(body, "source_tick", json_object_new_uint64(t->source_tick));
            if (t->source_tick_fraction.numerator)
                json_object_object_add(body, "source_tick_fraction", time_json(t->source_tick_fraction));
            json_object_object_add(body, "center_of_mass_m", vec_json(vec3(t->position.x,t->position.y,t->position.z)));
            const RayEvaluatedQuaternion q = t->orientation_quaternion;
            json_object *orientation = json_object_new_array();
            json_object_array_add(orientation,json_object_new_double(q.w));
            json_object_array_add(orientation,json_object_new_double(q.x));
            json_object_array_add(orientation,json_object_new_double(q.y));
            json_object_array_add(orientation,json_object_new_double(q.z));
            json_object_object_add(body, "orientation_wxyz", orientation);
            json_object_array_add(bodies, body);
        }
    }
    return o;
}

static json_object *resolve_receipt(const ShutterStillRequest *q, const ShutterExposurePlan *plan,
                                   const CameraSequenceSample *camera, const char *renderer,
                                   char *diag, size_t size) {
    json_object *receipt = json_object_new_object();
    json_object_object_add(receipt, "schema", json_object_new_string("optic_v3_shutter_exposure_v1"));
    json_object *photograph = json_object_new_object();
    json_object_object_add(receipt, "photograph", photograph);
    json_object_object_add(photograph, "scene_sha256", json_object_new_string(q->scene_sha256));
    if (q->rigid) {
        json_object_object_add(photograph, "rigid_result_revision", json_object_new_string(q->rigid_revision));
        json_object_object_add(photograph, "rigid_reconstruction",
            json_object_new_string(q->rigid_subtick ? "linear_slerp" : "exact_tick"));
    }
    if (q->glass_asset_path[0])
        json_object_object_add(photograph, "glass_asset_sha256", json_object_new_string(q->glass_asset_sha256));
    json_object_object_add(photograph, "camera_id", json_object_new_string(q->camera_id));
    json_object_object_add(photograph, "mode",
        json_object_new_string(q->settings.held_world ? "held_world" : "physical"));
    if (q->settings.held_world) {
        json_object_object_add(photograph, "held_simulation_time_s",
                               time_json(q->settings.held_simulation_time));
        json_object_object_add(photograph, "aperture_domain", json_object_new_string("presentation"));
    }
    json_object_object_add(photograph, "response", json_object_new_string("normalized"));
    json_object_object_add(photograph, "alignment", json_object_new_string(q->settings.centered ? "center" : "open"));
    json_object_object_add(photograph, "timestamp_s", time_json(q->settings.timestamp));
    json_object_object_add(photograph, "duration_s", time_json(q->settings.duration));
    json_object_object_add(photograph, "open_s", time_json(plan->open));
    json_object_object_add(photograph, "close_s", time_json(plan->close));
    if (!RuntimeSpectralSurfacePath_AddCameraLensJSON(photograph, &q->profile.surface_path)) {
        snprintf(diag, size, "could not record shutter lens parameters");
        goto fail;
    }
    if (q->animated_focus) json_object_object_add(photograph, "camera_focus_source",
                                                json_object_new_string("timeline"));
    char sha[65];
    if (!digest_json(photograph, sha)) goto fail;
    json_object_object_add(receipt, "photograph_sha256", json_object_new_string(sha));
    char seed_key[9];
    memcpy(seed_key, sha, 8);
    seed_key[8] = 0;
    ShutterExposureSettings streams = q->settings;
    streams.seed ^= (unsigned)strtoul(seed_key, NULL, 16) & UINT32_C(0x7fffffff);

    json_object_object_add(receipt, "renderer_sha256", json_object_new_string(renderer));
    json_object_object_add(receipt, "width", json_object_new_int(q->width));
    json_object_object_add(receipt, "height", json_object_new_int(q->height));
    json_object_object_add(receipt, "sampling_policy", json_object_new_string("midpoints_photograph_seed_stride_v1"));
    json_object_object_add(receipt, "display_exposure", json_object_new_double(q->profile.exposure));
    json_object_object_add(receipt, "soft_display", json_object_new_boolean(q->profile.soft_display));
    json_object_object_add(receipt, "master_seed", json_object_new_int(q->settings.seed));
    json_object_object_add(receipt, "camera_spp_per_stratum", json_object_new_int(q->settings.spp));
    json_object_object_add(receipt, "replicates", json_object_new_int(q->settings.replicates));
    json_object_object_add(receipt, "time_strata", json_object_new_int(q->settings.strata));
    unsigned count = q->settings.replicates * q->settings.strata;
    json_object_object_add(receipt, "total_spp", json_object_new_int(count * q->settings.spp));
    unsigned launches_per_map = q->recorded_volume ? (unsigned)(q->profile.map.samples*q->profile.map.source_count)
        : (unsigned)(q->profile.surface_path.caustic_passes*q->profile.surface_path.caustic_photons_per_pass);
    unsigned maps = launches_per_map ? count : 0;
    unsigned map_base = q->recorded_volume ? q->profile.map.seed : (unsigned)q->profile.surface_path.caustic_seed;
    if (q->recorded_volume) {
        json_object_object_add(receipt,"transport_route",json_object_new_string("recorded_spectral_volume_v1"));
        json_object_object_add(receipt,"camera_sampling",json_object_new_string("native_pixel_center"));
        json_object_object_add(receipt,"volume_subsets",json_object_new_string("single_scatter_only"));
    }
    json_object_object_add(receipt, "photon_map_builds", json_object_new_int(maps));
    if (maps) {
        json_object_object_add(receipt, "photon_map_policy", json_object_new_string("independent_per_sample_seed_stride_v1"));
        json_object_object_add(receipt, "photon_launches",
            json_object_new_int(maps*launches_per_map));
    }
    json_object_object_add(receipt, "linear_payload_bytes", json_object_new_uint64((uint64_t)q->width*q->height*11*3*8));
    json_object *samples = json_object_new_array();
    json_object_object_add(receipt, "samples", samples);
    for (unsigned i = 0; i < q->settings.strata; ++i) {
        RuntimeNative3DPreparedFrame frame = {0};
        if (!prepare(q, plan, i, &camera[i],
                     ShutterExposure_CameraSeed(&streams, 0, i),
                     ShutterExposure_MapSeed(&streams, map_base, 0, i),
                     &frame, diag, size)) goto fail;
        json_object *sample = json_object_new_object();
        json_object_array_add(samples, sample);
        json_object_object_add(sample, "simulation_time_s",
            time_json(q->settings.held_world ? q->settings.held_simulation_time : plan->times[i]));
        json_object_object_add(sample, "timeline_address",
            address_json(q->settings.held_world ? plan->held_sample : plan->samples[i]));
        if (q->settings.held_world) {
            json_object_object_add(sample, "presentation_time_s", time_json(plan->times[i]));
            json_object_object_add(sample, "presentation_address", address_json(plan->samples[i]));
        }
        json_object_object_add(sample, "camera_time_s", time_json(camera[i].motion_time));
        json_object_object_add(sample, "camera_address", address_json(camera[i].motion_sample));
        json_object_object_add(sample, "temporal_weight", time_json((SequenceTime){1, q->settings.strata}));
        json_object_object_add(sample, "film_weight_per_sample", time_json((SequenceTime){1, count}));
        json_object *prepared = sample_state(&frame);
        if (!prepared) {
            RuntimeNative3DPreparedFrame_Free(&frame);
            snprintf(diag, size, "could not record prepared shutter state");
            goto fail;
        }
        json_object_object_add(sample, "prepared", prepared);
        json_object *seeds = json_object_new_array();
        json_object_object_add(sample, "camera_seeds", seeds);
        json_object *map_plans = maps ? json_object_new_array() : NULL;
        if (maps) json_object_object_add(sample, "photon_maps", map_plans);
        for (unsigned b = 0; b < q->settings.replicates; ++b) {
            json_object_array_add(seeds, json_object_new_int(ShutterExposure_CameraSeed(&streams, b, i)));
            if (maps) {
                unsigned seed = ShutterExposure_MapSeed(&streams, map_base, b, i);
                char key[65];
                json_object *map=NULL;
                bool keyed=q->recorded_volume
                    ? ShutterRecordedVolume_Evaluate(q,plan,i,seed,&frame,NULL,key,&map,diag,size)
                    : RuntimeSpectralSurfacePath_SurfaceMapKey(frame.spectralFrame->surface_path,seed,key);
                if (!keyed) {
                    RuntimeNative3DPreparedFrame_Free(&frame);
                    if (!q->recorded_volume) snprintf(diag,size,"could not resolve shutter surface map plan");
                    goto fail;
                }
                if (!map) {
                    map=json_object_new_object();
                    json_object_object_add(map,"seed",json_object_new_int(seed));
                    json_object_object_add(map,"map_key",json_object_new_string(key));
                }
                json_object_array_add(map_plans, map);
            }
        }
        RuntimeNative3DPreparedFrame_Free(&frame);
    }
    if (!digest_json(receipt, sha)) goto fail;
    json_object_object_add(receipt, "render_plan_sha256", json_object_new_string(sha));
    json_object_object_add(receipt, "request_sha256", json_object_new_string(q->request_sha256));
    return receipt;
fail:
    json_object_put(receipt);
    return NULL;
}

static bool integrate(const ShutterStillRequest *q, const ShutterExposurePlan *plan,
                      const CameraSequenceSample *camera, json_object *receipt,
                      RuntimeSpectralShutterFilm *film, char *diag, size_t size) {
    double weight = 1.0 / (q->settings.replicates * q->settings.strata);
    json_object *samples = json_object_object_get(receipt, "samples");
    json_object *volume = q->recorded_volume ? json_object_new_array() : NULL;
    if (q->recorded_volume && !volume) return false;
    if (volume) json_object_object_add(receipt,"recorded_volume_readouts",volume);
    json_object *optical = q->glass_asset_path[0] ? json_object_new_array() : NULL;
    if (q->glass_asset_path[0] && !optical) return false;
    if (optical) json_object_object_add(receipt, "smooth_glass_readouts", optical);
    for (unsigned b = 0; b < q->settings.replicates; ++b) {
        for (unsigned i = 0; i < q->settings.strata; ++i) {
            json_object *sample = json_object_array_get_idx(samples, i);
            json_object *seeds = json_object_object_get(sample, "camera_seeds");
            unsigned seed = (unsigned)json_object_get_int(json_object_array_get_idx(seeds, b));
            json_object *maps = json_object_object_get(sample, "photon_maps");
            json_object *map = maps ? json_object_array_get_idx(maps, b) : NULL;
            unsigned map_seed = map ? (unsigned)json_object_get_int(json_object_object_get(map, "seed"))
                                    : (unsigned)q->profile.surface_path.caustic_seed;
            RuntimeNative3DPreparedFrame frame = {0};
            if (!prepare(q, plan, i, &camera[i], seed, map_seed, &frame, diag, size)) return false;
            json_object *expected = json_object_object_get(sample, "prepared");
            json_object *actual = sample_state(&frame);
            bool identical = actual && json_object_equal(expected, actual);
            json_object_put(actual);
            if (!identical) {
                RuntimeNative3DPreparedFrame_Free(&frame);
                snprintf(diag, size, "prepared shutter state differs from preflight at stratum %u", i);
                return false;
            }
            RuntimeSpectralShutterFilm_BeginSample(film, weight);
            bool ok;
            if (volume) {
                char key[65];
                json_object *actual_map=NULL;
                ok=ShutterRecordedVolume_Evaluate(q,plan,i,map_seed,&frame,film,key,&actual_map,diag,size);
                if (ok && strcmp(key,json_object_get_string(json_object_object_get(map,"map_key")))) {
                    snprintf(diag,size,"actual recorded volume map differs from preflight at stratum %u",i);
                    ok=false;
                }
                if (ok) {
                    json_object_object_add(actual_map,"stratum",json_object_new_int(i));
                    json_object_object_add(actual_map,"replicate",json_object_new_int(b));
                    json_object_array_add(volume,actual_map);
                } else json_object_put(actual_map);
            } else {
                RuntimeSpectralSurfacePath_SetPixelConsumer(frame.spectralFrame->surface_path,
                    RuntimeSpectralShutterFilm_Accumulate,film);
                ok=RuntimeSpectralTransport_Render(&frame,NULL,NULL,NULL,NULL,NULL);
                if (!ok) snprintf(diag,size,"%s",frame.spectralFrame->diagnostic);
            }
            if (ok && optical) {
                const RuntimeSpectralReadout *readout = &frame.spectralFrame->readout;
                if (map && (readout->map.reused || strcmp(readout->map.key,
                             json_object_get_string(json_object_object_get(map, "map_key"))))) {
                    snprintf(diag, size, "actual surface map differs from preflight at stratum %u", i);
                    ok = false;
                } else {
                    json_object *row = RuntimeSpectralSurfacePath_GlassReadoutJSON(&frame.spectralFrame->profile, readout);
                    if (row) {
                        json_object_object_add(row, "stratum", json_object_new_int(i));
                        json_object_object_add(row, "replicate", json_object_new_int(b));
                        json_object_array_add(optical, row);
                    } else {
                        snprintf(diag, size, "could not record shutter smooth glass readout");
                        ok = false;
                    }
                }
            }
            RuntimeNative3DPreparedFrame_Free(&frame);
            if (!ok) return false;
            if (!RuntimeSpectralShutterFilm_SampleComplete(film)) {
                snprintf(diag, size, "incomplete linear film from shutter stratum %u", i);
                return false;
            }
        }
    }
    return true;
}

static bool artifact(json_object *receipt, const char *role, const char *path) {
    char digest[65];
    if (!ray_tracing_sha256_file(path, digest)) return false;
    json_object *record = json_object_new_object();
    json_object_object_add(record, "file", json_object_new_string(strrchr(path, '/') + 1));
    json_object_object_add(record, "sha256", json_object_new_string(digest));
    json_object_object_add(receipt, role, record);
    return true;
}

static bool publish(const ShutterStillRequest *q, RuntimeSpectralShutterFilm *film,
                    json_object *receipt) {
    char image[PATH_MAX], linear[PATH_MAX], terminal[PATH_MAX];
    snprintf(image, sizeof(image), "%s/still.bmp", q->output_root);
    snprintf(linear, sizeof(linear), "%s/still.bmp.components.npy", q->output_root);
    snprintf(terminal, sizeof(terminal), "%s/exposure.json", q->output_root);
    if (!RuntimeSpectralShutterFilm_Write(film, linear, image, q->profile.exposure, q->profile.soft_display) ||
        !artifact(receipt, "image", image) || !artifact(receipt, "linear_components", linear)) return false;
    json_object_object_add(receipt, "complete", json_object_new_boolean(true));
    RayTracingDurableOutput output;
    if (!ray_tracing_durable_output_begin(&output, terminal)) return false;
    if (fprintf(output.stream, "%s\n", json_object_to_json_string_ext(receipt, JSON_C_TO_STRING_PRETTY)) < 0) {
        ray_tracing_durable_output_abort(&output);
        return false;
    }
    return ray_tracing_durable_output_commit(&output);
}

int RayTracingHeadlessShutter_Run(const char *path, const char *executable, bool render) {
    int code = 2;
    char diag[256] = "shutter setup failed", renderer[65], renderer_path[PATH_MAX];
    ShutterStillRequest *q = calloc(1, sizeof(*q));
    if (!q) return code;
    ShutterExposurePlan plan;
    CameraSequenceSample camera[SHUTTER_MAX_STRATA];
    json_object *receipt = NULL;
    RuntimeSpectralShutterFilm *film = NULL;
    if (!ShutterStillRequest_Read(path, q, diag, sizeof(diag))) goto done;
    if (strlen(q->output_root) >= PATH_MAX - 90 ||
        !renderer_path_for_process(executable, renderer_path) ||
        !ray_tracing_sha256_file(renderer_path, renderer)) {
        snprintf(diag, sizeof(diag), "shutter output path or renderer identity unavailable");
        goto done;
    }
    struct stat existing;
    if (render && (lstat(q->output_root, &existing) == 0 || errno != ENOENT)) {
        snprintf(diag, sizeof(diag), "shutter output root must be fresh");
        goto done;
    }
    LoadAllSettings();
    animSettings.spaceMode = SPACE_MODE_3D;
    animSettings.interactiveMode = false;
    animSettings.integratorMode3D = RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
    animSettings.temporalFrames3D = 1;
    animSettings.disneyDenoiseEnabled = false;
    animSettings.useTiledRenderer = false;
    sceneSettings.windowWidth = q->width;
    sceneSettings.windowHeight = q->height;
    if (!digest_matches(q->scene_path, q->scene_sha256) || !ShutterStillRequest_CheckGlassAsset(q) ||
        !ShutterStillRequest_CheckRigidInputs(q, false) ||
        !AnimationSelectSceneSource(SCENE_SOURCE_RUNTIME_SCENE, q->scene_path, true) ||
        !digest_matches(q->scene_path, q->scene_sha256)) {
        snprintf(diag, sizeof(diag), "could not apply the exact admitted shutter scene");
        goto done;
    }
    TimelineRate rate;
    TimelineRange range;
    if (RuntimeSceneTimelineClock(&rate, &range) != TIMELINE_STATUS_OK ||
        !ShutterStillRequest_Plan(q, rate, range, &plan, camera, diag, sizeof(diag))) goto done;
    receipt = resolve_receipt(q, &plan, camera, renderer, diag, sizeof(diag));
    if (!receipt) goto done;
    if (render) {
        if (mkdir(q->output_root, 0700)) {
            snprintf(diag, sizeof(diag), "could not exclusively create shutter output root");
            goto done;
        }
        film = RuntimeSpectralShutterFilm_Create(q->width, q->height);
        if (!film || !integrate(q, &plan, camera, receipt, film, diag, sizeof(diag))) goto done;
    }
    if (!digest_matches(q->scene_path, q->scene_sha256) || !ShutterStillRequest_CheckGlassAsset(q) ||
        !ShutterStillRequest_CheckRigidInputs(q, true) ||
        !ShutterRecordedVolume_CheckInputs(q->recorded_volume) ||
        !digest_matches(path, q->request_sha256) || !digest_matches(renderer_path, renderer)) {
        snprintf(diag, sizeof(diag), "shutter inputs changed during the attempt");
        goto done;
    }
    if (render && !publish(q, film, receipt)) {
        snprintf(diag, sizeof(diag), "shutter artifact publication failed");
        goto done;
    }
    if (!render) json_object_object_add(receipt, "complete", json_object_new_boolean(false));
    puts(json_object_to_json_string_ext(receipt, JSON_C_TO_STRING_PLAIN));
    code = 0;
done:
    if (code) fprintf(stderr, "ray_tracing_render_headless: %s\n", diag);
    RuntimeSpectralShutterFilm_Free(film);
    json_object_put(receipt);
    json_object_put(q->scene);
    free(q->recorded_volume);
    free(q);
    return code;
}
