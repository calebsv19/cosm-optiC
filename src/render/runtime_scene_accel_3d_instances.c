#include "render/runtime_scene_accel_3d_internal.h"
#include "runtime_studio_sphere.h"

#include "render/runtime_dynamic_geometry_accel_3d.h"
#include "render/runtime_mesh_blas_cache_3d.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Vec3 runtime_scene_accel_3d_instances_min(Vec3 a, Vec3 b) {
    Vec3 out = a;
    if (b.x < out.x) out.x = b.x;
    if (b.y < out.y) out.y = b.y;
    if (b.z < out.z) out.z = b.z;
    return out;
}

static Vec3 runtime_scene_accel_3d_instances_max(Vec3 a, Vec3 b) {
    Vec3 out = a;
    if (b.x > out.x) out.x = b.x;
    if (b.y > out.y) out.y = b.y;
    if (b.z > out.z) out.z = b.z;
    return out;
}

void RuntimeSceneAcceleration3D_FreeInstanceIdentityMaps(
    RuntimeSceneAcceleration3DInstanceBounds* instances,
    int instance_count) {
    if (!instances || instance_count <= 0) return;
    for (int i = 0; i < instance_count; ++i) {
        free(instances[i].sceneTriangleIndexByLocalTriangle);
        instances[i].sceneTriangleIndexByLocalTriangle = NULL;
        instances[i].sceneTriangleIndexByLocalTriangleCount = 0;
    }
}

bool RuntimeSceneAcceleration3D_CaptureInstanceBounds(
    const RuntimeScene3D* scene,
    RuntimeSceneAcceleration3DInstanceBounds** out_instances,
    int* out_instance_count,
    RuntimeSceneAcceleration3DDiagnosticsFn set_diag) {
    RuntimeSceneAcceleration3DInstanceBounds* instances = NULL;
    int instance_count = 0;

    if (out_instances) *out_instances = NULL;
    if (out_instance_count) *out_instance_count = 0;
    if (!out_instances || !out_instance_count) return false;
    if (!scene ||
        (scene->primitiveCount <= 0 && scene->curveInstanceCount <= 0)) {
        return true;
    }
    instances = (RuntimeSceneAcceleration3DInstanceBounds*)calloc(
        (size_t)(scene->primitiveCount + scene->curveInstanceCount),
        sizeof(*instances));
    if (!instances) {
        if (set_diag) set_diag("TLAS build failed: instance allocation failed");
        return false;
    }

    /* Accumulate by primitive in two mesh-wide passes. Primitives may be
     * interleaved, empty or owned by the dynamic geometry route. Compact
     * only after filling the identity maps so order and picking stay stable. */
    for (int p = 0; p < scene->primitiveCount; ++p) {
        RuntimeSceneAcceleration3DInstanceBounds *bounds = &instances[p];
        bounds->primitiveIndex = -1;
        if (RuntimeDynamicGeometryAcceleration3D_OwnsScenePrimitive(scene, p)) continue;
        bounds->primitiveIndex = p;
        bounds->min = vec3(DBL_MAX, DBL_MAX, DBL_MAX);
        bounds->max = vec3(-DBL_MAX, -DBL_MAX, -DBL_MAX);
        bounds->curveSceneInstanceIndex = -1;
        bounds->kind = RUNTIME_SCENE_ACCEL_3D_INSTANCE_TRIANGLE;
        bounds->sceneObjectIndex = scene->primitives[p].source.sceneObjectIndex;
        snprintf(bounds->objectId, sizeof(bounds->objectId), "%s",
                 scene->primitives[p].source.objectId);
    }
    for (int i = 0; i < scene->triangleMesh.triangleCount; ++i) {
        const RuntimeTriangle3D *tri = RUNTIME_GEOMETRY_AT(&scene->triangleMesh, i);
        int p = tri->primitiveIndex;
        if (p < 0 || p >= scene->primitiveCount || instances[p].primitiveIndex < 0) continue;
        RuntimeSceneAcceleration3DInstanceBounds *bounds = &instances[p];
        const Vec3 points[] = {tri->p0, tri->p1, tri->p2};
        for (int k = 0; k < 3; ++k) {
            bounds->min = runtime_scene_accel_3d_instances_min(bounds->min, points[k]);
            bounds->max = runtime_scene_accel_3d_instances_max(bounds->max, points[k]);
        }
        if (tri->localTriangleIndex == INT_MAX) {
            bounds->sceneTriangleIndexByLocalTriangleCount = -1;
        } else if (bounds->sceneTriangleIndexByLocalTriangleCount >= 0 &&
                   tri->localTriangleIndex >= bounds->sceneTriangleIndexByLocalTriangleCount) {
            bounds->sceneTriangleIndexByLocalTriangleCount = tri->localTriangleIndex + 1;
        }
    }
    for (int p = 0; p < scene->primitiveCount; ++p) {
        RuntimeSceneAcceleration3DInstanceBounds *bounds = &instances[p];
        int count = bounds->sceneTriangleIndexByLocalTriangleCount;
        if (count > 0 && (size_t)count <= SIZE_MAX / sizeof(int))
            bounds->sceneTriangleIndexByLocalTriangle = malloc((size_t)count * sizeof(int));
        if (!bounds->sceneTriangleIndexByLocalTriangle) {
            bounds->sceneTriangleIndexByLocalTriangleCount = 0;
            continue;
        }
        for (int k = 0; k < count; ++k) bounds->sceneTriangleIndexByLocalTriangle[k] = -1;
    }
    for (int i = 0; i < scene->triangleMesh.triangleCount; ++i) {
        const RuntimeTriangle3D *tri = RUNTIME_GEOMETRY_AT(&scene->triangleMesh, i);
        int p = tri->primitiveIndex, local = tri->localTriangleIndex;
        if (p < 0 || p >= scene->primitiveCount || local < 0) continue;
        RuntimeSceneAcceleration3DInstanceBounds *bounds = &instances[p];
        if (local >= bounds->sceneTriangleIndexByLocalTriangleCount) continue;
        if (bounds->sceneTriangleIndexByLocalTriangle[local] >= 0) {
            /* Ambiguous local IDs use the existing fallback. */
            free(bounds->sceneTriangleIndexByLocalTriangle);
            bounds->sceneTriangleIndexByLocalTriangle = NULL;
            bounds->sceneTriangleIndexByLocalTriangleCount = 0;
        } else {
            bounds->sceneTriangleIndexByLocalTriangle[local] = i;
        }
    }
    for (int p = 0; p < scene->primitiveCount; ++p) {
        if (instances[p].primitiveIndex < 0) continue;
        if (instances[p].min.x > instances[p].max.x) {
            free(instances[p].sceneTriangleIndexByLocalTriangle);
            continue;
        }
        double radius=studio_sphere_radius(scene,p);
        if (radius>0) {
            Vec3 center=studio_sphere_center(&scene->primitives[p]), extent=vec3(radius,radius,radius);
            instances[p].min=vec3_sub(center,extent);
            instances[p].max=vec3_add(center,extent);
        }
        if (p != instance_count) instances[instance_count] = instances[p];
        ++instance_count;
    }

    for (int curve_index = 0; curve_index < scene->curveInstanceCount; ++curve_index) {
        const RuntimeCurveSceneInstance3D* curve = &scene->curveInstances[curve_index];
        RuntimeSceneAcceleration3DInstanceBounds bounds;
        memset(&bounds, 0, sizeof(bounds));
        bounds.primitiveIndex = -1;
        bounds.curveSceneInstanceIndex = curve_index;
        bounds.sceneObjectIndex = curve->source.sceneObjectIndex;
        bounds.kind = RUNTIME_SCENE_ACCEL_3D_INSTANCE_CURVE;
        bounds.curveInstance = curve;
        snprintf(bounds.objectId,
                 sizeof(bounds.objectId),
                 "%s",
                 curve->source.objectId);
        snprintf(bounds.assetId,
                 sizeof(bounds.assetId),
                 "%s",
                 curve->assetId);
        if (!RuntimeSceneCurve3D_InstanceWorldBounds(
                curve, &bounds.min, &bounds.max)) {
            RuntimeSceneAcceleration3D_FreeInstanceIdentityMaps(
                instances, instance_count);
            free(instances);
            if (set_diag) {
                set_diag("TLAS build failed: invalid curve instance bounds");
            }
            return false;
        }
        instances[instance_count++] = bounds;
    }

    *out_instances = instances;
    *out_instance_count = instance_count;
    return true;
}

static Vec3 runtime_scene_accel_3d_instances_rotate(Vec3 p, Vec3 rotation) {
    double cx = cos(rotation.x);
    double sx = sin(rotation.x);
    double cy = cos(rotation.y);
    double sy = sin(rotation.y);
    double cz = cos(rotation.z);
    double sz = sin(rotation.z);
    Vec3 q = p;
    Vec3 r = q;

    q.y = r.y * cx - r.z * sx;
    q.z = r.y * sx + r.z * cx;
    r = q;
    q.x = r.x * cy + r.z * sy;
    q.z = -r.x * sy + r.z * cy;
    r = q;
    q.x = r.x * cz - r.y * sz;
    q.y = r.x * sz + r.y * cz;
    return q;
}

static Vec3 runtime_scene_accel_3d_instances_inverse_rotate(Vec3 p, Vec3 rotation) {
    double cx = cos(-rotation.x);
    double sx = sin(-rotation.x);
    double cy = cos(-rotation.y);
    double sy = sin(-rotation.y);
    double cz = cos(-rotation.z);
    double sz = sin(-rotation.z);
    Vec3 q = p;
    Vec3 r = q;

    q.x = r.x * cz - r.y * sz;
    q.y = r.x * sz + r.y * cz;
    r = q;
    q.x = r.x * cy + r.z * sy;
    q.z = -r.x * sy + r.z * cy;
    r = q;
    q.y = r.y * cx - r.z * sx;
    q.z = r.y * sx + r.z * cx;
    return q;
}

Vec3 RuntimeSceneAcceleration3D_TransformPoint(
    const RuntimeSceneAcceleration3DInstanceBounds* instance,
    Vec3 local_point) {
    Vec3 scaled;
    Vec3 p;
    if (!instance) return local_point;
    scaled = vec3(local_point.x * instance->scale.x,
                  local_point.y * instance->scale.y,
                  local_point.z * instance->scale.z);
    p = vec3_sub(scaled, instance->pivotScaled);
    p = runtime_scene_accel_3d_instances_rotate(p, instance->rotation);
    p = vec3_add(p, instance->pivotScaled);
    return vec3_add(p, instance->position);
}

Vec3 RuntimeSceneAcceleration3D_InverseTransformPoint(
    const RuntimeSceneAcceleration3DInstanceBounds* instance,
    Vec3 world_point) {
    Vec3 p;
    if (!instance) return world_point;
    p = vec3_sub(world_point, instance->position);
    p = vec3_sub(p, instance->pivotScaled);
    p = runtime_scene_accel_3d_instances_inverse_rotate(p, instance->rotation);
    p = vec3_add(p, instance->pivotScaled);
    if (fabs(instance->scale.x) > 1e-12) p.x /= instance->scale.x;
    if (fabs(instance->scale.y) > 1e-12) p.y /= instance->scale.y;
    if (fabs(instance->scale.z) > 1e-12) p.z /= instance->scale.z;
    return p;
}

Vec3 RuntimeSceneAcceleration3D_InverseTransformDirection(
    const RuntimeSceneAcceleration3DInstanceBounds* instance,
    Vec3 world_direction) {
    Vec3 d;
    if (!instance) return world_direction;
    d = runtime_scene_accel_3d_instances_inverse_rotate(world_direction, instance->rotation);
    if (fabs(instance->scale.x) > 1e-12) d.x /= instance->scale.x;
    if (fabs(instance->scale.y) > 1e-12) d.y /= instance->scale.y;
    if (fabs(instance->scale.z) > 1e-12) d.z /= instance->scale.z;
    return d;
}

static Vec3 runtime_scene_accel_3d_instances_mesh_pivot(
    const CoreMeshAssetRuntimeDocument* document,
    const RayTracingRuntimeMeshAssetInstance* instance) {
    CoreObjectVec3 min = {0};
    CoreObjectVec3 max = {0};
    if (!document || !instance) return vec3(0.0, 0.0, 0.0);
    if (instance->rotation_pivot_policy ==
        RAY_TRACING_RUNTIME_MESH_ROTATION_PIVOT_CUSTOM) {
        return vec3(instance->rotation_pivot_x * instance->scale_x,
                    instance->rotation_pivot_y * instance->scale_y,
                    instance->rotation_pivot_z * instance->scale_z);
    }
    if (document->vertex_count == 0u || !document->vertices ||
        instance->rotation_pivot_policy !=
            RAY_TRACING_RUNTIME_MESH_ROTATION_PIVOT_BOUNDS_CENTER) {
        return vec3(0.0, 0.0, 0.0);
    }
    min = document->contract.local_bounds.min;
    max = document->contract.local_bounds.max;
    if (min.x == 0.0 && min.y == 0.0 && min.z == 0.0 &&
        max.x == 0.0 && max.y == 0.0 && max.z == 0.0) {
        min = document->vertices[0].position;
        max = document->vertices[0].position;
        for (size_t i = 1u; i < document->vertex_count; ++i) {
            const CoreObjectVec3 p = document->vertices[i].position;
            if (p.x < min.x) min.x = p.x;
            if (p.y < min.y) min.y = p.y;
            if (p.z < min.z) min.z = p.z;
            if (p.x > max.x) max.x = p.x;
            if (p.y > max.y) max.y = p.y;
            if (p.z > max.z) max.z = p.z;
        }
    }
    return vec3(((min.x + max.x) * 0.5) * instance->scale_x,
                ((min.y + max.y) * 0.5) * instance->scale_y,
                ((min.z + max.z) * 0.5) * instance->scale_z);
}

/* One slot per primitive serves both as a hash bucket and as the
 * primitive-to-instance map. Zero is the end of a bucket chain. */
typedef struct {
    int headPlusOne;
    int nextPlusOne;
    int instance;
} MeshPlacementSlot;

static int mesh_placement_bucket(const char* id, int count) {
    uint32_t hash = 2166136261u;
    for (const unsigned char* p = (const unsigned char*)id; *p; ++p)
        hash = (hash ^ *p) * 16777619u;
    return (int)(hash % (uint32_t)count);
}

static MeshPlacementSlot* mesh_placement_index(
    const RuntimeScene3D* scene,
    const RuntimeSceneAcceleration3DInstanceBounds* instances,
    int instance_count) {
    const int count = scene->primitiveCount;
    if (count <= 0 || !instances || instance_count <= 0) return NULL;
    MeshPlacementSlot* slots = calloc((size_t)count, sizeof(*slots));
    if (!slots) return NULL;
    /* Reverse insertion preserves the first match of both linear searches,
     * including a first primitive with no corresponding acceleration entry. */
    for (int p = count - 1; p >= 0; --p) {
        slots[p].instance = -1;
        const RuntimePrimitive3D* primitive = &scene->primitives[p];
        if (primitive->kind != RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH) continue;
        const int bucket = mesh_placement_bucket(primitive->source.objectId, count);
        slots[p].nextPlusOne = slots[bucket].headPlusOne;
        slots[bucket].headPlusOne = p + 1;
    }
    for (int i = instance_count - 1; i >= 0; --i) {
        const int p = instances[i].primitiveIndex;
        if (p >= 0 && p < count) slots[p].instance = i;
    }
    return slots;
}

static int runtime_scene_accel_3d_instances_find_instance_for_primitive(
    const RuntimeSceneAcceleration3DInstanceBounds* instances,
    int instance_count,
    int primitive_index) {
    if (!instances || instance_count <= 0) return -1;
    for (int i = 0; i < instance_count; ++i) {
        if (instances[i].primitiveIndex == primitive_index) {
            return i;
        }
    }
    return -1;
}

static int runtime_scene_accel_3d_instances_find_primitive_for_mesh_instance(
    const RuntimeScene3D* scene,
    const RayTracingRuntimeMeshAssetInstance* mesh_instance,
    const MeshPlacementSlot* slots) {
    if (!scene || !mesh_instance) return -1;
    if (slots) {
        const char* id = mesh_instance->object_id;
        const int bucket = mesh_placement_bucket(id, scene->primitiveCount);
        for (int p = slots[bucket].headPlusOne - 1; p >= 0; p = slots[p].nextPlusOne - 1) {
            if (strcmp(scene->primitives[p].source.objectId, id) == 0) return p;
        }
        return -1;
    }
    for (int i = 0; i < scene->primitiveCount; ++i) {
        const RuntimePrimitive3D* primitive = &scene->primitives[i];
        if (primitive->kind != RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH) continue;
        if (strcmp(primitive->source.objectId, mesh_instance->object_id) == 0) {
            return i;
        }
    }
    return -1;
}

bool RuntimeSceneAcceleration3D_ApplyMeshAssetRecords(
    const RuntimeScene3D* scene,
    const RayTracingRuntimeMeshAssetSet* mesh_assets,
    RuntimeSceneAcceleration3DInstanceBounds* instances,
    int instance_count) {
    if (!scene || !mesh_assets || mesh_assets->instance_count <= 0) return true;
    /* A single placement only needs one scan. Allocation failure takes
     * that same path without discarding any bindings. */
    MeshPlacementSlot* slots = mesh_assets->instance_count > 1
        ? mesh_placement_index(scene, instances, instance_count) : NULL;
    for (int i = 0; i < mesh_assets->instance_count; ++i) {
        const RayTracingRuntimeMeshAssetInstance* mesh_instance = &ray_tracing_mesh_instances(mesh_assets)[i];
        const RayTracingRuntimeMeshAsset* asset = NULL;
        RuntimeMeshBLASCache3DView blas_view;
        int primitive_index = -1;
        int accel_index = -1;
        RuntimeSceneAcceleration3DInstanceBounds* accel_instance = NULL;

        if (mesh_instance->asset_index < 0 ||
            mesh_instance->asset_index >= mesh_assets->asset_count) {
            continue;
        }
        asset = &mesh_assets->assets[mesh_instance->asset_index];
        primitive_index = runtime_scene_accel_3d_instances_find_primitive_for_mesh_instance(
            scene, mesh_instance, slots);
        if (primitive_index < 0) continue;
        accel_index = slots ? slots[primitive_index].instance
            : runtime_scene_accel_3d_instances_find_instance_for_primitive(
                  instances, instance_count, primitive_index);
        if (accel_index < 0) continue;
        if (!RuntimeMeshBLASCache3D_FindAsset(asset, &blas_view)) {
            continue;
        }

        accel_instance = &instances[accel_index];
        accel_instance->meshAccelerated = true;
        accel_instance->assetIndex = mesh_instance->asset_index;
        snprintf(accel_instance->assetId,
                 sizeof(accel_instance->assetId),
                 "%s",
                 asset->asset_id);
        snprintf(accel_instance->assetPath,
                 sizeof(accel_instance->assetPath),
                 "%s",
                 asset->path);
        accel_instance->position = vec3(mesh_instance->position_x,
                                        mesh_instance->position_y,
                                        mesh_instance->position_z);
        accel_instance->rotation = vec3(mesh_instance->rotation_x,
                                        mesh_instance->rotation_y,
                                        mesh_instance->rotation_z);
        accel_instance->scale = vec3(mesh_instance->scale_x,
                                     mesh_instance->scale_y,
                                     mesh_instance->scale_z);
        accel_instance->pivotScaled =
            runtime_scene_accel_3d_instances_mesh_pivot(&asset->document, mesh_instance);
        /* Use the transform that produced this scene's triangles, not the
         * authored bridge record. This also survives prepared-scene copies. */
        const RuntimePrimitive3D* primitive = &scene->primitives[primitive_index];
        if (primitive->shape.meshTransform.valid) {
            accel_instance->position = primitive->shape.meshTransform.position;
            accel_instance->rotation = primitive->shape.meshTransform.rotation;
            accel_instance->scale = primitive->shape.meshTransform.scale;
            accel_instance->pivotScaled = primitive->shape.meshTransform.pivotScaled;
        }
        accel_instance->localMesh = blas_view.localMesh;
        accel_instance->indexedBLAS = blas_view.indexedBLAS;
    }
    free(slots);
    return true;
}
