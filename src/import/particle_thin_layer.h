#pragma once
#include "render/runtime_thin_layer.h"
#include <json-c/json.h>
#include <math.h>
#include <stdlib.h>

/* Only whole fluid cells are admitted. Occupied cells touching the ball's
 * interior must be assigned to the producer's clipped background field. */
static inline bool DecodeThinLayer(json_object *obj, const RuntimeSpectralFloor *f,
                                   RuntimeThinLayer **out) {
    if (!json_object_is_type(obj,json_type_object) || json_object_object_length(obj)!=4) return false;
    json_object *side=json_object_object_get(obj,"side"), *layers=json_object_object_get(obj,"layers"),
                *dz=json_object_object_get(obj,"dz_m"), *cells=json_object_object_get(obj,"cells");
    if (!json_object_is_type(side,json_type_int) || !json_object_is_type(layers,json_type_int) ||
        !(json_object_is_type(dz,json_type_double)||json_object_is_type(dz,json_type_int)) ||
        !json_object_is_type(cells,json_type_array)) return false;
    int n=json_object_get_int(side), nz=json_object_get_int(layers);
    double h=json_object_get_double(dz);
    size_t count=json_object_array_length(cells);
    if (n<2 || n>256 || nz<1 || nz>64 || !(h>=1e-8 && h<=.002) || !count || count>65536) return false;
    int total=n*n*nz;
    RuntimeThinLayer *l=calloc(1,sizeof(*l)+total*sizeof(float));
    if (!l) return false;
    l->side=n; l->layers=nz; l->dz=h;
    l->x=f->x; l->y=f->y; l->dx=f->n*f->dx/n; l->dy=f->n*f->dy/n;
    if (!(l->dx>=1e-6 && l->dy>=1e-6 && isfinite(l->dx) && isfinite(l->dy))) goto fail;
    int previous=-1;
    for (size_t q=0;q<count;++q) {
        json_object *pair=json_object_array_get_idx(cells,q);
        if (!json_object_is_type(pair,json_type_array) || json_object_array_length(pair)!=2) goto fail;
        json_object *key=json_object_array_get_idx(pair,0), *rho=json_object_array_get_idx(pair,1);
        if (!json_object_is_type(key,json_type_int) ||
            !(json_object_is_type(rho,json_type_double)||json_object_is_type(rho,json_type_int))) goto fail;
        int i=json_object_get_int(key);
        double density=json_object_get_double(rho);
        if (i<=previous || i>=total || !(density>0 && density<=1e12) || !((float)density>0)) goto fail;
        previous=i;
        Vec3 a=vec3(l->x+(i%n)*l->dx,l->y+(i/n%n)*l->dy,(i/(n*n))*h);
        Vec3 b=vec3(a.x+l->dx,a.y+l->dy,a.z+h);
        Vec3 c=f->center;
        double x=fmax(0,fmax(a.x-c.x,c.x-b.x)), y=fmax(0,fmax(a.y-c.y,c.y-b.y)),
               z=fmax(0,fmax(a.z-c.z,c.z-b.z));
        if (x*x+y*y+z*z < f->radius*f->radius) goto fail;
        l->density[i]=(float)density;
        if (!q) { l->minimum=a; l->maximum=b; }
        l->minimum=vec3(fmin(a.x,l->minimum.x),fmin(a.y,l->minimum.y),fmin(a.z,l->minimum.z));
        l->maximum=vec3(fmax(b.x,l->maximum.x),fmax(b.y,l->maximum.y),fmax(b.z,l->maximum.z));
    }
    *out=l;
    return true;
fail:
    free(l);
    return false;
}
