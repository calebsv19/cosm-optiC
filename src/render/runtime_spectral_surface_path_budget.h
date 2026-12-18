#ifndef OPTIC_SPECTRAL_SURFACE_PATH_BUDGET_H
#define OPTIC_SPECTRAL_SURFACE_PATH_BUDGET_H

#include "render/runtime_spectral_pencil.h"

/* Both scene input and programmatic profiles must satisfy the same budget.
 * Validate after all sources and medium settings have been resolved. */
static inline bool spectral_glass_budget_valid(const RuntimeSpectralPencil *profile) {
    const RuntimeSpectralSurfacePathConfig *p = &profile->surface_path;
    if (p->deposited_xyz) {
        if (!p->diffuse_launch || p->trace_enabled || p->sample_audit_enabled ||
            p->material_count<1 || p->material_count>SPECTRAL_PATH_MATERIALS) return false;
        int screens=0;
        for (int i=0;i<p->material_count;i++) {
            const RuntimeSpectralPathMaterial *m=&p->materials[i];
            if (!m->ground_glass) continue;
            ++screens;
            if (m->reflectance.count<2 || m->reflectance.count>SPECTRAL_MAP_KNOTS) return false;
            for (int j=1;j<m->reflectance.count;j++)
                if (m->reflectance.points[j][1]!=m->reflectance.points[0][1] ||
                    m->transmittance[j]!=m->transmittance[0]) return false;
        }
        if (!screens) return false;
    }
    if (!(p->subject_half_slope>0)) {
        if (p->subject_mis || p->subject_bounce) return false;
        for(int i=0;i<p->material_count && i<SPECTRAL_PATH_MATERIALS;++i)
            if (p->materials[i].brush_strength>0) return false;
    }
    if (p->panel_count<0 || p->panel_count>2 || (p->panel_count && !(p->subject_half_slope>0))) return false;
    for (int i=0;i<p->panel_count;i++) {
        const RuntimeSubjectPanel *a=p->panels+i;
        Vec3 n=vec3_cross(p->pupil_u,p->pupil_v);
        if (!(vec3_dot(vec3_sub(a->origin,p->pupil_center),n)>
            .5*(a->width*fabs(vec3_dot(n,a->axis_u))+a->height*fabs(vec3_dot(n,a->axis_v))))) return false;
    }
    if (p->subject_half_slope!=0 && !(p->studio_sampling && p->subject_half_slope>=.01 &&
        p->subject_half_slope<=2)) return false;
    if (p->studio_sampling && (!p->pupil_guide || !p->diffuse_launch || !p->deposited_xyz)) return false;
    if (p->pupil_guide) {
        double u=vec3_length(p->pupil_u),v=vec3_length(p->pupil_v);
        if (!p->caustic_guided || !p->caustic_passes || !(u>=1e-6 && u<=100 && v>=1e-6 && v<=100) ||
            !(fabs(vec3_dot(p->pupil_u,p->pupil_v))<=1e-10*u*v) ||
            !isfinite(vec3_length(p->pupil_center))) return false;
    }
    /* This estimator owns one reflected-light path family. Do not also
     * continue the camera through the screen and sample it a second time. */
    if (p->diffuse_launch && (!p->caustic_guided || !p->caustic_passes ||
        p->max_depth!=1 || p->medium || p->sky || p->native_sources ||
        p->glass_split_first || p->glass_split_bounded || p->glass_split_camera_exit))
        return false;
    if (p->disk_count && (p->disk_count<1 || p->disk_count>8 || !(p->disk_mass>0) ||
        !p->sky || p->native_sources || p->medium || p->thermal_plane_count ||
        p->thermal_volume.id[0] || p->ember.id[0] || p->caustic_passes || p->caustic_guided ||
        p->area_continuation || p->glass_split_first || p->glass_split_camera_exit ||
        p->glass_split_bounded)) return false;
    if (profile->glass_count < 0 || profile->glass_count > SPECTRAL_PATH_MATERIALS) return false;
    for (int i=0;i<profile->glass_count;i++) {
        const RuntimeSpectralGlass *g=&profile->glasses[i];
        if (!(g->reflection_reduction>=0 && g->reflection_reduction<=1)) return false;
        if (g->sampled_ior) {
            if (g->bk7 || g->ior!=g->ior_samples[1]) return false;
            for (int k=0;k<3;k++)
                if (!(g->ior_samples[k]>=1.0001 && g->ior_samples[k]<=3)) return false;
        }
    }
    /* Split branches carry a single interior bit. Keep those estimators and
     * volume coupling on their original scalar single-body contract. */
    if ((RuntimeSpectralPencil_HasElementOptics(profile)) &&
        (p->area_continuation || p->medium || p->glass_split_first ||
         p->glass_split_bounded || p->glass_split_camera_exit || (!p->caustic_passes && p->caustic_guided) ||
         p->thermal_plane_count || p->thermal_volume.id[0] || p->ember.id[0])) return false;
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
