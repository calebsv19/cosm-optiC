/* Collimated first scattering. Geometry and field integrals are shared by all
 * spectral bands. The remaining photon estimate retains orders two and up. */
#include "render/runtime_volume_3d_sampling.h"
#include "runtime_spectral_surface_map_internal.h"
#include "runtime_spectral_volume_internal.h"
#include <math.h>
#include <stdlib.h>
#include <float.h>

static double column(const RuntimeSpectralVolume *volume, Ray3D ray, double distance) {
    SpectralFieldRay it;
    double a, b, sum = 0;
    if (spectral_field_begin(&it, volume, ray, distance, false))
        while (spectral_field_next(&it, &a, &b)) sum += spectral_field_mass(&it, a, b);
    return sum;
}

/* A trilinear field is linear along a grid axis. Integrate its trapezoids
 * once, then interpolate the four neighboring integrals for each shadow ray.
 * Arbitrary directions and large/placed/cell-centered fields use column(). */
static int cardinal(Vec3 d) {
    if (fabs(d.x) == 1 && d.y == 0 && d.z == 0) return 0;
    if (fabs(d.y) == 1 && d.x == 0 && d.z == 0) return 1;
    if (fabs(d.z) == 1 && d.x == 0 && d.y == 0) return 2;
    return -1;
}
static double node_density(const RuntimeVolumeAttachment3D *vf, size_t i) {
    return vf->channels.solidMask && vf->channels.solidMask[i] ? 0 : vf->channels.density[i];
}
void spectral_prepare_axis_column(const RuntimeSpectralPencil *p, RuntimeSpectralSurfaceMap *m) {
    if (!p->volume.direct_single_scatter || !p->active_volume) return;
    /* Unclipped nodal prefix sums cannot represent a curved cut cell. */
    if (p->active_volume->support_radius_sq > 0) return;
    const RuntimeVolumeAttachment3D *vf = &p->active_volume->vf;
    const RuntimeVolumeGrid3D *g = &vf->grid;
    if (vf->hasPlacement || g->cellCentered || !g->cellCount || g->cellCount > 1048576) return;
    for (int j = 0; j < p->map.source_count; ++j) {
        int a = cardinal(p->map.sources[j].direction);
        if (a < 0 || m->axis_column[a]) continue;
        size_t dim[] = {g->gridW, g->gridH, g->gridD};
        size_t stride[] = {1, g->gridW, (size_t)g->gridW*g->gridH};
        double *sum = calloc(g->cellCount, sizeof(*sum));
        if (!sum) return;
        for (size_t i = 0; i < g->cellCount; ++i) {
            if ((i/stride[a]) % dim[a] == 0) continue;
            size_t prev = i-stride[a];
            sum[i] = sum[prev] + .5*(node_density(vf, prev)+node_density(vf, i));
        }
        m->axis_column[a] = sum;
    }
}
static double primitive(const double *sum, const RuntimeVolumeAttachment3D *vf,
                        size_t base, size_t stride, size_t dim, double x) {
    x = fmax(0, fmin((double)dim, x));
    size_t lo = (size_t)fmin(floor(x), (double)dim-1);
    size_t i = base+lo*stride;
    double f = x-lo, n = node_density(vf,i);
    double next = lo+1 < dim ? node_density(vf,i+stride) : n;
    return sum[i] + f*(n+.5*f*(next-n));
}
static double light_column(const RuntimeSpectralSurfaceMap *m, const RuntimeSpectralVolume *v,
                           Ray3D ray, double dist) {
    int a = cardinal(ray.direction);
    if (v->support_radius_sq > 0 || a < 0 || !m->axis_column[a]) return column(v,ray,dist);
    const RuntimeVolumeAttachment3D *vf = &v->vf;
    const RuntimeVolumeGrid3D *g = &vf->grid;
    double h = g->voxelSize;
    double pos[] = {(ray.origin.x-g->origin.x)/h,(ray.origin.y-g->origin.y)/h,
                    (ray.origin.z-g->origin.z)/h};
    double direction[] = {ray.direction.x,ray.direction.y,ray.direction.z};
    size_t dim[] = {g->gridW,g->gridH,g->gridD}, stride[] = {1,g->gridW,(size_t)g->gridW*g->gridH};
    int b = (a+1)%3, c = (a+2)%3;
    if (pos[b]<0 || pos[b]>=dim[b] || pos[c]<0 || pos[c]>=dim[c]) return 0;
    size_t y=(size_t)pos[b], z=(size_t)pos[c];
    double fy=pos[b]-y, fz=pos[c]-z, end=pos[a]+direction[a]*dist/h, total=0;
    for (int j=0;j<2;j++) for (int k=0;k<2;k++) {
        size_t base=(y+j<dim[b]?y+j:y)*stride[b]+(z+k<dim[c]?z+k:z)*stride[c];
        double from=primitive(m->axis_column[a],vf,base,stride[a],dim[a],pos[a]);
        double to=primitive(m->axis_column[a],vf,base,stride[a],dim[a],end);
        double delta=fabs(to-from);
        if (delta<=64*DBL_EPSILON*fmax(to,from) && fmax(to,from)>1e8)
            return column(v,ray,dist);
        total+=(j?fy:1-fy)*(k?fz:1-fz)*delta;
    }
    return h*total;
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

#include "runtime_floor_replay.h"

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
                    double rho = spectral_field_density(v, pos);
                    if (!(rho > 0)) continue;
                    double dist = vec3_dot(vec3_sub(pos,lamp->origin),lamp->direction);
                    Ray3D incoming = RuntimeRay3D_Make(pos, vec3_scale(lamp->direction,-1));
                    HitInfo3D blocker;
                    if (FloorReplayBallHit(&p->floor,incoming) < dist || RuntimeRay3D_TraceSceneFirstHit(scene,&incoming,1e-8,dist,&blocker)) continue;
                    double total = view_column + spectral_field_mass(&it,a,t) + light_column(map,v,incoming,dist);
                    double measure = (b-lo)*weights[j]*rho;
                    for (int k = 0; k < stats->band_count; ++k)
                        radiance[k] += measure * weight[k] * exp(-extinction[k]*total);
                }
            }
            view_column += mass;
        }
    }
}
