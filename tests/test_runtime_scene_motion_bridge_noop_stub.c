#include "import/runtime_scene_motion_bridge.h"
#include "import/runtime_rigid_result.h"

#include <string.h>

void runtime_scene_motion_bridge_reset(void) {
}

void runtime_scene_motion_bridge_apply_authoring(json_object* authoring,
                                                 double world_scale) {
    (void)authoring;
    (void)world_scale;
}

void runtime_scene_motion_bridge_get_last_summary(
    RuntimeMotionTrack3DSummary* out_summary) {
    if (!out_summary) return;
    memset(out_summary, 0, sizeof(*out_summary));
    out_summary->valid = true;
}

bool runtime_scene_motion_bridge_sample_object(const char* object_id,
                                               double normalized_t,
                                               RuntimeMotionTrack3DSample* out_sample) {
    (void)object_id;
    (void)normalized_t;
    if (out_sample) memset(out_sample, 0, sizeof(*out_sample));
    return false;
}

bool runtime_scene_motion_bridge_has_executable_motion(void) {
    return false;
}

/* These geometry-only fixtures have no accepted rigid result attachment. The
 * real unbound adapter succeeds without changing the authored instance. */
bool RuntimeRigidResultInstanceAtT(RayTracingRuntimeMeshAssetInstance *instance,
                                   double t) {
    (void)instance;
    (void)t;
    return true;
}

bool RuntimeRigidResultInstanceForShutter(RayTracingRuntimeMeshAssetInstance *instance,
                                         const RayEvaluatedSceneSnapshot *snapshot) {
    (void)snapshot;
    return RuntimeRigidResultInstanceAtT(instance,0.0);
}
