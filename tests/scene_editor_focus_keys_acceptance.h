#include "animation/timeline_camera_channels.h"
#include "editor/scene_editor_document_timeline.h"

static RuntimeSpectralCameraLens rack_preview_lens(SceneEditor *editor, int frame, bool override) {
    char diagnostic[256];
    assert(SceneEditorRenderActive());
    render_mcp_wait(editor);
    lens_draw_settle(editor);
    json_object *job = SceneEditorRenderJobRead(SceneEditorRenderLatestId(), true, diagnostic, sizeof(diagnostic));
    assert(job && json_object_get_boolean(authoring_t1_member(job,"artifact_integrity")));
    json_object *settings = authoring_t1_member(job,"settings");
    assert(json_object_get_int(authoring_t1_member(settings,"frame")) == frame);
    assert(json_object_get_boolean(authoring_t1_member(settings,"lens_preview")));
    assert(json_object_object_get_ex(settings,"camera_lens_override",NULL) == override);
    RuntimeSpectralCameraLens lens;
    assert(RuntimeSpectralCameraLens_Parse(authoring_t1_member(job,"camera_lens"),&lens));
    json_object_put(job);
    return lens;
}

static void focus_keyframes_workflow(SceneEditor *editor) {
    const int frames[] = {1,24,47};
    const int xs[] = {156,56,156}, ys[] = {76,40,76};
    const double expected[] = {5.098,9.999,5.098};
    double selected_focus[3];
    static TimelineDocument timeline;
    SceneEditorWorkspaceProfileSelect(editor,SCENE_WORKSPACE_RENDER);
    SDL_SetWindowSize(editor->window,1024,640);
    lens_draw_settle(editor);
    render_mcp_control(editor,"toggle");
    render_mcp_control(editor,"mode");
    render_mcp_control(editor,"mode");
    lens_edit(editor,"width","256");
    lens_edit(editor,"height","144");
    for (size_t i=0;i<3;++i) {
        char text[16];
        snprintf(text,sizeof(text),"%d",frames[i]);
        lens_edit(editor,"frame",text);
        render_mcp_control(editor,"lens");
        render_mcp_control(editor,"lens_pick");
        (void)rack_preview_lens(editor,frames[i],false);
        SDL_Rect image;
        assert(SceneEditorRenderPanelControl("focus_preview_image",&image));
        click(editor,(SDL_Rect){image.x+xs[i],image.y+ys[i],1,1});
        RuntimeSpectralCameraLens picked=rack_preview_lens(editor,frames[i],true);
        assert(fabs(picked.focus_distance_m-expected[i])<.075 && picked.aperture_diameter_m==.1);
        selected_focus[i]=picked.focus_distance_m;
        const unsigned long long before=SceneEditorDocumentRevision();
        render_mcp_control(editor,"focus_preview_key");
        RuntimeSpectralCameraLens keyed=rack_preview_lens(editor,frames[i],false);
        assert(keyed.focus_distance_m==picked.focus_distance_m &&
               SceneEditorDocumentRevision()==before+1);
        assert(SceneEditorDocumentGetTimeline(&timeline)==TIMELINE_STATUS_OK);
        assert(timeline.track_count==1 && timeline.tracks[0].key_count==i+1);
        assert(!strcmp(timeline.tracks[0].property_id,TIMELINE_CAMERA_FOCUS_PROPERTY));
        assert(timeline.tracks[0].keys[i].frame==frames[i] &&
               timeline.tracks[0].keys[i].value.as.scalar==picked.focus_distance_m);
        if (i==1) capture(editor,"wall-focus-key.ppm");
        render_mcp_control(editor,"focus_preview_back");
        render_mcp_control(editor,"lens_back");
    }
    char diagnostic[160];
    assert(SceneEditorDocumentUndo(diagnostic,sizeof(diagnostic)));
    assert(SceneEditorDocumentGetTimeline(&timeline)==TIMELINE_STATUS_OK && timeline.tracks[0].key_count==2);
    assert(SceneEditorDocumentRedo(diagnostic,sizeof(diagnostic)));
    assert(SceneEditorDocumentGetTimeline(&timeline)==TIMELINE_STATUS_OK && timeline.tracks[0].key_count==3);
    /* An automation edit uses the identical selected-camera command. Re-key the
       last frame with the picked value and verify that it replaces the key. */
    json_object *request=json_tokener_parse("{\"method\":\"animation.key_focus\",\"params\":{\"frame\":47}}");
    json_object *params=authoring_t1_member(request,"params");
    json_object_object_add(params,"focus_distance_m",json_object_new_double(selected_focus[2]));
    json_object_object_add(params,"expected_revision",json_object_new_uint64(SceneEditorDocumentRevision()));
    json_object *result=SceneEditorAgentControlDispatch(request);
    assert(result && json_object_get_boolean(authoring_t1_member(result,"ok")));
    json_object_put(result);
    json_object_put(request);
    assert(SceneEditorDocumentGetTimeline(&timeline)==TIMELINE_STATUS_OK && timeline.tracks[0].key_count==3);
    assert(SceneEditorChromeActionsSaveAuthoring());
    lens_draw_settle(editor);
    render_mcp_control(editor,"close");
    capture(editor,"focus-track.ppm");
    fprintf(stderr,"Native focus keys and automation PASS at %d, %d, %d\n",frames[0],frames[1],frames[2]);
}
