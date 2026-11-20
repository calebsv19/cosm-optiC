#ifndef RENDER_RUNTIME_SPECTRAL_CAMERA_LENS_H
#define RENDER_RUNTIME_SPECTRAL_CAMERA_LENS_H

#include <stdbool.h>
#include <json-c/json.h>

/* Both values zero represent the exact pinhole path. Active values are meters. */
typedef struct RuntimeSpectralCameraLens {
    double focus_distance_m;
    double aperture_diameter_m;
} RuntimeSpectralCameraLens;

bool RuntimeSpectralCameraLens_Valid(RuntimeSpectralCameraLens lens);
bool RuntimeSpectralCameraLens_Parse(json_object *object, RuntimeSpectralCameraLens *out);
json_object *RuntimeSpectralCameraLens_JSON(RuntimeSpectralCameraLens lens);

#endif
