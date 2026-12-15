#ifndef RUNTIME_GLASS_BOUNDS_H
#define RUNTIME_GLASS_BOUNDS_H
#include "render/runtime_scene_accel_3d_internal.h"
#include "render/runtime_spectral_pencil.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* A positive interval gap separates the convex hulls, hence all triangles.
 * A failed projection proves nothing, so refuse instead of assuming contact. */
static bool separated_meshes(const RuntimeScene3D *scene,int a,int b,Vec3 direction) {
    double length=vec3_length(direction);
    if (!(length>0) || !isfinite(length)) return false;
    Vec3 axis=vec3_scale(direction,1/length);
    double upper=-DBL_MAX,lower=DBL_MAX,scale=1;
    for (int i=0;i<scene->triangleMesh.triangleCount;++i) {
        const RuntimeTriangle3D *t=&scene->triangleMesh.triangles[i];
        if (t->primitiveIndex!=a && t->primitiveIndex!=b) continue;
        Vec3 vertices[]={t->p0,t->p1,t->p2};
        for (int k=0;k<3;++k) {
            double x=vec3_dot(vertices[k],axis);
            if (!isfinite(x)) return false;
            scale=fmax(scale,vec3_length(vertices[k]));
            if (t->primitiveIndex==a) upper=fmax(upper,x);
            else lower=fmin(lower,x);
        }
    }
    return upper!=-DBL_MAX && lower!=DBL_MAX && lower-upper>1e-6+256*DBL_EPSILON*scale;
}

static double glass_bounds(const RuntimeScene3D *scene,int glass,Vec3 *lo,Vec3 *hi) {
    RuntimeSceneAcceleration3DInstanceBounds *bounds=NULL;
    int count=0;double radius=0;
    if (!RuntimeSceneAcceleration3D_CaptureInstanceBounds(scene,&bounds,&count,NULL)) return 0;
    for (int i=0;i<count;++i) if (bounds[i].primitiveIndex==glass) {
        if (lo) *lo=bounds[i].min;
        if (hi) *hi=bounds[i].max;
        Vec3 extents=vec3_sub(bounds[i].max,bounds[i].min);
        radius=.03*fmax(extents.x,fmax(extents.y,extents.z));
        break;
    }
    RuntimeSceneAcceleration3D_FreeInstanceIdentityMaps(bounds,count);
    free(bounds);
    return radius;
}

static bool glass_separation(const RuntimeScene3D *scene,const char *const *ids,double aperture,
                             char *diag,size_t size) {
    if (scene->primitiveCount>SPECTRAL_PATH_MATERIALS) return false;
    Vec3 lo[SPECTRAL_PATH_MATERIALS],hi[SPECTRAL_PATH_MATERIALS];
    for (int i=0;i<scene->primitiveCount;++i) if (ids[i]) {
        if (!(glass_bounds(scene,i,&lo[i],&hi[i])>0)) {
            snprintf(diag,size,"missing bounds for glass %s",ids[i]);
            return false;
        }
        Vec3 eye=scene->camera.position;
        double margin=.5*aperture+1e-6;
        if (eye.x>=lo[i].x-margin && eye.x<=hi[i].x+margin &&
            eye.y>=lo[i].y-margin && eye.y<=hi[i].y+margin &&
            eye.z>=lo[i].z-margin && eye.z<=hi[i].z+margin) {
            snprintf(diag,size,"camera aperture must start outside glass bounds for %s",ids[i]);
            return false;
        }
        for (int j=0;j<i;++j) if (ids[j]) {
            double gap=fmax(fmax(lo[i].x-hi[j].x,lo[j].x-hi[i].x),
                fmax(fmax(lo[i].y-hi[j].y,lo[j].y-hi[i].y),fmax(lo[i].z-hi[j].z,lo[j].z-hi[i].z)));
            Vec3 direction=vec3_sub(vec3_add(lo[i],hi[i]),vec3_add(lo[j],hi[j]));
            if (!(gap>1e-6) && !separated_meshes(scene,j,i,direction)) {
                snprintf(diag,size,"glass %s and %s require proven separation > 1e-6 m (bounds or mesh center axis)",
                         ids[j],ids[i]);
                return false;
            }
        }
    }
    return true;
}
#endif
