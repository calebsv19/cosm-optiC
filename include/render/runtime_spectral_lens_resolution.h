#ifndef RENDER_RUNTIME_SPECTRAL_LENS_RESOLUTION_H
#define RENDER_RUNTIME_SPECTRAL_LENS_RESOLUTION_H
#include "render/runtime_spectral_lens_bench.h"

/* Reflection symmetry of the centered prescription and square stop.
 * Index 0 is the optical axis, index 8 the corresponding sensor boundary. */
#define LENS_FIELD_HALF 8
#define LENS_MTF_BINS 100
typedef struct {
    SpectralLensSpot spots[LENS_FIELD_HALF + 1][LENS_FIELD_HALF + 1];
} SpectralSharpnessMap;

typedef struct {
    double radial[LENS_MTF_BINS + 1], transverse[LENS_MTF_BINS + 1];
    unsigned accepted;
} SpectralLensMTF;

bool RuntimeSpectralSharpnessMap(const RuntimeSpectralCameraLens *lens, SpectralSharpnessMap *out);
bool RuntimeSpectralLensMTF(const RuntimeSpectralCameraLens *lens, int col, int row, double limit_lp_mm,
                            SpectralLensMTF *out);

typedef enum {
    LENS_GREEN, LENS_POLY, LENS_LATERAL, LENS_AXIAL, LENS_BLUE, LENS_RED, LENS_CHANNELS
} LensChannel;

/* Color maps use the same object field and physical detector for every band.
 * Lateral and axial cells hold a distance in mm rather than a spot radius. */
typedef struct {
    SpectralSharpnessMap maps[LENS_CHANNELS];
} SpectralColorMaps;

bool RuntimeSpectralColorMaps(const RuntimeSpectralCameraLens *lens, SpectralColorMaps *out);
bool RuntimeSpectralColorMTF(const RuntimeSpectralCameraLens *lens, int col, int row,
                             double limit_lp_mm, LensChannel channel, SpectralLensMTF *out);
#endif
