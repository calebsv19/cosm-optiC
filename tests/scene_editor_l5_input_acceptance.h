#include "editor/scene_editor_scene_commands.h"
#include "../src/editor/scene_editor_timeline_view.h"

static void l5_window_event(SceneEditor *editor, Uint8 type, Uint32 window_id) {
    SDL_Event event = {0};
    event.type = SDL_WINDOWEVENT;
    event.window.event = type;
    event.window.windowID = window_id;
    SceneEditorSessionRuntimeHandleEvent(editor, &event);
}

static void l5_begin_lens_edit(SceneEditor *editor) {
    render_mcp_control(editor, "toggle");
    render_mcp_control(editor, "mode");
    render_mcp_control(editor, "mode");
    render_mcp_control(editor, "lens");
    render_mcp_control(editor, "lens_mode");
    render_mcp_control(editor, "lens_focus");
    assert(SceneEditorRenderPanelDraftActive() && SDL_IsTextInputActive());
    SDL_Event text = {0};
    text.type = SDL_TEXTINPUT;
    snprintf(text.text.text, sizeof(text.text.text), "99");
    SceneEditorSessionRuntimeHandleEvent(editor, &text);
}

static void l5_lens_focus_loss(SceneEditor *editor) {
    const unsigned long long revision = SceneEditorDocumentRevision();
    l5_begin_lens_edit(editor);
    Uint32 window_id = SDL_GetWindowID(editor->window);
    l5_window_event(editor, SDL_WINDOWEVENT_FOCUS_LOST, window_id + 1);
    assert(SceneEditorRenderPanelDraftActive());
    l5_window_event(editor, SDL_WINDOWEVENT_FOCUS_LOST, window_id);
    assert(!SceneEditorRenderPanelDraftActive() && !SDL_IsTextInputActive());
    assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty());

    l5_window_event(editor, SDL_WINDOWEVENT_FOCUS_GAINED, window_id);
    lens_draw_settle(editor);
    lens_edit(editor, "lens_focus", "6.25");
    render_mcp_control(editor, "lens_apply");
    RuntimeSpectralCameraLens lens;
    assert(SceneEditorSpectralLensRead(&lens) && lens.focus_distance_m == 6.25);
    assert(SceneEditorDocumentRevision() > revision && SceneEditorDocumentIsDirty());
}

static void l5_lens_modal_takeover(SceneEditor *editor) {
    const unsigned long long revision = SceneEditorDocumentRevision();
    l5_begin_lens_edit(editor);
    SceneEditorSceneDialogOpen("open");
    assert(SceneEditorSceneDialogActive() && SDL_IsTextInputActive());
    assert(!SceneEditorRenderPanelDraftActive());
    key(editor, SDLK_ESCAPE);
    assert(!SceneEditorSceneDialogActive() && !SDL_IsTextInputActive());
    assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty());

    lens_draw_settle(editor);
    render_mcp_control(editor, "lens_focus");
    assert(SceneEditorRenderPanelDraftActive() && SDL_IsTextInputActive());
    choose_menu(editor, -1, SCENE_WORKSPACE_SCENE);
    assert(SceneEditorWorkspaceProfileGet() == SCENE_WORKSPACE_SCENE);
    assert(!SceneEditorRenderPanelDraftActive() && !SDL_IsTextInputActive());
}

static void l5_timeline_modal_takeover(SceneEditor *editor) {
    SceneEditorPaneLayout panes;
    assert(SceneEditorGetPaneLayout(&panes) && panes.timeline_visible);
    const TimelineLayout timeline = SceneEditorTimelineLayout(panes.timeline_rect);
    SDL_Event pointer = {0};
    pointer.type = SDL_MOUSEBUTTONDOWN;
    pointer.button.windowID = SDL_GetWindowID(editor->window);
    pointer.button.button = SDL_BUTTON_LEFT;
    pointer.button.x = timeline.ruler.x + timeline.ruler.w / 3;
    pointer.button.y = timeline.ruler.y + timeline.ruler.h / 2;
    SceneEditorSessionRuntimeHandleEvent(editor, &pointer);
    assert(SceneEditorTimelineInteractionActive());
    TimelineSample before;
    assert(SceneEditorTimelineCurrentSample(&before));

    SDL_Event move = {0};
    move.type = SDL_MOUSEMOTION;
    move.motion.windowID = pointer.button.windowID;
    move.motion.state = SDL_BUTTON_LMASK;
    move.motion.x = timeline.ruler.x + 2 * timeline.ruler.w / 3;
    move.motion.y = panes.viewport_rect.y + 12;
    SceneEditorSessionRuntimeHandleEvent(editor, &move);
    TimelineSample captured;
    assert(SceneEditorTimelineCurrentSample(&captured) &&
           captured.absolute_frame != before.absolute_frame);

    SceneEditorSceneDialogOpen("open");
    assert(SceneEditorSceneDialogActive() && SDL_IsTextInputActive());
    assert(!SceneEditorTimelineInteractionActive());
    key(editor, SDLK_ESCAPE);
    assert(!SceneEditorSceneDialogActive() && !SDL_IsTextInputActive());
    move.motion.x = timeline.ruler.x + timeline.ruler.w - 2;
    SceneEditorSessionRuntimeHandleEvent(editor, &move);
    pointer.type = SDL_MOUSEBUTTONUP;
    SceneEditorSessionRuntimeHandleEvent(editor, &pointer);
    TimelineSample after;
    assert(SceneEditorTimelineCurrentSample(&after) &&
           after.absolute_frame == captured.absolute_frame);
    assert(!SceneEditorDocumentIsDirty());

    pointer.type = SDL_MOUSEBUTTONDOWN;
    SceneEditorSessionRuntimeHandleEvent(editor, &pointer);
    assert(SceneEditorTimelineInteractionActive());
    char replacement[4096];
    assert(realpath("replacement.json", replacement));
    lifecycle_ui(editor, 2, replacement);
    assert(!SceneEditorTimelineInteractionActive());
    TimelineSample opened;
    assert(SceneEditorTimelineCurrentSample(&opened));
    SceneEditorSessionRuntimeHandleEvent(editor, &move);
    pointer.type = SDL_MOUSEBUTTONUP;
    SceneEditorSessionRuntimeHandleEvent(editor, &pointer);
    assert(SceneEditorTimelineCurrentSample(&after) &&
           after.absolute_frame == opened.absolute_frame);
    assert(!SceneEditorDocumentIsDirty());
}

static void l5_render_small_final(SceneEditor *editor) {
    render_mcp_control(editor, "toggle");
    render_mcp_control(editor, "mode");
    render_mcp_control(editor, "mode");
    lens_edit(editor, "width", "64");
    lens_edit(editor, "height", "40");
    lens_edit(editor, "temporal_frames", "2");
    render_mcp_control(editor, "start");
    render_mcp_wait(editor);
    render_mcp_control(editor, "results");
    assert(SceneEditorRenderPanelResultVerified());
}

static void l5_set_saved_focus(double distance) {
    char diagnostic[256];
    const unsigned long long revision = SceneEditorDocumentRevision();
    assert(SceneEditorSpectralLensSet((RuntimeSpectralCameraLens){distance, .1, SPECTRAL_STANDARD, {0}},
                                      revision, diagnostic, sizeof(diagnostic)));
    assert(SceneEditorDocumentRevision() > revision);
}

static void l5_final_revision(SceneEditor *editor) {
    l5_render_small_final(editor);
    char job_id[64], diagnostic[256];
    snprintf(job_id, sizeof(job_id), "%s", SceneEditorRenderLatestFinalId());
    const unsigned long long revision = SceneEditorDocumentRevision();
    l5_set_saved_focus(8);
    assert(!SceneEditorRenderPanelResultVerified());
    lens_draw_settle(editor);
    render_mcp_control(editor, "results");
    assert(!SceneEditorRenderPanelResultVerified());

    json_object *history = SceneEditorRenderJobRead(job_id, true, diagnostic, sizeof(diagnostic));
    assert(history && json_object_get_boolean(authoring_t1_member(history, "artifact_integrity")));
    assert(json_object_get_uint64(authoring_t1_member(history, "scene_revision")) == revision);
    json_object_put(history);

    render_mcp_control(editor, "start");
    render_mcp_wait(editor);
    render_mcp_control(editor, "results");
    assert(SceneEditorRenderPanelResultVerified() && strcmp(job_id, SceneEditorRenderLatestFinalId()));
}

static void l5_preview_revision(SceneEditor *editor) {
    l5_render_small_final(editor);
    char final_id[64], preview_id[64], diagnostic[256];
    snprintf(final_id, sizeof(final_id), "%s", SceneEditorRenderLatestFinalId());
    render_mcp_control(editor, "lens");
    render_mcp_control(editor, "lens_mode");
    SDL_Rect button, image;
    assert(SceneEditorRenderPanelControl("lens_pick", &button));
    SDL_Event pointer = {0};
    pointer.type = SDL_MOUSEBUTTONDOWN;
    pointer.button.windowID = SDL_GetWindowID(editor->window);
    pointer.button.button = SDL_BUTTON_LEFT;
    pointer.button.x = button.x + button.w / 2;
    pointer.button.y = button.y + button.h / 2;
    SceneEditorSessionRuntimeHandleEvent(editor, &pointer);
    pointer.type = SDL_MOUSEBUTTONUP;
    SceneEditorSessionRuntimeHandleEvent(editor, &pointer);
    assert(SceneEditorRenderActive());
    snprintf(preview_id, sizeof(preview_id), "%s", SceneEditorRenderLatestId());

    /* Let the job settle before the panel can draw its completion. */
    const unsigned long long revision = SceneEditorDocumentRevision();
    for (int i = 0; i < 4000 && SceneEditorRenderActive(); ++i) {
        SceneEditorRenderPoll();
        SDL_Delay(10);
    }
    assert(!SceneEditorRenderActive());
    assert(!SceneEditorRenderPanelControl("focus_preview_image", &image));
    l5_set_saved_focus(9);
    lens_draw_settle(editor);
    assert(!SceneEditorRenderPanelControl("focus_preview_image", &image));
    assert(!SceneEditorRenderPanelControl("focus_preview_key", &image));
    assert(!strcmp(final_id, SceneEditorRenderLatestFinalId()));

    json_object *history = SceneEditorRenderJobRead(preview_id, true, diagnostic, sizeof(diagnostic));
    assert(history && json_object_get_boolean(authoring_t1_member(history, "artifact_integrity")));
    assert(json_object_get_uint64(authoring_t1_member(history, "scene_revision")) == revision);
    json_object_put(history);

    render_mcp_control(editor, "focus_preview_refresh");
    render_mcp_wait(editor);
    lens_draw_settle(editor);
    assert(SceneEditorRenderPanelControl("focus_preview_image", &image));
    assert(strcmp(preview_id, SceneEditorRenderLatestId()) && !strcmp(final_id, SceneEditorRenderLatestFinalId()));
}

static void l5_input_ownership(SceneEditor *editor, const char *scenario) {
    SceneEditorWorkspaceProfileSelect(editor, SCENE_WORKSPACE_RENDER);
    lens_draw_settle(editor);
    if (!strcmp(scenario, "focus-loss")) l5_lens_focus_loss(editor);
    else if (!strcmp(scenario, "lens-modal")) l5_lens_modal_takeover(editor);
    else if (!strcmp(scenario, "timeline-modal")) l5_timeline_modal_takeover(editor);
    else if (!strcmp(scenario, "final-revision")) l5_final_revision(editor);
    else if (!strcmp(scenario, "preview-revision")) l5_preview_revision(editor);
    else assert(false);
    fprintf(stderr, "optiC L5 native input ownership PASS: %s\n", scenario);
}
