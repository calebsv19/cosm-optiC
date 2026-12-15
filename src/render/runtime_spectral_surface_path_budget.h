#ifndef OPTIC_SPECTRAL_SURFACE_PATH_BUDGET_H
#define OPTIC_SPECTRAL_SURFACE_PATH_BUDGET_H

#include "render/runtime_spectral_pencil.h"

/* Both scene input and programmatic profiles must satisfy the same budget.
 * Validate after all sources and medium settings have been resolved. */
static inline bool spectral_glass_budget_valid(const RuntimeSpectralPencil *profile) {
    const RuntimeSpectralSurfacePathConfig *p = &profile->surface_path;
    int extra = p->dielectric_interface_reserve;
    if (!extra) return true;
    return extra > 0 && extra <= 4 && p->max_depth > 1 && p->max_depth <= 12 - extra &&
           profile->glass_id[0] && p->area_continuation && !p->caustic_passes &&
           !p->medium && !p->native_sources && !p->sky && !p->thermal_plane_count &&
           !p->thermal_volume.id[0] && !p->ember.id[0];
}

static inline int spectral_glass_reserve(const RuntimeSpectralPencil *profile) {
    return profile->surface_path.dielectric_interface_reserve;
}

/* Credit an interface only when it is encountered, including this hit.
 * Branch-local reflection/transmission counts already include the common
 * prefix at a Fresnel split. Excess crossings consume the ordinary budget. */
static inline bool spectral_can_continue(int limit,int reserve,int depth,int interfaces) {
    int credit=interfaces<reserve ? interfaces : reserve;
    return depth+1 < limit+credit;
}

#endif
