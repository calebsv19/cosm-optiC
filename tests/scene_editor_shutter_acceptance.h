static void shutter_workflow(SceneEditor *editor, const char *scene, bool reopen) {
    char message[512];
    SceneEditorShutter stored;
    assert(SceneEditorShutterRead(&stored));
    if (reopen) {
        assert(stored.mode==EDITOR_SHUTTER_PHYSICAL && stored.duration.numerator==1 &&
               stored.duration.denominator==12 && stored.open_aligned);
        json_object *result=SceneEditorRenderJobRead("shutter-default",true,message,sizeof(message));
        assert(result && json_object_get_boolean(authoring_t1_member(result,"artifact_integrity")));
        json_object_put(result);
        return;
    }
    assert(stored.mode==EDITOR_SHUTTER_OFF);
    SceneEditorWorkspaceProfileSelect(editor,SCENE_WORKSPACE_RENDER);
    SceneEditorSessionRuntimeRender(editor);
    render_mcp_control(editor,"toggle");
    render_mcp_control(editor,"shutter_mode");
    render_mcp_control(editor,"shutter_alignment");
    render_mcp_control(editor,"shutter_duration");
    authoring_text(editor,"1/12");
    render_mcp_control(editor,"width");
    authoring_text(editor,"32");
    render_mcp_control(editor,"height");
    authoring_text(editor,"20");
    render_mcp_control(editor,"frame");
    authoring_text(editor,"24");
    render_mcp_control(editor,"shutter_save");
    assert(SceneEditorDocumentIsDirty());
    assert(SceneEditorChromeActionsSaveAuthoring());
    SceneEditorSessionRuntimeRender(editor);
    render_mcp_control(editor,"start");
    assert(SceneEditorRenderActive() && *SceneEditorRenderLatestId());
    render_mcp_wait(editor);
    render_mcp_control(editor,"results");
    assert(SceneEditorRenderPanelResultVerified());
    capture(editor,"shutter-render-panel.ppm");
    FILE *ui=fopen("ui-id.txt","w");
    assert(ui && fprintf(ui,"%s\n",SceneEditorRenderLatestId())>0 && fclose(ui)==0);
    const char *script=getenv("OPTIC_TEST_SHUTTER_MCP");
    assert(script);
    char *const args[]={"python3","-B",(char *)script,(char *)scene,NULL};
    pid_t pid;
    assert(posix_spawnp(&pid,"python3",NULL,NULL,args,environ)==0);
    int status=0;
    bool finished=false;
    for (int i=0;i<6000;++i) {
        SceneEditorAgentControlPoll();
        SDL_PumpEvents();
        SceneEditorSessionRuntimeRender(editor);
        if(waitpid(pid,&status,WNOHANG)==pid) {finished=true;break;}
        SDL_Delay(10);
    }
    if(!finished) {kill(pid,SIGTERM);waitpid(pid,&status,0);}
    assert(finished && WIFEXITED(status) && WEXITSTATUS(status)==0);
}
