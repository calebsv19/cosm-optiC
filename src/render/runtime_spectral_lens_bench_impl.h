/* Included alongside the taking lens solver. No scene, job or sampler state. */
static SpectralLensSpot lens_spot(const SolarTrain *train, double film, double stop, double distance,
                                  double side, double slope, double vertical, SpectralLensBand *band) {
    SpectralLensSpot spot = {0};

    double power = 0, mean_x = 0, mean_y = 0, moment = 0;
    const int half = LENS_BENCH_GRID / 2;
    for (int i = -half; i <= half; ++i) {
        for (int j = -half; j <= half; ++j) {
            Vec3 pupil = vec3(side * i / (2 * half), side * j / (2 * half), stop);
            Vec3 point;
            double weight;
            /* The meridional fan is a subset of the same square grid. */
            int stride = (LENS_BENCH_GRID - 1) / (LENS_BENCH_RAYS - 1);
            LensMeridianRay *path =
                band && !j && (i + half) % stride == 0 ? &band->rays[(i + half) / stride] : NULL;
            if (!solar_trace(train, film, pupil, slope + pupil.x / distance, vertical + pupil.y / distance, &point,
                             &weight, path, NULL))
                continue;
            /* Weighted online variance avoids cancellation at large image heights. */
            double dx = point.x - mean_x, dy = point.y - mean_y;
            power += weight;
            mean_x += weight * dx / power;
            mean_y += weight * dy / power;
            moment += weight * (dx * (point.x - mean_x) + dy * (point.y - mean_y));
            if (band) {
                band->hits[spot.accepted].x = point.x;
                band->hits[spot.accepted].y = point.y;
            }
            ++spot.accepted;
        }
    }
    if (spot.accepted)
        spot.rms_mm = sqrt(fmax(0, moment / power));
    if (band) {
        band->centroid_x = mean_x;
        band->centroid_y = mean_y;
    }
    return spot;
}

static bool lens_bench(const RuntimeSpectralCameraLens *lens, SpectralLensBench *out,
                       SpectralLensDiagram *diagram, bool edge) {
    if (!lens || !out || !lens->model || !RuntimeSpectralCameraLens_Valid(*lens))
        return false;
    const SpectralPrescription *p =
        lens->model == SPECTRAL_PRESCRIPTION ? &lens->definition : RuntimeSpectralLensPreset(lens->model);
    if (!p)
        return false;
    double scale, efl;
    double film = solar_focus(p, lens->focus_distance_m, &scale);
    /* In air the angular scale at the infinity conjugate is the effective focal length. */
    solar_focus(p, INFINITY, &efl);
    if (!isfinite(film) || !isfinite(scale) || scale < 1e-6 || film <= p->faces[2 * p->count - 1].z ||
        !isfinite(efl) || efl <= 0)
        return false;
    SolarTrain train = solar_train(p, 546);
    double side = lens->aperture_diameter_m * 1000, distance = lens->focus_distance_m * 1000;
    const double field = tan(LENS_BENCH_ANGLE * acos(-1.) / 180);
    if (diagram) {
        static const double wavelengths[LENS_BENCH_BANDS] = {450, 546, 650};
        diagram->film_z_mm = film;
        for (int i = 0; i < LENS_BENCH_BANDS; ++i) {
            SpectralLensBand *band = &diagram->bands[i];
            band->nm = wavelengths[i];
            SolarTrain spectral = solar_train(p, band->nm);
            band->spot =
                lens_spot(&spectral, film, p->stop_z_mm, distance, side, edge ? field : 0, 0, band);
        }
        return true;
    }
    *out = (SpectralLensBench){efl, film, lens_spot(&train, film, p->stop_z_mm, distance, side, 0, 0, NULL),
                               lens_spot(&train, film, p->stop_z_mm, distance, side, field, 0, NULL)};
    return true;
}

bool RuntimeSpectralLensMeasure(const RuntimeSpectralCameraLens *lens, SpectralLensBench *out) {
    return lens_bench(lens, out, NULL, false);
}

bool RuntimeSpectralLensDiagram(const RuntimeSpectralCameraLens *lens, bool edge, SpectralLensDiagram *out) {
    SpectralLensBench unused;
    return out && lens_bench(lens, &unused, out, edge);
}

#include "runtime_spectral_lens_coverage.h"
#include "runtime_spectral_lens_resolution.h"
