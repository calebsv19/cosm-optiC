#ifndef RUNTIME_FLOOR_REPLAY_H
#define RUNTIME_FLOOR_REPLAY_H
#include "render/runtime_spectral_pencil.h"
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
