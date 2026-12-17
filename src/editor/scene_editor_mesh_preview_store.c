#include "editor/scene_editor_material_perf.h"
#include "editor/scene_editor_mesh_preview_store.h"

#include "editor/scene_editor_mesh_preview_contract.h"
#include "editor/scene_editor_mesh_preview_shading.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct SceneEditorMeshPreviewStore {
    int asset_count;
    int instance_count;
    int recovered_instance_count;
    int bounds_fallback_instance_count;
    bool valid[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    bool contract_valid[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    bool bounds_valid[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    char asset_ids[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS][64];
    CoreMeshAssetBounds3 bounds[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    CoreObjectVec3* vertex_normals[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    size_t vertex_normal_counts[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    CoreObjectVec3* interactive_vertex_normals[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    size_t interactive_vertex_normal_counts[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    CoreMeshAssetRuntimeContract contracts[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    bool interactive_valid[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    CoreMeshPreviewLodMesh interactive_lods[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    CoreMeshPreviewLodMesh lods[RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS];
    RayTracingRuntimeMeshAssetInstance
        instances[SCENE_EDITOR_MESH_PREVIEW_MAX_PLACEMENTS];
} SceneEditorMeshPreviewStore;

static SceneEditorMeshPreviewStore g_mesh_preview_store;
#include <math.h>
#include "scene_editor_weather_mesh.inc"

static void scene_editor_mesh_preview_store_copy_asset_id(int asset_index,
                                                          const char* asset_id) {
    if (asset_index < 0 ||
        asset_index >= RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS ||
        !asset_id) {
        return;
    }
    snprintf(g_mesh_preview_store.asset_ids[asset_index],
             sizeof(g_mesh_preview_store.asset_ids[asset_index]),
             "%s",
             asset_id);
}

static void scene_editor_mesh_preview_store_add_instance(
    const RayTracingRuntimeMeshAssetInstance* source) {
    if (!source ||
        g_mesh_preview_store.instance_count >=
            SCENE_EDITOR_MESH_PREVIEW_MAX_PLACEMENTS ||
        !SceneEditorMeshPreviewStoreGetBounds(source->asset_index)) {
        return;
    }
    g_mesh_preview_store.instances[g_mesh_preview_store.instance_count++] = *source;
    if (!SceneEditorMeshPreviewStoreIsValid(source->asset_index)) {
        g_mesh_preview_store.bounds_fallback_instance_count += 1;
    }
}

void SceneEditorMeshPreviewStoreReset(void) {
    SceneEditorWeatherRevert();
    for (int i = 0; i < RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS; ++i) {
        SceneEditorMeshPreviewFreeLod(&g_mesh_preview_store.interactive_lods[i]);
        SceneEditorMeshPreviewFreeLod(&g_mesh_preview_store.lods[i]);
        free(g_mesh_preview_store.vertex_normals[i]);
        free(g_mesh_preview_store.interactive_vertex_normals[i]);
    }
    memset(&g_mesh_preview_store, 0, sizeof(g_mesh_preview_store));
}

static bool scene_editor_mesh_preview_store_build_vertex_normals(
    int asset_index,
    const CoreMeshAssetRuntimeDocument* document,
    const CoreMeshPreviewLodMesh* lod,
    bool interactive) {
    CoreObjectVec3* normals = NULL;
    if (asset_index < 0 || asset_index >= RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS ||
        !document || !lod || lod->vertex_count == 0u) {
        return false;
    }
    normals = (CoreObjectVec3*)malloc(lod->vertex_count * sizeof(*normals));
    if (!normals) return false;
    if (SceneEditorMeshPreviewLodUsesSourceVertexIndices(lod) &&
        document->vertex_normal_count == document->vertex_count) {
        for (size_t i = 0u; i < lod->vertex_count; ++i) {
            normals[i] = document->vertices[i].normal;
        }
    } else if (!SceneEditorMeshPreviewBuildSmoothNormals(
                   lod, normals, lod->vertex_count)) {
        free(normals);
        return false;
    }
    if (interactive) {
        g_mesh_preview_store.interactive_vertex_normals[asset_index] = normals;
        g_mesh_preview_store.interactive_vertex_normal_counts[asset_index] = lod->vertex_count;
    } else {
        g_mesh_preview_store.vertex_normals[asset_index] = normals;
        g_mesh_preview_store.vertex_normal_counts[asset_index] = lod->vertex_count;
    }
    return true;
}

static void scene_editor_mesh_preview_store_prepare(const RayTracingRuntimeMeshAssetSet* assets) {
    SceneEditorMeshPreviewStoreReset();
    if (!assets) return;
    for (int i = 0; i < assets->asset_count &&
                    i < RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS; ++i) {
        g_mesh_preview_store.contracts[i] = assets->assets[i].document.contract;
        g_mesh_preview_store.contract_valid[i] = true;
        g_mesh_preview_store.bounds[i] =
            assets->assets[i].document.contract.local_bounds;
        g_mesh_preview_store.bounds_valid[i] = true;
        scene_editor_mesh_preview_store_copy_asset_id(
            i, assets->assets[i].document.contract.asset_id);
        core_mesh_preview_lod_mesh_init(&g_mesh_preview_store.interactive_lods[i]);
        core_mesh_preview_lod_mesh_init(&g_mesh_preview_store.lods[i]);
        g_mesh_preview_store.valid[i] = SceneEditorMeshPreviewBuildLod(
            &assets->assets[i].document,
            assets->assets[i].procedural_solid_material_runtime_program.valid ? assets->assets[i].document.triangle_count : SCENE_EDITOR_MESH_PREVIEW_LOD_TRIANGLES,
            &g_mesh_preview_store.lods[i]);
        if (assets->assets[i].procedural_solid_material_runtime_program.valid) {
            g_mesh_preview_store.lods[i].attribute_protected = true;
        }
        /* Protected attributes require exact geometry at both qualities. Keep
         * one owned mesh; the quality getter already falls back to this LOD. */
        if (!g_mesh_preview_store.valid[i] ||
            !g_mesh_preview_store.lods[i].attribute_protected) {
            g_mesh_preview_store.interactive_valid[i] = SceneEditorMeshPreviewBuildLod(
                &assets->assets[i].document,
                SCENE_EDITOR_MESH_PREVIEW_INTERACTIVE_LOD_TRIANGLES,
                &g_mesh_preview_store.interactive_lods[i]);
        }
        if (g_mesh_preview_store.valid[i]) {
            (void)scene_editor_mesh_preview_store_build_vertex_normals(
                i, &assets->assets[i].document, &g_mesh_preview_store.lods[i], false);
            if (g_mesh_preview_store.interactive_valid[i]) {
                (void)scene_editor_mesh_preview_store_build_vertex_normals(
                    i,
                    &assets->assets[i].document,
                    &g_mesh_preview_store.interactive_lods[i],
                    true);
            }
        }
        g_mesh_preview_store.asset_count = i + 1;
    }
    for (int i = 0; i < assets->instance_count; ++i) {
        const RayTracingRuntimeMeshAssetInstance* source = &ray_tracing_mesh_instances(assets)[i];
        scene_editor_mesh_preview_store_add_instance(source);
    }
    for (int i = 0; i < assets->skipped_instance_count; ++i) {
        const RayTracingRuntimeMeshAssetSkippedInstance* skipped =
            &assets->skipped_instances[i];
        CoreMeshAssetRuntimeDocument document;
        RayTracingRuntimeMeshAssetInstance recovered = skipped->preview_instance;
        int asset_index = -1;
        for (int existing = 0; existing < g_mesh_preview_store.asset_count; ++existing) {
            if (g_mesh_preview_store.bounds_valid[existing] &&
                strcmp(g_mesh_preview_store.asset_ids[existing],
                       skipped->asset_id) == 0) {
                asset_index = existing;
                break;
            }
        }
        if (asset_index < 0) {
            if (g_mesh_preview_store.asset_count >= RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS)
                continue;
            CoreResult load_result;
            asset_index = g_mesh_preview_store.asset_count;
            core_mesh_asset_runtime_document_init(&document);
            load_result = core_mesh_asset_runtime_document_load_file(skipped->path, &document);
            if (load_result.code != CORE_OK ||
                strcmp(document.contract.asset_id, skipped->asset_id) != 0) {
                core_mesh_asset_runtime_document_free(&document);
                if (!skipped->preview.preview_metadata_valid ||
                    strcmp(skipped->preview.metadata.asset_id,
                           skipped->asset_id) != 0) {
                    continue;
                }
                g_mesh_preview_store.bounds[asset_index] =
                    skipped->preview.metadata.local_bounds;
                g_mesh_preview_store.bounds_valid[asset_index] = true;
                scene_editor_mesh_preview_store_copy_asset_id(
                    asset_index, skipped->asset_id);
                g_mesh_preview_store.asset_count += 1;
            } else {
                g_mesh_preview_store.contracts[asset_index] = document.contract;
                g_mesh_preview_store.contract_valid[asset_index] = true;
                g_mesh_preview_store.bounds[asset_index] =
                    document.contract.local_bounds;
                g_mesh_preview_store.bounds_valid[asset_index] = true;
                scene_editor_mesh_preview_store_copy_asset_id(
                    asset_index, document.contract.asset_id);
                core_mesh_preview_lod_mesh_init(
                    &g_mesh_preview_store.lods[asset_index]);
                core_mesh_preview_lod_mesh_init(
                    &g_mesh_preview_store.interactive_lods[asset_index]);
                g_mesh_preview_store.valid[asset_index] = SceneEditorMeshPreviewBuildLod(
                    &document, SCENE_EDITOR_MESH_PREVIEW_LOD_TRIANGLES,
                    &g_mesh_preview_store.lods[asset_index]);
                if (!g_mesh_preview_store.valid[asset_index] ||
                    !g_mesh_preview_store.lods[asset_index].attribute_protected) {
                    g_mesh_preview_store.interactive_valid[asset_index] =
                        SceneEditorMeshPreviewBuildLod(
                            &document, SCENE_EDITOR_MESH_PREVIEW_INTERACTIVE_LOD_TRIANGLES,
                            &g_mesh_preview_store.interactive_lods[asset_index]);
                }
                if (g_mesh_preview_store.valid[asset_index]) {
                    (void)scene_editor_mesh_preview_store_build_vertex_normals(
                        asset_index,
                        &document,
                        &g_mesh_preview_store.lods[asset_index],
                        false);
                }
                if (g_mesh_preview_store.interactive_valid[asset_index]) {
                    (void)scene_editor_mesh_preview_store_build_vertex_normals(
                        asset_index,
                        &document,
                        &g_mesh_preview_store.interactive_lods[asset_index],
                        true);
                }
                g_mesh_preview_store.asset_count += 1;
                core_mesh_asset_runtime_document_free(&document);
            }
        }
        recovered.asset_index = asset_index;
        scene_editor_mesh_preview_store_add_instance(&recovered);
        if (SceneEditorMeshPreviewStoreIsValid(asset_index)) {
            g_mesh_preview_store.recovered_instance_count += 1;
        }
    }
}

const CoreMeshPreviewLodMesh* SceneEditorMeshPreviewStoreGet(int asset_index) {
    if (!SceneEditorMeshPreviewStoreIsValid(asset_index)) return NULL;
    if (asset_index==weather_asset) return &weather_lod;
    return &g_mesh_preview_store.lods[asset_index];
}

const CoreMeshPreviewLodMesh* SceneEditorMeshPreviewStoreGetForQuality(int asset_index,
                                                                       bool interactive) {
    if (!SceneEditorMeshPreviewStoreIsValid(asset_index)) return NULL;
    if (asset_index==weather_asset) return &weather_lod;
    if (interactive && g_mesh_preview_store.interactive_valid[asset_index]) {
        return &g_mesh_preview_store.interactive_lods[asset_index];
    }
    return &g_mesh_preview_store.lods[asset_index];
}

const CoreMeshAssetRuntimeContract* SceneEditorMeshPreviewStoreGetContract(int asset_index) {
    if (asset_index < 0 ||
        asset_index >= RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS ||
        !g_mesh_preview_store.contract_valid[asset_index]) {
        return NULL;
    }
    return &g_mesh_preview_store.contracts[asset_index];
}

const CoreMeshAssetBounds3* SceneEditorMeshPreviewStoreGetBounds(int asset_index) {
    if (asset_index < 0 ||
        asset_index >= RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS ||
        !g_mesh_preview_store.bounds_valid[asset_index]) {
        return NULL;
    }
    if (asset_index==weather_asset) return &weather_bounds;
    return &g_mesh_preview_store.bounds[asset_index];
}

int SceneEditorMeshPreviewStoreInstanceCount(void) {
    return g_mesh_preview_store.instance_count;
}

const RayTracingRuntimeMeshAssetInstance* SceneEditorMeshPreviewStoreGetInstance(
    int instance_index) {
    if (instance_index < 0 || instance_index >= g_mesh_preview_store.instance_count) return NULL;
    return &g_mesh_preview_store.instances[instance_index];
}

bool SceneEditorMeshPreviewStoreHasSceneObject(int scene_object_index) {
    for (int i = 0; i < g_mesh_preview_store.instance_count; ++i) {
        if (g_mesh_preview_store.instances[i].scene_object_index == scene_object_index) return true;
    }
    return false;
}

int SceneEditorMeshPreviewStoreRecoveredInstanceCount(void) {
    return g_mesh_preview_store.recovered_instance_count;
}

int SceneEditorMeshPreviewStoreBoundsFallbackInstanceCount(void) {
    return g_mesh_preview_store.bounds_fallback_instance_count;
}

bool SceneEditorMeshPreviewStoreInstanceUsesBoundsFallback(int instance_index) {
    const RayTracingRuntimeMeshAssetInstance* instance =
        SceneEditorMeshPreviewStoreGetInstance(instance_index);
    return instance && SceneEditorMeshPreviewStoreGetBounds(instance->asset_index) &&
           !SceneEditorMeshPreviewStoreIsValid(instance->asset_index);
}

bool SceneEditorMeshPreviewStoreSceneObjectUsesBoundsFallback(int scene_object_index) {
    for (int i = 0; i < g_mesh_preview_store.instance_count; ++i) {
        if (g_mesh_preview_store.instances[i].scene_object_index ==
                scene_object_index &&
            SceneEditorMeshPreviewStoreInstanceUsesBoundsFallback(i)) {
            return true;
        }
    }
    return false;
}

bool SceneEditorMeshPreviewStoreIsValid(int asset_index) {
    return asset_index >= 0 && asset_index < RAY_TRACING_RUNTIME_MESH_ASSET_MAX_ASSETS &&
           g_mesh_preview_store.valid[asset_index];
}

bool SceneEditorMeshPreviewStoreGetVertexNormal(int asset_index,
                                                size_t vertex_index,
                                                bool interactive,
                                                CoreObjectVec3* out_normal) {
    CoreObjectVec3* normals = NULL;
    size_t normal_count = 0u;
    if (out_normal) memset(out_normal, 0, sizeof(*out_normal));
    if (!out_normal || !SceneEditorMeshPreviewStoreIsValid(asset_index)) {
        return false;
    }
    if (asset_index==weather_asset) {
        normals=weather_normals;
        normal_count=weather_lod.vertex_count;
    } else if (interactive && g_mesh_preview_store.interactive_vertex_normals[asset_index]) {
        normals = g_mesh_preview_store.interactive_vertex_normals[asset_index];
        normal_count = g_mesh_preview_store.interactive_vertex_normal_counts[asset_index];
    } else {
        normals = g_mesh_preview_store.vertex_normals[asset_index];
        normal_count = g_mesh_preview_store.vertex_normal_counts[asset_index];
    }
    if (!normals || vertex_index >= normal_count) return false;
    *out_normal = normals[vertex_index];
    return true;
}

void SceneEditorMeshPreviewStorePrepare(const RayTracingRuntimeMeshAssetSet* assets) {
    uint64_t start=SceneEditorMaterialPerfNow();
    scene_editor_mesh_preview_store_prepare(assets);
    if (assets && SceneEditorMeshPreviewStoreInstanceCount() !=
        assets->instance_count + assets->skipped_instance_count) {
        fprintf(stderr,"Mesh preview prepared %d of %d placements (capacity %d)\n",
                SceneEditorMeshPreviewStoreInstanceCount(),
                assets->instance_count + assets->skipped_instance_count,
                SCENE_EDITOR_MESH_PREVIEW_MAX_PLACEMENTS);
    }
    SceneEditorMaterialPerfAdd(SCENE_MATERIAL_PERF_GEOMETRY,start);
}
