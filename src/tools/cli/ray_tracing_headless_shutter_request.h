#ifndef RAY_TRACING_HEADLESS_SHUTTER_REQUEST_H
#define RAY_TRACING_HEADLESS_SHUTTER_REQUEST_H

#include "animation/camera_sequence.h"
#include "animation/shutter_exposure.h"
#include "animation/timeline_track.h"
#include "render/runtime_spectral_pencil.h"

#include <json-c/json.h>
#include <limits.h>

typedef struct ShutterStillRequest {
    ShutterExposureSettings settings;
    int width, height;
    char camera_id[TIMELINE_ID_CAPACITY];
    char scene_path[PATH_MAX], output_root[PATH_MAX];
    char scene_sha256[65], request_sha256[65];
    char glass_asset_path[PATH_MAX], glass_asset_sha256[65];
    RuntimeSpectralPencil profile;
    json_object *scene;
} ShutterStillRequest;

bool ShutterStillRequest_Read(const char *path, ShutterStillRequest *out, char *diag, size_t size);
bool ShutterStillRequest_CheckGlassAsset(const ShutterStillRequest *request);
bool ShutterStillRequest_Plan(const ShutterStillRequest *request, TimelineRate rate,
                              TimelineRange range, ShutterExposurePlan *plan,
                              CameraSequenceSample *camera, char *diag, size_t size);

#endif
