/* The input scene has two visible instances sharing a mountain snow graph. */
static void solid_graph_focus(SceneEditor *editor) {
    ObjectEditorSetSelectedObjectIndex(0);
    SceneEditorWorkspaceProfileSelect(editor,SCENE_WORKSPACE_MATERIALS);
    assert(SceneEditorFrameViewport(true));
    SceneEditorSessionRuntimeRender(editor);
}

static void solid_graph_acceptance(SceneEditor *editor,const char *scene,bool reopen) {
    solid_graph_focus(editor);
    char diagnostic[512];
    if(!reopen) {
        json_object *initial = SceneEditorSolidGraphRead(0,diagnostic,sizeof(diagnostic));
        assert(initial);
        json_object *definition = json_tokener_parse("{\"op\":\"publish_control\",\"definition\":{"
            "\"id\":\"coverage\",\"label\":\"Coverage\",\"node_id\":\"snowline\",\"parameter\":\"minimum\","
            "\"minimum\":0,\"maximum\":0.75,\"default\":0.52}}");
        assert(SceneEditorSolidGraphEdit(0,SceneEditorDocumentRevision(),
            json_object_get_string(json_object_object_get(initial,"graph_digest")), "object",
            definition,diagnostic,sizeof(diagnostic)));
        json_object_put(initial); json_object_put(definition);
        SceneEditorSessionRuntimeRender(editor);
        authoring_t1_click(editor,"solid_public_field");
        authoring_t1_text(editor,"0.19"); key(editor,SDLK_RETURN);
        json_object *changed = SceneEditorSolidGraphRead(0,diagnostic,sizeof(diagnostic));
        json_object *nodes = json_object_object_get(json_object_object_get(changed,"graph"),"nodes");
        json_object *params = json_object_object_get(json_object_array_get_idx(nodes,3),"parameters");
        assert(json_object_get_double(json_object_object_get(params,"minimum"))==0.19);
        json_object_put(changed);
        assert(SceneEditorDocumentUndo(diagnostic,sizeof(diagnostic)));
        assert(SceneEditorDocumentUndo(diagnostic,sizeof(diagnostic)));
        SceneEditorSessionRuntimeRender(editor);
        authoring_t1_click(editor,"solid_next"); /* height */
        authoring_t1_click(editor,"solid_next"); /* slope */
        authoring_t1_click(editor,"solid_next"); /* snowline */
        capture(editor,"solid-before.ppm");
        authoring_t1_click(editor,"solid_scope");
        authoring_t1_click(editor,"solid_parameter0");
        authoring_t1_text(editor,"0.27");key(editor,SDLK_RETURN);
        assert(SceneEditorDocumentIsDirty());
        capture(editor,"solid-inspector.ppm");
        authoring_t1_click(editor,"solid_canvas");capture(editor,"solid-canvas.ppm");
        authoring_t1_click(editor,"solid_add");
        json_object *added=SceneEditorSolidGraphRead(0,diagnostic,sizeof(diagnostic));assert(added);
        assert(json_object_array_length(json_object_object_get(json_object_object_get(added,"graph"),"nodes"))==6);
        json_object_put(added);assert(SceneEditorDocumentUndo(diagnostic,sizeof(diagnostic)));
        /* The selected new node disappears on Undo. Navigate back to snowline. */
        for(int i=0;i<3;++i)authoring_t1_click(editor,"solid_next");
        authoring_t1_click(editor,"solid_link_a");authoring_t1_click(editor,"solid_node:slope");
        json_object *wired=SceneEditorSolidGraphRead(0,diagnostic,sizeof(diagnostic));assert(wired);
        json_object *node=json_object_array_get_idx(json_object_object_get(json_object_object_get(wired,"graph"),"nodes"),3);
        assert(!strcmp(json_object_get_string(json_object_object_get(json_object_object_get(node,"inputs"),"a")),"slope"));
        json_object_put(wired);assert(SceneEditorDocumentUndo(diagnostic,sizeof(diagnostic)));
        const char *script=getenv("OPTIC_SOLID_GRAPH_MCP_TEST");assert(script);
        char *args[]={"python3","-B",(char*)script,(char*)scene,NULL};pid_t pid;
        assert(posix_spawnp(&pid,"python3",NULL,NULL,args,environ)==0);
        int status=0;bool finished=false;
        for(int i=0;i<3000;++i) {
            SceneEditorAgentControlPoll();SDL_PumpEvents();
            if(waitpid(pid,&status,WNOHANG)==pid) {finished=true;break;}SDL_Delay(10);
        }
        if(!finished){kill(pid,SIGTERM);waitpid(pid,&status,0);}
        assert(finished && WIFEXITED(status) && WEXITSTATUS(status)==0);
    }
    assert(!SceneEditorDocumentIsDirty());
    const RayTracingRuntimeMeshAssetSet *assets=ray_tracing_runtime_mesh_assets_last();
    assert(assets->instance_count==2 && assets->asset_count==2);
    for(int i=0;i<2;++i) {
        const RayTracingRuntimeMeshAsset *asset=&assets->assets[assets->instances[i].asset_index];
        assert(asset->procedural_solid_material_runtime_program.valid);
        assert(fabs(asset->procedural_solid_material_graph.nodes[3].minimum-(i==0?.08:.27))<1e-9);
        json_object *read=SceneEditorSolidGraphRead(i,diagnostic,sizeof(diagnostic));assert(read);
        assert(!strcmp(asset->effective_graph_digest,json_object_get_string(json_object_object_get(read,"graph_digest"))));
        json_object_put(read);
    }
    fprintf(stderr,"Verified retained snowline and two independent mesh programs (%s)\n",reopen?"reopen":"saved");
}
