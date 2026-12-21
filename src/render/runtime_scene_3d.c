#include "render/runtime_scene_3d.h"
#include "render/runtime_scene_curve_3d.h"
#include "render/runtime_triangle_bvh_3d.h"

#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>

const char* RuntimePrimitive3DKindLabel(RuntimePrimitive3DKind kind) {
    switch (kind) {
        case RUNTIME_PRIMITIVE_3D_KIND_PLANE:
            return "plane";
        case RUNTIME_PRIMITIVE_3D_KIND_RECT_PRISM:
            return "rect_prism";
        case RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH:
            return "triangle_mesh";
        case RUNTIME_PRIMITIVE_3D_KIND_CURVE:
            return "curve";
        case RUNTIME_PRIMITIVE_3D_KIND_INVALID:
        default:
            return "invalid";
    }
}

bool RuntimePrimitive3DKindSupportedByR0(RuntimePrimitive3DKind kind) {
    return kind == RUNTIME_PRIMITIVE_3D_KIND_PLANE ||
           kind == RUNTIME_PRIMITIVE_3D_KIND_RECT_PRISM;
}

/* Keep corner addresses stable across triangle reallocations and compaction.
 * Allocate only for UV-bearing faces. Limit the unused tail of a mixed mesh
 * to one block, and avoid a full block for small assets. */
typedef struct RuntimeTriangleCornerBlock3D {
    struct RuntimeTriangleCornerBlock3D* next;
    int used;
    int capacity;
    CoreMeshAssetSurfaceCorner corners[];
} RuntimeTriangleCornerBlock3D;

CoreMeshAssetSurfaceCorner* RuntimeTriangleMesh3D_AllocateCorners(RuntimeTriangleMesh3D* mesh) {
    if (!mesh || mesh->readOnlyBacking) return NULL;
    RuntimeTriangleCornerBlock3D* block = mesh->cornerBlocks;
    if (!block || block->used == block->capacity) {
        int capacity = 256;
        if (mesh->triangleCapacity > 0 && mesh->triangleCapacity < capacity)
            capacity = mesh->triangleCapacity;
        block = calloc(1, sizeof(*block) + (size_t)capacity * 3 * sizeof(*block->corners));
        if (!block) return NULL;
        block->capacity = capacity;
        block->next = mesh->cornerBlocks;
        mesh->cornerBlocks = block;
    }
    ++mesh->cornerTriangleCount;
    return &block->corners[3 * block->used++];
}

void RuntimeTriangleMesh3D_Init(RuntimeTriangleMesh3D* mesh) {
    if (!mesh) return;
    memset(mesh, 0, sizeof(*mesh));
}

typedef struct RuntimeTriangleBacking3D {
    atomic_uint refs;
} RuntimeTriangleBacking3D;

/* Retain only on the serialized cache owner. Releases may arrive in either
 * order. A normal copy always owns its own writable array. */
static bool share_plain_triangles(RuntimeTriangleMesh3D* dst, RuntimeTriangleMesh3D* src) {
    if (!src->triangles || src->triangleCount <= 0 || src->cornerBlocks ||
        src->cornerTriangleCount || src->bvh) return false;
    if (!src->readOnlyBacking) {
        for (int i = 0; i < src->triangleCount; ++i) {
            const RuntimeTriangle3D* triangle = &src->triangles[i];
            if (triangle->surfaceCorners || triangle->proceduralSolidMaterialRuntimeProgram)
                return false;
        }
        RuntimeTriangleBacking3D* backing = malloc(sizeof(*backing));
        if (!backing) return false;
        atomic_init(&backing->refs, 1u);
        src->readOnlyBacking = backing;
    } else if (atomic_load_explicit(&src->readOnlyBacking->refs, memory_order_relaxed) != 1u) {
        return false; /* one audit at a time */
    }
    atomic_fetch_add_explicit(&src->readOnlyBacking->refs, 1u, memory_order_relaxed);
    dst->readOnlyBacking = src->readOnlyBacking;
    dst->triangles = src->triangles;
    dst->triangleCount = dst->triangleCapacity = src->triangleCount;
    dst->bvhDirty = src->bvhDirty;
    return true;
}

void RuntimeTriangleMesh3D_Free(RuntimeTriangleMesh3D* mesh) {
    if (!mesh) return;
    if (mesh->world) mesh->world->release(mesh->world);
    mesh->world = NULL;
    RuntimeTriangleMesh3D_ClearBVH(mesh);
    while (mesh->cornerBlocks) {
        RuntimeTriangleCornerBlock3D* next = mesh->cornerBlocks->next;
        free(mesh->cornerBlocks);
        mesh->cornerBlocks = next;
    }
    mesh->cornerTriangleCount = 0;
    if (!mesh->readOnlyBacking ||
        atomic_fetch_sub_explicit(&mesh->readOnlyBacking->refs, 1u, memory_order_acq_rel) == 1u) {
        free(mesh->triangles);
        free(mesh->readOnlyBacking);
    }
    mesh->readOnlyBacking = NULL;
    mesh->triangles = NULL;
    mesh->triangleCount = 0;
    mesh->triangleCapacity = 0;
    mesh->bvhDirty = false;
}

bool RuntimeTriangleMesh3D_CopyRange(RuntimeTriangleMesh3D* dst,
                                     const RuntimeTriangleMesh3D* src, int first, int count) {
    if (!dst || !src || dst == src || dst->world || dst->triangles || dst->cornerBlocks ||
        first < 0 || count < 0 || first > src->triangleCount ||
        count > src->triangleCount - first) return false;
    if (count == 0) return true;
    if (!src->triangles || (size_t)count > SIZE_MAX / sizeof(*dst->triangles)) return false;
    const size_t bytes = (size_t)count * sizeof(*dst->triangles);
    dst->triangles = malloc(bytes);
    if (!dst->triangles) return false;
    memcpy(dst->triangles, src->triangles + first, bytes);
    dst->triangleCount = dst->triangleCapacity = count;
    dst->bvhDirty = true;
    if (!src->cornerBlocks) return true;
    for (int i = 0; i < count; ++i) {
        RuntimeTriangle3D* triangle = &dst->triangles[i];
        if (!triangle->surfaceCorners) continue;
        const CoreMeshAssetSurfaceCorner* original = triangle->surfaceCorners;
        triangle->surfaceCorners = RuntimeTriangleMesh3D_AllocateCorners(dst);
        if (!triangle->surfaceCorners) {
            RuntimeTriangleMesh3D_Free(dst);
            return false;
        }
        memcpy(triangle->surfaceCorners, original, 3 * sizeof(*original));
    }
    return true;
}

bool RuntimeTriangleMesh3D_CopyFrom(RuntimeTriangleMesh3D* dst,
                                    const RuntimeTriangleMesh3D* src) {
    if (!dst || !src) return false;
    if (dst == src) return true;
    RuntimeTriangleMesh3D_Free(dst);
    RuntimeTriangleMesh3D_Init(dst);
    if (!RuntimeTriangleMesh3D_CopyRange(dst, src, 0, src->triangleCount)) return false;
    dst->bvhDirty = src->bvhDirty;
    if (!RuntimeTriangleMesh3D_CopyBVH(dst, src)) {
        RuntimeTriangleMesh3D_Free(dst);
        return false;
    }
    return true;
}

bool RuntimeTriangleMesh3D_MakeWritable(RuntimeTriangleMesh3D* mesh) {
    if (!mesh) return false;
    if (mesh->world) return false;
    if (!mesh->readOnlyBacking) return true;
    RuntimeTriangleMesh3D owned = {0};
    if (!RuntimeTriangleMesh3D_CopyFrom(&owned, mesh)) return false;
    RuntimeTriangleMesh3D_Free(mesh);
    *mesh = owned;
    return true;
}

void RuntimeScene3D_Init(RuntimeScene3D* scene) {
    if (!scene) return;
    memset(scene, 0, sizeof(*scene));

    scene->scope.planeEnabled = true;
    scene->scope.rectPrismEnabled = true;
    scene->scope.triangleMeshEnabled = false;
    scene->scope.curveEnabled = false;

    scene->ownership.rendererOwnsGeometryTruth = true;
    scene->ownership.rendererOwnsVolumeAttachmentTruth = true;
    scene->ownership.sceneObjectsRemainCompatOnly = true;
    scene->ownership.previewDigestIsNonAuthoritative = true;
    scene->ownership.volumeAttachmentIsOptional = true;
    scene->ownership.geometryAndVolumeSourcesRemainSeparate = true;
    scene->ownership.legacyPlanarFluidOverlayRemainsSeparate = true;

    RuntimeEnvironment3D_Init(&scene->environment);

    scene->light.falloffMode = FORWARD_FALLOFF_MODE_QUADRATIC;
    scene->camera.zoom = 1.0;
    scene->camera.nearPlane = 0.1;

    RuntimeLightSet3D_Init(&scene->lightSet);
    RuntimeTriangleMesh3D_Init(&scene->triangleMesh);
    RuntimeEmissiveLightSet3D_Init(&scene->emissiveLightSet);
    RuntimeVolumeAttachment3D_Init(&scene->volume);
}

void RuntimeScene3D_Reset(RuntimeScene3D* scene) {
    RuntimeScene3DPrimitiveScope scope = {0};
    RuntimeScene3DOwnershipContract ownership = {0};
    if (!scene) return;

    scope = scene->scope;
    ownership = scene->ownership;
    RuntimeScene3D_Free(scene);
    RuntimeScene3D_Init(scene);
    scene->scope = scope;
    scene->ownership = ownership;
}

void RuntimeScene3D_Free(RuntimeScene3D* scene) {
    if (!scene) return;
    free(scene->primitives);
    scene->primitives = NULL;
    scene->primitiveCount = 0;
    scene->primitiveCapacity = 0;
    RuntimeTriangleMesh3D_Free(&scene->triangleMesh);
    RuntimeScene3D_ClearCurveInstances(scene);
    RuntimeEmissiveLightSet3D_Free(&scene->emissiveLightSet);
    RuntimeLightSet3D_Free(&scene->lightSet);
    RuntimeVolumeAttachment3D_Free(&scene->volume);
    scene->hasLight = false;
    scene->hasCamera = false;
}

static bool copy_scene(RuntimeScene3D* dst, const RuntimeScene3D* src,
                       RuntimeTriangleMesh3D* audit_source) {
    if (!dst || !src || dst == src) return false;

    RuntimeScene3D_Free(dst);
    RuntimeScene3D_Init(dst);
    dst->scope = src->scope;
    dst->ownership = src->ownership;
    dst->environment = src->environment;
    dst->light = src->light;
    dst->hasLight = src->hasLight;
    if (!RuntimeLightSet3D_CopyFrom(&dst->lightSet, &src->lightSet)) {
        RuntimeScene3D_Free(dst);
        RuntimeScene3D_Init(dst);
        return false;
    }
    dst->camera = src->camera;
    dst->hasCamera = src->hasCamera;
    dst->materialFlags = src->materialFlags;
    dst->capabilities = src->capabilities;
    dst->objectMaterialSummariesValid = src->objectMaterialSummariesValid;
    memcpy(dst->objectMaterialSummaries,
           src->objectMaterialSummaries,
           sizeof(dst->objectMaterialSummaries));

    if (src->primitiveCount > 0) {
        dst->primitives = (RuntimePrimitive3D*)malloc(sizeof(*dst->primitives) *
                                                      (size_t)src->primitiveCount);
        if (!dst->primitives) {
            RuntimeScene3D_Free(dst);
            RuntimeScene3D_Init(dst);
            return false;
        }
        memcpy(dst->primitives,
               src->primitives,
               sizeof(*dst->primitives) * (size_t)src->primitiveCount);
        dst->primitiveCount = src->primitiveCount;
        dst->primitiveCapacity = src->primitiveCount;
    }

    if ((!audit_source || !share_plain_triangles(&dst->triangleMesh, audit_source)) &&
        !RuntimeTriangleMesh3D_CopyFrom(&dst->triangleMesh, &src->triangleMesh)) {
        RuntimeScene3D_Free(dst);
        RuntimeScene3D_Init(dst);
        return false;
    }
    if (!RuntimeScene3D_CopyCurveInstances(dst, src)) {
        RuntimeScene3D_Free(dst);
        RuntimeScene3D_Init(dst);
        return false;
    }
    if (!RuntimeEmissiveLightSet3D_CopyFrom(&dst->emissiveLightSet,
                                            &src->emissiveLightSet)) {
        RuntimeScene3D_Free(dst);
        RuntimeScene3D_Init(dst);
        return false;
    }
    return true;
}

bool RuntimeScene3D_CopyGeometryFrom(RuntimeScene3D* dst, const RuntimeScene3D* src) {
    return copy_scene(dst, src, NULL);
}

bool RuntimeScene3D_CopyForReadOnlyAudit(RuntimeScene3D* dst, RuntimeScene3D* cache) {
    return copy_scene(dst, cache, cache && !cache->curveInstanceCount ? &cache->triangleMesh : NULL);
}
