#pragma once

#include <stdbool.h>

#include "core_mesh_preview.h"
#include "import/runtime_mesh_asset_loader.h"

/* Shared material placements still require individual preview slots. */
/* Match the loader's dense shared-material placement ceiling. */
#define SCENE_EDITOR_MESH_PREVIEW_MAX_PLACEMENTS 8192
#define SCENE_EDITOR_MESH_PREVIEW_INTERACTIVE_LOD_TRIANGLES 8000u
#define SCENE_EDITOR_MESH_PREVIEW_LOD_TRIANGLES 18000u

void SceneEditorMeshPreviewStoreReset(void);
void SceneEditorMeshPreviewStorePrepare(const RayTracingRuntimeMeshAssetSet* assets);
const CoreMeshPreviewLodMesh* SceneEditorMeshPreviewStoreGet(int asset_index);
const CoreMeshPreviewLodMesh* SceneEditorMeshPreviewStoreGetForQuality(int asset_index,
                                                                       bool interactive);
const CoreMeshAssetRuntimeContract* SceneEditorMeshPreviewStoreGetContract(int asset_index);
const CoreMeshAssetBounds3* SceneEditorMeshPreviewStoreGetBounds(int asset_index);
int SceneEditorMeshPreviewStoreInstanceCount(void);
const RayTracingRuntimeMeshAssetInstance* SceneEditorMeshPreviewStoreGetInstance(
    int instance_index);
bool SceneEditorMeshPreviewStoreHasSceneObject(int scene_object_index);
int SceneEditorMeshPreviewStoreRecoveredInstanceCount(void);
int SceneEditorMeshPreviewStoreBoundsFallbackInstanceCount(void);
bool SceneEditorMeshPreviewStoreInstanceUsesBoundsFallback(int instance_index);
bool SceneEditorMeshPreviewStoreSceneObjectUsesBoundsFallback(int scene_object_index);
bool SceneEditorMeshPreviewStoreIsValid(int asset_index);
bool SceneEditorMeshPreviewStoreGetVertexNormal(int asset_index,
                                                size_t vertex_index,
                                                bool interactive,
                                                CoreObjectVec3* out_normal);

/* Session-only weather overlay for a single smooth mesh. */
void SceneEditorWeatherRevert(void);
bool SceneEditorWeatherInstall(const char *path,const char *id);
uint64_t SceneEditorWeatherGeneration(void);
const double *SceneEditorWeatherCuts(const CoreMeshPreviewLodMesh *mesh,const double **depths);
const CoreObjectVec3 *SceneEditorWeatherRest(const CoreMeshPreviewLodMesh *mesh);
