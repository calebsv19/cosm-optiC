/* Bounded deterministic continuations for the native Direct Light inspection pass. */
#include "runtime_studio_preview.h"
#include "runtime_glass_bounds.h"
#include "import/runtime_mesh_asset_loader.h"
#include "render/runtime_camera_dielectric_3d.h"
#include "render/runtime_spectral_film.h"
#include "render/runtime_render_trace_cost_ledger_3d.h"

#include "config/config_manager.h"
#include "editor/scene_editor_material_face_placement.h"
#include "editor/scene_editor_material_stack.h"
#include "render/runtime_material_authored_texture_3d.h"
#include "render/runtime_surface_graph.h"
#include "render/runtime_surface_sampling.h"
#include "render/runtime_surface_mapping.h"

/* Only explicitly selected closed shells with a constant glass material.
 * Check the evaluated vertices, orientation, angular coverage and facet
 * error, not an asset label, collision shape or preview bounding sphere. */
static bool matches_sphere(const RuntimeScene3D *scene,int index) {
    const RuntimePrimitive3D *p=&scene->primitives[index];
    int obj=p->source.sceneObjectIndex;
    Vec3 scale=p->shape.meshTransform.scale,center=studio_sphere_center(p);
    double r=studio_sphere_radius(scene,index);
    if (!p->shape.meshTransform.valid || !(scale.x>0 && scale.x==scale.y && scale.x==scale.z) ||
        !(r>=1e-4 && r<=1e5 && vec3_length(center)<r*1e8) ||
        obj<0 || obj>=sceneSettings.objectCount || p->source.materialInstancePlusOne ||
        sceneSettings.sceneObjects[obj].textureId || sceneSettings.sceneObjects[obj].textureStrength>0 ||
        RuntimeSurfaceGraphActive(obj) || RuntimeSurfaceSamplingActive(obj) || RuntimeSurfaceMappingActive(obj) ||
        SceneEditorMaterialStackHasObjectStack(obj) || SceneEditorMaterialFacePlacementObjectHasActiveTextureOverride(obj) ||
        RuntimeMaterialAuthoredTextureGetBinding(obj,NULL,0,NULL,0,NULL)) return false;
    double angle=0;
    for (int j=0;j<scene->triangleMesh.triangleCount;++j) {
        const RuntimeTriangle3D *t=&scene->triangleMesh.triangles[j];
        if (t->primitiveIndex!=index) continue;
        if (t->hasRegionMaterial || t->hasRegionAuthoredMaterial || t->hasProceduralSurfaceMaterial ||
            t->proceduralSolidMaterialRuntimeProgram) return false;
        Vec3 a=vec3_scale(vec3_sub(t->p0,center),1/r);
        Vec3 b=vec3_scale(vec3_sub(t->p1,center),1/r);
        Vec3 c=vec3_scale(vec3_sub(t->p2,center),1/r);
        if (!(fabs(vec3_length(a)-1)<1e-6 && fabs(vec3_length(b)-1)<1e-6 &&
              fabs(vec3_length(c)-1)<1e-6)) return false;
        Vec3 cross=vec3_cross(vec3_sub(b,a),vec3_sub(c,a));
        double area=vec3_length(cross),det=vec3_dot(a,cross);
        if (!(area>0 && det>=.99*area)) return false;
        angle+=2*atan2(det,1+vec3_dot(a,b)+vec3_dot(b,c)+vec3_dot(c,a));
    }
    return fabs(angle-4*acos(-1))<1e-5;
}

bool RuntimeStudioPreview_Admit(const RuntimeScene3D *scene,char *diag,size_t size) {
    GlassBound glass[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_INSTANCES];
    int n=0;
    const RuntimeStudioEnvironment *env=&scene->studioEnvironment;
    for (int j=0;j<env->receiverCount;++j) {
        int matches=0;
        for (int i=0;i<scene->primitiveCount;++i) {
            const RuntimePrimitive3D *prim=&scene->primitives[i];
            if (strcmp(prim->source.objectId,env->ids[j])) continue;
            RuntimeMaterialPayload3D p;
            if (!RuntimeMaterialPayload3D_ResolveFromSceneObjectIndex(prim->source.sceneObjectIndex,&p) ||
                !p.valid || p.hasGlassTransportOverride || p.transparency>0) break;
            ++matches;
        }
        if (matches!=1) {
            snprintf(diag,size,"receivers: %s requires one opaque primitive",env->ids[j]);
            return false;
        }
    }
    if (scene->volume.enabled || scene->curveInstanceCount) {
        snprintf(diag,size,"remove attached volumes and curves for inspection or use ordinary Direct Light");
        return false;
    }
    for (int i=0;i<scene->primitiveCount;++i) {
        const RuntimePrimitive3D *prim=&scene->primitives[i];
        RuntimeMaterialPayload3D p;
        if (!RuntimeMaterialPayload3D_ResolveFromSceneObjectIndex(prim->source.sceneObjectIndex,&p) ||
            !p.valid || p.emissive>0) {
            snprintf(diag,size,"unsupported material or emissive geometry on %s, use opaque material and a scene light",prim->source.objectId);
            return false;
        }
        if (prim->kind==RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH && prim->shape.meshTransform.studioRadius>0 &&
            (!p.hasGlassTransportOverride || !matches_sphere(scene,i))) {
            snprintf(diag,size,"studio_spheres: %s needs uniform positive scale, a pivot-centered round shell "
                     "of the requested local radius and plain glass. Omit its entry for mesh tracing",
                     prim->source.objectId);
            return false;
        }
        if (!p.hasGlassTransportOverride && !(p.transparency>0)) continue;
        if (prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH ||
            !RuntimeSpectralFilm_IsClosedMesh(prim->source.objectId) || !p.hasGlassTransportOverride ||
            p.thinWalled || p.transparency!=1 || p.bsdf.roughness!=0 || !(p.opticalIor>1)) {
            snprintf(diag,size,"%s needs a closed mesh with explicit solid glass, IOR > 1, roughness 0 and transmission 1",
                     prim->source.objectId);
            return false;
        }
        if (n>=RAY_TRACING_RUNTIME_MESH_ASSET_MAX_INSTANCES) {
            snprintf(diag,size,"glass %s exceeds native mesh instance capacity, split the scene",prim->source.objectId);
            return false;
        }
        glass[n++]=(GlassBound){.primitive=i,.id=prim->source.objectId};
    }
    return glass_separation(scene,glass,n,0,diag,size);
}

typedef struct {
    const RuntimeScene3D *scene;
    const RuntimeNative3DSamplingContext *sampling;
    RuntimeNative3DRenderStats *stats;
    int remaining;
    bool bounced;
} Preview;

static Vec3 product(Vec3 a,Vec3 b) {return vec3(a.x*b.x,a.y*b.y,a.z*b.z);}
static double peak(Vec3 c) {return fmax(c.x,fmax(c.y,c.z));}

/* Distant white cards are a preview cue only. They do not illuminate receivers. */
static double soft_card(double x,double y) {
    double r=fmax(fabs(x),fabs(y));
    if (r>=1.15) return 0;
    if (r<=.85) return 1;
    double t=(1.15-r)/.3;
    return t*t*(3-2*t);
}

Vec3 RuntimeStudioPreview_Sky(const RuntimeStudioEnvironment *env,Vec3 direction) {
    double t=fmin(1,fmax(0,.5+.5*direction.z));
    return vec3_add(vec3_scale(env->lower,1-t),vec3_scale(env->upper,t));
}

typedef enum { GLASS_EXIT, GLASS_REFLECTION, RECEIVER_REFLECTION } Escape;

static Vec3 authored_background(const RuntimeScene3D *scene,Vec3 d,Escape event) {
    const RuntimeStudioEnvironment *env=&scene->studioEnvironment;
    Vec3 sky=RuntimeStudioPreview_Sky(env,d);
    double gain=scene->studioCardGain*(event==GLASS_EXIT?env->transmission:env->reflection);
    if (event==RECEIVER_REFLECTION) gain*=env->receiverCards;
    if (gain==0) return sky;
    for (int i=0;i<env->count;++i) {
        const RuntimeStudioCard *card=&env->cards[i];
        double z=vec3_dot(d,card->axis);
        if (z<=1e-12) continue;
        double x=fabs(vec3_dot(d,card->horizontal))/z;
        double y=fabs(vec3_dot(d,card->vertical))/z;
        if (x>=1 || y>=1) continue;
        double radius=card->ellipse?sqrt(x*x+y*y):fmax(x,y);
        if (radius>=1) continue;
        double t=fmin(1,(1-radius)/card->feather);
        sky=vec3_add(sky,vec3_scale(card->radiance,gain*t*t*(3-2*t)));
    }
    return sky;
}

static Vec3 background(const RuntimeScene3D *scene,Vec3 d,Escape event) {
    if (scene->studioEnvironment.enabled) return authored_background(scene,d,event);
    Vec3 c;
    RuntimeEnvironment3D_EvaluateBackgroundRGB(&scene->environment,d,&c.x,&c.y,&c.z);
    double roof=d.z>0 ? soft_card(d.x/(.72*d.z),(d.y/d.z-.42)/.23) : 0;
    double side=fabs(d.x);
    double strip=side>0 ? soft_card((d.y/side+.25)/.10,(d.z/side-.28)/.68) : 0;
    double gain=scene->studioCardGain*(roof*3+strip*2)*fmin(1,fmax(0,scene->light.intensity));
    return vec3_add(c,vec3(gain,gain,gain));
}

static Vec3 studio_interface(Preview *,const HitInfo3D *,const RuntimeMaterialPayload3D *,
                      Vec3,RuntimeCameraMedium3D,Vec3,int);

static Vec3 receiver_color(Preview *,const HitInfo3D *,Vec3,RuntimeCameraMedium3D,Vec3,int,Vec3);

static Vec3 follow(Preview *view,const HitInfo3D *hit,Vec3 direction,RuntimeCameraMedium3D medium,
                   Vec3 beta,int depth,Escape event) {
    Vec3 zero=vec3(0,0,0);
    if (!view->remaining || peak(beta)<.002) return zero;
    --view->remaining;
    ++view->stats->secondaryRayCount;
    RuntimeRenderTraceCostLedger3D_RecordRayAtDepth(event!=GLASS_EXIT ?
        RUNTIME_RENDER_TRACE_COST_RAY_REFLECTION_SPECULAR : RUNTIME_RENDER_TRACE_COST_RAY_TRANSMISSION, depth);
    Ray3D ray=RuntimeRay3D_MakeOffset(hit->position,HitInfo3D_OffsetNormal(hit),direction,1e-7);
    RuntimeLightEmitterTrace3DResult trace={0};
    if (!RuntimeLightEmitter3D_ResolveFirstHit(view->scene,&ray,1e-8,RUNTIME_RAY_3D_UNBOUNDED_SCENE_DISTANCE,&trace))
        return medium.count==1 ? product(beta,background(view->scene,direction,event)) : zero;
    ++view->stats->secondaryHitCount;
    HitInfo3D *next=&trace.geometryHitInfo;
    Vec3 attenuation;
    if (!RuntimeCausticPhotonMediumEntry3D_SegmentTransmittance(
            RuntimeCausticPhotonMediumStack3D_Top(&medium),trace.emitterWins?trace.emitterHitInfo.t:next->t,
            &attenuation)) return zero;
    beta=product(beta,attenuation);
    if (trace.emitterWins) return product(beta,RuntimeLightEmitter3D_RadianceRGB(&trace.emitterHitInfo));
    RuntimeMaterialPayload3D p;
    if (!RuntimeMaterialPayload3D_ResolveFromHit(next,&p)) return zero;
    if (p.hasGlassTransportOverride) return studio_interface(view,next,&p,direction,medium,beta,depth);
    RuntimeDirectLight3DResult r={0};
    if (!RuntimeDirectLight3D_ShadeHitWithPayload(view->scene,next,&p,view->sampling,&r)) return zero;
    runtime_native_3d_render_apply_ambient_hit_lighting(view->scene,next,&r.radianceR,&r.radianceG,
                                                       &r.radianceB,&r.radiance,&r.visible);
    Vec3 receiver=vec3(r.radianceR,r.radianceG,r.radianceB);
    if (view->scene->studioEnvironment.enabled) receiver=product(receiver,view->scene->studioEnvironment.receiver);
    if (p.transparency>0) return product(beta,receiver);
    return receiver_color(view,next,direction,medium,beta,depth,receiver);
}

/* Restore path-local eligibility across glass siblings. All branches share the ray budget. */
static Vec3 receiver_color(Preview *view,const HitInfo3D *hit,Vec3 incoming,
        RuntimeCameraMedium3D medium,Vec3 beta,int depth,Vec3 local) {
    Vec3 base=product(beta,local);
    const RuntimeStudioEnvironment *env=&view->scene->studioEnvironment;
    if (view->bounced || !env->receiverCount || depth>=8 || hit->primitiveIndex<0 ||
        hit->primitiveIndex>=view->scene->primitiveCount) return base;
    const char *id=view->scene->primitives[hit->primitiveIndex].source.objectId;
    double weight=0;
    for (int i=0;i<env->receiverCount;++i)
        if (!strcmp(id,env->ids[i])) weight=env->weights[i];
    if (!weight) return base;
    Vec3 normal=HitInfo3D_ShadingNormalForReflection(hit,vec3_scale(incoming,-1));
    Vec3 out=vec3_normalize(vec3_sub(incoming,vec3_scale(normal,2*vec3_dot(incoming,normal))));
    Vec3 ng=HitInfo3D_OffsetNormal(hit);
    if (vec3_dot(out,ng)*vec3_dot(incoming,ng)>=0)
        out=vec3_normalize(vec3_sub(incoming,vec3_scale(ng,2*vec3_dot(incoming,ng))));
    view->bounced=true;
    Vec3 reflection=follow(view,hit,out,medium,vec3_scale(beta,weight),depth+1,RECEIVER_REFLECTION);
    view->bounced=false;
    return vec3_add(vec3_scale(base,1-weight),reflection);
}

static Vec3 studio_interface(Preview *view,const HitInfo3D *hit,const RuntimeMaterialPayload3D *p,
                      Vec3 incoming,RuntimeCameraMedium3D medium,Vec3 beta,int depth) {
    Vec3 total=vec3(0,0,0);
    RuntimeDielectricTransport3D event;
    if (depth>=8 || !RuntimeCameraDielectric3D_Resolve(&medium,p,hit,incoming,&event)) return total;
    double f=event.totalInternalReflection?1:event.fresnel;
    /* Visit transmission first so dim internal branches cannot exhaust the
     * per-sample ray budget before the principal image has been resolved. */
    if (event.hasRefraction && f<1) {
        RuntimeCameraMedium3D next=medium;
        if (RuntimeCameraMedium3D_Transmit(&next,p,hit,&event)) {
            Vec3 weight=vec3_scale(beta,(1-f)*RuntimeCameraDielectric3D_RadianceScale(p,&event));
            if (p->hasGlassInterfaceTintOverride)
                weight=product(weight,vec3(p->glassInterfaceTintR,p->glassInterfaceTintG,p->glassInterfaceTintB));
            total=follow(view,hit,event.refractionDir,next,weight,depth+1,GLASS_EXIT);
        }
    }
    return vec3_add(total,follow(view,hit,event.reflectionDir,medium,vec3_scale(beta,f),depth+1,GLASS_REFLECTION));
}

Vec3 RuntimeStudioPreview_Shade(const RuntimeScene3D *scene,const RuntimePrimaryHit3DResult *primary,
    const RuntimeMaterialPayload3D *payload,const RuntimeNative3DSamplingContext *sampling,
    RuntimeNative3DRenderStats *stats,Vec3 local) {
    Preview view={scene,sampling,stats,20,false};
    RuntimeCameraMedium3D medium;
    RuntimeCameraMedium3D_Init(&medium);
    if (!payload->hasGlassTransportOverride)
        return receiver_color(&view,&primary->hitInfo,primary->primaryRay.direction,medium,vec3(1,1,1),0,local);
    return studio_interface(&view,&primary->hitInfo,payload,primary->primaryRay.direction,medium,vec3(1,1,1),0);
}
