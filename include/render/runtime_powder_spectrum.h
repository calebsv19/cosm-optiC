#ifndef RENDER_RUNTIME_POWDER_SPECTRUM_H
#define RENDER_RUNTIME_POWDER_SPECTRUM_H

#include "render/runtime_spectral_pencil.h"

/* Per prepared frame. Both curves are in m^-1 at the coating's reference
 * projected area per volume. An absent pair uses legacy volume coefficients. */
typedef struct {
    RuntimeSpectralCurve absorption, scattering;
    bool independent;
} RuntimePowderSpectrum;

#endif
