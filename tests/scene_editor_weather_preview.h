/* Run on a disposable copy of the weather sphere, never an authored original. */
static void weather_wait_for_geometry(uint64_t generation) {
    Uint32 start=SDL_GetTicks();
    while (SceneEditorWeatherGeneration()==generation && SDL_GetTicks()-start<90000) {
        SceneEditorSurfaceMaterialPanelPoll();
        SDL_Delay(20);
    }
    assert(SceneEditorWeatherGeneration()!=generation);
}
static void weather_preview_probe(SceneEditor *editor) {
    const RayTracingRuntimeMeshAssetInstance *mesh=SceneEditorMeshPreviewStoreGetInstance(0);
    assert(mesh);
    int index=mesh->scene_object_index,asset=mesh->asset_index;
    const CoreMeshPreviewLodMesh *original=SceneEditorMeshPreviewStoreGet(asset);
    assert(original);
    ObjectEditorSetSelectedObjectIndex(index);
    SceneEditorWorkspaceProfileSelect(editor,SCENE_WORKSPACE_MATERIALS);
    SceneEditorMeshPreviewModeSet(SCENE_EDITOR_MESH_DISPLAY_MATERIAL);
    SDL_SetWindowSize(editor->window,1280,1100);
    SceneEditorSessionRuntimeRender(editor);
    authoring_t1_click(editor,"section:Sources");
    authoring_t1_select(editor,"crust_field");
    uint64_t gen=SceneEditorWeatherGeneration();
    authoring_t1_click(editor,"weather_preview");
    weather_wait_for_geometry(gen);
    const CoreMeshPreviewLodMesh *lod=SceneEditorMeshPreviewStoreGet(asset);
    assert(lod && lod!=original);
    const CoreObjectVec3 *rest=SceneEditorWeatherRest(lod);
    assert(rest && memcmp(rest,lod->vertices,lod->vertex_count*sizeof(*rest)));
    size_t preview=lod->triangle_count;
    authoring_t1_click(editor,"parameter5");
    authoring_t1_text(editor,"0.028");
    key(editor,SDLK_RETURN);
    SceneEditorSessionRuntimeRender(editor); /* Publish the edited document before polling. */
    assert(SceneEditorMeshPreviewStoreGet(asset)==original);
    weather_wait_for_geometry(SceneEditorWeatherGeneration());
    assert(SceneEditorMeshPreviewStoreGet(asset)!=original);
    gen=SceneEditorWeatherGeneration();
    authoring_t1_click(editor,"weather_bake");
    weather_wait_for_geometry(gen);
    size_t baked=SceneEditorMeshPreviewStoreGet(asset)->triangle_count;
    assert(baked>preview);
    authoring_t1_click(editor,"weather_revert");
    assert(SceneEditorMeshPreviewStoreGet(asset)==original);
    assert(!SceneEditorWeatherRest(original));
    fprintf(stderr,"Weather editor passed: preview=%zu bake=%zu original=%zu\n",preview,baked,original->triangle_count);
}
