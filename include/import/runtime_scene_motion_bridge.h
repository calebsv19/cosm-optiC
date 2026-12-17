#ifndef RUNTIME_SCENE_MOTION_BRIDGE_H
#define RUNTIME_SCENE_MOTION_BRIDGE_H

#include <json-c/json.h>

#include "motion/runtime_motion_track_3d.h"

void runtime_scene_motion_bridge_reset(void);
void runtime_scene_motion_bridge_apply_authoring(json_object *authoring,
                                                 double world_scale);
void runtime_scene_motion_bridge_get_last_summary(RuntimeMotionTrack3DSummary *out_summary);
bool runtime_scene_motion_bridge_sample_object(const char *object_id,
                                               double normalized_t,
                                               RuntimeMotionTrack3DSample *out_sample);
bool runtime_scene_motion_bridge_has_executable_motion(void);

/* Conservative geometry key for one direct XYZ target. The enclosing
 * scene generation remains authoritative for all non-time dependencies. */
typedef struct RuntimeSceneTranslationKey {
    char id[RUNTIME_MOTION_TRACK_3D_OBJECT_ID_SIZE];
    double x, y, z;
} RuntimeSceneTranslationKey;

bool runtime_scene_motion_bridge_translation_key(double normalized_t,
                                                 RuntimeSceneTranslationKey *out);

#endif
