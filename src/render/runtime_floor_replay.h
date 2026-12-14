#ifndef RUNTIME_FLOOR_REPLAY_H
#define RUNTIME_FLOOR_REPLAY_H
#include "render/runtime_powder_spectrum.h"
#include <math.h>

/* Synthetic matte substrate and coating. Loading is relative to the saved
 * initial loading, with a bounded monotone optical response. */
static inline double FloorReplayReflectance(const RuntimeSpectralFloor *f,
                                            Vec3 p) {
  double u = (p.x - f->x) / f->dx, v = (p.y - f->y) / f->dy;
  double base = f->base_reflectance;
  if (!f->uniform_substrate)
    base = fmod(fabs(floor(u * 2) + floor(v * 2)), 2) < 1 ? .16 : .38;
  if (!(u >= 0 && v >= 0 && u < f->n && v < f->n))
    return base;
  double load = f->loading[(int)v * f->n + (int)u];
  return base + (.82 - base) * (-expm1(-load));
}

/* Finite two-flux diffuse layer over a matte substrate. */
static inline double FloorPowderReflectanceWithSpectrum(const RuntimeSpectralPencil *p,
                                                        const RuntimePowderSpectrum *spectrum,
                                                        Vec3 at, double nm) {
  const RuntimeSpectralFloor *f = &p->floor;
  const RuntimeSpectralCoating *c = f->coating;
  if (!c) return FloorReplayReflectance(f, at);
  double u = (at.x - f->x) / (f->n * f->dx);
  double v = (at.y - f->y) / (f->n * f->dy);
  double base=f->uniform_substrate ? f->base_reflectance :
      (fmod(fabs(floor(2*u*f->n)+floor(2*v*f->n)),2)<1 ? .16 : .38);
  if (!(u >= 0 && u < 1 && v >= 0 && v < 1)) return base;
  double x = fmax(0, fmin(c->side-1, u*c->side-.5));
  double y = fmax(0, fmin(c->side-1, v*c->side-.5));
  int i=(int)x, j=(int)y, right=i+(i+1<c->side), above=j+(j+1<c->side);
  double fx=x-i, fy=y-j;
  const float *row=c->area_ratio+j*c->side, *next=c->area_ratio+above*c->side;
  double area=(1-fy)*((1-fx)*row[i]+fx*row[right])+fy*((1-fx)*next[i]+fx*next[right]);
  bool independent = spectrum && spectrum->independent;
  double a=RuntimeSpectralCurve_Value(independent ? &spectrum->absorption : &p->volume.absorption,nm);
  double s=RuntimeSpectralCurve_Value(independent ? &spectrum->scattering : &p->volume.scattering,nm);
  if (area<=0 || a+s<=0) return base;
  double tau=area*((a+s)/c->reference_area_density);
  if (a==0) return base==1 ? 1 : 1.-(1.-base)/(1.+.5*tau*(1.-base));
  double k=sqrt(a/(a+s)), r=(1-k)/(1+k), loss=-expm1(-2*tau*k);
  double one_minus_r2=4*k/((1+k)*(1+k));
  return (base*one_minus_r2+(r-base)*loss)/(one_minus_r2+r*(r-base)*loss);
}

static inline double FloorPowderReflectance(const RuntimeSpectralPencil *p, Vec3 at, double nm) {
  return FloorPowderReflectanceWithSpectrum(p, NULL, at, nm);
}

/* Prescribed opaque sphere, with metre-scale coordinates and unit ray direction.
 */
static inline double FloorReplayBallHit(const RuntimeSpectralFloor *f,
                                        Ray3D ray) {
  if (!f->n)
    return INFINITY;
  Vec3 offset = vec3_sub(ray.origin, f->center);
  double b = vec3_dot(offset, ray.direction);
  double d = b * b - (vec3_dot(offset, offset) - f->radius * f->radius);
  if (d < 0)
    return INFINITY;
  double root = sqrt(d), t = -b - root;
  if (t <= 1e-9)
    t = -b + root;
  return t > 1e-9 ? t : INFINITY;
}
#endif
