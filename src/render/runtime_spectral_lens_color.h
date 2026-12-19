/* Weighted position and exit-slope moments. Free propagation by dz changes
 * the unnormalized spot variance to V + 2 dz C + dz^2 S. Its minimum is
 * at -C/S. Centering both moments removes the chief ray's lateral motion. */
typedef struct {
    double x, y, sx, sy, power, variance, covariance, spread;
    unsigned count;
} LensMoments;

static void lens_moment_add(LensMoments *m, Vec3 hit, Vec3 dir, double weight) {
    double dx = hit.x - m->x, dy = hit.y - m->y;
    double sx = dir.x / dir.z, sy = dir.y / dir.z;
    double dsx = sx - m->sx, dsy = sy - m->sy;
    m->count++;
    m->power += weight;
    m->x += weight * dx / m->power;
    m->y += weight * dy / m->power;
    m->sx += weight * dsx / m->power;
    m->sy += weight * dsy / m->power;
    m->variance += weight * (dx * (hit.x - m->x) + dy * (hit.y - m->y));
    m->covariance += weight * (dx * (sx - m->sx) + dy * (sy - m->sy));
    m->spread += weight * (dsx * (sx - m->sx) + dsy * (sy - m->sy));
}
static SpectralLensSpot lens_moment_spot(const LensMoments *m) {
    return (SpectralLensSpot){m->power > 0 ? sqrt(fmax(0, m->variance / m->power)) : 0, m->count};
}
static void lens_color_point(const ResolutionField *f, const SolarTrain trains[3], double u, double v, int i,
                             int j, SpectralColorMaps *out) {
    const int half = LENS_BENCH_GRID / 2;
    LensMoments m[3] = {{0}}, combined = {0};
    for (int a = -half; a <= half; a++)
        for (int b = -half; b <= half; b++) {
            Vec3 pupil =
                vec3(f->side * a / (2 * half), f->side * b / (2 * half), f->cfg.lens_definition.stop_z_mm);
            for (int k = 0; k < 3; k++) {
                Vec3 hit, dir;
                double weight;
                if (!solar_trace(&trains[k], f->film, pupil, u + pupil.x / f->distance,
                                 v + pupil.y / f->distance, &hit, &weight, NULL, &dir))
                    continue;
                lens_moment_add(&m[k], hit, dir, weight);
                lens_moment_add(&combined, hit, dir, weight);
            }
        }
    out->maps[LENS_BLUE].spots[j][i] = lens_moment_spot(m);
    out->maps[LENS_GREEN].spots[j][i] = lens_moment_spot(m + 1);
    out->maps[LENS_RED].spots[j][i] = lens_moment_spot(m + 2);
    out->maps[LENS_POLY].spots[j][i] = lens_moment_spot(&combined);
    double lateral = 0, lo = INFINITY, hi = -INFINITY;
    for (int k = 0; k < 3; k++) {
        if (!m[k].count)
            return;
        for (int h = 0; h < k; h++)
            lateral = fmax(lateral, hypot(m[k].x - m[h].x, m[k].y - m[h].y));
    }
    out->maps[LENS_LATERAL].spots[j][i] = (SpectralLensSpot){lateral, combined.count};
    for (int k = 0; k < 3; k++) {
        if (!(m[k].spread > 1e-14))
            return;
        double dz = -m[k].covariance / m[k].spread;
        if (!isfinite(dz) || f->film + dz <= trains[k].faces[trains[k].count - 1].z)
            return;
        lo = fmin(lo, dz);
        hi = fmax(hi, dz);
    }
    out->maps[LENS_AXIAL].spots[j][i] = (SpectralLensSpot){hi - lo, combined.count};
}
bool RuntimeSpectralColorMaps(const RuntimeSpectralCameraLens *lens, SpectralColorMaps *out) {
    ResolutionField f;
    if (!out || !resolution_field(lens, &f))
        return false;
    *out = (SpectralColorMaps){0};
    const SpectralPrescription *p = &lens->definition;
    SolarTrain trains[] = {solar_train(p, 450), f.train, solar_train(p, 650)};
    for (int j = 0; j <= LENS_FIELD_HALF; j++)
        for (int i = 0; i <= LENS_FIELD_HALF; i++) {
            double u, v;
            if (resolution_chief(&f, p->sensor_width_mm * i / (2 * LENS_FIELD_HALF),
                                 p->sensor_height_mm * j / (2 * LENS_FIELD_HALF), &u, &v))
                lens_color_point(&f, trains, u, v, i, j, out);
        }
    return out->maps[LENS_POLY].spots[0][0].accepted > 0;
}
