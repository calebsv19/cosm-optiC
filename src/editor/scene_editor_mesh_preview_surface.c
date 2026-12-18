#include "editor/scene_editor_event_planner.h"
#include "editor/scene_editor_material_perf.h"
#include "render/runtime_surface_graph.h"
#include "editor/scene_editor_material_stack.h"
#include "editor/scene_editor_surface_mapping_cache.h"
#include "render/runtime_surface_mapping.h"
#include "render/runtime_surface_sampling.h"
#include "render/runtime_material_payload_3d.h"
#include "render/runtime_material_authored_texture_3d.h"
#include "editor/scene_editor_material_face_placement.h"
#include "editor/scene_editor_viewport_material.h"
#include "editor/scene_editor_document.h"
#include <stddef.h>
#include "editor/scene_editor_object_transform_preview.h"
#include "editor/scene_editor_object_move_gizmo.h"
#include "editor/scene_editor_mesh_preview_surface.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "config/config_manager.h"
#include "core_time.h"
#include "editor/editor_mode_router.h"
#include "editor/scene_editor_mesh_preview_outline.h"
#include "editor/scene_editor_mesh_preview_shading.h"
#include "editor/scene_editor_mesh_preview_store.h"
#include "editor/scene_editor_primitive_preview_geometry.h"
#include "import/runtime_mesh_asset_loader.h"
#include "vk_renderer.h"

#define SCENE_EDITOR_MESH_SURFACE_INTERACTIVE_SCALE 0.75
#define SCENE_EDITOR_MESH_SURFACE_SETTLED_SCALE 1.00
#define SCENE_EDITOR_MESH_SURFACE_SETTLE_NS UINT64_C(150000000)

typedef struct SceneEditorMeshSurfacePoint3 {
    double x;
    double y;
    double z;
} SceneEditorMeshSurfacePoint3;

typedef struct SceneEditorMeshSurfaceVertex {
    double x;
    double y;
    double depth;
} SceneEditorMeshSurfaceVertex;

typedef struct SceneEditorMeshSurfaceCache {
    VkRenderer* renderer;
    VkRendererTexture texture;
    bool texture_valid;
    uint8_t* rgba;
    double* depth;
    int* owner;
    int width;
    int height;
    uint64_t signature;
    bool signature_valid;
    CoreTimeNs changed_at;
    bool rendered_interactive;
    bool pixels_valid;
    SceneEditorMeshPreviewFrameStats stats;
} SceneEditorMeshSurfaceCache;

static SceneEditorMeshSurfaceCache g_surface;
#include "scene_editor_visible_material.inc"

static uint64_t scene_editor_mesh_surface_hash(uint64_t hash,
                                               const void* bytes,
                                               size_t size) {
    const uint8_t* data = (const uint8_t*)bytes;
    for (size_t i = 0u; i < size; ++i) {
        hash ^= (uint64_t)data[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static bool scene_editor_mesh_surface_visible(int active_mode,
                                              int selected_object_index,
                                              int scene_object_index) {
    (void)active_mode; (void)selected_object_index;
    return scene_object_index>=0;
}

static uint64_t scene_editor_mesh_surface_signature(
    const SceneEditorDigestOverlayProjector* projector,
    int active_mode,
    int selected_object_index,
    SceneEditorMeshDisplayMode mode) {
    RuntimeSceneBridge3DPrimitiveSeedState seeds = {0};
    uint64_t hash = UINT64_C(1469598103934665603);
    uint64_t event_stamp=SceneEditorEventPlannerGeometryStamp();hash=scene_editor_mesh_surface_hash(hash,&event_stamp,sizeof(event_stamp));
    hash = scene_editor_mesh_surface_hash(hash, projector, sizeof(*projector));
    hash = scene_editor_mesh_surface_hash(hash, &active_mode, sizeof(active_mode));
    hash = scene_editor_mesh_surface_hash(hash, &selected_object_index,
                                          sizeof(selected_object_index));
    hash = scene_editor_mesh_surface_hash(hash, &mode, sizeof(mode));
    if(mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL) {
        unsigned long long revisions[]={SceneEditorDocumentRevision(),RuntimeSurfaceMappingRevision(),
            RuntimeMaterialAuthoredTextureRevision(),SceneEditorMaterialFacePlacementRevision()};
        hash=scene_editor_mesh_surface_hash(hash,revisions,sizeof(revisions));
        for(int i=0;i<sceneSettings.objectCount;++i) {
            const SceneObject* object=&sceneSettings.sceneObjects[i];
            hash=scene_editor_mesh_surface_hash(hash,&object->color,offsetof(SceneObject,dirty)-offsetof(SceneObject,color));
            RuntimeMaterialTextureStack stack={0};
            if(SceneEditorMaterialStackGetEffectiveObjectStack(object,i,&stack))
                hash=scene_editor_mesh_surface_hash(hash,&stack,sizeof(stack));
        }
    }
    SceneEditorDocumentTransform original,preview;
    if (SceneEditorObjectTransformPreview(selected_object_index,&original,&preview))
        hash=scene_editor_mesh_surface_hash(hash,&preview,sizeof(preview));
    runtime_scene_bridge_get_last_3d_primitive_seed_state(&seeds);
    hash = scene_editor_mesh_surface_hash(hash, &seeds.valid, sizeof(seeds.valid));
    hash = scene_editor_mesh_surface_hash(hash,
                                          &seeds.primitive_count,
                                          sizeof(seeds.primitive_count));
    for (int i = 0; seeds.valid && i < seeds.primitive_count; ++i) {
        RuntimeSceneBridgePrimitiveSeed evaluated;
        SceneEditorObjectTransformPreviewPrimitive(&seeds.primitives[i],&evaluated);
        hash = scene_editor_mesh_surface_hash(hash,&evaluated,sizeof(evaluated));
        hash = scene_editor_mesh_surface_hash(hash,
                                              &seeds.primitives[i],
                                              sizeof(seeds.primitives[i]));
        if (seeds.primitives[i].scene_object_index >= 0 &&
            seeds.primitives[i].scene_object_index < sceneSettings.objectCount) {
            hash = scene_editor_mesh_surface_hash(
                hash,
                &sceneSettings.sceneObjects[seeds.primitives[i].scene_object_index].color,
                sizeof(sceneSettings.sceneObjects[seeds.primitives[i].scene_object_index].color));
        }
    }
    for (int i = 0; i < SceneEditorMeshPreviewStoreInstanceCount(); ++i) {
        const RayTracingRuntimeMeshAssetInstance* instance =
            SceneEditorMeshPreviewStoreGetInstance(i);
        const CoreMeshPreviewLodMesh* lod = instance
                                                ? SceneEditorMeshPreviewStoreGet(
                                                      instance->asset_index)
                                                : NULL;
        if (!instance || !lod ||
            !scene_editor_mesh_surface_visible(active_mode,
                                               selected_object_index,
                                               instance->scene_object_index)) {
            continue;
        }
        /* Cache the geometry actually drawn, including timeline evaluation.
         * Equal poses (holds/paused playback) still reuse the surface. */
        RayTracingRuntimeMeshAssetInstance evaluated;
        SceneEditorObjectTransformPreviewMesh(instance,&evaluated);
        hash = scene_editor_mesh_surface_hash(hash, &evaluated, sizeof(evaluated));
        uint64_t generation=SceneEditorWeatherGeneration();
        hash = scene_editor_mesh_surface_hash(hash,&generation,sizeof(generation));
        hash = scene_editor_mesh_surface_hash(hash, &lod->vertex_count,
                                              sizeof(lod->vertex_count));
        hash = scene_editor_mesh_surface_hash(hash, &lod->triangle_count,
                                              sizeof(lod->triangle_count));
        if (instance->scene_object_index >= 0 &&
            instance->scene_object_index < sceneSettings.objectCount) {
            hash = scene_editor_mesh_surface_hash(
                hash,
                &sceneSettings.sceneObjects[instance->scene_object_index].color,
                sizeof(sceneSettings.sceneObjects[instance->scene_object_index].color));
        }
    }
    return hash;
}

static SceneEditorMeshSurfacePoint3 scene_editor_mesh_surface_rotate(
    SceneEditorMeshSurfacePoint3 point,
    const RayTracingRuntimeMeshAssetInstance* instance) {
    const double cx = cos(instance->rotation_x);
    const double sx = sin(instance->rotation_x);
    const double cy = cos(instance->rotation_y);
    const double sy = sin(instance->rotation_y);
    const double cz = cos(instance->rotation_z);
    const double sz = sin(instance->rotation_z);
    double value = point.y * cx - point.z * sx;
    point.z = point.y * sx + point.z * cx;
    point.y = value;
    value = point.x * cy + point.z * sy;
    point.z = -point.x * sy + point.z * cy;
    point.x = value;
    value = point.x * cz - point.y * sz;
    point.y = point.x * sz + point.y * cz;
    point.x = value;
    return point;
}

static SceneEditorMeshSurfacePoint3 scene_editor_mesh_surface_world(
    CoreObjectVec3 local,
    const CoreMeshAssetRuntimeContract* contract,
    const RayTracingRuntimeMeshAssetInstance* instance) {
    double source[]={local.x,local.y,local.z},world[3];
    if(SceneEditorEventPlannerWorldPoint(instance->object_id,source,world))return (SceneEditorMeshSurfacePoint3){world[0],world[1],world[2]};
    SceneEditorMeshSurfacePoint3 pivot = {0.0, 0.0, 0.0};
    SceneEditorMeshSurfacePoint3 point;
    if (instance->rotation_pivot_policy == RAY_TRACING_RUNTIME_MESH_ROTATION_PIVOT_CUSTOM) {
        pivot = (SceneEditorMeshSurfacePoint3){instance->rotation_pivot_x * instance->scale_x,
                                               instance->rotation_pivot_y * instance->scale_y,
                                               instance->rotation_pivot_z * instance->scale_z};
    } else if (instance->rotation_pivot_policy ==
               RAY_TRACING_RUNTIME_MESH_ROTATION_PIVOT_BOUNDS_CENTER) {
        pivot = (SceneEditorMeshSurfacePoint3){
            (contract->local_bounds.min.x + contract->local_bounds.max.x) *
                0.5 * instance->scale_x,
            (contract->local_bounds.min.y + contract->local_bounds.max.y) *
                0.5 * instance->scale_y,
            (contract->local_bounds.min.z + contract->local_bounds.max.z) *
                0.5 * instance->scale_z};
    }
    point = (SceneEditorMeshSurfacePoint3){local.x * instance->scale_x - pivot.x,
                                           local.y * instance->scale_y - pivot.y,
                                           local.z * instance->scale_z - pivot.z};
    point = scene_editor_mesh_surface_rotate(point, instance);
    point.x += pivot.x + instance->position_x;
    point.y += pivot.y + instance->position_y;
    point.z += pivot.z + instance->position_z;
    return point;
}

static SceneEditorMeshPreviewShadeNormal scene_editor_mesh_surface_world_normal(
    CoreObjectVec3 local,
    const RayTracingRuntimeMeshAssetInstance* instance) {
    double source[]={local.x,local.y,local.z},world[3];
    if(instance&&SceneEditorEventPlannerWorldDirection(instance->object_id,source,world))return (SceneEditorMeshPreviewShadeNormal){world[0],world[1],world[2]};
    SceneEditorMeshSurfacePoint3 normal = {local.x, local.y, local.z};
    if (!instance) return (SceneEditorMeshPreviewShadeNormal){normal.x, normal.y, normal.z};
    if (fabs(instance->scale_x) > 1e-12) normal.x /= instance->scale_x;
    if (fabs(instance->scale_y) > 1e-12) normal.y /= instance->scale_y;
    if (fabs(instance->scale_z) > 1e-12) normal.z /= instance->scale_z;
    normal = scene_editor_mesh_surface_rotate(normal, instance);
    return (SceneEditorMeshPreviewShadeNormal){normal.x, normal.y, normal.z};
}

static double scene_editor_mesh_surface_depth(
    const SceneEditorDigestOverlayProjector* projector,
    SceneEditorMeshSurfacePoint3 point) {
    return SceneEditorDigestOverlayViewDepth(projector, point.x, point.y, point.z);
}

static bool scene_editor_mesh_surface_project(
    const SceneEditorDigestOverlayProjector* projector,
    SceneEditorMeshSurfacePoint3 world,
    double scale,
    SceneEditorMeshSurfaceVertex* out) {
    double x = 0.0;
    double y = 0.0;
    if (!out || !SceneEditorDigestOverlayProjectPointF(projector,
                                                        world.x,
                                                        world.y,
                                                        world.z,
                                                        &x,
                                                        &y)) {
        return false;
    }
    *out = (SceneEditorMeshSurfaceVertex){
        (x - (double)projector->viewport.x) * scale,
        (y - (double)projector->viewport.y) * scale,
        scene_editor_mesh_surface_depth(projector, world)};
    return true;
}

/* Cleared per instance/raster: this bounds scratch memory independently of asset
 * size and cannot outlive an object transform, projector or LOD. Collisions
 * recompute the original arithmetic; seam/corner normals are never cached here. */
#define SCENE_EDITOR_VERTEX_CACHE_ENTRIES 4096u
typedef struct SceneEditorMeshSurfaceVertexCacheEntry {
    SceneEditorMeshSurfacePoint3 world;
    SceneEditorMeshSurfaceVertex screen;
    uint32_t index;
    bool valid, projected;
} SceneEditorMeshSurfaceVertexCacheEntry;
static bool scene_editor_mesh_surface_cached_vertex(
    SceneEditorMeshSurfaceVertexCacheEntry *cache,uint32_t index,
    const CoreMeshPreviewLodMesh *lod,const CoreMeshAssetRuntimeContract *contract,
    const RayTracingRuntimeMeshAssetInstance *instance,
    const SceneEditorDigestOverlayProjector *projector,double scale,
    SceneEditorMeshSurfacePoint3 *world,SceneEditorMeshSurfaceVertex *screen) {
    if(!cache){*world=scene_editor_mesh_surface_world(lod->vertices[index],contract,instance);
        return scene_editor_mesh_surface_project(projector,*world,scale,screen);}
    SceneEditorMeshSurfaceVertexCacheEntry *entry=&cache[index&(SCENE_EDITOR_VERTEX_CACHE_ENTRIES-1)];
    if(!entry->valid || entry->index!=index){
        entry->world=scene_editor_mesh_surface_world(lod->vertices[index],contract,instance);
        entry->projected=scene_editor_mesh_surface_project(projector,entry->world,scale,&entry->screen);
        entry->index=index;entry->valid=true;
    }
    *world=entry->world;if(entry->projected)*screen=entry->screen;return entry->projected;
}

static double scene_editor_mesh_surface_edge(double ax,
                                             double ay,
                                             double bx,
                                             double by,
                                             double px,
                                             double py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static SceneEditorMeshPreviewShadeNormal scene_editor_mesh_surface_normal(
    SceneEditorMeshSurfacePoint3 a,
    SceneEditorMeshSurfacePoint3 b,
    SceneEditorMeshSurfacePoint3 c) {
    const SceneEditorMeshSurfacePoint3 ab = {b.x - a.x, b.y - a.y, b.z - a.z};
    const SceneEditorMeshSurfacePoint3 ac = {c.x - a.x, c.y - a.y, c.z - a.z};
    return (SceneEditorMeshPreviewShadeNormal){ab.y * ac.z - ab.z * ac.y,
                                               ab.z * ac.x - ab.x * ac.z,
                                               ab.x * ac.y - ab.y * ac.x};
}

static SDL_Color scene_editor_mesh_surface_base_color(SceneEditorMeshDisplayMode mode,
                                                       int scene_object_index) {
    int packed = 0x7396b8;
    if (mode == SCENE_EDITOR_MESH_DISPLAY_SOLID) {
        return (SDL_Color){104u, 166u, 218u, 255u};
    }
    if (scene_object_index >= 0 && scene_object_index < sceneSettings.objectCount) {
        packed = sceneSettings.sceneObjects[scene_object_index].color;
    }
    return (SDL_Color){(Uint8)((packed >> 16) & 0xff),
                       (Uint8)((packed >> 8) & 0xff),
                       (Uint8)(packed & 0xff),
                       255u};
}

/* Stable object-space box projection for mesh assets without authored UVs.
 * Choose the projection once per face, never from the changing camera. */
static void material_uv(SceneEditorMeshSurfacePoint3 p,SceneEditorMeshPreviewShadeNormal normal,double* u,double* v) {
    if(fabs(normal.z)>=fabs(normal.x) && fabs(normal.z)>=fabs(normal.y)) {*u=p.x;*v=p.y;}
    else if(fabs(normal.y)>=fabs(normal.x)) {*u=p.x;*v=p.z;}
    else {*u=p.y;*v=p.z;}
}
static SceneEditorMeshPreviewShadeNormal material_view(const SceneEditorDigestOverlayProjector* p) {
    return (SceneEditorMeshPreviewShadeNormal){sin(p->pitch_rad)*sin(p->yaw_rad),sin(p->pitch_rad)*cos(p->yaw_rad),cos(p->pitch_rad)};
}
static SceneEditorMeshSurfacePoint3 mesh_local(CoreObjectVec3 p,const CoreMeshAssetRuntimeContract* c) {
    return (SceneEditorMeshSurfacePoint3){
        (p.x-c->local_bounds.min.x)/fmax(c->local_bounds.max.x-c->local_bounds.min.x,1e-9),
        (p.y-c->local_bounds.min.y)/fmax(c->local_bounds.max.y-c->local_bounds.min.y,1e-9),
        (p.z-c->local_bounds.min.z)/fmax(c->local_bounds.max.z-c->local_bounds.min.z,1e-9)};
}

static void scene_editor_primitive_surface_rasterize_triangle(
    const SceneEditorDigestOverlayProjector* projector,
    const SceneEditorPrimitivePreviewTriangle* triangle,
    int scene_object_index,
    const RuntimeSceneBridgePrimitiveSeed* primitive,
    const SceneEditorViewportMaterial* material,
    SceneEditorMeshDisplayMode mode,
    double scale,
    SceneEditorMeshPreviewFrameStats* stats) {
    const SDL_Color base = scene_editor_mesh_surface_base_color(mode, scene_object_index);
    const SceneEditorMeshSurfacePoint3 wa = {triangle->a.x, triangle->a.y, triangle->a.z};
    const SceneEditorMeshSurfacePoint3 wb = {triangle->b.x, triangle->b.y, triangle->b.z};
    const SceneEditorMeshSurfacePoint3 wc = {triangle->c.x, triangle->c.y, triangle->c.z};
    SceneEditorMeshSurfaceVertex a;
    SceneEditorMeshSurfaceVertex b;
    SceneEditorMeshSurfaceVertex c;
    SceneEditorMeshPreviewShadeNormal normal;
    double area = 0.0;
    int min_x = 0;
    int max_x = 0;
    int min_y = 0;
    int max_y = 0;

    if (!projector || !triangle || !stats ||
        !scene_editor_mesh_surface_project(projector, wa, scale, &a) ||
        !scene_editor_mesh_surface_project(projector, wb, scale, &b) ||
        !scene_editor_mesh_surface_project(projector, wc, scale, &c)) {
        return;
    }
    area = scene_editor_mesh_surface_edge(a.x, a.y, b.x, b.y, c.x, c.y);
    if (!isfinite(area) || fabs(area) <= 1e-8) return;
    min_x = (int)floor(fmin(a.x, fmin(b.x, c.x)));
    max_x = (int)ceil(fmax(a.x, fmax(b.x, c.x)));
    min_y = (int)floor(fmin(a.y, fmin(b.y, c.y)));
    max_y = (int)ceil(fmax(a.y, fmax(b.y, c.y)));
    if (max_x < 0 || max_y < 0 || min_x >= g_surface.width || min_y >= g_surface.height) {
        return;
    }
    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x >= g_surface.width) max_x = g_surface.width - 1;
    if (max_y >= g_surface.height) max_y = g_surface.height - 1;
    normal = scene_editor_mesh_surface_normal(wa, wb, wc);
    double ua=0,va=0,ub=0,vb=0,uc=0,vc=0;
    SceneEditorMeshPreviewShadeNormal view=material_view(projector);
    bool direct = mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL &&
        (RuntimeSurfaceSamplingActive(scene_object_index) || RuntimeSurfaceGraphActive(scene_object_index));
    if(mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL && !direct) {
        int face=0;
        RuntimeSurfaceMaterialPrimitiveIslandForSeed(primitive,vec3(wa.x,wa.y,wa.z),vec3(normal.x,normal.y,normal.z),&face,&ua,&va);
        RuntimeSurfaceMaterialPrimitiveIslandForSeed(primitive,vec3(wb.x,wb.y,wb.z),vec3(normal.x,normal.y,normal.z),&face,&ub,&vb);
        RuntimeSurfaceMaterialPrimitiveIslandForSeed(primitive,vec3(wc.x,wc.y,wc.z),vec3(normal.x,normal.y,normal.z),&face,&uc,&vc);
        material=SceneEditorViewportMaterialPrepareFace(scene_object_index,face);
    }
    double wx[3]={(c.y-b.y)/area,(a.y-c.y)/area,(b.y-a.y)/area};
    double wy[3]={(b.x-c.x)/area,(c.x-a.x)/area,(a.x-b.x)/area};
    Vec3 dpdx=vec3(wx[0]*wa.x+wx[1]*wb.x+wx[2]*wc.x,wx[0]*wa.y+wx[1]*wb.y+wx[2]*wc.y,wx[0]*wa.z+wx[1]*wb.z+wx[2]*wc.z);
    Vec3 dpdy=vec3(wy[0]*wa.x+wy[1]*wb.x+wy[2]*wc.x,wy[0]*wa.y+wy[1]*wb.y+wy[2]*wc.y,wy[0]*wa.z+wy[1]*wb.z+wy[2]*wc.z);
    for (int y = min_y; y <= max_y; ++y) {
        for (int x = min_x; x <= max_x; ++x) {
            const double px = (double)x + 0.5;
            const double py = (double)y + 0.5;
            const double w0 = scene_editor_mesh_surface_edge(b.x, b.y, c.x, c.y, px, py) / area;
            const double w1 = scene_editor_mesh_surface_edge(c.x, c.y, a.x, a.y, px, py) / area;
            const double w2 = 1.0 - w0 - w1;
            const size_t pixel = (size_t)y * (size_t)g_surface.width + (size_t)x;
            double depth = 0.0;
            SDL_Color color;
            if (w0 < -1e-4 || w1 < -1e-4 || w2 < -1e-4) continue;
            depth = w0 * a.depth + w1 * b.depth + w2 * c.depth;
            if (!SceneEditorMeshPreviewDepthWins(depth, g_surface.depth[pixel])) continue;
            if(direct) {
                HitInfo3D hit;HitInfo3D_Reset(&hit);hit.sceneObjectIndex=scene_object_index;
                hit.position=vec3(w0*wa.x+w1*wb.x+w2*wc.x,w0*wa.y+w1*wb.y+w2*wc.y,w0*wa.z+w1*wb.z+w2*wc.z);
                hit.normal=hit.shadingNormal=hit.geometricNormal=vec3(normal.x,normal.y,normal.z);
                hit.hasPixelFootprint=true;hit.pixelDpDx=dpdx;hit.pixelDpDy=dpdy;
                RuntimeMaterialPayload3D p;
                if(RuntimeMaterialPayload3D_ResolveFromHit(&hit,&p)){
                    RuntimeMaterialSurfaceEval e;
                    RuntimeMaterialPayload3D_ToPreviewSample(&p,true,&e);
                    color=SceneEditorViewportMaterialShadeSample(&e,sceneSettings.sceneObjects[scene_object_index].emissiveStrength,normal,view);
                }else color=(SDL_Color){255,0,255,255};
            } else {
                color = material ? SceneEditorViewportMaterialShade(material,normal,view,w0*ua+w1*ub+w2*uc,w0*va+w1*vb+w2*vc)
                                 : SceneEditorMeshPreviewShadeColor(base, normal);
            }
            g_surface.depth[pixel] = depth;
            g_surface.owner[pixel] = scene_object_index;
            g_surface.rgba[pixel * 4u + 0u] = color.r;
            g_surface.rgba[pixel * 4u + 1u] = color.g;
            g_surface.rgba[pixel * 4u + 2u] = color.b;
            g_surface.rgba[pixel * 4u + 3u] = color.a;
        }
    }
    stats->rendered_triangles += 1u;
}

static void scene_editor_primitive_surface_rasterize(
    const SceneEditorDigestOverlayProjector* projector,
    const RuntimeSceneBridgePrimitiveSeed* primitive,
    SceneEditorMeshDisplayMode mode,
    double scale,
    SceneEditorMeshPreviewFrameStats* stats) {
    SceneEditorPrimitivePreviewTriangle
        triangles[SCENE_EDITOR_PRIMITIVE_PREVIEW_MAX_TRIANGLES];
    size_t triangle_count = 0u;
    if (!primitive || !stats ||
        !SceneEditorPrimitivePreviewBuildTriangles(primitive,
                                                   triangles,
                                                   &triangle_count)) {
        return;
    }
    const SceneEditorViewportMaterial* material=NULL;
    for (size_t i = 0u; i < triangle_count; ++i) {
        scene_editor_primitive_surface_rasterize_triangle(projector,
                                                          &triangles[i],
                                                          primitive->scene_object_index,
                                                          primitive, material,
                                                          mode,
                                                          scale,
                                                          stats);
    }
    stats->rendered_instances += 1;
}

/* Affine orthographic projection. Reject only if every corner of the
 * transformed asset bounds lies beyond the same padded screen edge. */
static bool detail_outside(const SceneEditorDigestOverlayProjector *projector,
        const RayTracingRuntimeMeshAssetInstance *instance,
        const CoreMeshAssetRuntimeContract *contract,double scale) {
    const CoreMeshAssetBounds3 b=contract->local_bounds;
    if(!(b.max.x>b.min.x || b.max.y>b.min.y || b.max.z>b.min.z))return false;
    unsigned mask=15;
    for(unsigned i=0;i<8 && mask;i++){
        CoreObjectVec3 corner={i&1?b.max.x:b.min.x,i&2?b.max.y:b.min.y,i&4?b.max.z:b.min.z};
        SceneEditorMeshSurfacePoint3 world=scene_editor_mesh_surface_world(corner,contract,instance);
        SceneEditorMeshSurfaceVertex v;
        if(!scene_editor_mesh_surface_project(projector,world,scale,&v))return false;
        mask&=(v.x < -2 ? 1u:0u) | (v.y < -2 ? 2u:0u) |
              (v.x>g_surface.width+2 ? 4u:0u) | (v.y>g_surface.height+2 ? 8u:0u);
    }
    return mask!=0;
}

static void scene_editor_mesh_surface_rasterize(
    const SceneEditorDigestOverlayProjector* projector,
    const RayTracingRuntimeMeshAssetInstance* instance,
    const CoreMeshAssetRuntimeContract* contract,
    const CoreMeshPreviewLodMesh* lod,
    SceneEditorMeshDisplayMode mode,
    double scale,
    bool interactive,
    VisibleFrame *visible,
    SceneEditorMeshPreviewFrameStats* stats) {
    const SDL_Color base = scene_editor_mesh_surface_base_color(
        mode,
        instance->scene_object_index);
    const CoreObjectVec3 *rest_vertices=SceneEditorWeatherRest(lod);
    const double *depths=NULL,*cuts=SceneEditorWeatherCuts(lod,&depths);
    bool direct_mapping=mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL && RuntimeSurfaceMappingNeedsMeshAttributes(instance->scene_object_index) && RuntimeSurfaceMappingPreviewSupported(instance->scene_object_index);
    bool unsupported_mapping=mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL && RuntimeSurfaceMappingActive(instance->scene_object_index) && !RuntimeSurfaceMappingPreviewSupported(instance->scene_object_index);
    const SceneEditorSurfaceMappingCache* mapped=mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL ? SceneEditorSurfaceMappingCachePrepare(instance->scene_object_index) : NULL;
    const SceneEditorViewportMaterial* material=mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL && !mapped && !unsupported_mapping && !direct_mapping ? SceneEditorViewportMaterialPrepare(instance->scene_object_index) : NULL;
    SceneEditorMeshPreviewShadeNormal view=material_view(projector);
    SceneEditorMeshSurfaceVertexCacheEntry *vertex_cache=calloc(
        SCENE_EDITOR_VERTEX_CACHE_ENTRIES,sizeof(*vertex_cache));
    for (size_t triangle = 0u; triangle < lod->triangle_count; ++triangle) {
        const uint32_t ia = lod->indices[triangle * 3u + 0u];
        const uint32_t ib = lod->indices[triangle * 3u + 1u];
        const uint32_t ic = lod->indices[triangle * 3u + 2u];
        SceneEditorMeshSurfacePoint3 wa;
        SceneEditorMeshSurfacePoint3 wb;
        SceneEditorMeshSurfacePoint3 wc;
        SceneEditorMeshSurfaceVertex a;
        SceneEditorMeshSurfaceVertex b;
        SceneEditorMeshSurfaceVertex c;
        SceneEditorMeshPreviewShadeNormal normal_a;
        SceneEditorMeshPreviewShadeNormal normal_b;
        SceneEditorMeshPreviewShadeNormal normal_c;
        SceneEditorMeshPreviewShadeNormal face_normal;
        double area = 0.0;
        int min_x = 0;
        int max_x = 0;
        int min_y = 0;
        int max_y = 0;
        SDL_Color color;
        if (ia >= lod->vertex_count || ib >= lod->vertex_count || ic >= lod->vertex_count) {
            continue;
        }
        if (!scene_editor_mesh_surface_cached_vertex(vertex_cache,ia,lod,contract,instance,projector,scale,&wa,&a) ||
            !scene_editor_mesh_surface_cached_vertex(vertex_cache,ib,lod,contract,instance,projector,scale,&wb,&b) ||
            !scene_editor_mesh_surface_cached_vertex(vertex_cache,ic,lod,contract,instance,projector,scale,&wc,&c)) {
            continue;
        }
        area = scene_editor_mesh_surface_edge(a.x, a.y, b.x, b.y, c.x, c.y);
        if (!isfinite(area) || fabs(area) <= 1e-8) continue;
        min_x = (int)floor(fmin(a.x, fmin(b.x, c.x)));
        max_x = (int)ceil(fmax(a.x, fmax(b.x, c.x)));
        min_y = (int)floor(fmin(a.y, fmin(b.y, c.y)));
        max_y = (int)ceil(fmax(a.y, fmax(b.y, c.y)));
        if (max_x < 0 || max_y < 0 || min_x >= g_surface.width || min_y >= g_surface.height) {
            continue;
        }
        if (min_x < 0) min_x = 0;
        if (min_y < 0) min_y = 0;
        if (max_x >= g_surface.width) max_x = g_surface.width - 1;
        if (max_y >= g_surface.height) max_y = g_surface.height - 1;
        /* Vertex normals and procedural UVs need only be evaluated once
         * the first sample survives both coverage and depth. Keep actual
         * displaced vertices for face normals even with rest mapping. */
        SceneEditorMeshSurfacePoint3 actual_a=wa,actual_b=wb,actual_c=wc;
        bool normals_ready=false;
        double ua=0,va=0,ub=0,vb=0,uc=0,vc=0;
        /* Keep projection, depth and normals on the displaced triangle.
         * Drive procedural graph sampling from its corresponding original face. */
        if (direct_mapping && rest_vertices) {
            wa=scene_editor_mesh_surface_world(rest_vertices[ia],contract,instance);
            wb=scene_editor_mesh_surface_world(rest_vertices[ib],contract,instance);
            wc=scene_editor_mesh_surface_world(rest_vertices[ic],contract,instance);
        }
        double wx[3]={(c.y-b.y)/area,(a.y-c.y)/area,(b.y-a.y)/area};
    double wy[3]={(b.x-c.x)/area,(c.x-a.x)/area,(a.x-b.x)/area};
    Vec3 dpdx=vec3(wx[0]*wa.x+wx[1]*wb.x+wx[2]*wc.x,wx[0]*wa.y+wx[1]*wb.y+wx[2]*wc.y,wx[0]*wa.z+wx[1]*wb.z+wx[2]*wc.z);
    Vec3 dpdy=vec3(wy[0]*wa.x+wy[1]*wb.x+wy[2]*wc.x,wy[0]*wa.y+wy[1]*wb.y+wy[2]*wc.y,wy[0]*wa.z+wy[1]*wb.z+wy[2]*wc.z);
    RuntimeSurfaceMeshSamplePrepared prepared_material;
    unsigned deferred=0;
    bool prepared_direct=false,prepare_attempted=false;
    for (int y = min_y; y <= max_y; ++y) {
            for (int x = min_x; x <= max_x; ++x) {
                const double px = (double)x + 0.5;
                const double py = (double)y + 0.5;
                const double w0 = scene_editor_mesh_surface_edge(b.x, b.y, c.x, c.y, px, py) / area;
                const double w1 = scene_editor_mesh_surface_edge(c.x, c.y, a.x, a.y, px, py) / area;
                const double w2 = 1.0 - w0 - w1;
                const size_t pixel = (size_t)y * (size_t)g_surface.width + (size_t)x;
                double depth = 0.0;
                if (w0 < -1e-4 || w1 < -1e-4 || w2 < -1e-4) continue;
                depth = w0 * a.depth + w1 * b.depth + w2 * c.depth;
                if (!SceneEditorMeshPreviewDepthWins(depth, g_surface.depth[pixel])) continue;
                if(!normals_ready) {
                    if(!lod->surface_corners) {
                        face_normal = scene_editor_mesh_surface_normal(actual_a, actual_b, actual_c);
                        normal_a = face_normal;
                        normal_b = face_normal;
                        normal_c = face_normal;
                        {
                            CoreObjectVec3 local_normal;
                            if (SceneEditorMeshPreviewStoreGetVertexNormal(
                                    instance->asset_index, ia, interactive, &local_normal)) {
                                normal_a = scene_editor_mesh_surface_world_normal(local_normal, instance);
                            }
                            if (SceneEditorMeshPreviewStoreGetVertexNormal(
                                    instance->asset_index, ib, interactive, &local_normal)) {
                                normal_b = scene_editor_mesh_surface_world_normal(local_normal, instance);
                            }
                            if (SceneEditorMeshPreviewStoreGetVertexNormal(
                                    instance->asset_index, ic, interactive, &local_normal)) {
                                normal_c = scene_editor_mesh_surface_world_normal(local_normal, instance);
                            }
                        }
                    } else {
                        normal_a=scene_editor_mesh_surface_world_normal(lod->surface_corners[triangle*3].normal,instance);
                        normal_b=scene_editor_mesh_surface_world_normal(lod->surface_corners[triangle*3+1].normal,instance);
                        normal_c=scene_editor_mesh_surface_world_normal(lod->surface_corners[triangle*3+2].normal,instance);
                    }
                    if(material) {
                        SceneEditorMeshSurfacePoint3 la=mesh_local(lod->vertices[ia],contract),lb=mesh_local(lod->vertices[ib],contract),lc=mesh_local(lod->vertices[ic],contract);
                        SceneEditorMeshPreviewShadeNormal face=scene_editor_mesh_surface_normal(la,lb,lc);
                        material_uv(la,face,&ua,&va);material_uv(lb,face,&ub,&vb);material_uv(lc,face,&uc,&vc);
                    }
                    normals_ready=true;
                }
                if(visible->pixels)visible->pixels[pixel].triangle=0;
                SceneEditorMeshPreviewShadeNormal shading_normal={0};
                if(!direct_mapping)shading_normal=(SceneEditorMeshPreviewShadeNormal){w0*normal_a.x+w1*normal_b.x+w2*normal_c.x,
                    w0*normal_a.y+w1*normal_b.y+w2*normal_c.y,w0*normal_a.z+w1*normal_b.z+w2*normal_c.z};
                /* Direct/mapped material paths below replace the fallback color.
                 * Avoid evaluating studio-free fallback lighting only to discard it. */
                if(!direct_mapping && !mapped && !unsupported_mapping)
                    color=material ? SceneEditorViewportMaterialShade(material,shading_normal,view,w0*ua+w1*ub+w2*uc,w0*va+w1*vb+w2*vc)
                                   : SceneEditorMeshPreviewShadeColor(base,shading_normal);
                if(direct_mapping) {
                    /* Prepare only after coverage/depth wins; subpixel or occluded
                     * triangles must not pay setup they previously never needed. */
                    if(!prepare_attempted){prepared_direct=RuntimeSurfaceMaterialPrepareMeshTriangle(
                        instance->scene_object_index,instance->asset_index,triangle,lod,&dpdx,&dpdy,&prepared_material);prepare_attempted=true;
                        if (prepared_direct && cuts) {
                            prepared_material.coat_depths=depths;
                            prepared_material.cut_m[0]=cuts[ia];
                            prepared_material.cut_m[1]=cuts[ib];
                            prepared_material.cut_m[2]=cuts[ic];
                        }
                    }
                    /* Coverage admits a small edge tolerance. Material queries stay
                     * on the triangle so prepared geometry fields remain valid. */
                    double weights[3]={fmax(0,w0),fmax(0,w1),fmax(0,w2)};
                    double total=weights[0]+weights[1]+weights[2];
                    for(int k=0;k<3;++k) weights[k]/=total;
                    double u=weights[0],v=weights[1],w=weights[2];
                    Vec3 world=vec3(u*wa.x+v*wb.x+w*wc.x,u*wa.y+v*wb.y+w*wc.y,u*wa.z+v*wb.z+w*wc.z);
                    shading_normal=(SceneEditorMeshPreviewShadeNormal){u*normal_a.x+v*normal_b.x+w*normal_c.x,
                        u*normal_a.y+v*normal_b.y+w*normal_c.y,u*normal_a.z+v*normal_b.z+w*normal_c.z};
                    if(visible->pixels && prepared_direct && !mapped && !unsupported_mapping &&
                       (deferred || visible->count+1<visible->capacity)) {
                        if(!deferred) {
                            deferred=++visible->count;
                            visible->triangles[deferred]=(VisibleTriangle){prepared_material,view,
                                sceneSettings.sceneObjects[instance->scene_object_index].emissiveStrength};
                        }
                        visible->pixels[pixel]=(VisiblePixel){{u,v,w},world,shading_normal,deferred};
                        visible->candidates++;
                        if(!visible->compare) {
                            g_surface.depth[pixel]=depth;
                            g_surface.owner[pixel]=instance->scene_object_index;
                            continue;
                        }
                    }
                    RuntimeMaterialSurfaceEval eval;
                    color=prepared_direct && RuntimeSurfaceMaterialSamplePreparedMesh(&prepared_material,weights,world,
                        vec3(shading_normal.x,shading_normal.y,shading_normal.z),&eval) ?
                        SceneEditorViewportMaterialShadeSample(&eval,sceneSettings.sceneObjects[instance->scene_object_index].emissiveStrength,shading_normal,view):(SDL_Color){255,0,255,255};
                }
                if(unsupported_mapping) color=((x/12+y/12)%2)?(SDL_Color){92,70,92,255}:(SDL_Color){142,115,142,255};
                if(mapped) {
                    Vec3 world=vec3(w0*wa.x+w1*wb.x+w2*wc.x,w0*wa.y+w1*wb.y+w2*wc.y,w0*wa.z+w1*wb.z+w2*wc.z);
                    CoreObjectVec3 la=lod->vertices[ia],lb=lod->vertices[ib],lc=lod->vertices[ic];
                    Vec3 rest=vec3(w0*la.x+w1*lb.x+w2*lc.x,w0*la.y+w1*lb.y+w2*lc.y,w0*la.z+w1*lb.z+w2*lc.z);
                    double dx0=(c.y-b.y)/area,dx1=(a.y-c.y)/area,dx2=-dx0-dx1;
                    double dy0=-(c.x-b.x)/area,dy1=-(a.x-c.x)/area,dy2=-dy0-dy1;
                    Vec3 wx=vec3_add(world,vec3(dx0*wa.x+dx1*wb.x+dx2*wc.x,dx0*wa.y+dx1*wb.y+dx2*wc.y,dx0*wa.z+dx1*wb.z+dx2*wc.z));
                    Vec3 wy=vec3_add(world,vec3(dy0*wa.x+dy1*wb.x+dy2*wc.x,dy0*wa.y+dy1*wb.y+dy2*wc.y,dy0*wa.z+dy1*wb.z+dy2*wc.z));
                    Vec3 rx=vec3_add(rest,vec3(dx0*la.x+dx1*lb.x+dx2*lc.x,dx0*la.y+dx1*lb.y+dx2*lc.y,dx0*la.z+dx1*lb.z+dx2*lc.z));
                    Vec3 ry=vec3_add(rest,vec3(dy0*la.x+dy1*lb.x+dy2*lc.x,dy0*la.y+dy1*lb.y+dy2*lc.y,dy0*la.z+dy1*lb.z+dy2*lc.z));
                    RuntimeMaterialSurfaceEval e;
                    color=SceneEditorSurfaceMappingCacheSample(mapped,world,rest,wx,rx,wy,ry,&e) ?
                        SceneEditorViewportMaterialShadeSample(&e,sceneSettings.sceneObjects[instance->scene_object_index].emissiveStrength,shading_normal,view) : (SDL_Color){255,0,255,255};
                }
                g_surface.depth[pixel] = depth;
                g_surface.owner[pixel] = instance->scene_object_index;
                g_surface.rgba[pixel * 4u + 0u] = color.r;
                g_surface.rgba[pixel * 4u + 1u] = color.g;
                g_surface.rgba[pixel * 4u + 2u] = color.b;
                g_surface.rgba[pixel * 4u + 3u] = color.a;
            }
        }
        stats->rendered_triangles += 1u;
    }
    free(vertex_cache);
}

static bool scene_editor_mesh_surface_prepare(int width, int height) {
    const size_t pixels = (size_t)width * (size_t)height;
    if (width <= 0 || height <= 0 || pixels > SIZE_MAX / 4u) return false;
    if (g_surface.width != width || g_surface.height != height) {
        uint8_t* rgba = (uint8_t*)malloc(pixels * 4u);
        double* depth = (double*)malloc(pixels * sizeof(*depth));
        int* owner = (int*)malloc(pixels * sizeof(*owner));
        if (!rgba || !depth || !owner) {
            free(rgba);
            free(depth);
            free(owner);
            return false;
        }
        SceneEditorMaterialPerfPixels(NULL,0);
        free(g_surface.rgba);
        free(g_surface.depth);
        free(g_surface.owner);
        g_surface.rgba = rgba;
        g_surface.depth = depth;
        g_surface.owner = owner;
        g_surface.width = width;
        g_surface.height = height;
    }
    memset(g_surface.rgba, 0, pixels * 4u);
    for (size_t i = 0u; i < pixels; ++i) {
        g_surface.depth[i] = SceneEditorMeshPreviewDepthClearValue();
        g_surface.owner[i] = -1;
    }
    return true;
}

static bool scene_editor_mesh_surface_upload(VkRenderer* renderer) {
    VkResult result;
    if (g_surface.texture_valid &&
        (g_surface.texture.width != (uint32_t)g_surface.width ||
         g_surface.texture.height != (uint32_t)g_surface.height)) {
        vk_renderer_wait_idle(renderer);
        vk_renderer_texture_destroy(renderer, &g_surface.texture);
        memset(&g_surface.texture, 0, sizeof(g_surface.texture));
        g_surface.texture_valid = false;
    }
    if (!g_surface.texture_valid) {
        result = vk_renderer_texture_create_from_rgba(renderer,
                                                      g_surface.rgba,
                                                      (uint32_t)g_surface.width,
                                                      (uint32_t)g_surface.height,
                                                      VK_FILTER_LINEAR,
                                                      &g_surface.texture);
        g_surface.texture_valid = result == VK_SUCCESS;
        return g_surface.texture_valid;
    }
    return vk_renderer_texture_update_rgba_subrect(renderer,
                                                    &g_surface.texture,
                                                    g_surface.rgba,
                                                    (size_t)g_surface.width * 4u,
                                                    0u,
                                                    0u,
                                                    (uint32_t)g_surface.width,
                                                    (uint32_t)g_surface.height) == VK_SUCCESS;
}

bool SceneEditorMeshPreviewSurfaceRender(
    SDL_Renderer* renderer,
    const SceneEditorDigestOverlayProjector* projector,
    int active_editor_mode,
    int selected_object_index,
    int hover_object_index,
    SceneEditorMeshDisplayMode mode,
    SceneEditorMeshPreviewFrameStats* out_stats) {
    VkRenderer* vk = (VkRenderer*)renderer;
    const CoreTimeNs now = core_time_now_ns();
    uint64_t signature = 0u;
    bool changed = false;
    bool interactive;
    bool reraster;
    double scale;
    SDL_Rect destination;
    if (!renderer || !projector ||
        (mode != SCENE_EDITOR_MESH_DISPLAY_SOLID &&
         mode != SCENE_EDITOR_MESH_DISPLAY_MATERIAL)) {
        return false;
    }

    uint64_t stage_start=SceneEditorMaterialPerfNow();
    size_t submitted_triangles=0;
    signature = scene_editor_mesh_surface_signature(projector,
                                                    active_editor_mode,
                                                    selected_object_index,
                                                    mode);
    SceneEditorMaterialPerfAdd(SCENE_MATERIAL_PERF_SIGNATURE,stage_start);
    changed = !g_surface.signature_valid || signature != g_surface.signature;
    if (changed) g_surface.changed_at = now;
    interactive = now != 0u &&
                  core_time_diff_ns(now, g_surface.changed_at) <
                      SCENE_EDITOR_MESH_SURFACE_SETTLE_NS;
    if(SceneEditorMaterialPerfForceSettled())interactive=false;
    bool streaming=mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL &&
                   RuntimeSurfaceCameraDetailPending();
    bool fast=mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL && getenv("OPTIC_INTERACTIVE_DETAIL");
    if(streaming && fast)interactive=true;
    reraster = streaming || changed || !g_surface.pixels_valid ||
               interactive != g_surface.rendered_interactive;
    g_surface.signature = signature;
    g_surface.signature_valid = true;
    if (reraster) {
        RuntimeSceneBridge3DPrimitiveSeedState seeds = {0};
        SceneEditorMeshPreviewFrameStats stats = {0};
        scale = interactive ? SCENE_EDITOR_MESH_SURFACE_INTERACTIVE_SCALE
                            : SCENE_EDITOR_MESH_SURFACE_SETTLED_SCALE;
        if(fast && interactive)scale=.28;
        stats.mode = mode;
        stage_start=SceneEditorMaterialPerfNow();
        if (!scene_editor_mesh_surface_prepare(
                (int)ceil((double)projector->viewport.w * scale),
                (int)ceil((double)projector->viewport.h * scale))) {
            return false;
        }
        SceneEditorMaterialPerfAdd(SCENE_MATERIAL_PERF_BUFFER,stage_start);
        stage_start=SceneEditorMaterialPerfNow();
        runtime_scene_bridge_get_last_3d_primitive_seed_state(&seeds);
        VisibleFrame visible={0};
        if(fast && getenv("OPTIC_VISIBLE_MATERIAL"))visible_begin(&visible);
        if(mode==SCENE_EDITOR_MESH_DISPLAY_MATERIAL)
            RuntimeSurfaceCameraDetailView(vec3(projector->center_x,projector->center_y,projector->center_z),1.,projector->scale,1);
        for (int i = 0; seeds.valid && i < seeds.primitive_count; ++i) {
            const RuntimeSceneBridgePrimitiveSeed* primitive = &seeds.primitives[i];
            RuntimeSceneBridgePrimitiveSeed display_primitive;
            SceneEditorObjectTransformPreviewPrimitive(primitive,&display_primitive);
            primitive=&display_primitive;
            if (primitive->guide_only) continue;
            if (!scene_editor_mesh_surface_visible(active_editor_mode,
                                                   selected_object_index,
                                                   primitive->scene_object_index)) {
                continue;
            }
            SceneEditorDigestOverlayProjector object_projector;
            SceneEditorObjectMoveGizmoPreviewProjector(primitive->scene_object_index,projector,&object_projector);
            scene_editor_primitive_surface_rasterize(&object_projector,
                                                     primitive,
                                                     mode,
                                                     scale,
                                                     &stats);
        }
        for (int i = 0; i < SceneEditorMeshPreviewStoreInstanceCount(); ++i) {
            const RayTracingRuntimeMeshAssetInstance* instance =
                SceneEditorMeshPreviewStoreGetInstance(i);
            const CoreMeshAssetRuntimeContract* contract = instance
                                                               ? SceneEditorMeshPreviewStoreGetContract(
                                                                     instance->asset_index)
                                                               : NULL;
            const CoreMeshPreviewLodMesh* lod = instance
                                                    ? SceneEditorMeshPreviewStoreGetForQuality(
                                                          instance->asset_index,
                                                          interactive)
                                                    : NULL;
            if (!instance || !contract || !lod ||
                !scene_editor_mesh_surface_visible(active_editor_mode,
                                                   selected_object_index,
                                                   instance->scene_object_index)) {
                continue;
            }
            RayTracingRuntimeMeshAssetInstance display_instance;
            SceneEditorObjectTransformPreviewMesh(instance,&display_instance);
            instance=&display_instance;
            SceneEditorDigestOverlayProjector object_projector;
            SceneEditorObjectMoveGizmoPreviewProjector(instance->scene_object_index,projector,&object_projector);
            if(fast && interactive && !SceneEditorWeatherRest(lod) &&
               detail_outside(&object_projector,instance,contract,scale))continue;
            submitted_triangles+=lod->triangle_count;
            scene_editor_mesh_surface_rasterize(&object_projector,
                                                instance,
                                                contract,
                                                lod,
                                                mode,
                                                scale,
                                                interactive,&visible,
                                                &stats);
            stats.rendered_instances += 1;
        }
        visible_finish(&visible);
        RuntimeSurfaceCameraDetailEndEditor();
        SceneEditorMaterialPerfAdd(SCENE_MATERIAL_PERF_RASTER_SHADE,stage_start);
        stage_start=SceneEditorMaterialPerfNow();
        stats.rendered_outline_pixels = SceneEditorMeshPreviewApplyOutlines(
            g_surface.rgba,
            g_surface.depth,
            g_surface.owner,
            g_surface.width,
            g_surface.height,
            selected_object_index,
            hover_object_index);
        SceneEditorMaterialPerfAdd(SCENE_MATERIAL_PERF_OUTLINE,stage_start);
        stage_start=SceneEditorMaterialPerfNow();
        if (!scene_editor_mesh_surface_upload(vk)) return false;
        SceneEditorMaterialPerfAdd(SCENE_MATERIAL_PERF_UPLOAD,stage_start);
        g_surface.renderer = vk;
        if(fast && getenv("OPTIC_DETAIL_TRACE"))
            fprintf(stderr,"detail-frame ns=%llu cost_ms=%.2f interactive=%d scale=%.3f pixels=%dx%d\n",
                (unsigned long long)now,(double)core_time_diff_ns(core_time_now_ns(),now)/1e6,
                interactive,projector->scale,g_surface.width,g_surface.height);
        g_surface.stats = stats;
        g_surface.rendered_interactive = interactive;
        g_surface.pixels_valid = true;
    }
    SceneEditorMaterialPerfPixels(g_surface.rgba,(size_t)g_surface.width*g_surface.height*4);
    SceneEditorMaterialPerfFrame(reraster,interactive,g_surface.width,g_surface.height,submitted_triangles,g_surface.stats.rendered_triangles,g_surface.stats.rendered_instances);
    if (!g_surface.texture_valid || g_surface.stats.rendered_instances == 0) return false;
    destination = projector->viewport;
    vk_renderer_draw_texture(vk, &g_surface.texture, NULL, &destination);
    if (out_stats) *out_stats = g_surface.stats;
    return true;
}

void SceneEditorMeshPreviewSurfaceReset(SDL_Renderer* renderer) {
    SceneEditorViewportMaterialReset();
    VkRenderer* vk = (VkRenderer*)renderer;
    if (g_surface.texture_valid && vk) {
        vk_renderer_wait_idle(vk);
        vk_renderer_texture_destroy(vk, &g_surface.texture);
    }
    SceneEditorMaterialPerfPixels(NULL,0);
    free(g_surface.rgba);
    free(g_surface.depth);
    free(g_surface.owner);
    memset(&g_surface, 0, sizeof(g_surface));
}
