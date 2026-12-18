/* Reciprocal camera connection. Coordinates in mm, +z towards the film.
 * Sample a point on the physical front stop. Solve for the incident slope
 * which refracts onto this film sample, then reverse that exterior segment.
 * No taking optics are inserted into the scene or scene acceleration tree. */
#include "render/runtime_spectral_camera_lens.h"
typedef struct {
    double z, r, sphere, a, b, c;
} SolarFace;
typedef struct {
    const SolarFace *faces;
    int count;
    double eta[3];
} SolarTrain;
static SolarTrain solar_train(int model, double nm) {
    static const SolarFace pair[] = {
        {0, 20, 256, 0, 0, 0}, {6, 20, -256, 0, 0, 0}, {9, 20, 300, 0, 0, 0}, {15, 20, -300, 0, 0, 0}};
    static const SolarFace triplet[] = {{0, 24, 0, 3.00601964123, -3.52206408019, -2.67741169934},
                                        {9, 24, 0, -5.22252739279, -2.71736521702, -.317526890771},
                                        {17, 32, 0, -7.94489651061, .850222836636, 4.16017932492},
                                        {20, 32, 0, 7.49180156242, -1.23993120965, .531404794422},
                                        {29, 43, 0, -.806550316106, .522746395258, -.106864385618},
                                        {42, 43, 0, -7.07472914357, .260959836791, .258494026164}};
    double d = nm <= 546 ? .006 * fmin(1, (546 - nm) / 96) : -.00372 * fmin(1, (nm - 546) / 104);
    if (model == SPECTRAL_ORIGINAL)
        return (SolarTrain){pair, 4, {1.514 + d, 1.53 + d, 0}};
    return (SolarTrain){triplet, 6, {1.72 + d, 1.49 + 1.5 * d, 1.72 + d}};
}
/* 546 nm paraxial transfer. Only sets focus and the initial guess. */
static double solar_focus(int model, double distance, double *scale) {
    SolarTrain t = solar_train(model, 546);
    double z = -1, x = 1, u = 1 / (1000 * distance), y = 0, v = 1;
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
static bool solar_project(const SolarTrain *t, double film, Vec3 pupil, double u, double v, Vec3 *image,
                          double *energy) {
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
            if (s->sphere) {
                double h = copysign(sqrt(s->sphere * s->sphere - r2), s->sphere);
                sag = r2 / (s->sphere + h);
                grad = 1 / h;
            } else {
                double q = r2 / 900;
                sag = q * (s->a + q * (s->b + q * s->c));
                grad = (s->a + q * (2 * s->b + 3 * q * s->c)) / 450;
            }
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
    *image = vec3_add(pos, vec3_scale(dir, (film - pos.z) / dir.z));
    return true;
}
static Vec3 solar_direction(const RuntimeCameraProjector3D *c, double u, double v) {
    return vec3_normalize(vec3_sub(c->forward, vec3_add(vec3_scale(c->right, u), vec3_scale(c->up, v))));
}
static double solar_camera_ray(const RuntimeCameraProjector3D *c, const RuntimeSpectralSurfacePathConfig *p,
                               double nm, double a, double b, Ray3D *ray) {
    SolarTrain train = solar_train(p->lens_model, nm);
    double side = p->lens_aperture_diameter_m * 1000, scale;
    double film = solar_focus(p->lens_model, p->lens_focus_distance_m, &scale);
    Vec3 pupil = vec3((a - .5) * side, (b - .5) * side, -1);
    // Projector FOV defines the gate on a nominal 135 mm camera.
    double f = -135 / vec3_dot(ray->direction, c->forward);
    double tx = f * vec3_dot(ray->direction, c->right), ty = f * vec3_dot(ray->direction, c->up);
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
