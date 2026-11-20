#include "import/runtime_sequence_source.h"
#include "app/scene_atmosphere_sequence.h"
#include "motion/scene_motion_plans.h"
#include "app/evaluated_scene_service.h"
#include "import/runtime_rigid_result.h"
#include "import/runtime_camera_rig.h"
#include "app/scene_atmosphere_runtime.h"

#include "animation/timeline_property_registry.h"
#include "animation/timeline_frame_snapshot.h"
#include "app/preview_camera_sample.h"
#include "app/evaluated_camera_route.h"
#include "app/evaluated_light_route.h"
#include "motion/scene_motion_paths.h"
#include "import/runtime_scene_timeline.h"
#include "import/runtime_scene_object_timeline.h"
#include "config/config_manager.h"
#include "import/runtime_scene_bridge.h"
#include "import/runtime_scene_light_timeline_bridge.h"
#include "import/runtime_scene_light_timeline_io.h"
#include "import/runtime_scene_motion_bridge.h"
#include "render/runtime_native_3d_prepare_cache.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static RayEvaluatedPlaybackMode ray_evaluated_playback_mode(void) {
    if (animSettings.bounceMode) return RAY_EVALUATED_PLAYBACK_BOUNCE;
    if (strcmp(animSettings.loopMode, "loop") == 0) {
        return RAY_EVALUATED_PLAYBACK_LOOP;
    }
    return RAY_EVALUATED_PLAYBACK_STOP;
}

TimelineStatus RayEvaluatedSceneCaptureCompatibilityTransforms(
    const RuntimeMotionTrack3DSummary* motion,
    const TimelineEvaluationContext* frame,
    RayEvaluatedObjectTransform* out_transforms,
    size_t capacity,
    size_t* out_count) {
    RayEvaluatedObjectTransform
        captured[RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY] = {{0}};
    size_t count = 0u;
    if (!motion || !frame || !out_count ||
        (capacity > 0u && !out_transforms) ||
        capacity > RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY) {
        return TIMELINE_STATUS_INVALID_ARGUMENT;
    }
    *out_count = 0u;
    if (!motion->valid) return TIMELINE_STATUS_OK;
    if (motion->stored_tracks < 0 ||
        motion->stored_tracks > RUNTIME_MOTION_TRACK_3D_MAX_TRACKS) {
        return TIMELINE_STATUS_INVALID_ARGUMENT;
    }
    for (int i = 0; i < motion->stored_tracks; ++i) {
        const RuntimeMotionTrack3D* track = &motion->tracks[i];
        RuntimeMotionTrack3DSample sample = {0};
        RayEvaluatedObjectTransform transform = {0};
        if (!RuntimeMotionTrack3DSampleTrack(track, frame->normalized_t, &sample)) {
            continue;
        }
        if (count >= capacity) return TIMELINE_STATUS_CAPACITY_EXCEEDED;
        transform.valid = true;
        snprintf(transform.target_id, sizeof(transform.target_id), "%s",
                 track->object_id);
        transform.source =
            RAY_EVALUATED_OBJECT_TRANSFORM_COMPATIBILITY_MOTION;
        transform.has_position = sample.has_position;
        transform.has_rotation = sample.has_rotation;
        transform.position = (TimelineVec3){
            sample.position_x, sample.position_y, sample.position_z};
        transform.rotation_radians = (TimelineVec3){
            sample.pitch_radians, sample.yaw_radians, sample.roll_radians};
        transform.frame = *frame;
        captured[count++] = transform;
    }
    if (count > 0u) {
        memcpy(out_transforms, captured, count * sizeof(captured[0]));
    }
    *out_count = count;
    return TIMELINE_STATUS_OK;
}

static TimelineVec3 ray_evaluated_vec3(Vec3 value) {
    TimelineVec3 result = {value.x, value.y, value.z};
    return result;
}

static void ray_evaluated_copy_light_base(
    const RuntimeLightSource3D* source,
    const char* target_id,
    RayEvaluatedLight* out_light) {
    if (!source || !out_light) return;
    memset(out_light, 0, sizeof(*out_light));
    out_light->valid = true;
    out_light->enabled = source->enabled;
    snprintf(out_light->target_id, sizeof(out_light->target_id), "%s",
             target_id ? target_id : "");
    snprintf(out_light->runtime_light_id, sizeof(out_light->runtime_light_id),
             "%s", source->id);
    out_light->kind = (int)source->kind;
    out_light->origin = (int)source->origin;
    out_light->emission_profile = (int)source->emissionProfile;
    out_light->position = ray_evaluated_vec3(source->position);
    out_light->axis_u = ray_evaluated_vec3(source->axisU);
    out_light->axis_v = ray_evaluated_vec3(source->axisV);
    out_light->normal = ray_evaluated_vec3(source->normal);
    out_light->radius = source->radius;
    if (out_light->radius <= 0.0 &&
        (out_light->kind == RUNTIME_LIGHT_SOURCE_3D_KIND_POINT ||
         out_light->kind == RUNTIME_LIGHT_SOURCE_3D_KIND_SPHERE) &&
        animSettings.lightRadius > 0.0) {
        out_light->radius = animSettings.lightRadius;
    }
    if (out_light->kind == RUNTIME_LIGHT_SOURCE_3D_KIND_POINT ||
        out_light->kind == RUNTIME_LIGHT_SOURCE_3D_KIND_SPHERE) {
        out_light->kind = out_light->radius > 0.0
                              ? RUNTIME_LIGHT_SOURCE_3D_KIND_SPHERE
                              : RUNTIME_LIGHT_SOURCE_3D_KIND_POINT;
    }
    out_light->width = source->width;
    out_light->height = source->height;
    out_light->color = ray_evaluated_vec3(source->color);
    out_light->intensity = source->intensity;
    out_light->radiometry_mode = (int)source->radiometryMode;
    out_light->radiance = source->radiance;
    out_light->falloff_distance = source->falloffDistance;
    out_light->falloff_mode = (int)animSettings.forwardFalloffMode;
}

static bool ray_evaluated_capture_camera(const TimelineEvaluationContext* context, double normalized_t,
                                         RayEvaluatedCamera* out_camera) {
    PreviewCameraSample sample = {0};
    TimelineFrameSnapshot snapshot;
    TimelineStatus status;
    if (!out_camera || !context) return false;
    bool handled=false;
    if(!RuntimeCameraRigEvaluate(context,NULL,out_camera,&handled))return false;
    if(handled)return true;
    status = RuntimeSceneTimelineSample(context->sample, &snapshot);
    if (status == TIMELINE_STATUS_OK) {
        if (!EvaluatedCameraRouteSample(&sceneSettings.camera,
                sceneSettings.cameraZ, &sceneSettings.cameraPath,
                &sceneSettings.cameraPath3D, normalized_t,
                sceneSettings.windowWidth, sceneSettings.windowHeight,
                &snapshot, &sample)) return false;
    } else if (status == TIMELINE_STATUS_TARGET_NOT_FOUND) {
        if (!PreviewCameraSampleEvaluate(&sceneSettings.camera,
                sceneSettings.cameraZ, &sceneSettings.cameraPath,
                &sceneSettings.cameraPath3D, normalized_t,
                sceneSettings.windowWidth, sceneSettings.windowHeight,
                &sample)) return false;
    } else return false;
    EvaluatedCameraApplyFocusTarget(&sample);
    memset(out_camera, 0, sizeof(*out_camera));
    snprintf(out_camera->target_id,sizeof(out_camera->target_id),"camera/main");
    out_camera->valid = sample.valid;
    out_camera->uses_authored_path = sample.uses_authored_path;
    out_camera->position.x = sample.position_x;
    out_camera->position.y = sample.position_y;
    out_camera->position.z = sample.position_z;
    out_camera->has_orientation_frame=sample.has_orientation_frame;
    out_camera->orientation_fallback=sample.orientation_fallback;
    out_camera->orientation_frame=sample.orientation_frame;
    out_camera->yaw_radians = sample.yaw_radians;
    out_camera->pitch_radians = sample.pitch_radians;
    out_camera->fov_y_degrees = sample.fov_y_degrees;
    out_camera->focus_distance_m = sample.focus_distance_m;
    out_camera->motion_sample = context->sample;
    out_camera->aspect_ratio = sample.aspect_ratio;
    out_camera->zoom = sceneSettings.camera.zoom;
    return out_camera->valid;
}

static void ray_evaluated_fail(RayEvaluatedSceneServiceResult* result,
                               TimelineStatus status,
                               const char* message) {
    memset(result, 0, sizeof(*result));
    result->status = status;
    snprintf(result->status_line, sizeof(result->status_line),
             "Evaluated scene unavailable: %s (%s)",
             message ? message : "unknown error", TimelineStatusLabel(status));
}

static TimelineStatus ray_evaluated_authored_context(
    const RuntimeSceneLightTimelineDocument* document,
    TimelineSample sample,
    TimelineEvaluationContext* out_context) {
    if (!document || !document->valid || !out_context) {
        return TIMELINE_STATUS_INVALID_ARGUMENT;
    }
    return TimelineEvaluationContextBuild(document->timeline.rate,
                                          document->timeline.range,
                                          sample,
                                          out_context);
}

static TimelineStatus ray_evaluated_runtime_context(
    const RuntimeSceneLightTimelineDocument* document,
    TimelineSample sample,
    TimelineEvaluationContext* out_context) {
    TimelineRate scene_rate;
    TimelineRange scene_range;
    TimelineStatus scene_status = RuntimeSceneTimelineClock(&scene_rate, &scene_range);
    if (scene_status == TIMELINE_STATUS_OK)
        return TimelineEvaluationContextBuild(scene_rate, scene_range, sample, out_context);
    if (scene_status != TIMELINE_STATUS_TARGET_NOT_FOUND) return scene_status;
    TimelineRate rate = {
        (uint32_t)(animSettings.fps > 0 ? animSettings.fps : 30), 1u};
    uint64_t runtime_frames =
        animSettings.frameLimit > 0 ? (uint64_t)animSettings.frameLimit : 1u;
    if (animSettings.framesForTravel > 0 &&
        runtime_frames < (uint64_t)animSettings.framesForTravel) {
        runtime_frames = (uint64_t)animSettings.framesForTravel;
    }
    if (document && document->valid &&
        document->timeline.range.frame_count > runtime_frames) {
        runtime_frames = document->timeline.range.frame_count;
    }
    return TimelineEvaluationContextBuild(
        rate, (TimelineRange){0, runtime_frames},
        sample, out_context);
}

static bool ray_evaluated_animation_context(
    const TimelineEvaluationContext* timeline_context,
    TimelineEvaluationContext* out_context) {
    double travel_frames =
        (double)(animSettings.framesForTravel > 0
                     ? animSettings.framesForTravel
                     : 1);
    double progress;
    if (!timeline_context || !out_context) return false;

    progress = timeline_context->absolute_frame_position / travel_frames;
    if (animSettings.bounceMode) {
        double phase = fmod(progress, 2.0);
        if (phase < 0.0) phase += 2.0;
        progress = phase <= 1.0 ? phase : 2.0 - phase;
    } else if (strcmp(animSettings.loopMode, "loop") == 0) {
        progress = fmod(progress, 1.0);
        if (progress < 0.0) progress += 1.0;
    } else {
        if (progress < 0.0) progress = 0.0;
        if (progress > 1.0) progress = 1.0;
    }
    *out_context = *timeline_context;
    out_context->normalized_t = progress;
    return true;
}

static bool ray_evaluated_light_travel_context(
    const RuntimeSceneLightTimelineDocument* document,
    const TimelineEvaluationContext* scene_context,
    const TimelineEvaluationContext* animation_context,
    TimelineEvaluationContext* out_context,
    double* out_frame_scale) {
    double timeline_span;
    double travel_frames;
    double frame_scale;
    double mapped_frame;
    double raw_progress;
    double whole_frame;
    double subframe;
    uint64_t subframe_numerator;
    int64_t end_frame;
    TimelineSample mapped_sample = {0, 0u, 1u};
    if (!document || !scene_context || !animation_context || !out_context ||
        !out_frame_scale || !TimelineRateIsValid(document->timeline.rate) ||
        !TimelineRangeIsValid(document->timeline.range)) {
        return false;
    }
    timeline_span =
        document->timeline.range.frame_count > 1u
            ? (double)(document->timeline.range.frame_count - 1u)
            : 0.0;
    travel_frames =
        (double)(animSettings.framesForTravel > 0
                     ? animSettings.framesForTravel
                     : 1);
    frame_scale = timeline_span / travel_frames;
    raw_progress = scene_context->absolute_frame_position / travel_frames;
    if (animSettings.bounceMode) {
        double phase = fmod(raw_progress, 2.0);
        if (phase < 0.0) phase += 2.0;
        if (phase > 1.0) frame_scale = -frame_scale;
    } else if (strcmp(animSettings.loopMode, "loop") != 0 &&
               raw_progress >= 1.0) {
        frame_scale = 0.0;
    }
    mapped_frame =
        (double)document->timeline.range.start_frame +
        animation_context->normalized_t * timeline_span;
    if (!isfinite(mapped_frame) ||
        TimelineRangeEndFrame(document->timeline.range, &end_frame) !=
            TIMELINE_STATUS_OK ||
        mapped_frame < (double)document->timeline.range.start_frame ||
        mapped_frame > (double)end_frame) {
        return false;
    }
    whole_frame = floor(mapped_frame);
    subframe = mapped_frame - whole_frame;
    mapped_sample.absolute_frame = (int64_t)whole_frame;
    if (subframe > 0.0) {
        subframe_numerator =
            (uint64_t)llround(subframe * (double)UINT32_MAX);
        if (subframe_numerator >= (uint64_t)UINT32_MAX) {
            if (mapped_sample.absolute_frame >= end_frame) return false;
            mapped_sample.absolute_frame += 1;
        } else if (subframe_numerator > 0u) {
            mapped_sample.subframe_numerator =
                (uint32_t)subframe_numerator;
            mapped_sample.subframe_denominator = UINT32_MAX;
        }
    }
    if (TimelineEvaluationContextBuild(
            document->timeline.rate, document->timeline.range,
            mapped_sample, out_context) != TIMELINE_STATUS_OK) {
        return false;
    }
    *out_frame_scale = frame_scale;
    return isfinite(frame_scale);
}

static bool ray_evaluated_build_authored(
    const RuntimeSceneLightTimelineDocument* document,
    const TimelineEvaluationContext* context,
    RayEvaluatedPlaybackMode playback_mode,
    bool reverse_direction,
    bool clamped,
    bool use_animation_travel_for_light,
    RayEvaluatedSceneServiceResult* out_result) {
    RuntimeSceneBridge3DLightSeedState light_state = {0};
    RuntimeSceneLightTimelineTarget target = {0};
    RuntimeNative3DPreparedSceneCacheStats cache_stats = {0};
    TimelineEvaluationContext animation_context = {0};
    TimelineEvaluationContext light_context = {0};
    TimelineLightMotionSample motion = {0};
    TimelineFrameSnapshot frame_snapshot = {0};
    TimelinePropertyRegistry property_registry = {0};
    const TimelinePropertyEvaluationResult* progress_property = NULL;
    const TimelinePropertyEvaluationResult* intensity_property = NULL;
    TimelineEvaluationResult progress_provenance = {0};
    TimelineEvaluationResult intensity_provenance = {0};
    RayEvaluatedSceneSnapshotInputs inputs = {0};
    RayEvaluatedObjectTransform object_transforms[
        RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY] = {{0}};
    RuntimeMotionTrack3DSummary motion_summary = {0};
    size_t object_transform_count = 0u;
    const TimelineTrack* progress_track = NULL;
    double light_frame_scale = 1.0;
    TimelineStatus status;

    if (!document || !context || !out_result ||
        document->progress_track_index >= document->timeline.track_count) {
        return false;
    }
    if (!ray_evaluated_animation_context(context, &animation_context)) {
        ray_evaluated_fail(out_result, TIMELINE_STATUS_INVALID_SNAPSHOT,
                           "animation travel context is invalid");
        return false;
    }
    /* A retained scene timeline owns geometry time as well as channel time. */
    if(!use_animation_travel_for_light) animation_context=*context;
    progress_track = &document->timeline.tracks[
        document->progress_track_index];
    light_context = *context;
    if (use_animation_travel_for_light &&
        !ray_evaluated_light_travel_context(
            document, context, &animation_context,
            &light_context, &light_frame_scale)) {
        ray_evaluated_fail(out_result, TIMELINE_STATUS_INVALID_SNAPSHOT,
                           "light travel context is invalid");
        return false;
    }
    status = TimelinePropertyRegistryInitFoundationDefaults(
        &property_registry);
    if (status == TIMELINE_STATUS_OK) {
        status = TimelineFrameSnapshotBuild(
            &property_registry, &document->timeline, &light_context,
            &frame_snapshot);
    }
    if(status == TIMELINE_STATUS_OK && !MotionPlansRuntimeSnapshot(&frame_snapshot)) status=TIMELINE_STATUS_INVALID_SNAPSHOT;
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(
            out_result, status, "authored property snapshot evaluation failed");
        return false;
    }
    for (size_t i = 0u; i < frame_snapshot.property_count; ++i) {
        const TimelinePropertyEvaluationResult* property =
            &frame_snapshot.properties[i];
        /* A property name identifies a channel, not its entity owner. */
        if (strcmp(property->track.target_id, progress_track->target_id) != 0)
            continue;
        if (strcmp(property->track.property_id,
                   "light/path_progress") == 0 || !strcmp(property->track.property_id, MOTION_LIGHT_PROGRESS_PROPERTY)) {
            progress_property = property;
        } else if (strcmp(property->track.property_id,
                          "light/intensity") == 0) {
            intensity_property = property;
        }
    }
    if (!progress_property) {
        ray_evaluated_fail(
            out_result, TIMELINE_STATUS_INVALID_TRACK,
            "enabled path-progress property is missing");
        return false;
    }
    progress_provenance = progress_property->track;
    if (intensity_property) {
        intensity_provenance = intensity_property->track;
    }
    status = !strcmp(progress_track->property_id, MOTION_LIGHT_PROGRESS_PROPERTY)
        ? EvaluatedLightRouteSample(&progress_property->track, &light_context, &motion)
        : TimelineLightMotionEvaluateResult(
        progress_track, &progress_property->track,
        &document->spatial_path, &document->spatial_path_3d,
        &light_context, &motion);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status, "light motion evaluation failed");
        return false;
    }
    if (use_animation_travel_for_light) {
        motion.progress_per_frame *= light_frame_scale;
        if (motion.speed_valid) {
            motion.world_speed_per_second *= fabs(light_frame_scale);
        }
        if (progress_provenance.derivative_valid) {
            progress_provenance.derivative_per_frame *= light_frame_scale;
        }
        if (intensity_provenance.derivative_valid) {
            intensity_provenance.derivative_per_frame *= light_frame_scale;
        }
    }
    runtime_scene_bridge_get_last_3d_light_seed_state(&light_state);
    if (!light_state.valid || light_state.light_count <= 0) {
        ray_evaluated_fail(out_result, TIMELINE_STATUS_TARGET_NOT_FOUND,
                           "runtime light seed state is unavailable");
        return false;
    }
    status = RuntimeSceneLightTimelineResolveTarget(
        light_state.lights, (size_t)light_state.light_count, motion.target_id, &target);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status, "authored light target resolution failed");
        return false;
    }
    RuntimeNative3DPreparedSceneCacheStatsSnapshot(&cache_stats);
    inputs.source = RAY_EVALUATED_SCENE_SOURCE_AUTHORED_TIMELINE;
    inputs.playback_mode = playback_mode;
    inputs.reverse_direction = reverse_direction;
    inputs.clamped = clamped;
    inputs.frame = animation_context;
    inputs.identity.scene_revision = cache_stats.generation;
    inputs.identity.timeline_revision = RuntimeSceneTimelineRevision() ^ RuntimeSequenceRevision() ^ RuntimeCameraRigRevision();
    inputs.identity.timeline_revision ^= RayEvaluatedTimelineFingerprint(
        &document->timeline, &document->spatial_path, &document->spatial_path_3d);
    ray_evaluated_copy_light_base(&light_state.lights[target.light_index],
                                  motion.target_id, &inputs.light);
    inputs.light.position = motion.position;
    inputs.light.progress = motion.progress;
    inputs.light.progress_per_frame = motion.progress_per_frame;
    inputs.light.path_length_world = motion.path_length_world;
    inputs.light.world_speed_per_second = motion.world_speed_per_second;
    inputs.light.global_path_t = motion.global_path_t;
    inputs.light.speed_valid = motion.speed_valid;
    inputs.light.path_progress_provenance = progress_provenance;
    inputs.light.property_provenance = progress_provenance;
    if (intensity_property) {
        inputs.light.intensity =
            intensity_property->track.value.as.scalar;
        inputs.light.intensity_authored = true;
        inputs.light.intensity_provenance = intensity_provenance;
    }
    if (!ray_evaluated_capture_camera(
            context, animation_context.normalized_t, &inputs.camera)) {
        ray_evaluated_fail(out_result, TIMELINE_STATUS_INVALID_SNAPSHOT,
                           "camera evaluation failed");
        return false;
    }
    runtime_scene_motion_bridge_get_last_summary(&motion_summary);
    status = RayEvaluatedSceneCaptureCompatibilityTransforms(
        &motion_summary, &animation_context, object_transforms,
        RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY, &object_transform_count);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status,
                           "object compatibility motion capture failed");
        return false;
    }
    status=RuntimeObjectTimelineCapture(&inputs.frame,object_transforms,RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY,&object_transform_count);
    if(status!=TIMELINE_STATUS_OK) {ray_evaluated_fail(out_result,status,"object timeline evaluation failed");return false;}
    status=RuntimeSequenceEvaluate(&inputs.frame,&inputs.sequence,&inputs.has_sequence);
    if(status!=TIMELINE_STATUS_OK) {ray_evaluated_fail(out_result,status,"sequence source sample unavailable");return false;}
    status=RuntimeRigidResultCapture(&inputs.frame,object_transforms,RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY,&object_transform_count);
    if(status!=TIMELINE_STATUS_OK) {ray_evaluated_fail(out_result,status,"rigid result exact tick unavailable");return false;}
    inputs.invalidation_domains |= object_transform_count?TIMELINE_INVALIDATION_RIGID_TRANSFORM:0;
    inputs.object_transforms = object_transforms;
    inputs.object_transform_count = object_transform_count;
    inputs.simulation.source = RAY_EVALUATED_SIMULATION_NONE;
    inputs.simulation.valid = false;
    if(!SceneAtmosphereRuntimeSimulation(animSettings.runtimeScenePath,&inputs.frame,
        &inputs.simulation,out_result->status_line,sizeof(out_result->status_line))) {
        out_result->status=TIMELINE_STATUS_INVALID_SNAPSHOT;out_result->valid=false;return false;
    }
    if(inputs.has_sequence && inputs.simulation.valid && !RuntimeSequenceVolumeActive() &&
       !SceneAtmosphereSequenceMatches(SceneAtmosphereRuntimeRead(),&inputs.sequence)) {
        ray_evaluated_fail(out_result,TIMELINE_STATUS_INVALID_SNAPSHOT,"sequence mode does not admit animated simulation caches");return false;
    }
    if(inputs.simulation.valid) inputs.invalidation_domains |= TIMELINE_INVALIDATION_VOLUME;
    inputs.invalidation_domains |= frame_snapshot.invalidation_domains;
    inputs.diagnostics = "immutable authored evaluated-scene snapshot";
    status = RayEvaluatedSceneSnapshotBuild(&inputs, &out_result->snapshot);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status, "snapshot validation failed");
        return false;
    }
    out_result->valid = true;
    out_result->status = TIMELINE_STATUS_OK;
    snprintf(out_result->status_line, sizeof(out_result->status_line),
             "Frame %lld+%u/%u %s %s traversal=authored progress=%.3f speed=%.3f world/s",
             (long long)context->sample.absolute_frame,
             context->sample.subframe_numerator,
             context->sample.subframe_denominator,
             RayEvaluatedPlaybackModeLabel(playback_mode),
             RayEvaluatedSceneSourceLabel(inputs.source),
             motion.progress,
             motion.speed_valid ? motion.world_speed_per_second : 0.0);
    return true;
}

static bool ray_evaluated_build_legacy(
    const TimelineEvaluationContext* context,
    RayEvaluatedPlaybackMode playback_mode,
    bool reverse_direction,
    bool clamped,
    bool rigid_subtick,
    RayEvaluatedSceneServiceResult* out_result) {
    RuntimeSceneBridge3DLightSeedState light_state = {0};
    RuntimeNative3DPreparedSceneCacheStats cache_stats = {0};
    RayEvaluatedSceneSnapshotInputs inputs = {0};
    RayEvaluatedObjectTransform object_transforms[
        RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY] = {{0}};
    RuntimeMotionTrack3DSummary motion_summary = {0};
    size_t object_transform_count = 0u;
    Point light_point = {0};
    double light_z = 0.0;
    TimelineStatus status;

    if (!context || !out_result) return false;
    runtime_scene_bridge_get_last_3d_light_seed_state(&light_state);
    RuntimeNative3DPreparedSceneCacheStatsSnapshot(&cache_stats);
    inputs.source = RAY_EVALUATED_SCENE_SOURCE_LEGACY_PREVIEW_FALLBACK;
    inputs.playback_mode = playback_mode;
    inputs.reverse_direction = reverse_direction;
    inputs.clamped = clamped;
    inputs.frame = *context;
    inputs.identity.scene_revision = cache_stats.generation;
    inputs.identity.timeline_revision = RuntimeSceneTimelineRevision() ^ RuntimeSequenceRevision() ^ RuntimeCameraRigRevision();
    if (light_state.valid && light_state.light_count > 0) {
        ray_evaluated_copy_light_base(&light_state.lights[0],
                                      "legacy/first-light", &inputs.light);
    } else {
        inputs.light.valid = true;
        inputs.light.enabled = true;
        snprintf(inputs.light.target_id, sizeof(inputs.light.target_id),
                 "legacy/compatibility-light");
        snprintf(inputs.light.runtime_light_id,
                 sizeof(inputs.light.runtime_light_id), "compatibility-light");
        inputs.light.color.x = 1.0;
        inputs.light.color.y = 1.0;
        inputs.light.color.z = 1.0;
        inputs.light.intensity = animSettings.lightIntensity;
        inputs.light.radius = animSettings.lightRadius;
        inputs.light.falloff_distance = animSettings.forwardDecay;
        inputs.light.falloff_mode = (int)animSettings.forwardFalloffMode;
    }
    light_point = (sceneSettings.bezierPath.numPoints >= 2)
                      ? GetPositionAlongPathNormalized(&sceneSettings.bezierPath,
                                                       context->normalized_t)
                      : sceneSettings.bezierPath.points[0];
    light_z = (sceneSettings.bezierPath.numPoints >= 2)
                  ? CameraPath3D_GetPositionZNormalized(
                        &sceneSettings.bezierPath, &sceneSettings.bezierPath3D,
                        context->normalized_t)
                  : sceneSettings.bezierPath3D.point_z[0];
    inputs.light.position.x = light_point.x;
    inputs.light.position.y = light_point.y;
    inputs.light.position.z = light_z;
    inputs.light.progress = context->normalized_t;
    inputs.light.global_path_t = context->normalized_t;
    if (!ray_evaluated_capture_camera(context, context->normalized_t, &inputs.camera)) {
        ray_evaluated_fail(out_result, TIMELINE_STATUS_INVALID_SNAPSHOT,
                           "legacy camera evaluation failed");
        return false;
    }
    runtime_scene_motion_bridge_get_last_summary(&motion_summary);
    status = RayEvaluatedSceneCaptureCompatibilityTransforms(
        &motion_summary, context, object_transforms,
        RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY, &object_transform_count);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status,
                           "legacy object compatibility motion capture failed");
        return false;
    }
    status=RuntimeObjectTimelineCapture(&inputs.frame,object_transforms,RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY,&object_transform_count);
    if(status!=TIMELINE_STATUS_OK) {ray_evaluated_fail(out_result,status,"object timeline evaluation failed");return false;}
    status=RuntimeSequenceEvaluate(&inputs.frame,&inputs.sequence,&inputs.has_sequence);
    if(status!=TIMELINE_STATUS_OK) {ray_evaluated_fail(out_result,status,"sequence source sample unavailable");return false;}
    inputs.rigid_subtick=rigid_subtick;
    status=rigid_subtick
        ? RuntimeRigidResultCaptureSubtick(&inputs.frame,object_transforms,RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY,&object_transform_count)
        : RuntimeRigidResultCapture(&inputs.frame,object_transforms,RAY_EVALUATED_OBJECT_TRANSFORM_CAPACITY,&object_transform_count);
    if(status!=TIMELINE_STATUS_OK) {ray_evaluated_fail(out_result,status,"rigid result exact tick unavailable");return false;}
    inputs.invalidation_domains |= object_transform_count?TIMELINE_INVALIDATION_RIGID_TRANSFORM:0;
    inputs.object_transforms = object_transforms;
    inputs.object_transform_count = object_transform_count;
    inputs.simulation.source = RAY_EVALUATED_SIMULATION_NONE;
    inputs.simulation.valid = false;
    if(!SceneAtmosphereRuntimeSimulation(animSettings.runtimeScenePath,&inputs.frame,
        &inputs.simulation,out_result->status_line,sizeof(out_result->status_line))) {
        out_result->status=TIMELINE_STATUS_INVALID_SNAPSHOT;out_result->valid=false;return false;
    }
    if(inputs.has_sequence && inputs.simulation.valid && !RuntimeSequenceVolumeActive() &&
       !SceneAtmosphereSequenceMatches(SceneAtmosphereRuntimeRead(),&inputs.sequence)) {
        ray_evaluated_fail(out_result,TIMELINE_STATUS_INVALID_SNAPSHOT,"sequence mode does not admit animated simulation caches");return false;
    }
    if(inputs.simulation.valid) inputs.invalidation_domains |= TIMELINE_INVALIDATION_VOLUME;
    inputs.invalidation_domains |= TIMELINE_INVALIDATION_LIGHTING |
                                  TIMELINE_INVALIDATION_CAMERA;
    inputs.diagnostics =
        "explicit legacy Preview fallback; no authored light timeline present";
    status = RayEvaluatedSceneSnapshotBuild(&inputs, &out_result->snapshot);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status, "legacy snapshot validation failed");
        return false;
    }
    out_result->valid = true;
    out_result->status = TIMELINE_STATUS_OK;
    snprintf(out_result->status_line, sizeof(out_result->status_line),
             "Frame %lld+%u/%u %s legacy-fallback traversal=legacy-normalized progress=%.3f",
             (long long)context->sample.absolute_frame,
             context->sample.subframe_numerator,
             context->sample.subframe_denominator,
             RayEvaluatedPlaybackModeLabel(playback_mode),
             context->normalized_t);
    return true;
}

bool RayEvaluatedSceneCaptureAuthoredSample(
    TimelineSample sample,
    RayEvaluatedSceneServiceResult* out_result) {
    RuntimeSceneLightTimelineDocument document = {0};
    TimelineEvaluationContext context = {0};
    TimelineStatus status;
    if (!out_result) return false;
    memset(out_result, 0, sizeof(*out_result));
    TimelineRate scene_rate;
    TimelineRange scene_range;
    status = RuntimeSceneTimelineClock(&scene_rate, &scene_range);
    if (status == TIMELINE_STATUS_OK)
        return RayEvaluatedSceneCaptureSample(sample, out_result);
    if (status != TIMELINE_STATUS_TARGET_NOT_FOUND) {
        ray_evaluated_fail(out_result, status, "scene timeline clock is invalid");
        return false;
    }
    if (!RuntimeSceneLightTimelineGetLast(&document)) {
        ray_evaluated_fail(out_result, TIMELINE_STATUS_TARGET_NOT_FOUND,
                           "no authored light timeline is active");
        return false;
    }
    status = ray_evaluated_authored_context(&document, sample, &context);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status, "authored frame context is invalid");
        return false;
    }
    return ray_evaluated_build_authored(&document, &context,
                                        RAY_EVALUATED_PLAYBACK_STOP,
                                        false, false, false, out_result);
}

bool RayEvaluatedSceneCaptureSample(
    TimelineSample sample,
    RayEvaluatedSceneServiceResult* out_result) {
    return RayEvaluatedSceneCaptureSampleWithPlayback(
        sample, RAY_EVALUATED_PLAYBACK_STOP, false, false, out_result);
}

TimelineStatus RayEvaluatedSceneResolveTimelineClock(
    TimelineRate* out_rate,
    TimelineRange* out_range) {
    RuntimeSceneLightTimelineDocument document = {0};
    TimelineRate rate = {0};
    TimelineRange range = {0};

    if (!out_rate || !out_range) {
        return TIMELINE_STATUS_INVALID_ARGUMENT;
    }
    if(RuntimeCameraRigClock(out_rate,out_range))return TIMELINE_STATUS_OK;
    TimelineStatus scene_clock = RuntimeSceneTimelineClock(&rate, &range);
    if (scene_clock == TIMELINE_STATUS_OK) {
        *out_rate = rate;
        *out_range = range;
        return TIMELINE_STATUS_OK;
    }
    if (scene_clock != TIMELINE_STATUS_TARGET_NOT_FOUND) return scene_clock;
    if (RuntimeSequenceClock(&rate,&range)) {
        *out_rate=rate;*out_range=range;return TIMELINE_STATUS_OK;
    }
    if (RuntimeSceneLightTimelineGetLast(&document)) {
        rate = document.timeline.rate;
        range = document.timeline.range;
    } else {
        rate.frames_per_second_numerator =
            (uint32_t)(animSettings.fps > 0 ? animSettings.fps : 30);
        rate.frames_per_second_denominator = 1u;
        range.start_frame = 0;
        range.frame_count =
            (uint64_t)(animSettings.framesForTravel > 0
                           ? animSettings.framesForTravel
                           : 1);
    }
    if (!TimelineRateIsValid(rate)) return TIMELINE_STATUS_INVALID_RATE;
    if (!TimelineRangeIsValid(range)) return TIMELINE_STATUS_INVALID_RANGE;
    *out_rate = rate;
    *out_range = range;
    return TIMELINE_STATUS_OK;
}

bool RayEvaluatedSceneCaptureSampleWithPlayback(
    TimelineSample sample,
    RayEvaluatedPlaybackMode playback_mode,
    bool reverse_direction,
    bool clamped,
    RayEvaluatedSceneServiceResult* out_result) {
    RuntimeSceneLightTimelineDocument document = {0};
    TimelineRate rate = {0};
    TimelineRange range = {0};
    TimelineEvaluationContext context = {0};
    TimelineStatus status;

    if (!out_result) return false;
    memset(out_result, 0, sizeof(*out_result));
    if (RuntimeSceneLightTimelineGetLast(&document)) {
        status = ray_evaluated_runtime_context(&document, sample, &context);
        if (status != TIMELINE_STATUS_OK) {
            ray_evaluated_fail(out_result, status,
                               "runtime frame context is invalid");
            return false;
        }
        bool compatibility_travel = true;
        TimelineRate scene_rate;
        TimelineRange scene_range;
        if (RuntimeSceneTimelineClock(&scene_rate, &scene_range) == TIMELINE_STATUS_OK) {
            /* The legacy document supplies spatial geometry during migration;
             * the retained scene timeline owns authored channels and time. */
            char spatial_target[TIMELINE_ID_CAPACITY];
            snprintf(spatial_target,sizeof(spatial_target),"%s",
                document.timeline.tracks[document.progress_track_index].target_id);
            status = RuntimeSceneTimelineCopy(&document.timeline);
            if (status == TIMELINE_STATUS_OK) {
                status=TIMELINE_STATUS_TARGET_NOT_FOUND;
                for(size_t i=0;i<document.timeline.track_count;++i) {
                    const TimelineTrack* track=&document.timeline.tracks[i];
                    if(track->enabled && !strcmp(track->target_id,spatial_target) &&
                        (!strcmp(track->property_id,"light/path_progress") || !strcmp(track->property_id,MOTION_LIGHT_PROGRESS_PROPERTY))) {
                        document.progress_track_index=i;
                        status=TIMELINE_STATUS_OK;
                        break;
                    }
                }
            }
            if (status != TIMELINE_STATUS_OK) {
                ray_evaluated_fail(out_result, status, "scene timeline light migration is incomplete");
                return false;
            }
            compatibility_travel = false;
        }
        return ray_evaluated_build_authored(
            &document, &context, playback_mode,
            reverse_direction, clamped, compatibility_travel, out_result);
    }
    status = RayEvaluatedSceneResolveTimelineClock(&rate, &range);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status,
                           "fallback timeline clock is invalid");
        return false;
    }
    status = TimelineEvaluationContextBuild(rate, range, sample, &context);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status,
                           "fallback frame context is invalid");
        return false;
    }
    return ray_evaluated_build_legacy(
        &context, playback_mode, reverse_direction, clamped, false, out_result);
}

bool RayEvaluatedSceneCaptureForElapsed(
    double elapsed_seconds,
    RayEvaluatedSceneServiceResult* out_result) {
    RuntimeSceneLightTimelineDocument document = {0};
    TimelineRate rate = {0};
    TimelineRange range = {0};
    TimelineSample sample = {0};
    TimelineEvaluationContext context = {0};
    RayEvaluatedPlaybackMode mode = ray_evaluated_playback_mode();
    bool reverse_direction = false;
    bool clamped = false;
    TimelineStatus status;

    if (!out_result) return false;
    memset(out_result, 0, sizeof(*out_result));
    if(RuntimeCameraRigClock(&rate,&range)){
        status=RayEvaluatedTimelineSampleFromElapsed(rate,range,elapsed_seconds,mode,&sample,&reverse_direction,&clamped);
        if(status!=TIMELINE_STATUS_OK)return false;
        return RayEvaluatedSceneCaptureSampleWithPlayback(sample,mode,reverse_direction,clamped,out_result);
    }
    status = RuntimeSceneTimelineClock(&rate, &range);
    if (status == TIMELINE_STATUS_OK) {
        status = RayEvaluatedTimelineSampleFromElapsed(rate, range, elapsed_seconds,
            mode, &sample, &reverse_direction, &clamped);
        if (status != TIMELINE_STATUS_OK) {
            ray_evaluated_fail(out_result, status, "scene timeline elapsed time mapping failed");
            return false;
        }
        return RayEvaluatedSceneCaptureSampleWithPlayback(sample, mode,
            reverse_direction, clamped, out_result);
    }
    if (status != TIMELINE_STATUS_TARGET_NOT_FOUND) {
        ray_evaluated_fail(out_result, status, "scene timeline clock is invalid");
        return false;
    }
    if (RuntimeSceneLightTimelineGetLast(&document)) {
        rate.frames_per_second_numerator =
            (uint32_t)(animSettings.fps > 0 ? animSettings.fps : 30);
        rate.frames_per_second_denominator = 1u;
        range.start_frame = 0;
        range.frame_count =
            (uint64_t)(animSettings.frameLimit > animSettings.framesForTravel
                           ? animSettings.frameLimit
                           : animSettings.framesForTravel);
        if (range.frame_count == 0u) range.frame_count = 1u;
    } else {
        status = RayEvaluatedSceneResolveTimelineClock(&rate, &range);
        if (status != TIMELINE_STATUS_OK) {
            ray_evaluated_fail(out_result, status,
                               "fallback timeline clock is invalid");
            return false;
        }
    }
    status = RayEvaluatedTimelineSampleFromElapsed(
        rate, range, elapsed_seconds, mode, &sample,
        &reverse_direction, &clamped);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status, "elapsed time mapping failed");
        return false;
    }
    status = TimelineEvaluationContextBuild(rate, range, sample, &context);
    if (status != TIMELINE_STATUS_OK) {
        ray_evaluated_fail(out_result, status, "frame context construction failed");
        return false;
    }
    if (document.valid) {
        return ray_evaluated_build_authored(&document, &context, mode,
                                            reverse_direction, clamped, true,
                                            out_result);
    }
    return ray_evaluated_build_legacy(&context, mode, reverse_direction,
                                      clamped, false, out_result);
}

bool RayEvaluatedSceneCaptureViewSample(TimelineSample sample,const char *camera_id,RayEvaluatedSceneServiceResult *out){
    if(!out||!camera_id)return false;
    RayEvaluatedSceneServiceResult candidate;if(!RayEvaluatedSceneCaptureSample(sample,&candidate))return false;
    bool handled=false;if(!RuntimeCameraRigEvaluate(&candidate.snapshot.frame,camera_id,&candidate.snapshot.camera,&handled))return false;
    if(!handled&&strcmp(camera_id,"camera/main"))return false;
    if(RayEvaluatedSceneSnapshotValidate(&candidate.snapshot)!=TIMELINE_STATUS_OK)return false;
    *out=candidate;return true;
}

bool RayEvaluatedSceneCaptureRigidSubtickView(TimelineSample sample, const char *camera_id,
                                             RayEvaluatedSceneServiceResult *out) {
    TimelineRate rate;
    TimelineRange range;
    TimelineEvaluationContext frame;
    bool handled;
    if (!out || !camera_id ||
        RuntimeSceneTimelineClock(&rate,&range)!=TIMELINE_STATUS_OK ||
        TimelineEvaluationContextBuild(rate,range,sample,&frame)!=TIMELINE_STATUS_OK ||
        !ray_evaluated_build_legacy(&frame,RAY_EVALUATED_PLAYBACK_STOP,false,false,true,out) ||
        !RuntimeCameraRigEvaluate(&frame,camera_id,&out->snapshot.camera,&handled) || !handled)
        return false;
    out->snapshot.rigid_shutter=true;
    return RayEvaluatedSceneSnapshotValidate(&out->snapshot)==TIMELINE_STATUS_OK;
}

bool RayEvaluatedSceneCaptureHeldViewSample(TimelineSample world, TimelineSample presentation,
    const char *camera_id, RayEvaluatedSceneServiceResult *out) {
    RayEvaluatedSceneServiceResult candidate;
    if (!out || !camera_id || !RayEvaluatedSceneCaptureSample(world, &candidate)) return false;
    TimelineEvaluationContext context;
    const TimelineEvaluationContext *frozen = &candidate.snapshot.frame;
    if (TimelineEvaluationContextBuild(frozen->rate, frozen->range, presentation, &context)
        != TIMELINE_STATUS_OK) return false;
    bool handled;
    RayEvaluatedCamera camera;
    if (!RuntimeCameraRigEvaluate(&context, camera_id, &camera, &handled) || !handled) return false;
    camera.has_separate_presentation_sample = true;
    camera.presentation_sample = presentation;
    candidate.snapshot.camera = camera;
    if (RayEvaluatedSceneSnapshotValidate(&candidate.snapshot) != TIMELINE_STATUS_OK ||
        !RuntimeCameraRigSnapshotMatches(&candidate.snapshot)) return false;
    *out = candidate;
    return true;
}
