#include "import/runtime_sequence_source.h"
#include "import/runtime_scene_bridge.h"
#include "import/runtime_rigid_result.h"
bool runtime_scene_bridge_apply_json_prepared(const char *,RuntimeSceneBridgePreflight *,RuntimeRigidResult *);

#include "config/config_manager.h"
#include "core_io.h"
#include "import/runtime_curve_asset_loader.h"
#include "import/runtime_mesh_asset_loader.h"
#include "import/runtime_scene_bridge_json_utils.h"
#include "import/runtime_scene_volume_defaults.h"
#include "render/runtime_surface_sampling.h"
#include <limits.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Reject stale maps before a replacement mesh can reinterpret vertex IDs. */
static bool rest_meshes_match(json_object *root,const RayTracingRuntimeMeshAssetSet *set,
                              char *diagnostic,size_t size) {
    json_object *objects=json_object_object_get(root,"objects");
    if (!json_object_is_type(objects,json_type_array)) return true;
    for (size_t i=0;i<json_object_array_length(objects);++i) {
        json_object *o=json_object_array_get_idx(objects,i);
        json_object *ext=json_object_object_get(o,"extensions");
        json_object *rt=json_object_object_get(ext,"ray_tracing");
        json_object *map=json_object_object_get(rt,"rest_surface_v1");
        if (!map) continue;
        const char *id=json_object_get_string(json_object_object_get(o,"object_id"));
        json_object *points=json_object_object_get(map,"positions");
        json_object *hash=json_object_object_get(map,"topology");
        const RayTracingRuntimeMeshAssetInstance *items=ray_tracing_mesh_instances(set);
        const CoreMeshAssetRuntimeDocument *mesh=NULL;
        for (int j=0;id && j<set->instance_count;++j) {
            int a=items[j].asset_index;
            if (a>=0 && a<set->asset_count && !strcmp(id,items[j].object_id))
                mesh=&set->assets[a].document;
        }
        if (!mesh || !json_object_is_type(points,json_type_array) ||
            json_object_array_length(points)!=mesh->vertex_count ||
            !json_object_is_type(hash,json_type_int)) goto stale;
        uint32_t digest=2166136261u;
        for (size_t j=0;j<mesh->triangle_count;++j) {
            const CoreMeshAssetRuntimeTriangle *t=&mesh->triangles[j];
            digest=(digest^(uint32_t)t->a)*16777619u;
            digest=(digest^(uint32_t)t->b)*16777619u;
            digest=(digest^(uint32_t)t->c)*16777619u;
        }
        if (json_object_get_int64(hash)!=digest) goto stale;
    }
    return true;
stale:
    snprintf(diagnostic,size,"Rest surface topology mismatch. Rebake from the source mesh.");
    return false;
}

/* Surface charts, rigid bindings and optical boundaries need the full mesh.
 * The preview byte limit must not discard geometry required by a saved job. */
static bool runtime_scene_bridge_requires_full_surface_meshes(const char *text) {
    json_object *root=json_tokener_parse(text),*objects=NULL,*ext=NULL,*ray=NULL,*authoring=NULL,*rows=NULL;
    bool required=false;
    if(!root)return false;
    json_object *rigid_ext=NULL,*rigid=NULL;json_object_object_get_ex(root,"extensions",&rigid_ext);
    if(rigid_ext)json_object_object_get_ex(rigid_ext,"rigid_scene",&rigid);
    required=rigid!=NULL;
    json_object_object_get_ex(root,"objects",&objects);
    for(size_t i=0;json_object_is_type(objects,json_type_array)&&i<json_object_array_length(objects);++i){
        json_object *o=json_object_array_get_idx(objects,i),*map=NULL,*sampling=NULL,*method=NULL;
        json_object *solid=json_object_object_get(o,"procedural_solid_material_ref");
        required |= json_object_object_get(solid,"graph_override") != NULL;
        ext=ray=NULL;json_object_object_get_ex(o,"extensions",&ext);
        if(ext)json_object_object_get_ex(ext,"ray_tracing",&ray);
        if(ray){json_object_object_get_ex(ray,"surface_mapping",&map);json_object_object_get_ex(ray,"surface_sampling",&sampling);}
        if(map)json_object_object_get_ex(map,"method",&method);
        required|=json_object_object_get(ray,"rest_surface_v1")!=NULL || sampling!=NULL||(json_object_is_type(method,json_type_string)&&!strcmp(json_object_get_string(method),"authored_uv"));
    }
    ext=ray=NULL;json_object_object_get_ex(root,"extensions",&ext);
    if(ext)json_object_object_get_ex(ext,"ray_tracing",&ray);
    if (ray) {
        json_object *profile=json_object_object_get(ray,"spectral_transport_v1");
        json_object *surface=json_object_object_get(profile,"surface_path_v1");
        json_object *materials=json_object_object_get(surface,"materials");
        for (size_t i=0;json_object_is_type(materials,json_type_array) &&
             i<json_object_array_length(materials);++i) {
            json_object *material=json_object_array_get_idx(materials,i);
            json_object *model=json_object_object_get(material,"model");
            if (json_object_is_type(model,json_type_string) &&
                json_object_get_string_len(model)==sizeof("smooth_glass")-1 &&
                !strcmp(json_object_get_string(model),"smooth_glass")) {
                required=true;
                break;
            }
        }
        json_object_object_get_ex(ray,"authoring",&authoring);
    }
    if(authoring)json_object_object_get_ex(authoring,"object_materials",&rows);
    for(size_t i=0;json_object_is_type(rows,json_type_array)&&i<json_object_array_length(rows);++i){
        json_object *graph=NULL;json_object_object_get_ex(json_object_array_get_idx(rows,i),"surface_graph",&graph);required|=graph!=NULL;
        json_object *binding=NULL,*maps=NULL;json_object_object_get_ex(json_object_array_get_idx(rows,i),"surface_material_binding",&binding);
        if(binding)json_object_object_get_ex(binding,"mappings",&maps);
        for(size_t j=0;json_object_is_type(maps,json_type_array)&&j<json_object_array_length(maps);++j){
            json_object *definition=NULL,*method=NULL;json_object_object_get_ex(json_object_array_get_idx(maps,j),"definition",&definition);
            if(definition)json_object_object_get_ex(definition,"method",&method);
            required|=json_object_is_type(method,json_type_string)&&!strcmp(json_object_get_string(method),"authored_uv");
        }
    }
    json_object_put(root);return required;
}

#define RUNTIME_SCENE_BRIDGE_EDITOR_MESH_PREVIEW_MAX_ASSET_BYTES (1024u * 1024u)

bool runtime_scene_bridge_preflight_file(const char *runtime_scene_path,
                                         RuntimeSceneBridgePreflight *out_preflight) {
    CoreBuffer file_data = {0};
    CoreResult io_result;
    char *json_text = NULL;
    bool ok;
    RuntimeRigidResult *rigid=NULL;

    if (!runtime_scene_path || !out_preflight) return false;
    runtime_scene_bridge_preflight_reset(out_preflight);

    io_result = core_io_read_all(runtime_scene_path, &file_data);
    if (io_result.code != CORE_OK || !file_data.data || file_data.size == 0) {
        runtime_scene_bridge_preflight_diag(out_preflight, "failed to read runtime scene file");
        core_io_buffer_free(&file_data);
        return false;
    }

    json_text = (char *)malloc(file_data.size + 1u);
    if (!json_text) {
        runtime_scene_bridge_preflight_diag(out_preflight, "out of memory");
        core_io_buffer_free(&file_data);
        return false;
    }
    memcpy(json_text, file_data.data, file_data.size);
    json_text[file_data.size] = '\0';
    core_io_buffer_free(&file_data);

    char previous_context[PATH_MAX];
    snprintf(previous_context, sizeof(previous_context), "%s", RuntimeSurfaceSamplingScenePathContext());
    if (RuntimeSurfaceSamplingSetScenePathContext(runtime_scene_path)) {
        ok = runtime_scene_bridge_preflight_json(json_text, out_preflight);
        (void)RuntimeSurfaceSamplingSetScenePathContext(previous_context);
    } else {
        runtime_scene_bridge_preflight_diag(out_preflight, "invalid surface resource scene path context");
        ok = false;
    }
    json_object *rest_root=ok ? json_tokener_parse(json_text) : NULL;
    if (ok) {
        ok=rest_root && RuntimeSequenceValidate(rest_root,runtime_scene_path,
              out_preflight->diagnostics,sizeof(out_preflight->diagnostics)) &&
            RuntimeRigidResultPrepare(rest_root,runtime_scene_path,&rigid,
              out_preflight->diagnostics,sizeof(out_preflight->diagnostics));
    }
    free(json_text);
    if (ok) {
        RayTracingRuntimeCurveAssetSet *curve_assets =
            calloc(1u, sizeof(*curve_assets));
        if (!curve_assets) {
            runtime_scene_bridge_preflight_diag(
                out_preflight, "out of memory");
            if(rest_root) json_object_put(rest_root);
            RuntimeRigidResultFree(rigid);
            return false;
        }
        ray_tracing_runtime_curve_asset_set_init(curve_assets);
        /*
         * Curve sidecars are digest-bound but intentionally do not yet have the
         * mesh loader's file-stamp cache. Always reload during preflight so a
         * changed sidecar cannot be hidden by a previous scene-path match.
         */
        ok = ray_tracing_runtime_curve_assets_load_scene_file(
            runtime_scene_path,
            curve_assets,
            out_preflight->diagnostics,
            sizeof(out_preflight->diagnostics));
        ray_tracing_runtime_curve_asset_set_free(curve_assets);
        free(curve_assets);
    }
    if (ok) {
        RayTracingRuntimeMeshAssetSet *mesh_assets =
            calloc(1u, sizeof(*mesh_assets));
        if (!mesh_assets) {
            runtime_scene_bridge_preflight_diag(
                out_preflight, "out of memory");
            if(rest_root) json_object_put(rest_root);
            RuntimeRigidResultFree(rigid);
            return false;
        }
        const RayTracingRuntimeMeshAssetSet *loaded=mesh_assets;
        ray_tracing_runtime_mesh_asset_set_init(mesh_assets);
        if (ray_tracing_runtime_mesh_assets_last_matches_scene_file(runtime_scene_path)) {
            loaded=ray_tracing_runtime_mesh_assets_last();
        } else {
            ok=ray_tracing_runtime_mesh_assets_load_scene_file(runtime_scene_path,mesh_assets,
                out_preflight->diagnostics,sizeof(out_preflight->diagnostics));
        }
        if (ok) ok=RuntimeRigidResultMeshesMatch(rigid,loaded,out_preflight->diagnostics,
                                                 sizeof(out_preflight->diagnostics)) &&
                   rest_meshes_match(rest_root,loaded,out_preflight->diagnostics,
                                     sizeof(out_preflight->diagnostics));
        ray_tracing_runtime_mesh_asset_set_free(mesh_assets);
        free(mesh_assets);
    }
    if(rest_root) json_object_put(rest_root);
    RuntimeRigidResultFree(rigid);
    return ok;
}

static bool runtime_scene_bridge_apply_file_with_options(const char *runtime_scene_path,
                                                         RuntimeSceneBridgePreflight *out_summary,
                                                         bool load_mesh_assets) {
    CoreBuffer file_data = {0};
    CoreResult io_result;
    char runtime_scene_path_copy[sizeof(animSettings.runtimeScenePath)];
    char previous_runtime_scene_path[sizeof(animSettings.runtimeScenePath)];
    char *json_text = NULL;
    RayTracingRuntimeMeshAssetSet *mesh_assets = NULL;
    RayTracingRuntimeCurveAssetSet *curve_assets = NULL;
    bool ok;

    if (!runtime_scene_path || !out_summary) return false;
    runtime_scene_bridge_preflight_reset(out_summary);
    mesh_assets = calloc(1u, sizeof(*mesh_assets));
    curve_assets = calloc(1u, sizeof(*curve_assets));
    if (!mesh_assets || !curve_assets) {
        runtime_scene_bridge_preflight_diag(out_summary, "out of memory");
        free(mesh_assets);
        free(curve_assets);
        return false;
    }
    ray_tracing_runtime_mesh_asset_set_init(mesh_assets);
    ray_tracing_runtime_curve_asset_set_init(curve_assets);
    snprintf(previous_runtime_scene_path,
             sizeof(previous_runtime_scene_path),
             "%s",
             animSettings.runtimeScenePath);
    snprintf(runtime_scene_path_copy,
             sizeof(runtime_scene_path_copy),
             "%s",
             runtime_scene_path);

    io_result = core_io_read_all(runtime_scene_path_copy, &file_data);
    if (io_result.code != CORE_OK || !file_data.data || file_data.size == 0) {
        runtime_scene_bridge_preflight_diag(out_summary, "failed to read runtime scene file");
        core_io_buffer_free(&file_data);
        ray_tracing_runtime_mesh_asset_set_free(mesh_assets);
        ray_tracing_runtime_curve_asset_set_free(curve_assets);
        free(mesh_assets);
        free(curve_assets);
        return false;
    }

    json_text = (char *)malloc(file_data.size + 1u);
    if (!json_text) {
        runtime_scene_bridge_preflight_diag(out_summary, "out of memory");
        core_io_buffer_free(&file_data);
        ray_tracing_runtime_curve_asset_set_free(curve_assets);
        free(mesh_assets);
        free(curve_assets);
        return false;
    }
    memcpy(json_text, file_data.data, file_data.size);
    json_text[file_data.size] = '\0';
    core_io_buffer_free(&file_data);

    if (!ray_tracing_runtime_curve_assets_load_scene_file(
            runtime_scene_path_copy,
            curve_assets,
            out_summary->diagnostics,
            sizeof(out_summary->diagnostics))) {
        free(json_text);
        ray_tracing_runtime_curve_asset_set_free(curve_assets);
        free(curve_assets);
        ray_tracing_runtime_mesh_asset_set_free(mesh_assets);
        free(mesh_assets);
        return false;
    }

    if (load_mesh_assets || runtime_scene_bridge_requires_full_surface_meshes(json_text)) {
        if (!ray_tracing_runtime_mesh_assets_load_scene_file(
                runtime_scene_path_copy,
                mesh_assets,
                out_summary->diagnostics,
                sizeof(out_summary->diagnostics))) {
            free(json_text);
            ray_tracing_runtime_curve_asset_set_free(curve_assets);
            free(curve_assets);
            ray_tracing_runtime_mesh_asset_set_free(mesh_assets);
            free(mesh_assets);
            return false;
        }
    } else {
        if (!ray_tracing_runtime_mesh_assets_load_scene_file_preview_limited(
                runtime_scene_path_copy,
                RUNTIME_SCENE_BRIDGE_EDITOR_MESH_PREVIEW_MAX_ASSET_BYTES,
                mesh_assets,
                out_summary->diagnostics,
                sizeof(out_summary->diagnostics))) {
            ray_tracing_runtime_mesh_asset_set_free(mesh_assets);
            ray_tracing_runtime_mesh_asset_set_init(mesh_assets);
        }
    }

    RuntimeRigidResult *rigid=NULL;
    json_object *rigid_root=json_tokener_parse(json_text);
    bool rigid_ok=rigid_root && RuntimeSequenceValidate(rigid_root,runtime_scene_path_copy,out_summary->diagnostics,sizeof(out_summary->diagnostics)) && RuntimeRigidResultPrepare(rigid_root,runtime_scene_path_copy,&rigid,out_summary->diagnostics,sizeof(out_summary->diagnostics)) && RuntimeRigidResultMeshesMatch(rigid,mesh_assets,out_summary->diagnostics,sizeof(out_summary->diagnostics));
    if (rigid_ok) rigid_ok=rest_meshes_match(rigid_root,mesh_assets,out_summary->diagnostics,sizeof(out_summary->diagnostics));
    if(rigid_root)json_object_put(rigid_root);
    if(!rigid_ok) {
        RuntimeRigidResultFree(rigid);free(json_text);
        ray_tracing_runtime_mesh_asset_set_free(mesh_assets);free(mesh_assets);
        ray_tracing_runtime_curve_asset_set_free(curve_assets);free(curve_assets);
        return false;
    }
    snprintf(animSettings.runtimeScenePath,
             sizeof(animSettings.runtimeScenePath),
             "%s",
             runtime_scene_path_copy);
    char previous_context[PATH_MAX];
    snprintf(previous_context, sizeof(previous_context), "%s", RuntimeSurfaceSamplingScenePathContext());
    if (RuntimeSurfaceSamplingSetScenePathContext(runtime_scene_path_copy)) {
        ok = runtime_scene_bridge_apply_json_prepared(json_text, out_summary,rigid);
        if(ok)rigid=NULL;
        (void)RuntimeSurfaceSamplingSetScenePathContext(previous_context);
    } else {
        runtime_scene_bridge_preflight_diag(out_summary, "invalid surface resource scene path context");
        ok = false;
    }
    if (ok) {
        ray_tracing_runtime_mesh_assets_take_last_for_scene(
            runtime_scene_path_copy, mesh_assets);
        ray_tracing_runtime_curve_assets_take_last_for_scene(
            runtime_scene_path_copy, curve_assets);
    }
    if (ok) {
        runtime_scene_volume_defaults_apply_transition(&animSettings,
                                                       previous_runtime_scene_path,
                                                       runtime_scene_path_copy);
        snprintf(animSettings.runtimeScenePath,
                 sizeof(animSettings.runtimeScenePath),
                 "%s",
                 runtime_scene_path_copy);
    } else {
        if (runtime_scene_bridge_empty_after_failure())
            animSettings.runtimeScenePath[0] = '\0';
        else
            snprintf(animSettings.runtimeScenePath,
                     sizeof(animSettings.runtimeScenePath), "%s", previous_runtime_scene_path);
        ray_tracing_runtime_mesh_asset_set_free(mesh_assets);
        ray_tracing_runtime_curve_asset_set_free(curve_assets);
    }
    RuntimeRigidResultFree(rigid);
    free(json_text);
    free(mesh_assets);
    free(curve_assets);
    return ok;
}

bool runtime_scene_bridge_apply_file(const char *runtime_scene_path,
                                     RuntimeSceneBridgePreflight *out_summary) {
    return runtime_scene_bridge_apply_file_with_options(runtime_scene_path, out_summary, true);
}

bool runtime_scene_bridge_apply_file_defer_mesh_assets(const char *runtime_scene_path,
                                                       RuntimeSceneBridgePreflight *out_summary) {
    return runtime_scene_bridge_apply_file_with_options(runtime_scene_path, out_summary, false);
}
