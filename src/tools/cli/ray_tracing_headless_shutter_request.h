#ifndef RAY_TRACING_HEADLESS_SHUTTER_REQUEST_H
#define RAY_TRACING_HEADLESS_SHUTTER_REQUEST_H

#include "animation/camera_sequence.h"
#include "animation/shutter_exposure.h"
#include "animation/timeline_track.h"
#include "render/runtime_spectral_pencil.h"
#include "render/runtime_spectral_camera_lens.h"

#include <json-c/json.h>
#include <limits.h>

typedef struct ShutterRecordedVolume ShutterRecordedVolume;

typedef struct ShutterAsset {
    char path[PATH_MAX], sha256[65];
} ShutterAsset;

typedef struct ShutterStillRequest {
    ShutterExposureSettings settings;
    int width, height;
    char camera_id[TIMELINE_ID_CAPACITY];
    char scene_path[PATH_MAX], output_root[PATH_MAX];
    char scene_sha256[65], request_sha256[65], expected_scene_sha256[65];
    char glass_asset_path[PATH_MAX], glass_asset_sha256[65];
    bool rigid, rigid_subtick;
    char rigid_bundle[PATH_MAX], rigid_revision[65];
    ShutterAsset rigid_meshes[32];
    size_t rigid_mesh_count;
    ShutterRecordedVolume *recorded_volume;
    bool override_lens, animated_focus;
    RuntimeSpectralCameraLens lens;
    RuntimeSpectralPencil profile;
    json_object *scene;
} ShutterStillRequest;

bool ShutterStillRequest_Read(const char *path, ShutterStillRequest *out, char *diag, size_t size);
bool ShutterStillRequest_LocalPath(const ShutterStillRequest *,const char *,char[PATH_MAX]);
bool ShutterStillRequest_CheckAsset(const char *,const char *,size_t);
bool ShutterStillRequest_CheckRigidInputs(const ShutterStillRequest *, bool);
bool ShutterStillRequest_CheckGlassAsset(const ShutterStillRequest *request);
bool ShutterStillRequest_Plan(ShutterStillRequest *request, TimelineRate rate,
                              TimelineRange range, ShutterExposurePlan *plan,
                              CameraSequenceSample *camera, char *diag, size_t size);

#endif
