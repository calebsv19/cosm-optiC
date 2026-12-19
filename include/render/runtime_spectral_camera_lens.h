#ifndef RENDER_RUNTIME_SPECTRAL_CAMERA_LENS_H
#define RENDER_RUNTIME_SPECTRAL_CAMERA_LENS_H

#include "render/runtime_spectral_prescription.h"
#include <json-c/json.h>

typedef enum { SPECTRAL_STANDARD, SPECTRAL_ORIGINAL, SPECTRAL_SOLAR_III, SPECTRAL_PRESCRIPTION } SpectralLensModel;
static inline const char *SpectralLensMode(int model) {
    return model==SPECTRAL_ORIGINAL ? "solar_pair" : model==SPECTRAL_SOLAR_III ? "solar_iii" :
           model==SPECTRAL_PRESCRIPTION ? "prescription" : "thin_lens";
}

/* Both values zero represent the exact pinhole path. Active values are meters. */
typedef struct RuntimeSpectralCameraLens {
    double focus_distance_m;
    double aperture_diameter_m;
    SpectralLensModel model;
    SpectralPrescription definition;
} RuntimeSpectralCameraLens;

bool RuntimeSpectralCameraLens_Valid(RuntimeSpectralCameraLens lens);
bool RuntimeSpectralCameraLens_Parse(json_object *object, RuntimeSpectralCameraLens *out);
json_object *RuntimeSpectralCameraLens_JSON(RuntimeSpectralCameraLens lens);

#endif
