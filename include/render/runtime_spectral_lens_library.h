#ifndef RENDER_RUNTIME_SPECTRAL_LENS_LIBRARY_H
#define RENDER_RUNTIME_SPECTRAL_LENS_LIBRARY_H
#include "render/runtime_spectral_camera_lens.h"

/* NULL for non-library models. Borrowed immutable application lifetime. */
const SpectralPrescription *RuntimeSpectralLensPreset(SpectralLensModel model);

#endif
