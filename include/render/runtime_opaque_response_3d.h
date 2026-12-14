#pragma once
#include "render/runtime_material_payload_3d.h"

double RuntimeOpaqueResponse3D_DiffuseTransmission(double f0, double nl, double nv);

bool RuntimeOpaqueResponse3D_Resolve(const RuntimeMaterialPayload3D *payload,
                                     const double *override_f0,
                                     RuntimeOpaqueResponse3D *out);

/* Cosine sampling cancels the Lambertian cosine and pi. */
static inline double RuntimeOpaqueResponse3D_DiffuseGain(double f0, const HitInfo3D *hit,
    Vec3 view, Vec3 direction, double probability) {
    if (probability <= 0 || vec3_dot(HitInfo3D_OffsetNormal(hit), direction) <= 0)
        return 0;
    return RuntimeOpaqueResponse3D_DiffuseTransmission(f0, vec3_dot(hit->normal, direction),
        vec3_dot(hit->normal, view)) / probability;
}
