/* Evaluate incoming spectral radiance at the entrance plane. The forward
 * tracer still owns the blades, taking optics and all screen deposits. */
#include "render/runtime_dielectric_transport_3d.h"
static double subject_random(uint64_t id, unsigned dimension) {
    return RuntimeSpectral_Uniform64(id ^ ((dimension + 1) * UINT64_C(0x8bad57a5beead41d)));
}
#include "render/runtime_specular_bsdf_3d.h"
// Auxiliary panels use radiance ratios to the sampled key spectrum.
static double panel_gain(const RuntimeSubjectPanel *p, double nm) {
    double t = fmin(2, fmax(0, (nm - 450) / 100));
    return t < 1 ? p->gain[0] + t * (p->gain[1] - p->gain[0])
                 : p->gain[1] + (t - 1) * (p->gain[2] - p->gain[1]);
}
static double panel_distance(const RuntimeSubjectPanel *s, Ray3D ray, double limit) {
    double c = vec3_dot(s->normal, ray.direction);
    if (fabs(c) < 1e-12)
        return -1;
    double t = vec3_dot(vec3_sub(s->origin, ray.origin), s->normal) / c;
    if (!(t > 1e-9 && t < limit))
        return -1;
    Vec3 q = vec3_sub(vec3_add(ray.origin, vec3_scale(ray.direction, t)), s->origin);
    if (fabs(vec3_dot(q, s->axis_u)) > .5 * s->width || fabs(vec3_dot(q, s->axis_v)) > .5 * s->height)
        return -1;
    return t;
}
/* One sample per panel and one BSDF sample. For disjoint visible emitters
 * only the nearest panel competes, in solid-angle measure. */
static double subject_power(double p, double q) {
    if (!(p > 0))
        return 0;
    double r = q / p;
    return 1 / (1 + r * r);
}
static double subject_direct(const RuntimeScene3D *scene, const RuntimeSubjectPanel *s, Vec3 x, Vec3 n,
                             double rho, uint64_t id, const RuntimeSubjectPanel *lights, int count,
                             const RuntimePrincipledBSDF3D *bsdf, const HitInfo3D *hit, Vec3 view) {
    Vec3 light =
        vec3_add(s->origin, vec3_add(vec3_scale(s->axis_u, s->width * (subject_random(id, 4) - .5)),
                                     vec3_scale(s->axis_v, s->height * (subject_random(id, 5) - .5))));
    Vec3 delta = vec3_sub(light, x);
    double d = vec3_length(delta);
    if (!(d > 1e-8))
        return 0;
    Vec3 w = vec3_scale(delta, 1 / d);
    double a = vec3_dot(n, w), b = -vec3_dot(s->normal, w);
    if (a <= 0 || b <= 0 || (!bsdf && rho <= 0))
        return 0;
    Ray3D shadow = RuntimeRay3D_Make(x, w);
    HitInfo3D blocker;
    if (RuntimeRay3D_TraceSceneFirstHit(scene, &shadow, 1e-8, d - 1e-8, &blocker))
        return 0;
    for (int j = 0; j < count; j++)
        if (&lights[j] != s && panel_distance(lights + j, shadow, d - 1e-8) > 0)
            return 0;
    if (bsdf) {
        double p = d * d / (s->width * s->height * b);
        double q = RuntimeSpecularBSDF3D_Pdf(bsdf, hit, view, w);
        return RuntimeSpecularBSDF3D_EvaluateCos(bsdf, hit, view, w).x * subject_power(p, q) / p;
    }
    return rho * s->width * s->height * a * b / (M_PI * d * d);
}
static bool subject_launch(const RuntimeScene3D *scene, const RuntimeSpectralPencil *p, LaunchGuide g,
                           uint64_t id, int sample, double nm, Ray3D *forward, double *weight,
                           RuntimeSpectralMapStats *st) {
    const RuntimeSpectralSurfacePathConfig *s = &p->surface_path;
    double h = s->subject_half_slope;
    Vec3 x = vec3_add(g.center, vec3_add(vec3_scale(g.u, 2 * subject_random(id, 0) - 1),
                                         vec3_scale(g.v, 2 * subject_random(id, 1) - 1)));
    double u = subject_random(id, 2), v = subject_random(id, 3);
    /* Jitter a square grid in slope space. Non-square counts use plain MC. */
    int side = (int)sqrt(p->map.samples);
    if (side * side == p->map.samples) {
        u = (sample % side + u) / side;
        v = (sample / side + v) / side;
    }
    Vec3 w = vec3_normalize(vec3_add(g.normal, vec3_add(vec3_scale(vec3_normalize(g.u), h * (2 * u - 1)),
                                                        vec3_scale(vec3_normalize(g.v), h * (2 * v - 1)))));
    Ray3D ray = RuntimeRay3D_Make(x, w);
    *forward = RuntimeRay3D_Make(x, vec3_scale(w, -1));
    *weight = 0;
    /* dOmega=cos^3 du dv, projected area contributes the fourth cosine.
     * Source sampler returns total hemispherical emitter flux. */
    double c = vec3_dot(w, g.normal);
    double beta = g.area * 4 * h * h * c * c * c * c / (M_PI * s->width * s->height);
    const RuntimeSpectralGlass *inside = NULL;
    bool reflected = false, transmitted = false, rough = false;
    RuntimeSubjectPanel lights[3] = {
        {s->origin, s->axis_u, s->axis_v, s->normal, s->width, s->height, {1, 1, 1}}};
    int count = s->panel_count + 1;
    for (int i = 1; i < count; i++)
        lights[i] = s->panels[i - 1];
    const RuntimeMaterialPayload3D material = {.hasGlassTransportOverride = true, .bsdf.roughness = 0};
    bool bounced = false, matte_ray = false;
    double previous_pdf = 0;
    for (int depth = 0; depth < 24; depth++) {
        HitInfo3D hit;
        bool found =
            RuntimeRay3D_TraceSceneFirstHit(scene, &ray, 1e-9, RUNTIME_RAY_3D_UNBOUNDED_SCENE_DISTANCE, &hit);
        double mis = 1, light = -1, limit = found ? hit.t : INFINITY;
        for (int i = 0; i < count && !inside; i++) {
            double t = panel_distance(lights + i, ray, limit);
            if (t > 0) {
                limit = t;
                double cosine = -vec3_dot(lights[i].normal, ray.direction);
                if (previous_pdf > 0 && cosine > 0)
                    mis = subject_power(previous_pdf, t * t / (lights[i].width * lights[i].height * cosine));
                light = vec3_dot(lights[i].normal, ray.direction) < 0 ? panel_gain(lights + i, nm) : 0;
            }
        }
        if (light >= 0 && !inside) {
            if (!matte_ray)
                *weight += beta * light * mis;
            break;
        }
        matte_ray = false;
        previous_pdf = 0;
        if (!found || vec3_dot(vec3_sub(hit.position, g.center), g.normal) <= 0) {
            if (inside)
                return false;
            break;
        }
        Vec3 n = HitInfo3D_BoundaryNormal(&hit);
        if (vec3_dot(n, ray.direction) > 0)
            n = vec3_scale(n, -1);
        const char *name = hit.source.objectId;
        const RuntimeSpectralGlass *glass = NULL;
        for (int i = 0; i < p->glass_count; i++)
            if (!strcmp(name, p->glasses[i].id)) {
                glass = p->glasses + i;
                break;
            }
        if (inside && inside != glass)
            return false;
        if (glass) {
            double ior = spectral_element_index(glass, nm), from = inside ? ior : 1, to = inside ? 1 : ior;
            RuntimeDielectricTransport3D e;
            if (!RuntimeDielectricTransport3D_ResolveSmoothHit(&material, &hit, ray.direction, from, to,
                                                               &e) ||
                e.entering == (inside != NULL))
                return false;
            if (inside)
                beta *= exp(-spectral_glass_extinction(inside, nm) * hit.t);
            if (e.totalInternalReflection ||
                subject_random(id, 6 + depth) < e.fresnel * (1 - glass->reflection_reduction)) {
                ++st->subject_fresnel;
                ray = RuntimeRay3D_Make(hit.position, e.reflectionDir);
            } else {
                beta *= (from / to) * (from / to);
                if (inside)
                    transmitted = true;
                inside = inside ? NULL : glass;
                ray = RuntimeRay3D_Make(hit.position, e.refractionDir);
            }
        } else {
            const RuntimeSpectralPathMaterial *row = NULL;
            for (int i = 0; i < s->material_count; i++)
                if (!strcmp(s->materials[i].object_id, name)) {
                    row = s->materials + i;
                    break;
                }
            if (!row || row->ground_glass)
                break;
            double rho = RuntimeSpectralCurve_Value(&row->reflectance, nm);
            if (!row->mirror && !row->ggx) {
                for (int i = 0; i < count; i++)
                    *weight += beta * panel_gain(lights + i, nm) *
                               subject_direct(scene, lights + i, hit.position, n, rho,
                                              id ^ (i * UINT64_C(0x32c9498d20ff135d)) ^
                                                  (bounced ? UINT64_C(0xd7bc33ed6132bf21) : 0),
                                              lights, count, NULL, NULL, n);
                // Cosine continuation has throughput rho. Exclude the immediate
                // light hit because the matte connection already owns it.
                if (bounced || !s->subject_bounce || rho <= 0 || depth == 23)
                    break;
                Vec3 t = vec3_normalize(vec3_cross(n, fabs(n.z) < .99 ? vec3(0, 0, 1) : vec3(1, 0, 0)));
                double r = sqrt(subject_random(id, 101)), phi = 2 * M_PI * subject_random(id, 102);
                Vec3 dir = vec3_add(
                    vec3_scale(n, sqrt(fmax(0, 1 - r * r))),
                    vec3_add(vec3_scale(t, r * cos(phi)), vec3_scale(vec3_cross(n, t), r * sin(phi))));
                beta *= rho;
                bounced = matte_ray = true;
                ray = RuntimeRay3D_Make(hit.position, dir);
                continue;
            }
            if (!row->two_sided && vec3_dot(HitInfo3D_BoundaryNormal(&hit), ray.direction) >= 0)
                return true;
            if (row->ggx) {
                RuntimePrincipledBSDF3D bsdf = RuntimePrincipledBSDF3D_Default();
                bsdf.valid = true;
                bsdf.roughness = row->roughness;
                bsdf.anisotropy = row->brush_strength;
                bsdf.machiningDirection = row->brush_axis;
                bsdf.specularF0R = bsdf.specularF0G = bsdf.specularF0B = rho;
                if (s->subject_mis && depth < 23) {
                    Vec3 view = vec3_scale(ray.direction, -1);
                    double direct = 0;
                    for (int i = 0; i < count; i++) {
                        uint64_t key = id ^ ((1 + 3 * depth + i) * UINT64_C(0x49f1b2a33c856bdf));
                        direct += panel_gain(lights + i, nm) * subject_direct(scene, lights + i, hit.position,
                                                                              n, rho, key, lights, count,
                                                                              &bsdf, &hit, view);
                    }
                    if (direct > 0)
                        rough = true;
                    *weight += beta * direct;
                }
                RuntimeSpecularBSDF3DSample lobe = RuntimeSpecularBSDF3D_Sample(
                    &bsdf, &hit, vec3_scale(ray.direction, -1), 1, subject_random(id, 40 + 2 * depth),
                    subject_random(id, 41 + 2 * depth));
                if (!lobe.valid || vec3_dot(lobe.direction, n) <= 0)
                    break;
                if (s->subject_mis)
                    previous_pdf = lobe.pdf;
                beta *= lobe.throughputR;
                rough = true;
                ray = RuntimeRay3D_Make(hit.position, lobe.direction);
            } else {
                beta *= rho;
                reflected = true;
                Vec3 r = vec3_sub(ray.direction, vec3_scale(n, 2 * vec3_dot(n, ray.direction)));
                ray = RuntimeRay3D_Make(hit.position, r);
            }
        }
        if (depth == 23)
            ++st->subject_limited;
    }
    if (*weight > 0) {
        if (rough)
            ++st->subject_rough;
        if (reflected)
            ++st->subject_mirror;
        if (transmitted)
            ++st->subject_transmitted;
    }
    return isfinite(*weight) && *weight >= 0;
}
