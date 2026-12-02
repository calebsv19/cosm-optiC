#ifndef SCENE_EDITOR_SHUTTER_H
#define SCENE_EDITOR_SHUTTER_H

#include "animation/sequence_time.h"
#include <json-c/json.h>
#include <sys/types.h>

typedef enum {
    EDITOR_SHUTTER_OFF,
    EDITOR_SHUTTER_PHYSICAL,
    EDITOR_SHUTTER_HELD_WORLD,
} SceneEditorShutterMode;

typedef struct {
    SceneEditorShutterMode mode;
    SequenceTime duration, hold;
    bool open_aligned, reconstruct;
    unsigned strata, spp, seed;
} SceneEditorShutter;

SceneEditorShutter SceneEditorShutterDefaults(void);
bool SceneEditorShutterRead(SceneEditorShutter *out);
bool SceneEditorShutterParse(json_object *value, SceneEditorShutter *out);
json_object *SceneEditorShutterJSON(const SceneEditorShutter *value);
bool SceneEditorShutterSet(const SceneEditorShutter *value, char *diag, size_t size);
json_object *SceneEditorShutterRequest(const SceneEditorShutter *value, int frame,
                                     int width, int height, const char *scene_sha256,
                                     char *diag, size_t size);
bool SceneEditorShutterHelper(char *path, size_t size);
pid_t SceneEditorShutterLaunch(const char *helper, const char *root);
bool SceneEditorShutterVerify(const char *root, const char *source_sha,
                              const char *request_sha, const char *renderer_sha,
                              char image_sha[65], char exposure_sha[65]);

#endif
