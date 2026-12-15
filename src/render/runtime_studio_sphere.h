#ifndef RUNTIME_STUDIO_SPHERE_H
#define RUNTIME_STUDIO_SPHERE_H
#include "render/runtime_ray_3d.h"
#include <math.h>

/* Local inspection only. The radius is about the evaluated mesh pivot.
 * The original triangles are retained for every non-preview consumer. */
static inline double studio_sphere_radius(const RuntimeScene3D *scene,int i) {
    if (!scene->studioGlassPreview || i<0 || i>=scene->primitiveCount) return 0;
    const RuntimePrimitive3D *p=&scene->primitives[i];
    return p->kind==RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH && p->shape.meshTransform.studioRadius>0
        ? p->shape.meshTransform.studioRadius*p->shape.meshTransform.scale.x : 0;
}

static inline Vec3 studio_sphere_center(const RuntimePrimitive3D *p) {
    return vec3_add(p->shape.meshTransform.position,p->shape.meshTransform.pivotScaled);
}

/* Use the closest point on the line to avoid cancellation in b*b-a*c
 * for long rays. Select the first root inside the original world interval. */
static inline bool studio_sphere_hit(const RuntimePrimitive3D *p,int i,double radius,const Ray3D *ray,
                                     double t_min,double t_max,HitInfo3D *hit) {
    Vec3 d=ray->direction, relative=vec3_sub(ray->origin,studio_sphere_center(p));
    double a=vec3_dot(d,d);
    if (!(a>0 && radius>0) || !isfinite(a)) return false;
    double mid=-vec3_dot(relative,d)/a;
    Vec3 closest=vec3(fma(mid,d.x,relative.x),fma(mid,d.y,relative.y),fma(mid,d.z,relative.z));
    double square=fma(radius,radius,-vec3_dot(closest,closest));
    if (!(square>=0)) return false;
    double delta=sqrt(square/a);
    double t=mid-delta;
    bool entering=t>=t_min;
    if (!entering) t=mid+delta;
    if (!(t>=t_min && t<=t_max && isfinite(t))) return false;
    Vec3 radial=vec3_add(closest,vec3_scale(d,entering?-delta:delta));
    Vec3 normal=vec3_scale(radial,(entering?1.0:-1.0)/radius);
    HitInfo3D_Reset(hit);
    hit->t=t;
    hit->position=vec3_add(studio_sphere_center(p),radial);
    hit->geometricNormal=hit->shadingNormal=hit->normal=normal;
    hit->hasBoundaryOrientation=true;
    hit->boundaryEntering=entering;
    hit->primitiveIndex=i;
    hit->source=p->source;
    hit->sceneObjectIndex=p->source.sceneObjectIndex;
    return true;
}
#endif
