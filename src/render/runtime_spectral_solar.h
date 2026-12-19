/* Reciprocal camera connection. Coordinates in mm, +z towards the film.
 * Sample a point on the physical front stop. Solve for the incident slope
 * which refracts onto this film sample, then reverse that exterior segment.
 * No taking optics are inserted into the scene or scene acceleration tree. */
#include "render/runtime_spectral_lens_bench.h"
#include "runtime_spectral_presets.h"

typedef struct {
    const SolarFace *faces;
    int count;
    double eta[SPECTRAL_LENS_ELEMENTS];
} SolarTrain;

const SpectralPrescription *RuntimeSpectralLensPreset(SpectralLensModel model) {
    switch (model) {
    case SPECTRAL_ORIGINAL: return &original_preset;
    case SPECTRAL_SOLAR_III: return &solar_iii_preset;
    default: return NULL;
    }
}
static const SpectralPrescription *solar_definition(const RuntimeSpectralSurfacePathConfig *p) {
    return p->lens_model == SPECTRAL_PRESCRIPTION ? &p->lens_definition :
           RuntimeSpectralLensPreset(p->lens_model);
}
static SolarTrain solar_train(const SpectralPrescription *lens, double nm) {
    double d = nm <= 546 ? .006 * fmin(1, (546 - nm) / 96) : -.00372 * fmin(1, (nm - 546) / 104);
    SolarTrain t = {lens->faces, 2 * lens->count, {0}};
    for (int i = 0; i < lens->count; ++i)
        t.eta[i] = lens->ior_546[i] + lens->dispersion_scale[i] * d;
    return t;
}
/* Paraxial transfer sets the shared physical film plane and initial guess. */
static double solar_focus_at(const SpectralPrescription *lens, double distance, double nm, double *scale) {
    SolarTrain t = solar_train(lens, nm);
    double z = lens->stop_z_mm, x = 1, u = 1 / (1000 * distance), y = 0, v = 1;
    for (int i = 0; i < t.count; i++) {
        const SolarFace *s = t.faces + i;
        double n = t.eta[i / 2], a = i % 2 ? n : 1, b = i % 2 ? 1 : n;
        double k = (b - a) * (s->sphere ? 1 / s->sphere : 2 * s->a / 900);
        x += (s->z - z) * u;
        y += (s->z - z) * v;
        z = s->z;
        u = (a * u - k * x) / b;
        v = (a * v - k * y) / b;
    }
    *scale = y - v * x / u;
    return z - x / u;
}
static double solar_focus(const SpectralPrescription *lens, double distance, double *scale) {
    return solar_focus_at(lens, distance, SpectralFocusNm(lens), scale);
}
static bool solar_trace(const SolarTrain *t, double film, Vec3 pupil, double u, double v, Vec3 *image,
                          double *energy, LensMeridianRay *path, Vec3 *exit_dir) {
    if (path) {
        path->count = 1;
        path->reached_film = false;
        path->vertices[0] = (LensMeridianPoint){pupil.z, pupil.x};
    }
    Vec3 pos = pupil, dir = vec3_normalize(vec3(u, v, 1));
    const RuntimeMaterialPayload3D material = {.hasGlassTransportOverride = true, .bsdf.roughness = 0};
    *energy = 1;
    for (int i = 0; i < t->count; i++) {
        const SolarFace *s = t->faces + i;
        double step = (s->z - pos.z) / dir.z, grad = 0;
        Vec3 p;
        for (int j = 0;; j++) {
            if (j == 10)
                return false;
            p = vec3_add(pos, vec3_scale(dir, step));
            double r2 = p.x * p.x + p.y * p.y, sag;
            sag = SpectralFaceSag(s, r2, &grad);
            double err = p.z - s->z - sag;
            if (fabs(err) < 1e-8)
                break;
            double slope = dir.z - grad * (p.x * dir.x + p.y * dir.y);
            if (!(slope > 1e-6))
                return false;
            step -= err / slope;
        }
        if (!(step > 0 && p.x * p.x + p.y * p.y <= s->r * s->r))
            return false;
        if (path)
            path->vertices[path->count++] = (LensMeridianPoint){p.z, p.x};
        Vec3 normal = vec3(grad * p.x, grad * p.y, -1);
        double n = t->eta[i / 2];
        RuntimeDielectricTransport3D event;
        if (!RuntimeDielectricTransport3D_ResolveInterface(&material, normal, dir, i % 2 ? n : 1,
                                                           i % 2 ? 1 : n, &event) ||
            !event.hasRefraction || !(event.refractionDir.z > 1e-6))
            return false;
        // Same illustrative 90 percent reflection suppression as the saved assemblies.
        *energy *= 1 - .1 * event.fresnel;
        pos = p;
        dir = event.refractionDir;
    }
    if (exit_dir) *exit_dir = dir;
    *image = vec3_add(pos, vec3_scale(dir, (film - pos.z) / dir.z));
    if (path) {
        path->vertices[path->count++] = (LensMeridianPoint){film, image->x};
        path->reached_film = true;
    }
    return true;
}
static bool solar_project(const SolarTrain *t, double film, Vec3 pupil, double u, double v, Vec3 *image,
                          double *energy) {
    return solar_trace(t, film, pupil, u, v, image, energy, NULL, NULL);
}
static Vec3 solar_direction(const RuntimeCameraProjector3D *c, double u, double v) {
    return vec3_normalize(vec3_sub(c->forward, vec3_add(vec3_scale(c->right, u), vec3_scale(c->up, v))));
}
static double solar_camera_ray(const RuntimeCameraProjector3D *c, const RuntimeSpectralSurfacePathConfig *p,
                               double nm, double a, double b, Ray3D *ray) {
    const SpectralPrescription *lens = solar_definition(p);
    SolarTrain train = solar_train(lens, nm);
    double side = p->lens_aperture_diameter_m * 1000, scale;
    double film = solar_focus(lens, p->lens_focus_distance_m, &scale);
    Vec3 pupil = vec3((a - .5) * side, (b - .5) * side, lens->stop_z_mm);
    // Projector FOV defines the gate on a nominal 135 mm camera.
    double f = -135 / vec3_dot(ray->direction, c->forward);
    double tx = f * vec3_dot(ray->direction, c->right), ty = f * vec3_dot(ray->direction, c->up);
    // Fit the entire physical sensor with square pixels. Samples outside are masked.
    double pitch = 0;
    if (lens->sensor_width_mm) {
        pitch = fmax(lens->sensor_width_mm / c->viewportWidth, lens->sensor_height_mm / c->viewportHeight);
        tx *= pitch * c->viewportWidth / (270 * c->tanHalfFovX);
        ty *= pitch * c->viewportHeight / (270 * c->tanHalfFovY);
        if (fabs(tx) > lens->sensor_width_mm / 2 || fabs(ty) > lens->sensor_height_mm / 2)
            return 0;
    }
    double u = tx / scale + pupil.x / (1000 * p->lens_focus_distance_m);
    double v = ty / scale + pupil.y / (1000 * p->lens_focus_distance_m);
    for (int j = 0; j < 7; j++) {
        const double h = 1e-6;
        Vec3 r, x, y;
        double e, unused;
        if (!solar_project(&train, film, pupil, u, v, &r, &e) ||
            !solar_project(&train, film, pupil, u + h, v, &x, &unused) ||
            !solar_project(&train, film, pupil, u, v + h, &y, &unused))
            return 0;
        x = vec3_scale(vec3_sub(x, r), 1 / h);
        y = vec3_scale(vec3_sub(y, r), 1 / h);
        double det = x.x * y.y - x.y * y.x;
        if (!(det > 1e-6))
            return 0;
        double dx = tx - r.x, dy = ty - r.y;
        if (dx * dx + dy * dy < 1e-12) {
            Vec3 origin = vec3_add(
                c->origin, vec3_add(vec3_scale(c->right, pupil.x * .001), vec3_scale(c->up, pupil.y * .001)));
            *ray = RuntimeRay3D_Make(origin, solar_direction(c, u, v));
            ray->hasDifferentials = ray->hasDifferentialOrigins = true;
            ray->originDx = ray->originDy = origin;
            double sx = -270 * c->tanHalfFovX / (c->viewportWidth * det),
                   sy = 270 * c->tanHalfFovY / (c->viewportHeight * det);
            if (pitch) {
                sx = -pitch / det;
                sy = pitch / det;
            }
            ray->directionDx = solar_direction(c, u + sx * y.y, v - sx * x.y);
            ray->directionDy = solar_direction(c, u - sy * y.x, v + sy * x.x);
            // Incident projected solid angle per film area, relative to 28 mm at infinity.
            double d = 1 + u * u + v * v;
            return e * (side * side / (28 * 28)) * 135 * 135 / (d * d * det);
        }
        u += (dx * y.y - dy * y.x) / det;
        v += (dy * x.x - dx * x.y) / det;
    }
    return 0;
}
