#ifndef RUNTIME_GLASS_BOUNDS_H
#define RUNTIME_GLASS_BOUNDS_H
#include "render/runtime_scene_accel_3d_internal.h"
#include "runtime_studio_sphere.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* Gilbert support search on B-A. Only a strict gap over every world
 * vertex can certify separation. Iteration exhaustion is inconclusive.
 * Negative b represents the camera aperture's enclosing ball. */
static bool separated_meshes(const RuntimeScene3D *scene,int a,int b,Vec3 direction,
                             double radius,size_t *budget) {
    Vec3 closest=direction;
    for (int step=0;step<24;++step) {
        int count=scene->triangleMesh.triangleCount;
        if (count<=0 || (size_t)count>*budget) { *budget=0; return false; }
        *budget-=(size_t)count;
        double length=vec3_length(closest);
        if (!(length>0) || !isfinite(length)) return false;
        Vec3 axis=vec3_scale(closest,1/length);
        if (fabs(vec3_length(axis)-1)>64*DBL_EPSILON) return false;
        Vec3 pa=vec3(0,0,0),pb=scene->camera.position;
        double upper=-DBL_MAX,lower=b<0?vec3_dot(pb,axis):DBL_MAX;
        double scale=b<0?vec3_length(pb):1;
        for (int i=0;i<count;++i) {
            const RuntimeTriangle3D *t=RUNTIME_FACE_AT(&scene->triangleMesh, i);
            if (t->primitiveIndex!=a && (b<0 || t->primitiveIndex!=b)) continue;
            Vec3 vertices[]={t->p0,t->p1,t->p2};
            for (int k=0;k<3;++k) {
                double x=vec3_dot(vertices[k],axis);
                if (!isfinite(x)) return false;
                scale=fmax(scale,vec3_length(vertices[k]));
                if (t->primitiveIndex==a) {
                    if (x>upper) {upper=x;pa=vertices[k];}
                } else if (x<lower) {lower=x;pb=vertices[k];}
            }
        }
        if (upper==-DBL_MAX || lower==DBL_MAX) return false;
        /* A faceted gap alone cannot certify an analytic boundary. Extend
         * the supporting interval to the actual sphere on each side. */
        double ra=studio_sphere_radius(scene,a),rb=studio_sphere_radius(scene,b);
        if (ra>0) {
            pa=vec3_add(studio_sphere_center(&scene->primitives[a]),vec3_scale(axis,ra));
            upper=vec3_dot(pa,axis);
        }
        if (rb>0) {
            pb=vec3_sub(studio_sphere_center(&scene->primitives[b]),vec3_scale(axis,rb));
            lower=vec3_dot(pb,axis);
        }
        if (lower-upper>radius+1e-6+256*DBL_EPSILON*fmax(1,scale)) return true;
        Vec3 support=vec3_sub(pb,pa);
        if (!step) {closest=support;continue;}
        Vec3 d=vec3_sub(support,closest);
        double norm=vec3_dot(d,d);
        if (!(norm>0)) return false;
        double t=fmin(1,-vec3_dot(closest,d)/norm);
        if (!(t>0)) return false;
        closest=vec3_add(closest,vec3_scale(d,t));
    }
    return false;
}

typedef struct {
    int primitive;
    const char *id;
    Vec3 lo,hi;
} GlassBound;

static bool glass_separation(const RuntimeScene3D *scene,GlassBound *items,int n,double aperture,
                             char *diag,size_t size) {
    if (!n) return true;
    RuntimeSceneAcceleration3DInstanceBounds *bounds=NULL;
    int count=0;
    if (!RuntimeSceneAcceleration3D_CaptureInstanceBounds(scene,&bounds,&count,NULL)) {
        snprintf(diag,size,"cannot allocate glass bounds for %d meshes",n);
        return false;
    }
    bool valid=true;
    for (int i=0;i<n;++i) {
        int k=0;
        while (k<count && bounds[k].primitiveIndex!=items[i].primitive) ++k;
        if (k==count || !(vec3_length(vec3_sub(bounds[k].max,bounds[k].min))>0)) {
            snprintf(diag,size,"missing glass bounds for %s, use a static closed mesh",items[i].id);
            valid=false;
            break;
        }
        items[i].lo=bounds[k].min;
        items[i].hi=bounds[k].max;
    }
    RuntimeSceneAcceleration3D_FreeInstanceIdentityMaps(bounds,count);
    free(bounds);
    if (!valid) return false;
    size_t budget=16000000;
    for (int i=0;i<n;++i) {
        GlassBound a=items[i];
        Vec3 eye=scene->camera.position;
        double margin=.5*aperture+1e-6;
        Vec3 center=vec3_scale(vec3_add(a.lo,a.hi),.5);
        if (eye.x>=a.lo.x-margin && eye.x<=a.hi.x+margin &&
            eye.y>=a.lo.y-margin && eye.y<=a.hi.y+margin &&
            eye.z>=a.lo.z-margin && eye.z<=a.hi.z+margin &&
            !separated_meshes(scene,a.primitive,-1,vec3_sub(eye,center),.5*aperture,&budget)) {
            snprintf(diag,size,"move camera aperture outside glass %s bounds or simplify mesh (%s)",
                     a.id,budget?"no separating plane":"triangle budget reached");
            return false;
        }
        for (int j=0;j<i;++j) {
            GlassBound b=items[j];
            double gap=fmax(fmax(a.lo.x-b.hi.x,b.lo.x-a.hi.x),
                fmax(fmax(a.lo.y-b.hi.y,b.lo.y-a.hi.y),fmax(a.lo.z-b.hi.z,b.lo.z-a.hi.z)));
            Vec3 direction=vec3_sub(center,vec3_scale(vec3_add(b.lo,b.hi),.5));
            if (!(gap>1e-6) && !separated_meshes(scene,b.primitive,a.primitive,direction,0,&budget)) {
                snprintf(diag,size,"glass %s and %s require proven separation > 1e-6 m (%s), "
                         "increase gap or simplify meshes for inspection",b.id,a.id,
                         budget?"no separating plane":"triangle budget reached");
                return false;
            }
        }
    }
    return true;
}
#endif
