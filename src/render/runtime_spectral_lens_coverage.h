/* Use the same inverse connection and Jacobian as the taking camera. An
 * unmasked nominal gate lets us evaluate points beyond the chosen sensor.
 * This projector maps direction (-x,-y,135) to the film point (x,y) in mm. */
static const RuntimeCameraProjector3D bench_projector = {.forward = {0, 0, 1},
                                             .right = {1, 0, 0},
                                             .up = {0, 1, 0},
                                             .tanHalfFovX = 1,
                                             .tanHalfFovY = 1,
                                             .viewportWidth = 270,
                                             .viewportHeight = 270};

static double coverage_light(const RuntimeSpectralSurfacePathConfig *config, double x, double y,
                             Vec3 *chief) {
    double power = 0;
    enum { N = 9 };
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) {
            Ray3D ray = {.direction = {-x, -y, 135}};
            double weight = solar_camera_ray(&bench_projector, config, 546, (i + .5) / N, (j + .5) / N, &ray);
            if (weight > 0 && isfinite(weight)) {
                power += weight;
                if (chief && i == N / 2 && j == N / 2)
                    *chief = ray.direction;
            }
        }
    return power;
}

/* The square pupil breaks continuous rotational symmetry. Sample the axis,
 * halfway azimuth and diagonal in the first octant, retaining the dimmest. */
static double coverage_ring(const RuntimeSpectralSurfacePathConfig *config, double r) {
    double power = coverage_light(config, r, 0, NULL);
    for (int j = 1; j <= 2; j++) {
        double angle = j * acos(-1.) / 8;
        power = fmin(power, coverage_light(config, r * cos(angle), r * sin(angle), NULL));
    }
    return power;
}

bool RuntimeSpectralLensCoverage(const RuntimeSpectralCameraLens *lens, SpectralLensCoverage *out) {
    if (!out || !lens || lens->model != SPECTRAL_PRESCRIPTION || !RuntimeSpectralCameraLens_Valid(*lens) ||
        !lens->definition.sensor_width_mm)
        return false;
    const SpectralPrescription *p = &lens->definition;
    double scale, film = solar_focus(p, lens->focus_distance_m, &scale);
    if (!isfinite(film) || !isfinite(scale) || scale < 1e-6 || film <= p->faces[2 * p->count - 1].z)
        return false;
    RuntimeSpectralSurfacePathConfig cfg = {.lens_model = lens->model,
                                            .lens_definition = *p,
                                            .lens_focus_distance_m = lens->focus_distance_m,
                                            .lens_aperture_diameter_m = lens->aperture_diameter_m};
    cfg.lens_definition.sensor_width_mm = cfg.lens_definition.sensor_height_mm = 0;
    double center = coverage_light(&cfg, 0, 0, NULL);
    if (!(center > 0))
        return false;
    double x = p->sensor_width_mm / 2, y = p->sensor_height_mm / 2;
    SpectralLensCoverage c = {.width_mm = 2 * x,
                              .height_mm = 2 * y,
                              .scan_radius_mm = hypot(100, 100),
                              .lower_bound = true,
                              .profile = {1}};
    double step = c.scan_radius_mm / LENS_COVERAGE_STEPS;
    c.diameter_mm = 2 * c.scan_radius_mm;
    for (int i = 1; i <= LENS_COVERAGE_STEPS; i++) {
        double hi = i * step;
        c.profile[i] = coverage_ring(&cfg, hi) / center;
        if (c.lower_bound && c.profile[i] < .5) {
            double lo = hi - step;
            for (int j = 0; j < 7; ++j) {
                double mid = (lo + hi) / 2;
                if (coverage_ring(&cfg, mid) < .5 * center)
                    hi = mid;
                else
                    lo = mid;
            }
            c.diameter_mm = 2 * lo;
            c.lower_bound = false;
        }
    }
    Vec3 chief = {0};
    c.edge_light = coverage_light(&cfg, fmax(x, y), 0, NULL) / center;
    c.corner_light = coverage_light(&cfg, x, y, &chief) / center;
    if (chief.z > 0) {
        double u = -chief.x / chief.z, v = -chief.y / chief.z;
        c.chief_valid = true;
        c.corner_distortion_pct = 100 * (hypot(x, y) / (scale * hypot(u, v)) - 1);
        SolarTrain train = solar_train(p, 546);
        c.corner = lens_spot(&train, film, p->stop_z_mm, 1000 * lens->focus_distance_m,
                             1000 * lens->aperture_diameter_m, u, v, NULL);
    }
    *out = c;
    return true;
}
