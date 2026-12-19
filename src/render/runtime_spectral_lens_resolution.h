#include "render/runtime_spectral_lens_resolution.h"

/* Locate each field using the actual chief ray rather than assuming that
 * an off-axis sensor point follows the paraxial mapping. */
typedef struct {
    RuntimeSpectralSurfacePathConfig cfg;
    SolarTrain train;
    double film, distance, side;
} ResolutionField;

static bool resolution_field(const RuntimeSpectralCameraLens *lens, ResolutionField *f) {
    if (!lens || lens->model != SPECTRAL_PRESCRIPTION || !RuntimeSpectralCameraLens_Valid(*lens) ||
        !lens->definition.sensor_width_mm)
        return false;
    const SpectralPrescription *p = &lens->definition;
    double scale;
    f->film = solar_focus(p, lens->focus_distance_m, &scale);
    if (!isfinite(f->film) || !isfinite(scale) || scale < 1e-6 || f->film <= p->faces[2 * p->count - 1].z)
        return false;
    f->train = solar_train(p, 546);
    f->distance = 1000 * lens->focus_distance_m;
    f->side = 1000 * lens->aperture_diameter_m;
    f->cfg = (RuntimeSpectralSurfacePathConfig){.lens_model = lens->model,
                                                .lens_definition = *p,
                                                .lens_focus_distance_m = lens->focus_distance_m,
                                                .lens_aperture_diameter_m = lens->aperture_diameter_m};
    f->cfg.lens_definition.sensor_width_mm = f->cfg.lens_definition.sensor_height_mm = 0;
    return true;
}
static bool resolution_chief(const ResolutionField *f, double x, double y, double *u, double *v) {
    Ray3D ray = {.direction = {-x, -y, 135}};
    if (!(solar_camera_ray(&bench_projector, &f->cfg, 546, .5, .5, &ray) > 0 && ray.direction.z > 0))
        return false;
    *u = -ray.direction.x / ray.direction.z;
    *v = -ray.direction.y / ray.direction.z;
    return true;
}
bool RuntimeSpectralSharpnessMap(const RuntimeSpectralCameraLens *lens, SpectralSharpnessMap *out) {
    ResolutionField f;
    if (!out || !resolution_field(lens, &f))
        return false;
    const SpectralPrescription *p = &lens->definition;
    *out = (SpectralSharpnessMap){0};
    for (int j = 0; j <= LENS_FIELD_HALF; j++)
        for (int i = 0; i <= LENS_FIELD_HALF; i++) {
            double u, v;
            if (resolution_chief(&f, p->sensor_width_mm * i / (2 * LENS_FIELD_HALF),
                                 p->sensor_height_mm * j / (2 * LENS_FIELD_HALF), &u, &v))
                out->spots[j][i] = lens_spot(&f.train, f.film, p->stop_z_mm, f.distance, f.side, u, v, NULL);
        }
    return out->spots[0][0].accepted > 0;
}

/* Accumulate complex amplitude before taking the modulus. Subtracting the
 * target position only rotates phase. One recurrence step per frequency. */
typedef struct {
    double re[LENS_MTF_BINS + 1], im[LENS_MTF_BINS + 1];
} LensFourier;
static void lens_fourier_add(LensFourier *a, double phase, double weight) {
    double c = cos(phase), s = sin(phase), x = weight, y = 0;
    for (int i = 0; i <= LENS_MTF_BINS; i++) {
        a->re[i] += x;
        a->im[i] += y;
        double next = x * c - y * s;
        y = x * s + y * c;
        x = next;
    }
}
static double pupil_jitter(unsigned *state) {
    *state = *state * 1664525u + 1013904223u;
    return ((*state >> 8) + .5) / 16777216.;
}
static bool lens_transfer_channel(const RuntimeSpectralCameraLens *lens, int col, int row, double limit,
                                  SpectralLensMTF *out, int half, LensChannel channel) {
    ResolutionField f;
    if (!out || col < 0 || row < 0 || col > LENS_FIELD_HALF || row > LENS_FIELD_HALF ||
        !(limit > 0 && limit <= 100) || !resolution_field(lens, &f))
        return false;
    const SpectralPrescription *p = &lens->definition;
    double x = p->sensor_width_mm * col / (2 * LENS_FIELD_HALF),
           y = p->sensor_height_mm * row / (2 * LENS_FIELD_HALF);
    double u, v;
    if (!resolution_chief(&f, x, y, &u, &v))
        return false;
    double r = hypot(x, y), rx = r ? x / r : 1, ry = r ? y / r : 0;
    double step = 2 * acos(-1.) * limit / LENS_MTF_BINS;
    LensFourier radial = {0}, transverse = {0};
    unsigned state = 1234567, accepted = 0;
    SolarTrain trains[] = {solar_train(p, 450), f.train, solar_train(p, 650)};
    int first = channel == LENS_RED ? 2 : channel == LENS_GREEN ? 1 : 0;
    int end = channel == LENS_BLUE ? 1 : channel == LENS_GREEN ? 2 : 3;
    /* Deterministic stratification suppresses periodic pupil-grid aliases.
     * Mirror each sample through the four quadrants of the square stop. */
    for (int j = 0; j < half; j++)
        for (int i = 0; i < half; i++) {
            double a = (i + pupil_jitter(&state)) * f.side / (2 * half),
                   b = (j + pupil_jitter(&state)) * f.side / (2 * half);
            for (int k = 0; k < 4; k++) {
                Vec3 pupil = vec3(k & 1 ? -a : a, k & 2 ? -b : b, p->stop_z_mm), hit;
                /* Equal incident energy. Preserve lateral color phase by using
                 * one film origin and normalizing only after all bands. */
                for (int band = first; band < end; band++) {
                    double weight;
                    if (!solar_project(&trains[band], f.film, pupil, u + pupil.x / f.distance,
                                       v + pupil.y / f.distance, &hit, &weight))
                        continue;
                    double dx = hit.x - x, dy = hit.y - y;
                    lens_fourier_add(&radial, step * (dx * rx + dy * ry), weight);
                    lens_fourier_add(&transverse, step * (dy * rx - dx * ry), weight);
                    ++accepted;
                }
            }
        }
    if (!(radial.re[0] > 0))
        return false;
    out->accepted = accepted;
    for (int i = 0; i <= LENS_MTF_BINS; i++) {
        out->radial[i] = fmin(1, hypot(radial.re[i], radial.im[i]) / radial.re[0]);
        out->transverse[i] = fmin(1, hypot(transverse.re[i], transverse.im[i]) / transverse.re[0]);
    }
    return true;
}
bool RuntimeSpectralColorMTF(const RuntimeSpectralCameraLens *lens, int col, int row, double limit,
                             LensChannel channel, SpectralLensMTF *out) {
    return channel >= LENS_GREEN && channel < LENS_CHANNELS &&
           lens_transfer_channel(lens, col, row, limit, out, 64, channel);
}
bool RuntimeSpectralLensMTF(const RuntimeSpectralCameraLens *lens, int col, int row, double limit_lp_mm,
                            SpectralLensMTF *out) {
    return RuntimeSpectralColorMTF(lens, col, row, limit_lp_mm, LENS_GREEN, out);
}

#include "runtime_spectral_lens_color.h"
