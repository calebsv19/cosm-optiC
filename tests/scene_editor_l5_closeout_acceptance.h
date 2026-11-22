static void l5_enter_render(SceneEditor *editor) {
    SceneEditorWorkspaceProfileSelect(editor, SCENE_WORKSPACE_RENDER);
    lens_draw_settle(editor);
}

static void l5_camera_inspector(SceneEditor *editor, bool modal) {
    l5_enter_render(editor);
    CameraEditorSetSelectedPointIndex(0);
    lens_draw_settle(editor);
    SceneEditorPaneLayout panes;
    assert(SceneEditorGetPaneLayout(&panes));
    SDL_Rect x_field = {panes.right_content_rect.x + 10, panes.right_content_rect.y + 48, 32, 24};
    unsigned long long revision = SceneEditorDocumentRevision();
    click(editor, x_field);
    assert(SceneEditorCameraInspectorActive() && SDL_IsTextInputActive());
    rename_text(editor, "57");
    if (modal) {
        SceneEditorSceneDialogOpen("open");
        assert(SceneEditorSceneDialogActive() && SDL_IsTextInputActive());
        assert(!SceneEditorCameraInspectorActive());
        key(editor, SDLK_ESCAPE);
        assert(!SceneEditorSceneDialogActive() && !SDL_IsTextInputActive());
    } else {
        const Uint32 window = SDL_GetWindowID(editor->window);
        l5_window_event(editor, SDL_WINDOWEVENT_FOCUS_LOST, window + 1);
        assert(SceneEditorCameraInspectorActive());
        l5_window_event(editor, SDL_WINDOWEVENT_FOCUS_LOST, window);
        assert(!SceneEditorCameraInspectorActive() && !SDL_IsTextInputActive());
        l5_window_event(editor, SDL_WINDOWEVENT_FOCUS_GAINED, window);
    }
    assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty());

    lens_draw_settle(editor);
    click(editor, x_field);
    assert(SceneEditorCameraInspectorActive());
    authoring_text(editor, "bad");
    assert(SceneEditorCameraInspectorActive() && SceneEditorDocumentRevision() == revision);
    key(editor, SDLK_ESCAPE);
    click(editor, x_field);
    authoring_text(editor, "5.75");
    assert(!SceneEditorCameraInspectorActive() && !SDL_IsTextInputActive());
    assert(SceneEditorDocumentRevision() == revision + 1 && SceneEditorDocumentCanUndo());
    assert(sceneSettings.cameraPath.points[0].x == 5.75);
}

static void l5_repeat_escape(SceneEditor *editor) {
    SDL_Event event = {0};
    event.type = SDL_KEYDOWN;
    event.key.windowID = SDL_GetWindowID(editor->window);
    event.key.keysym.sym = SDLK_ESCAPE;
    event.key.repeat = 1;
    SceneEditorSessionRuntimeHandleEvent(editor, &event);
    event.type = SDL_KEYUP;
    SceneEditorSessionRuntimeHandleEvent(editor, &event);
}

static void l5_modal_render_panel(SceneEditor *editor, bool rename_object) {
    l5_enter_render(editor);
    const unsigned long long revision = SceneEditorDocumentRevision();
    render_mcp_control(editor, "toggle");
    SDL_Rect field;
    if (rename_object) {
        ObjectEditorSetSelectedObjectIndex(0);
        lens_draw_settle(editor);
        key(editor, SDLK_F2);
        assert(SceneEditorRenameActive() && SDL_IsTextInputActive());
        key(editor, SDLK_ESCAPE);
        assert(!SceneEditorRenameActive());
    } else {
        render_mcp_control(editor, "width");
        assert(SceneEditorRenderPanelDraftActive());
        l5_window_event(editor, SDL_WINDOWEVENT_CLOSE, SDL_GetWindowID(editor->window));
        assert(SceneEditorLifecycleClosePending());
        assert(!SceneEditorRenderPanelDraftActive() && !SDL_IsTextInputActive());
        key(editor, SDLK_ESCAPE);
        assert(!SceneEditorLifecycleClosePending());
    }
    l5_repeat_escape(editor);
    lens_draw_settle(editor);
    assert(SceneEditorRenderPanelControl("width", &field));
    assert(editor->running && SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty());
}

static void l5_timeline_pointer(SceneEditor *editor, Uint32 type, Uint8 button, int x, int y) {
    SDL_Event event = {0};
    event.type = type;
    event.button.windowID = SDL_GetWindowID(editor->window);
    event.button.button = button;
    event.button.x = x;
    event.button.y = y;
    SceneEditorSessionRuntimeHandleEvent(editor, &event);
}

static void l5_timeline_release(SceneEditor *editor, bool retime) {
    l5_enter_render(editor);
    const unsigned long long revision = SceneEditorDocumentRevision();
    SDL_Rect row;
    if (retime) {
        assert(SceneEditorTimelineTrackRect(0, &row));
    } else {
        assert(SceneEditorTimelineControl("ruler", &row));
    }
    const int y = row.y + row.h / 2;
    const int x24 = SceneEditorTimelineFrameX(24);
    const int x28 = SceneEditorTimelineFrameX(28);
    l5_timeline_pointer(editor, SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT, x24, y);
    assert(SceneEditorTimelineInteractionActive());
    l5_timeline_pointer(editor, SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT, x28, y);
    assert(!SceneEditorTimelineInteractionActive());
    if (retime) {
        static TimelineDocument document;
        assert(SceneEditorDocumentGetTimeline(&document) == TIMELINE_STATUS_OK);
        assert(document.tracks[0].keys[1].frame == 28);
        assert(SceneEditorDocumentRevision() == revision + 1 && SceneEditorDocumentCanUndo());
    } else {
        TimelineSample sample;
        assert(SceneEditorTimelineCurrentSample(&sample) && sample.absolute_frame == 28);
        assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty());
    }
}

static void l5_pan_release(SceneEditor *editor) {
    l5_enter_render(editor);
    SDL_Rect ruler;
    assert(SceneEditorTimelineControl("ruler", &ruler));
    const unsigned long long revision = SceneEditorDocumentRevision();
    const int before = SceneEditorTimelineFrameX(24);
    const int x = ruler.x + ruler.w / 2;
    const int y = ruler.y + ruler.h / 2;
    l5_timeline_pointer(editor, SDL_MOUSEBUTTONDOWN, SDL_BUTTON_MIDDLE, x, y);
    assert(SceneEditorTimelineInteractionActive());
    l5_timeline_pointer(editor, SDL_MOUSEBUTTONUP, SDL_BUTTON_MIDDLE, x + 32, y);
    assert(!SceneEditorTimelineInteractionActive());
    assert(SceneEditorTimelineFrameX(24) == before + 32);
    assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty());
}

static void l5_curve_release(SceneEditor *editor) {
    l5_enter_render(editor);
    assert(SceneEditorTimelineSelectTrack(0));
    lens_draw_settle(editor);
    SDL_Rect button, graph;
    assert(SceneEditorTimelineControl("curves", &button));
    click(editor, button);
    assert(SceneEditorTimelineControl("graph", &graph));
    TimelineTrack track;
    TimelineRate rate;
    TimelineRange range;
    TimelineSample sample;
    assert(SceneEditorTimelineSelectedTrack(&track, &rate, &range, &sample));
    assert(track.key_count == 3 && track.keys[1].frame == 24);
    const double low = track.keys[0].value.as.scalar;
    const double high = track.keys[1].value.as.scalar;
    assert(low == track.keys[2].value.as.scalar && high > low);
    const double pad = (high - low) * .15;
    const int y = graph.y + graph.h - (int)llround((high - (low - pad)) / (high - low + 2 * pad) * graph.h);
    const int x24 = SceneEditorTimelineFrameX(24);
    const int x28 = SceneEditorTimelineFrameX(28);
    const unsigned long long revision = SceneEditorDocumentRevision();
    l5_timeline_pointer(editor, SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT, x24, y);
    assert(SceneEditorTimelineInteractionActive());
    l5_timeline_pointer(editor, SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT, x28, y + 12);
    assert(!SceneEditorTimelineInteractionActive());
    assert(SceneEditorTimelineSelectedTrack(&track, &rate, &range, &sample));
    assert(track.keys[1].frame == 28 && track.keys[1].value.as.scalar < high);
    assert(SceneEditorDocumentRevision() == revision + 1);
}

static void l5_result_process(SceneEditor *editor, bool reopen) {
    l5_enter_render(editor);
    char message[256];
    if (!reopen) {
        l5_render_small_final(editor);
        json_object *result = SceneEditorRenderJobRead(SceneEditorRenderLatestFinalId(), true, message, sizeof(message));
        assert(result && json_object_to_file("l5-reopen-job.json", result) == 0);
        json_object_put(result);
        return;
    }
    assert(!*SceneEditorRenderLatestFinalId() && !SceneEditorRenderPanelResultVerified());
    json_object *expected = json_object_from_file("l5-reopen-job.json");
    assert(expected);
    const char *id = json_object_get_string(authoring_t1_member(expected, "job_id"));
    json_object *history = SceneEditorRenderJobRead(id, true, message, sizeof(message));
    assert(history && json_object_equal(history, expected));
    assert(json_object_get_boolean(authoring_t1_member(history, "artifact_integrity")));
    assert(!*SceneEditorRenderLatestFinalId() && !SceneEditorRenderPanelResultVerified());
    l5_render_small_final(editor);
    assert(strcmp(id, SceneEditorRenderLatestFinalId()));
    json_object_put(history);
    json_object_put(expected);
    assert(!SceneEditorDocumentIsDirty());
}

static void l5_closeout_acceptance(SceneEditor *editor, const char *scenario) {
    if (!strcmp(scenario, "camera-window")) l5_camera_inspector(editor, false);
    else if (!strcmp(scenario, "camera-modal")) l5_camera_inspector(editor, true);
    else if (!strcmp(scenario, "rename-modal")) l5_modal_render_panel(editor, true);
    else if (!strcmp(scenario, "close-modal")) l5_modal_render_panel(editor, false);
    else if (!strcmp(scenario, "ruler-release")) l5_timeline_release(editor, false);
    else if (!strcmp(scenario, "key-release")) l5_timeline_release(editor, true);
    else if (!strcmp(scenario, "pan-release")) l5_pan_release(editor);
    else if (!strcmp(scenario, "curve-release")) l5_curve_release(editor);
    else if (!strcmp(scenario, "render-process")) l5_result_process(editor, false);
    else if (!strcmp(scenario, "render-reopen")) l5_result_process(editor, true);
    else assert(false);
    fprintf(stderr, "optiC L5 closeout PASS: %s\n", scenario);
}
