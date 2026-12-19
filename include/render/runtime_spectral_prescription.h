#ifndef RENDER_RUNTIME_SPECTRAL_PRESCRIPTION_H
#define RENDER_RUNTIME_SPECTRAL_PRESCRIPTION_H
#include <math.h>
#include <stdbool.h>

#define SPECTRAL_LENS_ELEMENTS 8

typedef struct {
    double z, r, sphere, a, b, c;
} SolarFace;

/* Immutable by-value snapshot. No borrowed scene JSON in render jobs. */
typedef struct {
    double stop_z_mm;
    int count;
    double ior_546[SPECTRAL_LENS_ELEMENTS], dispersion_scale[SPECTRAL_LENS_ELEMENTS];
    SolarFace faces[2 * SPECTRAL_LENS_ELEMENTS];
    double sensor_width_mm, sensor_height_mm; /* Both zero inherit the projector gate. */
    double focus_nm; /* Zero inherits the original 546 nm focus. */
} SpectralPrescription;

static inline double SpectralFocusNm(const SpectralPrescription *p) {
    return p->focus_nm ? p->focus_nm : 546;
}

static inline bool SpectralPrescriptionEqual(const SpectralPrescription *x, const SpectralPrescription *y) {
    if (SpectralFocusNm(x) != SpectralFocusNm(y) ||
        x->sensor_width_mm != y->sensor_width_mm || x->sensor_height_mm != y->sensor_height_mm ||
        x->stop_z_mm != y->stop_z_mm || x->count != y->count || x->count > SPECTRAL_LENS_ELEMENTS)
        return false;
    for (int i = 0; i < x->count; i++)
        if (x->ior_546[i] != y->ior_546[i] || x->dispersion_scale[i] != y->dispersion_scale[i])
            return false;
    for (int i = 0; i < 2 * x->count; i++) {
        const SolarFace *a = x->faces + i, *b = y->faces + i;
        if (a->z != b->z || a->r != b->r || a->sphere != b->sphere || a->a != b->a || a->b != b->b ||
            a->c != b->c)
            return false;
    }
    return true;
}

/* Conservative axial bounds. Each polynomial term is monotone within a
 * radial interval, so this also rejects intersections between samples. */
static inline bool SpectralFaceBounds(const SolarFace *s, double *minimum, double *maximum) {
    double lo = 0, hi = 0;
    if (s->sphere) {
        if (!(fabs(s->sphere) > s->r && fabs(s->sphere) <= 1e6) || s->a || s->b || s->c)
            return false;
        double h = copysign(sqrt(s->sphere * s->sphere - s->r * s->r), s->sphere);
        double sag = s->r * s->r / (s->sphere + h);
        lo = fmin(0, sag);
        hi = fmax(0, sag);
    } else {
        double step = s->r * s->r / (900 * 128);
        for (int j = 0; j < 128; j++) {
            double q = j * step, t = (j + 1) * step;
            lo = fmin(lo, fmin(s->a * q, s->a * t) + fmin(s->b * q * q, s->b * t * t) +
                              fmin(s->c * q * q * q, s->c * t * t * t));
            hi = fmax(hi, fmax(s->a * q, s->a * t) + fmax(s->b * q * q, s->b * t * t) +
                              fmax(s->c * q * q * q, s->c * t * t * t));
        }
    }
    *minimum = lo;
    *maximum = hi;
    return true;
}

static inline bool SpectralPrescriptionValid(const SpectralPrescription *p) {
    if (p->focus_nm && !(p->focus_nm >= 450 && p->focus_nm <= 650))
        return false;
    if ((p->sensor_width_mm || p->sensor_height_mm) &&
        !(p->sensor_width_mm >= 1 && p->sensor_width_mm <= 200 && p->sensor_height_mm >= 1 &&
          p->sensor_height_mm <= 200))
        return false;
    if (p->count < 1 || p->count > SPECTRAL_LENS_ELEMENTS || !(p->stop_z_mm >= -500 && p->stop_z_mm < 0) ||
        p->faces[0].z != 0)
        return false;
    double previous = p->stop_z_mm;
    for (int i = 0; i < 2 * p->count; i++) {
        const SolarFace *s = p->faces + i;
        double n = p->ior_546[i / 2], d = p->dispersion_scale[i / 2];
        if (!(n >= 1.05 && n <= 3 && d >= 0 && d <= 5 && s->r > 0 && s->r <= 100 && s->z >= 0 &&
              s->z <= 1000 && fabs(s->a) <= 100 && fabs(s->b) <= 100 && fabs(s->c) <= 100))
            return false;
        double lo, hi;
        if (!SpectralFaceBounds(s, &lo, &hi))
            return false;
        if (s->z + lo <= previous + 1e-6)
            return false;
        previous = s->z + hi;
    }
    return true;
}
#endif
