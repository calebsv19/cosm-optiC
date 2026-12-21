#pragma once
#include "render/runtime_physical_glass_3d.h"
#include "runtime_spectral_native_material.h"

/* EmissiveLightSet is ordered by global triangle index. Invert its area
 * proposal on a BSDF hit so the two estimators share the same MIS density. */
static inline const RuntimeEmissiveLightCandidate3D *native_emitter(const RuntimeEmissiveLightSet3D *set,
                                                                    int triangle) {
    int lo = 0, hi = set->candidateCount;
    if (!set->valid || triangle < 0)
        return NULL;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        if (set->candidates[mid].triangleIndex < triangle)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo < set->candidateCount && set->candidates[lo].triangleIndex == triangle ? &set->candidates[lo]
                                                                                     : NULL;
}

static inline double native_emitter_pdf(const RuntimeEmissiveLightSet3D *set,
                                        const RuntimeEmissiveLightCandidate3D *face, Vec3 direction,
                                        double distance) {
    if (!face || !(set->totalWeight > 0 && face->area > 0))
        return 0;
    double cosine = fabs(vec3_dot(face->normal, direction));
    return cosine > 0 ? face->weight / set->totalWeight * distance * distance / (face->area * cosine) : 0;
}

static inline double native_emitter_sample(const RuntimeSpectralSurfacePath *context,
                                           const PathMaterial *material, const HitInfo3D *hit, Vec3 position,
                                           Vec3 view, double nm, bool continuation, PathRandom *rng) {
    const RuntimeScene3D *scene = context->scene;
    const RuntimeEmissiveLightSet3D *set = &scene->emissiveLightSet;
    if (!set->valid || !set->candidateCount || !(set->totalWeight > 0))
        return 0;
    double target = spectral_path_random(rng) * set->totalWeight;
    int lo = 0, hi = set->candidateCount - 1;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        if (set->candidates[mid].cumulativeWeight < target)
            lo = mid + 1;
        else
            hi = mid;
    }
    const RuntimeEmissiveLightCandidate3D *face = &set->candidates[lo];
    const RuntimeTriangle3D *tri = RUNTIME_FACE_AT(&scene->triangleMesh, face->triangleIndex);
    double a = sqrt(spectral_path_random(rng)), b = spectral_path_random(rng);
    Vec3 point = vec3_add(vec3_scale(tri->p0, 1 - a),
                          vec3_add(vec3_scale(tri->p1, a * (1 - b)), vec3_scale(tri->p2, a * b)));
    Vec3 delta = vec3_sub(point, position);
    double distance = vec3_length(delta);
    if (!(distance > 1e-7))
        return 0;
    Vec3 direction = vec3_scale(delta, 1 / distance);
    double pdf = native_emitter_pdf(set, face, direction, distance), bsdf_pdf = 0;
    if (!(pdf > 0))
        return 0;
    double fcos = spectral_path_material_eval(material, hit, view, direction, &bsdf_pdf);
    if (!(fcos > 0))
        return 0;
    Ray3D ray = RuntimeRay3D_Make(position, direction);
    HitInfo3D light;
    if (!RuntimeRay3D_TraceSceneFirstHit(scene, &ray, 1e-7, distance + 1e-6, &light) ||
        light.triangleIndex != face->triangleIndex)
        return 0;
    RuntimeMaterialPayload3D payload;
    if (!RuntimeMaterialPayload3D_ResolveFromHit(&light, &payload) || !(payload.emissive > 0))
        return 0;
    double ratio = continuation ? bsdf_pdf / pdf : 0;
    double radiance = spectral_native_emission(&payload, nm, context->native_normalization);
    return radiance * fabs(vec3_dot(light.normal, direction)) * fcos / pdf / (1 + ratio * ratio);
}

/* Track the entered primitive rather than assuming a watertight scan or
 * trusting its winding. An open mesh must never absorb the rest of the world. */
static inline bool native_glass_step(const PathMaterial *m, const HitInfo3D *hit, bool exiting, Ray3D *ray,
                                     PathRandom *rng, double *beta, bool *reflected) {
    RuntimeMaterialPayload3D optical = {.hasGlassTransportOverride = true, .thinWalled = m->thin_walled};
    optical.bsdf.roughness = m->glass_roughness;
    double from = exiting ? m->ior : 1, to = exiting ? 1 : m->ior;
    Vec3 normal = HitInfo3D_BoundaryNormal(hit);
    Vec3 next;
    if (m->thin_walled || optical.bsdf.roughness > 1e-8) {
        RuntimePhysicalGlass3DSample sample;
        double u = spectral_path_random(rng);
        double v = spectral_path_random(rng);
        if (!RuntimePhysicalGlass3D_Sample(&optical, normal, ray->direction, from, to, u, v,
                                           spectral_path_random(rng), &sample))
            return false;
        *reflected = sample.reflected;
        *beta *= sample.weight;
        next = sample.direction;
    } else {
        RuntimeDielectricTransport3D event;
        if (!RuntimeDielectricTransport3D_ResolveSmoothHit(&optical, hit, ray->direction, from, to, &event))
            return false;
        *reflected = !event.hasRefraction || spectral_path_random(rng) < event.fresnel;
        next = *reflected ? event.reflectionDir : event.refractionDir;
        if (!*reflected)
            *beta *= (from / to) * (from / to);
    }
    if (!*reflected)
        *beta *= m->interface_tint;
    double offset = vec3_dot(normal, next) < 0 ? -1e-7 : 1e-7;
    *ray = RuntimeRay3D_Make(vec3_add(hit->position, vec3_scale(normal, offset)), next);
    return isfinite(*beta) && *beta > 0;
}
