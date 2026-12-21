#include "render/runtime_mesh_blas_cache_3d.h"

#include "core_io.h"
#include "import/runtime_mesh_cache_integrity.h"
#include "import/runtime_mesh_asset_pack.h"
#include "import/runtime_mesh_asset_loader_authored_material.h"
#include "math/vec3.h"
#include "render/runtime_mesh_accel_pack_3d.h"
#include "render/runtime_scene_3d.h"
#include "render/runtime_triangle_bvh_internal_3d.h"

#include <limits.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>

#define RUNTIME_MESH_BLAS_CACHE_3D_ACCEL_SCHEMA_VERSION 3u
#define RUNTIME_MESH_BLAS_CACHE_3D_BLAS_BUILDER_VERSION 1u
#define RUNTIME_MESH_BLAS_CACHE_3D_TRIANGLE_LAYOUT_VERSION 4u
#define RUNTIME_MESH_BLAS_CACHE_3D_BVH_LAYOUT_VERSION 1u
#define RUNTIME_MESH_BLAS_CACHE_3D_BVH_BUILDER_POLICY_VERSION 1u
#define RUNTIME_MESH_BLAS_CACHE_3D_ACCEL_POLICY_STATIC_TLAS_BLAS 1u

typedef struct RuntimeMeshBLASCache3DEntry {
    bool valid;
    char asset_id[64];
    char source_sha256[65];
    unsigned long long graph_generation;
    char graph_owner[64];
    char effective_graph_digest[65];
    char path[RAY_TRACING_RUNTIME_MESH_ASSET_PATH_MAX];
    long long mtime_sec;
    long long mtime_nsec;
    long long file_size;
    size_t vertex_count;
    size_t source_triangle_count;
    char procedural_cache_identity_sha256[
        PROCEDURAL_SURFACE_DERIVED_ASSET_DIGEST_CAPACITY];
    char procedural_solid_material_binding_digest_sha256[
        PROCEDURAL_SOLID_MATERIAL_BINDING_DIGEST_CAPACITY];
    char procedural_solid_authored_binding_digest_sha256[
        PROCEDURAL_SOLID_MATERIAL_BINDING_DIGEST_CAPACITY];
    RuntimeTriangleMesh3D local_mesh;
    RuntimeIndexedBLAS3D indexed;
} RuntimeMeshBLASCache3DEntry;

static RuntimeMeshBLASCache3DEntry
    gRuntimeMeshBLASCache3D[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
static RuntimeSceneAcceleration3DDiagnostics gRuntimeMeshBLASCache3DDiagnostics;
static char gRuntimeMeshBLASCache3DLastDiagnostics[1024] = "ok";

static double runtime_mesh_blas_cache_3d_elapsed_ms_since(
    const struct timespec* start_time) {
    struct timespec now = {0};
    double elapsed = 0.0;
    if (!start_time) return 0.0;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0.0;
    elapsed = (double)(now.tv_sec - start_time->tv_sec) * 1000.0;
    elapsed += (double)(now.tv_nsec - start_time->tv_nsec) / 1000000.0;
    return elapsed < 0.0 ? 0.0 : elapsed;
}

static void runtime_mesh_blas_cache_3d_set_diag(const char* message) {
    snprintf(gRuntimeMeshBLASCache3DLastDiagnostics,
             sizeof(gRuntimeMeshBLASCache3DLastDiagnostics),
             "%s",
             (message && message[0]) ? message : "ok");
}

static RayTracingRuntimeMeshAssetPersistentCacheMode
runtime_mesh_blas_cache_3d_persistent_mode(void) {
    const char* mode = getenv("RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_MODE");
    if (!mode || !mode[0]) {
        return RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_READ_WRITE;
    }
    if (strcmp(mode, "0") == 0 ||
        strcmp(mode, "off") == 0 ||
        strcmp(mode, "disabled") == 0 ||
        strcmp(mode, "disable") == 0) {
        return RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_DISABLED;
    }
    if (strcmp(mode, "read_only") == 0 ||
        strcmp(mode, "readonly") == 0 ||
        strcmp(mode, "ro") == 0) {
        return RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_READ_ONLY;
    }
    if (strcmp(mode, "refresh") == 0 ||
        strcmp(mode, "rebuild") == 0 ||
        strcmp(mode, "force") == 0) {
        return RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_REFRESH;
    }
    return RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_READ_WRITE;
}

static bool runtime_mesh_blas_cache_3d_persistent_reads_enabled(
    RayTracingRuntimeMeshAssetPersistentCacheMode mode) {
    return mode == RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_READ_WRITE ||
           mode == RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_READ_ONLY;
}

static bool runtime_mesh_blas_cache_3d_persistent_writes_enabled(
    RayTracingRuntimeMeshAssetPersistentCacheMode mode) {
    return mode == RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_READ_WRITE ||
           mode == RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_REFRESH;
}

static const char* runtime_mesh_blas_cache_3d_cache_root(void) {
    const char* root = getenv("RAY_TRACING_RUNTIME_MESH_ASSET_CACHE_ROOT");
    if (root && root[0]) return root;
    root = getenv("RAY_TRACING_RUNTIME_MESH_ASSET_PACK_CACHE_ROOT");
    if (root && root[0]) return root;
    root = getenv("TMPDIR");
    if (root && root[0]) return root;
    return "/private/tmp";
}

static bool runtime_mesh_blas_cache_3d_ensure_directory(const char* path) {
    char tmp[RAY_TRACING_RUNTIME_MESH_ASSET_PATH_MAX];
    size_t len = 0u;

    if (!path || !path[0]) return false;
    if (snprintf(tmp, sizeof(tmp), "%s", path) >= (int)sizeof(tmp)) return false;
    len = strlen(tmp);
    while (len > 1u && tmp[len - 1u] == '/') {
        tmp[len - 1u] = '\0';
        --len;
    }

    for (char* p = tmp + 1; *p; ++p) {
        if (*p != '/') continue;
        *p = '\0';
        if (tmp[0] != '\0' && mkdir(tmp, 0777) != 0 && errno != EEXIST) {
            *p = '/';
            return false;
        }
        *p = '/';
    }

    if (mkdir(tmp, 0777) != 0 && errno != EEXIST) return false;
    return true;
}

static bool runtime_mesh_blas_cache_3d_accel_cache_dir(char* out_dir,
                                                       size_t out_dir_size) {
    const char* root = runtime_mesh_blas_cache_3d_cache_root();
    if (!out_dir || out_dir_size == 0u || !root || !root[0]) return false;
    if (snprintf(out_dir,
                 out_dir_size,
                 "%s/ray_tracing_runtime_mesh_asset_accel_cache",
                 root) >= (int)out_dir_size) {
        out_dir[0] = '\0';
        return false;
    }
    if (!runtime_mesh_blas_cache_3d_ensure_directory(out_dir)) {
        struct stat st;
        if (stat(out_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
            out_dir[0] = '\0';
            return false;
        }
    }
    return true;
}

/* Path-independent persistent records contain geometry only. Material and
 * graph bindings are resolved for the active owner after loading the BLAS. */
static bool accel_path(const char *root, const char *digest, char *path, size_t capacity) {
    if (!root || !root[0] || !path || !capacity || !ray_tracing_sha256_is_valid_hex(digest))
        return false;
    int n = snprintf(path, capacity, "%s/blas-v%u-core%u-b%u-t%u-h%u-p%u-a%u-abi%zu-%s.rtmaccel",
                     root, RUNTIME_MESH_BLAS_CACHE_3D_ACCEL_SCHEMA_VERSION,
                     (unsigned)CORE_MESH_ASSET_SCHEMA_VERSION_1,
                     RUNTIME_MESH_BLAS_CACHE_3D_BLAS_BUILDER_VERSION,
                     RUNTIME_MESH_BLAS_CACHE_3D_TRIANGLE_LAYOUT_VERSION,
                     RUNTIME_MESH_BLAS_CACHE_3D_BVH_LAYOUT_VERSION,
                     RUNTIME_MESH_BLAS_CACHE_3D_BVH_BUILDER_POLICY_VERSION,
                     RUNTIME_MESH_BLAS_CACHE_3D_ACCEL_POLICY_STATIC_TLAS_BLAS,
                     sizeof(void *), digest);
    return n > 0 && (size_t)n < capacity;
}

bool RuntimeMeshAccelPack3D_CachePathForSource(const char *root, const char *source,
                                               char *path, size_t capacity) {
    char digest[RAY_TRACING_SHA256_HEX_SIZE];
    if (path && capacity) path[0] = 0;
    return source && runtime_mesh_cache_file_digest(source, digest) && accel_path(root, digest, path, capacity);
}

static void runtime_mesh_blas_cache_3d_stamp_path(const char* path,
                                                  long long* out_mtime_sec,
                                                  long long* out_mtime_nsec,
                                                  long long* out_file_size) {
    struct stat st;
    if (out_mtime_sec) *out_mtime_sec = 0;
    if (out_mtime_nsec) *out_mtime_nsec = 0;
    if (out_file_size) *out_file_size = 0;
    if (!path || !path[0] || stat(path, &st) != 0) return;
    if (out_mtime_sec) *out_mtime_sec = (long long)st.st_mtime;
#if defined(__APPLE__)
    if (out_mtime_nsec) *out_mtime_nsec = (long long)st.st_mtimespec.tv_nsec;
#elif defined(st_mtim)
    if (out_mtime_nsec) *out_mtime_nsec = (long long)st.st_mtim.tv_nsec;
#else
    if (out_mtime_nsec) *out_mtime_nsec = 0;
#endif
    if (out_file_size) *out_file_size = (long long)st.st_size;
}

static void runtime_mesh_blas_cache_3d_accel_key(
    const RayTracingRuntimeMeshAsset* asset,
    RuntimeMeshAccelPack3DKey* out_key) {
    memset(out_key, 0, sizeof(*out_key));
    snprintf(out_key->source_key.source_path, sizeof(out_key->source_key.source_path),
             "sha256:%s", asset->source_sha256);
    out_key->source_key.source_size_bytes = asset->file_size_bytes;
    out_key->source_key.core_mesh_asset_schema_version = CORE_MESH_ASSET_SCHEMA_VERSION_1;
    out_key->source_key.ray_tracing_cache_schema_version =
        RUNTIME_MESH_BLAS_CACHE_3D_ACCEL_SCHEMA_VERSION;
    out_key->source_key.pointer_size_bytes = (uint32_t)sizeof(void*);
    out_key->accel_cache_schema_version =
        RUNTIME_MESH_BLAS_CACHE_3D_ACCEL_SCHEMA_VERSION;
    out_key->blas_builder_version = RUNTIME_MESH_BLAS_CACHE_3D_BLAS_BUILDER_VERSION;
    out_key->triangle_layout_version = RUNTIME_MESH_BLAS_CACHE_3D_TRIANGLE_LAYOUT_VERSION;
    out_key->bvh_layout_version = RUNTIME_MESH_BLAS_CACHE_3D_BVH_LAYOUT_VERSION;
    out_key->bvh_builder_policy_version =
        RUNTIME_MESH_BLAS_CACHE_3D_BVH_BUILDER_POLICY_VERSION;
    out_key->acceleration_policy =
        RUNTIME_MESH_BLAS_CACHE_3D_ACCEL_POLICY_STATIC_TLAS_BLAS;
    out_key->pointer_size_bytes = (uint32_t)sizeof(void*);
    out_key->source_triangle_count =
        asset ? (uint32_t)asset->document.triangle_count : 0u;
}

static bool runtime_mesh_blas_cache_3d_material_binding_digest(
    const RayTracingRuntimeMeshAsset* asset,
    char out_digest[PROCEDURAL_SOLID_MATERIAL_BINDING_DIGEST_CAPACITY]) {
    ProceduralSolidMaterialBindingReport report = {0};
    if (!out_digest) return false;
    out_digest[0] = '\0';
    if (!asset || !asset->procedural_solid_material_valid) return true;
    return ProceduralSolidMaterialBindingV1_Digest(
        &asset->procedural_solid_material_binding, out_digest, &report);
}

static bool runtime_mesh_blas_cache_3d_authored_binding_digest(
    const RayTracingRuntimeMeshAsset* asset,
    char out_digest[PROCEDURAL_SOLID_MATERIAL_BINDING_DIGEST_CAPACITY]) {
    ProceduralSolidAuthoredBindingReport report = {0};
    if (!out_digest) return false;
    out_digest[0] = '\0';
    if (!asset || !asset->procedural_solid_authored_material_valid) return true;
    return ProceduralSolidAuthoredMaterialBindingV1_Digest(
        &asset->procedural_solid_authored_binding, out_digest, &report);
}

static bool runtime_mesh_blas_cache_3d_entry_matches(
    const RuntimeMeshBLASCache3DEntry* entry,
    const RayTracingRuntimeMeshAsset* asset,
    long long mtime_sec,
    long long mtime_nsec,
    long long file_size) {
    char material_binding_digest[
        PROCEDURAL_SOLID_MATERIAL_BINDING_DIGEST_CAPACITY] = {0};
    char authored_binding_digest[
        PROCEDURAL_SOLID_MATERIAL_BINDING_DIGEST_CAPACITY] = {0};
    if (!runtime_mesh_blas_cache_3d_material_binding_digest(
            asset, material_binding_digest) ||
        !runtime_mesh_blas_cache_3d_authored_binding_digest(
            asset, authored_binding_digest)) {
        return false;
    }
    return entry && entry->valid && asset &&
           strcmp(entry->asset_id, asset->asset_id) == 0 &&
           strcmp(entry->source_sha256, asset->source_sha256) == 0 &&
           strcmp(entry->graph_owner, asset->graph_owner) == 0 &&
           strcmp(entry->path, asset->path) == 0 &&
           strcmp(entry->effective_graph_digest, asset->effective_graph_digest) == 0 &&
           entry->graph_generation == asset->graph_generation &&
           entry->mtime_sec == mtime_sec &&
           entry->mtime_nsec == mtime_nsec &&
           entry->file_size == file_size &&
           entry->vertex_count == asset->document.vertex_count &&
           entry->source_triangle_count == asset->document.triangle_count &&
           strcmp(entry->procedural_cache_identity_sha256,
                  asset->procedural_surface_valid
                      ? asset->procedural_manifest.cache_identity_sha256
                      : "") == 0 &&
           strcmp(
               entry->procedural_solid_material_binding_digest_sha256,
               material_binding_digest) == 0 &&
           strcmp(
               entry->procedural_solid_authored_binding_digest_sha256,
               authored_binding_digest) == 0;
}

static _Thread_local bool indexed_requested;

bool RuntimeMeshBLASCache3D_IndexedRequested(void) {
    return indexed_requested;
}

bool RuntimeMeshBLASCache3D_SetIndexed(bool enabled) {
    bool previous = indexed_requested;
    indexed_requested = enabled;
    return previous;
}

static void release_geometry(RuntimeMeshBLASCache3DEntry *entry) {
    RuntimeTriangleMesh3D_Free(&entry->local_mesh);
    runtime_triangle_bvh_destroy(entry->indexed.bvh);
    free(entry->indexed.positions);
    free(entry->indexed.faces);
    entry->indexed = (RuntimeIndexedBLAS3D){0};
}

static int runtime_mesh_blas_cache_3d_find(
    const RayTracingRuntimeMeshAsset* asset,
    long long mtime_sec,
    long long mtime_nsec,
    long long file_size) {
    for (int i = 0; i < RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS; ++i) {
        if (!indexed_requested && gRuntimeMeshBLASCache3D[i].indexed.bvh) continue;
        if (runtime_mesh_blas_cache_3d_entry_matches(&gRuntimeMeshBLASCache3D[i],
                                                     asset,
                                                     mtime_sec,
                                                     mtime_nsec,
                                                     file_size)) {
            return i;
        }
    }
    return -1;
}

static int runtime_mesh_blas_cache_3d_slot_for(const RayTracingRuntimeMeshAsset* asset,
                                               const bool *in_use) {
    int free_slot = -1, victim = -1;
    if (!asset) return -1;
    for (int i = 0; i < RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS; ++i) {
        if (in_use[i]) continue;
        if (victim < 0) victim = i;
        RuntimeMeshBLASCache3DEntry* entry = &gRuntimeMeshBLASCache3D[i];
        if (!entry->valid) {
            if (free_slot < 0) free_slot = i;
            continue;
        }
        if (strcmp(entry->asset_id, asset->asset_id) == 0 &&
           strcmp(entry->graph_owner, asset->graph_owner) == 0 &&
            strcmp(entry->path, asset->path) == 0) {
            release_geometry(entry);
            memset(entry, 0, sizeof(*entry));
            gRuntimeMeshBLASCache3DDiagnostics.blasCacheInvalidations += 1u;
            return i;
        }
    }
    if (free_slot >= 0) return free_slot;

    /* The caller replaces the victim after the new BLAS is ready. Never
     * evict a slot already selected by this preparation pass. */
    if (victim >= 0) ++gRuntimeMeshBLASCache3DDiagnostics.blasCacheInvalidations;
    return victim;
}

static Vec3 runtime_mesh_blas_cache_3d_vertex_position(
    const CoreMeshAssetRuntimeVertex* vertex) {
    if (!vertex) return vec3(0.0, 0.0, 0.0);
    return vec3(vertex->position.x, vertex->position.y, vertex->position.z);
}

static RuntimeSurfaceMaterialVertex3D
runtime_mesh_blas_cache_3d_material_vertex(
    const ProceduralSurfaceMaterialSample* sample) {
    RuntimeSurfaceMaterialVertex3D value = {0};
    if (!sample) return value;
    value.colorR = sample->final_color_r;
    value.colorG = sample->final_color_g;
    value.colorB = sample->final_color_b;
    value.roughness = sample->final_roughness;
    value.snowLikelihood = sample->snow_likelihood;
    return value;
}

/* Compact only after persistent-pack validation and material binding.
 * A failed conversion leaves the original fully usable. Retain no pointers
 * into the loader document, which may be released before the BLAS cache. */
static bool move_indexed(const CoreMeshAssetRuntimeDocument *doc,
                         RuntimeTriangleMesh3D *mesh, RuntimeIndexedBLAS3D *out) {
    if (!RuntimeTriangleMesh3D_HasReadyBVH(mesh) || mesh->triangleCount <= 0 ||
        !mesh->triangles || !doc->vertices || !doc->triangles ||
        doc->vertex_count > UINT32_MAX || !doc->vertex_count ||
        doc->vertex_count > SIZE_MAX / sizeof(Vec3) ||
        (size_t)mesh->triangleCount > SIZE_MAX / sizeof(RuntimeIndexedFace3D)) return false;
    Vec3 *positions = malloc(doc->vertex_count * sizeof(*positions));
    RuntimeIndexedFace3D *faces = malloc((size_t)mesh->triangleCount * sizeof(*faces));
    if (!positions || !faces) goto fallback;
    for (size_t i = 0; i < doc->vertex_count; ++i)
        positions[i] = runtime_mesh_blas_cache_3d_vertex_position(&doc->vertices[i]);
    for (int i = 0; i < mesh->triangleCount; ++i) {
        const RuntimeTriangle3D *t = &mesh->triangles[i];
        int j = t->localTriangleIndex;
        if (j < 0 || (size_t)j >= doc->triangle_count || t->primitiveIndex != -1) goto fallback;
        const CoreMeshAssetRuntimeTriangle *f = &doc->triangles[j];
        if (f->a >= doc->vertex_count || f->b >= doc->vertex_count || f->c >= doc->vertex_count ||
            memcmp(&positions[f->a], &t->p0, sizeof(Vec3)) ||
            memcmp(&positions[f->b], &t->p1, sizeof(Vec3)) ||
            memcmp(&positions[f->c], &t->p2, sizeof(Vec3))) goto fallback;
        faces[i] = (RuntimeIndexedFace3D){f->a, f->b, f->c, j};
    }
    *out = (RuntimeIndexedBLAS3D){mesh->bvh, positions, faces, doc->vertex_count, mesh->triangleCount};
    mesh->bvh = NULL;
    RuntimeTriangleMesh3D_Free(mesh);
    return true;
fallback:
    free(positions);
    free(faces);
    return false;
}

static bool runtime_mesh_blas_cache_3d_build_local_mesh(
    const RayTracingRuntimeMeshAsset* asset,
    RuntimeTriangleMesh3D* out_mesh) {
    const CoreMeshAssetRuntimeDocument* document = NULL;
    RuntimeTriangle3D* triangles = NULL;
    int appended = 0;

    if (!asset || !out_mesh) {
        runtime_mesh_blas_cache_3d_set_diag("BLAS build failed: invalid input");
        return false;
    }
    document = &asset->document;
    RuntimeTriangleMesh3D_Init(out_mesh);
    if (document->triangle_count == 0u || !document->triangles ||
        document->vertex_count == 0u || !document->vertices) {
        return true;
    }
    if (document->triangle_count > (size_t)INT_MAX) {
        runtime_mesh_blas_cache_3d_set_diag("BLAS build failed: triangle count exceeds int range");
        return false;
    }

    triangles = (RuntimeTriangle3D*)calloc(document->triangle_count, sizeof(*triangles));
    if (!triangles) {
        runtime_mesh_blas_cache_3d_set_diag("BLAS build failed: triangle allocation failed");
        return false;
    }

    out_mesh->triangleCapacity = (int)document->triangle_count;
    for (size_t i = 0; i < document->triangle_count; ++i) {
        const CoreMeshAssetRuntimeTriangle* src = &document->triangles[i];
        RuntimeTriangle3D* dst = NULL;
        Vec3 p0;
        Vec3 p1;
        Vec3 p2;
        Vec3 normal;
        double normal_len = 0.0;

        if (src->a >= document->vertex_count ||
            src->b >= document->vertex_count ||
            src->c >= document->vertex_count) {
            continue;
        }
        p0 = runtime_mesh_blas_cache_3d_vertex_position(&document->vertices[src->a]);
        p1 = runtime_mesh_blas_cache_3d_vertex_position(&document->vertices[src->b]);
        p2 = runtime_mesh_blas_cache_3d_vertex_position(&document->vertices[src->c]);
        normal = vec3_cross(vec3_sub(p1, p0), vec3_sub(p2, p0));
        normal_len = vec3_length(normal);
        if (normal_len <= 1e-18) continue;
        normal = vec3_scale(normal, 1.0 / normal_len);

        dst = &triangles[appended++];
        dst->p0 = p0;
        dst->p1 = p1;
        dst->p2 = p2;
        dst->normal = normal;
        if (document->vertex_normal_count == document->vertex_count) {
            dst->vertexNormal0 = vec3(document->vertices[src->a].normal.x,
                                      document->vertices[src->a].normal.y,
                                      document->vertices[src->a].normal.z);
            dst->vertexNormal1 = vec3(document->vertices[src->b].normal.x,
                                      document->vertices[src->b].normal.y,
                                      document->vertices[src->b].normal.z);
            dst->vertexNormal2 = vec3(document->vertices[src->c].normal.x,
                                      document->vertices[src->c].normal.y,
                                      document->vertices[src->c].normal.z);
            dst->hasVertexNormals = true;
        }
        if(document->surface_corners && document->surface_corner_count==document->triangle_count*3) {
            dst->surfaceCorners = RuntimeTriangleMesh3D_AllocateCorners(out_mesh);
            if (!dst->surfaceCorners) {
                free(triangles);
                RuntimeTriangleMesh3D_Free(out_mesh);
                runtime_mesh_blas_cache_3d_set_diag("BLAS surface corner allocation failed");
                return false;
            }
            dst->hasSurfaceUV=true;memcpy(dst->uvSetId,document->uv_set_id,sizeof(dst->uvSetId));
            memcpy(dst->surfaceCorners,document->surface_corners+i*3,3 * sizeof(*dst->surfaceCorners));
            Vec3 n[3];for(int k=0;k<3;++k) n[k]=vec3(dst->surfaceCorners[k].normal.x,dst->surfaceCorners[k].normal.y,dst->surfaceCorners[k].normal.z);
            dst->hasVertexNormals=true;dst->vertexNormal0=n[0];dst->vertexNormal1=n[1];dst->vertexNormal2=n[2];
        }
        dst->twoSided = false;
        if (asset->procedural_surface_valid &&
            asset->procedural_material.valid &&
            asset->procedural_material.vertex_count ==
                document->vertex_count) {
            dst->hasProceduralSurfaceMaterial = true;
            dst->proceduralMaterial0 =
                runtime_mesh_blas_cache_3d_material_vertex(
                    &asset->procedural_material.vertex_samples[src->a]);
            dst->proceduralMaterial1 =
                runtime_mesh_blas_cache_3d_material_vertex(
                    &asset->procedural_material.vertex_samples[src->b]);
            dst->proceduralMaterial2 =
                runtime_mesh_blas_cache_3d_material_vertex(
                    &asset->procedural_material.vertex_samples[src->c]);
        }
        dst->primitiveIndex = -1;
        dst->sceneObjectIndex = -1;
        dst->localTriangleIndex = (int)i;
    }

    if (appended <= 0) {
        free(triangles);
        out_mesh->triangleCapacity = 0;
        return true;
    }
    out_mesh->triangles = triangles;
    out_mesh->triangleCount = appended;
    out_mesh->triangleCapacity = appended;
    out_mesh->bvhDirty = true;
    if (!RuntimeTriangleMesh3D_BuildBVH(out_mesh)) {
        runtime_mesh_blas_cache_3d_set_diag(RuntimeTriangleMesh3D_BVHLastDiagnostics());
        RuntimeTriangleMesh3D_Free(out_mesh);
        return false;
    }
    return true;
}

static bool runtime_mesh_blas_cache_3d_apply_material_binding(
    const RayTracingRuntimeMeshAsset* asset,
    RuntimeTriangleMesh3D* mesh) {
    const CoreMeshAssetRuntimeDocument* document = NULL;
    if (!asset || !mesh) return false;
    if (!asset->procedural_solid_material_valid) return true;
    document = &asset->document;
    for (int i = 0; i < mesh->triangleCount; ++i) {
        RuntimeTriangle3D* triangle = &mesh->triangles[i];
        ProceduralSolidMaterialPreset material =
            PROCEDURAL_SOLID_MATERIAL_DEFAULT;
        int source_index = triangle->localTriangleIndex;
        if (source_index < 0 ||
            (size_t)source_index >= document->triangle_count ||
            !ProceduralSolidMaterialBindingV1_Resolve(
                &asset->procedural_solid_material_binding,
                document->triangles[source_index].surface_group_id,
                &material,
                NULL)) {
            runtime_mesh_blas_cache_3d_set_diag(
                "BLAS material binding failed: triangle region unresolved");
            return false;
        }
        triangle->hasRegionMaterial = true;
        triangle->regionMaterialId = (int)material;
        if (asset->procedural_solid_authored_material_valid) {
            if (asset->procedural_solid_material_graph_valid &&
                (size_t)source_index <
                    asset->procedural_solid_composed_triangle_material_count) {
                triangle->hasRegionAuthoredMaterial = true;
                triangle->regionAuthoredMaterial =
                    asset->procedural_solid_composed_triangle_materials[
                        source_index];
                if (asset->procedural_solid_material_runtime_program.valid) {
                    triangle->proceduralSolidMaterialRuntimeProgram =
                        &asset->procedural_solid_material_runtime_program;
                }
            } else {
                const ProceduralSolidAuthoredMaterialV1* authored =
                    runtime_mesh_asset_resolve_procedural_solid_authored_material(
                        asset,
                        document->triangles[source_index].surface_group_id);
                if (authored) {
                    triangle->hasRegionAuthoredMaterial = true;
                    triangle->regionAuthoredMaterial = authored->surface;
                }
            }
        }
    }
    return true;
}

static uint64_t runtime_mesh_blas_cache_3d_cached_asset_count(void) {
    uint64_t count = 0u;
    for (int i = 0; i < RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS; ++i) {
        if (gRuntimeMeshBLASCache3D[i].valid) count += 1u;
    }
    return count;
}

bool RuntimeMeshBLASCache3D_PrepareAssetSet(
    const RayTracingRuntimeMeshAssetSet* mesh_assets) {
    uint64_t call_hits = 0u;
    uint64_t call_misses = 0u;
    bool had_assets = false;
    RayTracingRuntimeMeshAssetPersistentCacheMode persistent_mode =
        runtime_mesh_blas_cache_3d_persistent_mode();
    bool persistent_can_read =
        runtime_mesh_blas_cache_3d_persistent_reads_enabled(persistent_mode);
    bool persistent_can_write =
        runtime_mesh_blas_cache_3d_persistent_writes_enabled(persistent_mode);

    runtime_mesh_blas_cache_3d_set_diag("ok");
    gRuntimeMeshBLASCache3DDiagnostics.blasPrepareCalls += 1u;
    if (!mesh_assets || mesh_assets->asset_count <= 0) {
        gRuntimeMeshBLASCache3DDiagnostics.enabled = false;
        gRuntimeMeshBLASCache3DDiagnostics.reuseStatus =
            RUNTIME_SCENE_ACCEL_3D_REUSE_DISABLED;
        gRuntimeMeshBLASCache3DDiagnostics.blasCachedAssetCount =
            runtime_mesh_blas_cache_3d_cached_asset_count();
        return true;
    }

    bool in_use[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS] = {false};
    had_assets = true;
    for (int i = 0; i < mesh_assets->asset_count; ++i) {
        const RayTracingRuntimeMeshAsset* asset = &mesh_assets->assets[i];
        long long mtime_sec = 0;
        long long mtime_nsec = 0;
        long long file_size = 0;
        int cached_index = -1;
        int slot = -1;
        RuntimeMeshBLASCache3DEntry* entry = NULL;
        RuntimeTriangleMesh3D local_mesh;
        struct timespec build_start = {0};
        char accel_cache_path[RAY_TRACING_RUNTIME_MESH_ASSET_PATH_MAX] = {0};
        bool accel_cache_path_ok = false;
        RuntimeMeshAccelPack3DKey accel_key;
        char cache_dir[RAY_TRACING_RUNTIME_MESH_ASSET_PATH_MAX];
        bool loaded_persistent = false;

        runtime_mesh_blas_cache_3d_stamp_path(asset->path,
                                              &mtime_sec,
                                              &mtime_nsec,
                                              &file_size);
        cached_index = runtime_mesh_blas_cache_3d_find(asset,
                                                       mtime_sec,
                                                       mtime_nsec,
                                                       file_size);
        if (cached_index >= 0) {
            gRuntimeMeshBLASCache3DDiagnostics.blasCacheHits += 1u;
            in_use[cached_index] = true;
            call_hits += 1u;
            continue;
        }

        gRuntimeMeshBLASCache3DDiagnostics.blasCacheMisses += 1u;
        call_misses += 1u;
        slot = runtime_mesh_blas_cache_3d_slot_for(asset, in_use);
        if (slot < 0) {
            runtime_mesh_blas_cache_3d_set_diag("BLAS cache failed: no cache slot available");
            return false;
        }
        memset(&local_mesh, 0, sizeof(local_mesh));
        if (persistent_mode == RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_REFRESH) {
            gRuntimeMeshBLASCache3DDiagnostics.blasPersistentCacheRefreshes += 1u;
        }
        if (!asset->procedural_surface_valid && asset->path[0] &&
            asset->document.triangle_count > 0u &&
            asset->document.triangle_count <= (size_t)UINT32_MAX &&
            (persistent_can_read || persistent_can_write)) {
            runtime_mesh_blas_cache_3d_accel_key(asset, &accel_key);
            accel_cache_path_ok = asset->source_sha256[0] &&
                runtime_mesh_blas_cache_3d_accel_cache_dir(cache_dir, sizeof(cache_dir)) &&
                accel_path(cache_dir, asset->source_sha256, accel_cache_path, sizeof(accel_cache_path));
        }
        if (persistent_can_read && accel_cache_path_ok &&
            core_io_path_exists(accel_cache_path)) {
            char pack_diag[256] = {0};
            struct timespec read_start = {0};
            (void)clock_gettime(CLOCK_MONOTONIC, &read_start);
            loaded_persistent =
                RuntimeMeshAccelPack3D_ReadCacheFile(accel_cache_path,
                                                     &accel_key,
                                                     &local_mesh,
                                                     pack_diag,
                                                     sizeof(pack_diag));
            gRuntimeMeshBLASCache3DDiagnostics.blasPersistentCacheReadMs +=
                runtime_mesh_blas_cache_3d_elapsed_ms_since(&read_start);
            if (loaded_persistent) {
                gRuntimeMeshBLASCache3DDiagnostics.blasPersistentCacheHits += 1u;
            } else {
                gRuntimeMeshBLASCache3DDiagnostics.blasPersistentCacheInvalidations += 1u;
            }
        }
        if (!loaded_persistent && accel_cache_path_ok &&
            (persistent_can_read || persistent_can_write)) {
            gRuntimeMeshBLASCache3DDiagnostics.blasPersistentCacheMisses += 1u;
        }
        if (!loaded_persistent) {
            (void)clock_gettime(CLOCK_MONOTONIC, &build_start);
            if (!runtime_mesh_blas_cache_3d_build_local_mesh(asset, &local_mesh)) {
                gRuntimeMeshBLASCache3DDiagnostics.blasBuildMs +=
                    runtime_mesh_blas_cache_3d_elapsed_ms_since(&build_start);
                return false;
            }
            gRuntimeMeshBLASCache3DDiagnostics.blasBuildMs +=
                runtime_mesh_blas_cache_3d_elapsed_ms_since(&build_start);
            if (persistent_can_write && accel_cache_path_ok &&
                RuntimeTriangleMesh3D_HasReadyBVH(&local_mesh)) {
                char pack_diag[256] = {0};
                struct timespec write_start = {0};
                (void)clock_gettime(CLOCK_MONOTONIC, &write_start);
                if (RuntimeMeshAccelPack3D_WriteCacheFile(accel_cache_path,
                                                          &accel_key,
                                                          &local_mesh,
                                                          pack_diag,
                                                          sizeof(pack_diag))) {
                    gRuntimeMeshBLASCache3DDiagnostics.blasPersistentCacheWrites += 1u;
                }
                gRuntimeMeshBLASCache3DDiagnostics.blasPersistentCacheWriteMs +=
                    runtime_mesh_blas_cache_3d_elapsed_ms_since(&write_start);
            }
            gRuntimeMeshBLASCache3DDiagnostics.blasFullRebuilds += 1u;
        }
        if (!runtime_mesh_blas_cache_3d_apply_material_binding(
                asset, &local_mesh)) {
            RuntimeTriangleMesh3D_Free(&local_mesh);
            return false;
        }

        in_use[slot] = true;
        entry = &gRuntimeMeshBLASCache3D[slot];
        release_geometry(entry);
        memset(entry, 0, sizeof(*entry));
        entry->valid = true;
        memcpy(entry->source_sha256, asset->source_sha256, sizeof(entry->source_sha256));
        strcpy(entry->graph_owner, asset->graph_owner);
        strcpy(entry->effective_graph_digest, asset->effective_graph_digest);
        entry->graph_generation = asset->graph_generation;
        snprintf(entry->asset_id, sizeof(entry->asset_id), "%s", asset->asset_id);
        snprintf(entry->path, sizeof(entry->path), "%s", asset->path);
        entry->mtime_sec = mtime_sec;
        entry->mtime_nsec = mtime_nsec;
        entry->file_size = file_size;
        entry->vertex_count = asset->document.vertex_count;
        entry->source_triangle_count = asset->document.triangle_count;
        snprintf(entry->procedural_cache_identity_sha256,
                 sizeof(entry->procedural_cache_identity_sha256), "%s",
                 asset->procedural_surface_valid
                     ? asset->procedural_manifest.cache_identity_sha256
                     : "");
        if (!runtime_mesh_blas_cache_3d_material_binding_digest(
                asset,
                entry->procedural_solid_material_binding_digest_sha256)) {
            RuntimeTriangleMesh3D_Free(&local_mesh);
            memset(entry, 0, sizeof(*entry));
            runtime_mesh_blas_cache_3d_set_diag(
                "BLAS material binding failed: digest unavailable");
            return false;
        }
        if (!runtime_mesh_blas_cache_3d_authored_binding_digest(
                asset,
                entry->procedural_solid_authored_binding_digest_sha256)) {
            RuntimeTriangleMesh3D_Free(&local_mesh);
            memset(entry, 0, sizeof(*entry));
            runtime_mesh_blas_cache_3d_set_diag(
                "BLAS authored material binding failed: digest unavailable");
            return false;
        }
        if (!indexed_requested) {
            entry->local_mesh = local_mesh;
        } else if (!move_indexed(&asset->document, &local_mesh, &entry->indexed)) {
            RuntimeTriangleMesh3D_Free(&local_mesh);
            memset(entry, 0, sizeof(*entry));
            runtime_mesh_blas_cache_3d_set_diag("compact geometry requires indexed mesh acceleration");
            return false;
        }
    }

    gRuntimeMeshBLASCache3DDiagnostics.enabled = had_assets;
    gRuntimeMeshBLASCache3DDiagnostics.blasCachedAssetCount =
        runtime_mesh_blas_cache_3d_cached_asset_count();
    if (call_misses > 0u) {
        gRuntimeMeshBLASCache3DDiagnostics.reuseStatus =
            RUNTIME_SCENE_ACCEL_3D_REUSE_REBUILT;
    } else if (call_hits > 0u) {
        gRuntimeMeshBLASCache3DDiagnostics.reuseStatus =
            RUNTIME_SCENE_ACCEL_3D_REUSE_REUSED;
    } else {
        gRuntimeMeshBLASCache3DDiagnostics.reuseStatus =
            RUNTIME_SCENE_ACCEL_3D_REUSE_DISABLED;
    }
    return true;
}

bool RuntimeMeshBLASCache3D_FindAsset(const RayTracingRuntimeMeshAsset* asset,
                                      RuntimeMeshBLASCache3DView* out_view) {
    long long mtime_sec = 0;
    long long mtime_nsec = 0;
    long long file_size = 0;
    int cached_index = -1;
    RuntimeMeshBLASCache3DEntry* entry = NULL;

    if (out_view) memset(out_view, 0, sizeof(*out_view));
    if (!asset || !out_view) return false;

    runtime_mesh_blas_cache_3d_stamp_path(asset->path,
                                          &mtime_sec,
                                          &mtime_nsec,
                                          &file_size);
    cached_index = runtime_mesh_blas_cache_3d_find(asset,
                                                   mtime_sec,
                                                   mtime_nsec,
                                                   file_size);
    if (cached_index < 0) {
        runtime_mesh_blas_cache_3d_set_diag("BLAS lookup failed: asset not cached");
        return false;
    }

    entry = &gRuntimeMeshBLASCache3D[cached_index];
    out_view->ready = entry->indexed.bvh || RuntimeTriangleMesh3D_HasReadyBVH(&entry->local_mesh);
    snprintf(out_view->assetId, sizeof(out_view->assetId), "%s", entry->asset_id);
    snprintf(out_view->path, sizeof(out_view->path), "%s", entry->path);
    out_view->mtimeSec = entry->mtime_sec;
    out_view->mtimeNsec = entry->mtime_nsec;
    out_view->fileSize = entry->file_size;
    out_view->vertexCount = entry->vertex_count;
    out_view->sourceTriangleCount = entry->source_triangle_count;
    out_view->localMesh = entry->indexed.bvh ? NULL : &entry->local_mesh;
    out_view->indexedBLAS = entry->indexed.bvh ? &entry->indexed : NULL;
    return out_view->ready;
}

void RuntimeMeshBLASCache3D_SnapshotDiagnostics(
    RuntimeSceneAcceleration3DDiagnostics* out_diagnostics) {
    if (!out_diagnostics) return;
    *out_diagnostics = gRuntimeMeshBLASCache3DDiagnostics;
    out_diagnostics->blasCachedAssetCount =
        runtime_mesh_blas_cache_3d_cached_asset_count();
}

void RuntimeMeshBLASCache3D_ResetForTests(void) {
    for (int i = 0; i < RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS; ++i) {
        release_geometry(&gRuntimeMeshBLASCache3D[i]);
        memset(&gRuntimeMeshBLASCache3D[i], 0, sizeof(gRuntimeMeshBLASCache3D[i]));
    }
    gRuntimeMeshBLASCache3DDiagnostics =
        RuntimeSceneAcceleration3DDiagnostics_Disabled();
    runtime_mesh_blas_cache_3d_set_diag("ok");
}

const char* RuntimeMeshBLASCache3D_LastDiagnostics(void) {
    return gRuntimeMeshBLASCache3DLastDiagnostics;
}
