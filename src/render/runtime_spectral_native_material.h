#pragma once

#include "runtime_spectral_surface_path_internal.h"

/* Native RGB scenes have no measured spectra. Keep explicit spectral rows,
 * calibrated sources and mapped caustics on their own transport contracts. */
static inline bool spectral_native_scene(const RuntimeSpectralPencil *profile) {
    const RuntimeSpectralSurfacePathConfig *p = &profile->surface_path;
    return p->native_materials && p->native_sources && !p->material_count && !profile->glass_count &&
           !profile->glass_id[0] && !p->caustic_passes && !p->medium && !p->thermal_plane_count &&
           !p->thermal_volume.id[0] && !p->ember.id[0];
}

/* The opaque BSDF owns only the residual lobe. Never edit the cached hit,
 * the imported material, or the scene to obtain this response. */
static inline bool spectral_native_response(const RuntimeMaterialPayload3D *payload, const double *f0,
                                            bool native, RuntimeOpaqueResponse3D *out) {
    if (!native || (!payload->emissive && !payload->transparency && !payload->hasGlassTransportOverride))
        return RuntimeOpaqueResponse3D_Resolve(payload, f0, out);
    if (!isfinite(payload->emissive) || payload->emissive < 0 ||
        !(payload->transparency >= 0 && payload->transparency <= 1) ||
        (payload->transparency > 0 &&
         (!isfinite(payload->opticalIor) || payload->opticalIor <= 0 ||
          !isfinite(payload->absorptionDistance) || payload->absorptionDistance <= 0)))
        return false;
    RuntimeMaterialPayload3D residual = *payload;
    residual.emissive = residual.transparency = 0;
    residual.hasGlassTransportOverride = false;
    return RuntimeOpaqueResponse3D_Resolve(&residual, f0, out);
}

static inline double spectral_native_emission(const RuntimeMaterialPayload3D *payload, double nm,
                                              double normalization) {
    Vec3 rgb = vec3(payload->baseColorR, payload->baseColorG, payload->baseColorB);
    return payload->emissive * RuntimeSpectral_RGBBasis(rgb, nm) / normalization;
}
