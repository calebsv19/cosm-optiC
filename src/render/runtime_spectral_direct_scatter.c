/* Collimated first scattering. Geometry and field integrals are shared by all
 * spectral bands. The remaining photon estimate retains orders two and up. */
#include "render/runtime_volume_3d_sampling.h"
#include "runtime_spectral_surface_map_internal.h"
#include "runtime_spectral_volume_internal.h"
#include <math.h>

static double column(const RuntimeSpectralVolume *volume, Ray3D ray, double distance) {
    SpectralFieldRay it;
    double a, b, sum = 0;
    if (spectral_field_begin(&it, volume, ray, distance, false))
        while (spectral_field_next(&it, &a, &b)) sum += spectral_field_mass(&it, a, b);
    return sum;
}

/* Clip to the half-infinite cylinder so a narrow lamp cannot disappear
 * between adjacent field quadrature points. */
static bool beam_interval(const RuntimeSpectralLamp *lamp, Ray3D ray, double *lo, double *hi) {
    Vec3 delta = vec3_sub(ray.origin, lamp->origin);
    double z = vec3_dot(delta, lamp->direction), dz = vec3_dot(ray.direction, lamp->direction);
    if (dz > 0) *lo = fmax(*lo, -z / dz);
    else if (dz < 0) *hi = fmin(*hi, -z / dz);
    else if (z <= 0) return false;
    Vec3 offset = vec3_sub(delta, vec3_scale(lamp->direction, z));
    Vec3 slope = vec3_sub(ray.direction, vec3_scale(lamp->direction, dz));
    double a = vec3_dot(slope, slope), b = vec3_dot(slope, offset);
    double c = vec3_dot(offset, offset) - lamp->aperture_m * lamp->aperture_m;
    if (a == 0) return c <= 0 && *hi > *lo;
    double det = b*b - a*c;
    if (det <= 0) return false;
    double q = -b - copysign(sqrt(det), b);
    double t0 = q/a, t1 = c/q;
    *lo = fmax(*lo, fmin(t0, t1));
    *hi = fmin(*hi, fmax(t0, t1));
    return *hi > *lo;
}

void spectral_direct_scatter(const RuntimeSpectralPencil *p, const RuntimeSpectralSurfaceMap *map,
                             const RuntimeScene3D *scene, Ray3D ray, double limit,
                             const RuntimeSpectralMapStats *stats, double *radiance) {
    const RuntimeSpectralVolume *v = p->active_volume;
    double extinction[SPECTRAL_MAP_MAX_BANDS];
    double scattering[SPECTRAL_MAP_MAX_BANDS];
    for (int k = 0; k < stats->band_count; ++k) {
        double nm = stats->bands[k].nm;
        scattering[k] = RuntimeSpectralCurve_Value(&v->config.scattering, nm);
        extinction[k] = scattering[k] + RuntimeSpectralCurve_Value(&v->config.absorption, nm);
    }
    for (int lamp_id = 0; lamp_id < p->map.source_count; ++lamp_id) {
        const RuntimeSpectralLamp *lamp = &p->map.sources[lamp_id];
        SpectralFieldRay it;
        if (!spectral_field_begin(&it, v, ray, limit, false)) continue;
        double start = it.t, end = it.end;
        if (!beam_interval(lamp, ray, &start, &end)) continue;
        double view_column = 0;
        double weight[SPECTRAL_MAP_MAX_BANDS];
        double mu = -vec3_dot(ray.direction, lamp->direction);
        for (int k = 0; k < stats->band_count; ++k) {
            double ph = spectral_phase_value(v->mie_phase, stats->bands[k].nm, mu);
            weight[k] = map->direct_watts[lamp_id][k] * scattering[k] * ph /
                        (M_PI * lamp->aperture_m * lamp->aperture_m);
        }
        double a, b;
        it.end = end;
        while (spectral_field_next(&it, &a, &b)) {
            double mass = spectral_field_mass(&it, a, b);
            if (!(mass > 0)) continue;
            double lo = fmax(a, start);
            if (lo < b) {
                static const double nodes[] = {.06943184420297371, .33000947820757187,
                                               .6699905217924281, .9305681557970262};
                static const double weights[] = {.17392742256872693, .32607257743127307,
                                                 .32607257743127307, .17392742256872693};
                for (int j = 0; j < 4; ++j) {
                    double t = lo + (b-lo)*nodes[j];
                    Vec3 pos = vec3_add(ray.origin, vec3_scale(ray.direction,t));
                    double rho = RuntimeVolume3D_SampleDensityAtPosition(&v->vf, pos);
                    if (!(rho > 0)) continue;
                    double dist = vec3_dot(vec3_sub(pos,lamp->origin),lamp->direction);
                    Ray3D incoming = RuntimeRay3D_Make(pos, vec3_scale(lamp->direction,-1));
                    HitInfo3D blocker;
                    if (RuntimeRay3D_TraceSceneFirstHit(scene,&incoming,1e-8,dist,&blocker)) continue;
                    double total = view_column + spectral_field_mass(&it,a,t) + column(v,incoming,dist);
                    double measure = (b-lo)*weights[j]*rho;
                    for (int k = 0; k < stats->band_count; ++k)
                        radiance[k] += measure * weight[k] * exp(-extinction[k]*total);
                }
            }
            view_column += mass;
        }
    }
}
