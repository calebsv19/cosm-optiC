#ifndef RENDER_RUNTIME_SPECTRAL_LENS_BENCH_H
#define RENDER_RUNTIME_SPECTRAL_LENS_BENCH_H
#include "render/runtime_spectral_lens_library.h"

/* Same forward meridional profile as the surface intersection solver.
 * The caller restricts radius to the face's clear aperture. */
static inline double SpectralFaceSag(const SolarFace *s, double r2, double *gradient) {
    if (s->sphere) {
        double h = copysign(sqrt(s->sphere * s->sphere - r2), s->sphere);
        *gradient = 1 / h;
        return r2 / (s->sphere + h);
    }
    double q = r2 / 900;
    *gradient = (s->a + q * (2 * s->b + 3 * q * s->c)) / 450;
    return q * (s->a + q * (s->b + q * s->c));
}

typedef struct {
    double rms_mm;
    unsigned accepted;
} SpectralLensSpot;

typedef struct {
    double effective_mm, film_z_mm;
    SpectralLensSpot center, edge;
} SpectralLensBench;

#define LENS_BENCH_GRID 33
#define LENS_BENCH_ANGLE 24.7
bool RuntimeSpectralLensMeasure(const RuntimeSpectralCameraLens *lens, SpectralLensBench *out);

#define LENS_BENCH_RAYS 9
#define LENS_BENCH_BANDS 3
typedef struct {
    double z, x;
} LensMeridianPoint;
typedef struct {
    int count;
    bool reached_film;
    LensMeridianPoint vertices[2 * SPECTRAL_LENS_ELEMENTS + 2];
} LensMeridianRay;
typedef struct {
    double nm, centroid_x, centroid_y;
    SpectralLensSpot spot;
    struct { double x, y; } hits[LENS_BENCH_GRID * LENS_BENCH_GRID];
    LensMeridianRay rays[LENS_BENCH_RAYS];
} SpectralLensBand;
typedef struct {
    double film_z_mm;
    SpectralLensBand bands[LENS_BENCH_BANDS];
} SpectralLensDiagram;

bool RuntimeSpectralLensDiagram(const RuntimeSpectralCameraLens *lens, bool edge, SpectralLensDiagram *out);

#define LENS_COVERAGE_STEPS 24
typedef struct {
    double width_mm, height_mm, diameter_mm, scan_radius_mm;
    double profile[LENS_COVERAGE_STEPS + 1];
    double edge_light, corner_light, corner_distortion_pct;
    SpectralLensSpot corner;
    bool lower_bound, chief_valid;
} SpectralLensCoverage;

/* Physical format required. Relative illumination for a uniform 546 nm field. */
bool RuntimeSpectralLensCoverage(const RuntimeSpectralCameraLens *lens, SpectralLensCoverage *out);
#endif
