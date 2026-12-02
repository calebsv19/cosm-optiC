static json_object *focus_preview_receipt(SceneEditor *editor, FILE *log, const char *name,
                                          bool is_preview) {
    char diagnostic[256];
    char id[64];
    snprintf(id, sizeof(id), "%s", SceneEditorRenderLatestId());
    assert(*id);
    render_mcp_wait(editor);
    lens_draw_settle(editor);
    json_object *job = SceneEditorRenderJobRead(id, true, diagnostic, sizeof(diagnostic));
    assert(job && json_object_get_boolean(authoring_t1_member(job, "artifact_integrity")));
    json_object *settings = authoring_t1_member(job, "settings");
    json_object *preview = NULL;
    assert(json_object_object_get_ex(settings, "lens_preview", &preview) == is_preview);
    assert(json_object_get_int(authoring_t1_member(settings, "frame")) == 24);
    if (is_preview) {
        assert(json_object_get_int(authoring_t1_member(settings, "width")) == 256);
        assert(json_object_get_int(authoring_t1_member(settings, "height")) == 144);
        assert(json_object_get_int(authoring_t1_member(settings, "camera_samples_override")) == 24);
        assert(!json_object_object_get_ex(settings, "shutter", NULL));
        SDL_Rect image;
        assert(SceneEditorRenderPanelControl("focus_preview_image", &image));
        assert(image.w == 256 && image.h == 144);
    }
    assert(fprintf(log, "%s %s\n", name, id) > 0 && fflush(log) == 0);
    return job;
}

static double focus_pick_loading_bay(SceneEditor *editor, FILE *log, const char *name,
                                     int x, int y, double expected, const char *screenshot) {
    SDL_Rect image;
    render_mcp_control(editor, "focus_preview_pick");
    assert(SceneEditorRenderPanelControl("focus_preview_image", &image));
    click(editor, (SDL_Rect){image.x+x, image.y+y, 1, 1});
    assert(SceneEditorRenderActive());
    json_object *job = focus_preview_receipt(editor, log, name, true);
    RuntimeSpectralCameraLens lens;
    assert(RuntimeSpectralCameraLens_Parse(authoring_t1_member(job, "camera_lens"), &lens));
    assert(fabs(lens.focus_distance_m-expected) < .075 && lens.aperture_diameter_m == .1);
    capture(editor, screenshot);
    json_object_put(job);
    return lens.focus_distance_m;
}

static void pick_focus_workflow(SceneEditor *editor) {
    char diagnostic[128];
    RuntimeSpectralCameraLens lens;
    const unsigned long long revision = SceneEditorDocumentRevision();
    assert(SceneEditorSpectralLensRead(&lens) && lens.aperture_diameter_m == 0);
    SceneEditorWorkspaceProfileSelect(editor, SCENE_WORKSPACE_RENDER);
    lens_draw_settle(editor);
    render_mcp_control(editor, "toggle");
    render_mcp_control(editor, "shutter_mode");
    lens_edit(editor, "width", "512");
    lens_edit(editor, "height", "288");
    lens_edit(editor, "frame", "24");
    lens_edit(editor, "shutter_duration", "1/24");
    lens_edit(editor, "shutter_strata", "4");
    lens_edit(editor, "temporal_frames", "4");

    FILE *log = fopen("focus-preview-jobs.txt", "w");
    assert(log);
    render_mcp_control(editor, "start");
    json_object *job = focus_preview_receipt(editor, log, "original-final", false);
    char final_id[64];
    snprintf(final_id, sizeof(final_id), "%s", SceneEditorRenderLatestFinalId());
    assert(*final_id);
    json_object_put(job);
    render_mcp_control(editor, "shutter_mode");
    lens_edit(editor, "shutter_duration", "1/24");
    lens_edit(editor, "shutter_strata", "4");
    lens_edit(editor, "temporal_frames", "4");
    lens_set_thin(editor);
    lens_edit(editor, "lens_focus", "7");
    SDL_SetWindowSize(editor->window, 1024, 640);
    lens_draw_settle(editor);
    capture(editor, "focus-lens-controls.ppm");

    render_mcp_control(editor, "lens_preview");
    assert(SceneEditorRenderActive());
    job = focus_preview_receipt(editor, log, "starting-preview", true);
    assert(!strcmp(final_id, SceneEditorRenderLatestFinalId()));
    double depth;
    assert(!SceneEditorRenderPickFocus(SceneEditorRenderLatestId(), 23, 156, 76,
                                      &depth, diagnostic, sizeof(diagnostic)));
    json_object_put(job);

    SDL_Rect panel, within;
    SceneEditorPaneLayout layout;
    assert(SceneEditorGetPaneLayout(&layout));
    assert(SceneEditorRenderPanelControl("panel", &panel));
    assert(SDL_IntersectRect(&panel, &layout.viewport_rect, &within) && SDL_RectEquals(&panel, &within));

    const double cart = focus_pick_loading_bay(editor, log, "cart-preview", 156, 76, 5.098,
                                               "focus-cart-preview.ppm");
    const double wall = focus_pick_loading_bay(editor, log, "wall-preview", 56, 40, 9.999,
                                               "focus-wall-preview.ppm");
    assert(wall > cart + 4 && !strcmp(final_id, SceneEditorRenderLatestFinalId()));
    assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty());

    render_mcp_control(editor, "focus_preview_back");
    SDL_Rect field;
    assert(SceneEditorRenderPanelControl("lens_focus", &field));
    render_mcp_control(editor, "start");
    job = focus_preview_receipt(editor, log, "wall-final", false);
    json_object *settings = authoring_t1_member(job, "settings");
    json_object *shutter = authoring_t1_member(settings, "shutter");
    assert(shutter && json_object_get_int(authoring_t1_member(shutter, "time_strata")) == 4);
    assert(json_object_get_int(authoring_t1_member(settings, "width")) == 512);
    assert(json_object_get_int(authoring_t1_member(settings, "height")) == 288);
    assert(RuntimeSpectralCameraLens_Parse(authoring_t1_member(job, "camera_lens"), &lens));
    assert(lens.focus_distance_m == wall && lens.aperture_diameter_m == .1);
    assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty());
    json_object_put(job);
    assert(fclose(log) == 0);
    fprintf(stderr, "Loading-bay Pick Focus and Quick Preview PASS (cart %.6f m, wall %.6f m)\n", cart, wall);
}
