#include "import/runtime_mesh_asset_loader_internal.h"

/* Each process owns its parser and document cache. The subsequent scene load
 * still validates identity, geometry, bounds, ownership and content digests. */
static int prepare_preview_meshes(int count, char **paths) {
    if (count < 1 || count > 256 ||
        runtime_mesh_asset_pack_cache_mode() != RAY_TRACING_RUNTIME_MESH_ASSET_PERSISTENT_CACHE_READ_WRITE)
        return 2;
    ray_tracing_runtime_mesh_assets_timing_reset();
    g_runtime_mesh_asset_timing.asset_persistent_cache_mode = runtime_mesh_asset_pack_cache_mode();
    for (int i = 0; i < count; ++i) {
        struct stat info;
        const char *path = paths[i];
        if (path[0] != '/' || strlen(path) >= RAY_TRACING_RUNTIME_MESH_ASSET_PATH_MAX ||
            stat(path, &info) || !S_ISREG(info.st_mode) || info.st_size <= 0 ||
            info.st_size > 32 * 1024 * 1024)
            return 2;
        CoreMeshAssetRuntimeDocument mesh;
        core_mesh_asset_runtime_document_init(&mesh);
        char hash[65], diagnostic[256] = {0};
        bool loaded = runtime_mesh_asset_load_document_cached(path, "preview", hash,
                                                             &mesh, diagnostic, sizeof diagnostic);
        core_mesh_asset_runtime_document_free(&mesh);
        ray_tracing_runtime_mesh_assets_reset_cache();
        if (!loaded) return 1;
    }
    return g_runtime_mesh_asset_timing.asset_persistent_cache_hits +
           g_runtime_mesh_asset_timing.asset_persistent_cache_writes == count ? 0 : 1;
}
