#pragma once
#include "render/runtime_spectral_pencil.h"

/* Relative airborne density on a floor-aligned finite-volume grid. The
 * prepared frame owns the allocation and the transport volume borrows it. */
typedef struct {
    int side, layers;
    double x, y, dx, dy, dz;
    Vec3 minimum, maximum; /* occupied bounds */
    float density[];
} RuntimeThinLayer;

static inline float RuntimeThinLayerDensity(const RuntimeThinLayer *l, Vec3 p) {
    if (p.z < 0 || p.z >= l->dz*l->layers) return 0;
    double x=(p.x-l->x)/l->dx, y=(p.y-l->y)/l->dy, z=p.z/l->dz;
    if (!(x>=0 && y>=0 && x<l->side && y<l->side && z<l->layers)) return 0;
    return l->density[(int)x+l->side*((int)y+l->side*(int)z)];
}
