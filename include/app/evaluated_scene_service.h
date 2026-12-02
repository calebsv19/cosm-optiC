#ifndef RAY_TRACING_EVALUATED_SCENE_SERVICE_H
#define RAY_TRACING_EVALUATED_SCENE_SERVICE_H

#include <stdbool.h>

#include "animation/evaluated_scene_snapshot.h"
#include "motion/runtime_motion_track_3d.h"

typedef struct RayEvaluatedSceneServiceResult {
    bool valid;
    TimelineStatus status;
    RayEvaluatedSceneSnapshot snapshot;
    char status_line[RAY_EVALUATED_SCENE_DIAGNOSTICS_CAPACITY];
} RayEvaluatedSceneServiceResult;

TimelineStatus RayEvaluatedSceneCaptureCompatibilityTransforms(
    const RuntimeMotionTrack3DSummary* motion,
    const TimelineEvaluationContext* frame,
    RayEvaluatedObjectTransform* out_transforms,
    size_t capacity,
    size_t* out_count);
TimelineStatus RayEvaluatedSceneResolveTimelineClock(
    TimelineRate* out_rate,
    TimelineRange* out_range);
bool RayEvaluatedSceneCaptureForElapsed(
    double elapsed_seconds,
    RayEvaluatedSceneServiceResult* out_result);
bool RayEvaluatedSceneCaptureAuthoredSample(
    TimelineSample sample,
    RayEvaluatedSceneServiceResult* out_result);
bool RayEvaluatedSceneCaptureSample(
    TimelineSample sample,
    RayEvaluatedSceneServiceResult* out_result);
bool RayEvaluatedSceneCaptureSampleWithPlayback(
    TimelineSample sample,
    RayEvaluatedPlaybackMode playback_mode,
    bool reverse_direction,
    bool clamped,
    RayEvaluatedSceneServiceResult* out_result);

/* Derive an independent viewport-bound event view; no shared settings mutation. */
bool RayEvaluatedSceneBindViewport(const RayEvaluatedSceneSnapshot*,int,int,RayEvaluatedSceneSnapshot*);
bool RayEvaluatedSceneCaptureViewSample(TimelineSample sample,const char *camera_id,RayEvaluatedSceneServiceResult *out_result);
/* Headless authored held-world capture. Both samples use the same declared
 * timeline, but only presentation drives the selected continuous camera. */
bool RayEvaluatedSceneCaptureRigidSubtickView(TimelineSample, const char *,
    RayEvaluatedSceneServiceResult *);
bool RayEvaluatedSceneCaptureHeldViewSample(TimelineSample world, TimelineSample presentation,
    const char *camera_id, RayEvaluatedSceneServiceResult *out);

#endif
