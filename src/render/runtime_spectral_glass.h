#pragma once
#include "render/runtime_spectral_pencil.h"
#include <math.h>

static inline double spectral_element_index(const RuntimeSpectralGlass *g,double nm) {
    if (!g->sampled_ior) return g->bk7 ? RuntimeSpectralBK7Index(nm) : g->ior;
    /* Interpolate in inverse squared wavelength. Hold the measured end values. */
    if (nm<=450) return g->ior_samples[0];
    if (nm>=650) return g->ior_samples[2];
    int i=nm<546?0:1;
    double a=i?546:450,b=i?650:546;
    double f=(1/(nm*nm)-1/(a*a))/(1/(b*b)-1/(a*a));
    return (1-f)*g->ior_samples[i]+f*g->ior_samples[i+1];
}

static inline double spectral_glass_extinction(const RuntimeSpectralGlass *g,double nm) {
    if (!g->tinted) return g->absorption;
    int i=nm<550 ? 0 : 1;
    double t=fmin(1,fmax(0,(nm-450)/100-i));
    return (1-t)*g->extinction[i]+t*g->extinction[i+1];
}

/* A perfectly absorbing stop never needs receiver coordinates or a gather. */
static inline bool spectral_black_stop(const RuntimeSpectralPathMaterial *m) {
    if (m->ggx || m->mirror || m->opaque_dielectric || m->reflectance.count<2) return false;
    for (int i=0;i<m->reflectance.count;++i)
        if (m->reflectance.points[i][1]!=0) return false;
    return true;
}

static inline bool spectral_receiver(const RuntimeSpectralPathMaterial *m) {
    return m && (m->mesh_receiver || m->ground_glass);
}

static inline double spectral_sheet_transmission(const RuntimeSpectralPathMaterial *m,double nm) {
    if (!m->ground_glass) return 0;
    for (int i=1;i<m->reflectance.count;++i) {
        double lo=m->reflectance.points[i-1][0],hi=m->reflectance.points[i][0];
        if (nm<=hi) {
            double f=(nm-lo)/(hi-lo);
            return (1-f)*m->transmittance[i-1]+f*m->transmittance[i];
        }
    }
    return 0;
}

/* A finite slab couples parallel exterior faces at the same tangent point.
 * Trace the normal chord so blockers, holes, rims and other instances cannot
 * borrow a deposit. An unmatched face absorbs the transmission allocation. */
static inline bool spectral_sheet_peer(const RuntimeScene3D *scene,int primitive,Vec3 point,
                                       Vec3 normal,double thickness,HitInfo3D *peer) {
    Ray3D chord=RuntimeRay3D_Make(point,vec3_scale(normal,-1));
    double tolerance=fmax(1e-9,thickness*1e-5);
    return RuntimeRay3D_TraceSceneFirstHit(scene,&chord,1e-10,thickness+tolerance,peer) &&
        peer->primitiveIndex==primitive && fabs(peer->t-thickness)<=tolerance &&
        vec3_dot(HitInfo3D_BoundaryNormal(peer),normal)<-0.99999999;
}

static inline bool spectral_receiver_valid(const RuntimeSpectralPathMaterial *row) {
    const RuntimeSpectralCurve *r=&row->reflectance;
    if (row->mesh_receiver==row->ground_glass || !row->two_sided || row->opaque_dielectric ||
        row->mirror || row->ggx || r->count<2 || r->count>SPECTRAL_MAP_KNOTS ||
        r->points[0][0]!=380 || r->points[r->count-1][0]!=780 ||
        (row->thickness_m!=0 && !(row->ground_glass && row->thickness_m>=1e-6 && row->thickness_m<=1)))
        return false;
    for (int i=0;i<r->count;++i) {
        double t=row->ground_glass ? row->transmittance[i] : 0;
        if (!(r->points[i][1]>=0 && t>=0 && t+r->points[i][1]<=1) ||
            (i && !(r->points[i][0]>r->points[i-1][0]))) return false;
    }
    return true;
}
