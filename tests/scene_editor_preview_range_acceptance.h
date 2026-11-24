#include "../src/editor/scene_editor_animation_preview.h"

static json_object *wait_animation_preview(SceneEditor *editor, const char *state) {
    Uint64 deadline = SDL_GetTicks64() + 90000;
    while (SceneEditorPreviewBusy() && SDL_GetTicks64() < deadline) {
        SceneEditorSessionRuntimeRender(editor);
        SDL_Delay(10);
    }
    assert(!SceneEditorPreviewBusy());
    json_object *status = SceneEditorPreviewRead();
    if (strcmp(json_object_get_string(json_object_object_get(status, "state")), state))
        fprintf(stderr, "Preview status: %s\n", json_object_to_json_string(status));
    assert(!strcmp(json_object_get_string(json_object_object_get(status, "state")), state));
    SceneEditorSessionRuntimeRender(editor);
    return status;
}

static void animation_preview_range_acceptance(SceneEditor *editor, const char *scene, bool reopen) {
    SceneEditorWorkspaceProfileSelect(editor, SCENE_WORKSPACE_RENDER);
    SDL_SetWindowSize(editor->window, 1024, 640);
    for (int i = 0; i < 3; ++i) { SDL_Delay(40); SceneEditorSessionRuntimeRender(editor); }
    SceneEditorRenderOptions before = SceneEditorRenderOptionsGet();
    unsigned long long revision = SceneEditorDocumentRevision();
    render_mcp_control(editor, "preview_toggle");
    json_object *status = wait_animation_preview(editor, "completed");
    if (reopen) {
        json_object *review = json_object_object_get(status, "review");
        assert(json_object_object_get(review, "accepted") && !json_object_object_get(review, "candidate"));
        SDL_Rect rect;
        assert(SceneEditorRenderPanelControl("preview_open", &rect));
        json_object_put(status);
        fprintf(stderr, "Preview Range compact reopen retained accepted media: PASS\n");
        return;
    }
    json_object_put(status);
    assert(SceneEditorTimelineSeek(11));
    render_mcp_control(editor, "preview_set_in");
    assert(SceneEditorTimelineSeek(18));
    render_mcp_control(editor, "preview_set_out");
    assert(SceneEditorTimelineSeek(12));
    render_mcp_control(editor, "preview_pin");
    render_mcp_control(editor, "preview_ambient");
    render_mcp_control(editor, "preview_plan");
    status = wait_animation_preview(editor, "completed");
    json_object *plan = json_object_object_get(status, "plan");
    assert(plan && json_object_get_int(json_object_object_get(plan, "first")) == 11);
    assert(json_object_get_int(json_object_object_get(plan, "last")) == 18);
    assert(json_object_get_int(json_object_object_get(plan, "render_count")) == 7);
    assert(json_object_to_file("preview-ui-plan.json", plan) == 0);
    json_object_put(status);
    capture(editor, "preview-range-compact.ppm");
    render_mcp_control(editor, "preview_start");
    render_mcp_control(editor, "preview_cancel");
    json_object_put(wait_animation_preview(editor, "canceled"));
    render_mcp_control(editor, "preview_start");
    status = wait_animation_preview(editor, "completed");
    json_object *candidate = json_object_object_get(json_object_object_get(status, "review"), "candidate");
    assert(candidate && json_object_to_file("preview-ui-candidate.json", candidate) == 0);
    json_object_put(status);
    render_mcp_control(editor, "preview_accept");
    json_object_put(wait_animation_preview(editor, "completed"));
    render_mcp_control(editor, "preview_keep_result");
    status = wait_animation_preview(editor, "completed");
    assert(json_object_get_boolean(json_object_object_get(json_object_object_get(status, "result"), "kept")));
    json_object_put(status);
    render_mcp_control(editor, "preview_keep_result");
    json_object_put(wait_animation_preview(editor, "completed"));
    render_mcp_control(editor, "preview_prune_result");
    status = wait_animation_preview(editor, "completed");
    assert(json_object_get_boolean(json_object_object_get(json_object_object_get(status, "result"), "prune_plan")));
    assert(json_object_object_get(json_object_object_get(status, "review"), "accepted"));
    json_object_put(status);

    const char *script = getenv("OPTIC_PREVIEW_MCP_TEST");
    assert(script);
    char *const args[] = {"python3", "-B", (char *)script, (char *)scene, NULL};
    pid_t child;
    assert(!posix_spawnp(&child, "python3", NULL, NULL, args, environ));
    int result = 0;
    bool finished = false;
    Uint64 deadline = SDL_GetTicks64() + 90000;
    while (SDL_GetTicks64() < deadline) {
        SceneEditorAgentControlPoll();
        SceneEditorSessionRuntimeRender(editor);
        if (waitpid(child, &result, WNOHANG) == child) { finished = true; break; }
        SDL_Delay(10);
    }
    if (!finished) { kill(child, SIGTERM); waitpid(child, &result, 0); }
    assert(finished && WIFEXITED(result) && WEXITSTATUS(result) == 0);
    SceneEditorRenderOptions after = SceneEditorRenderOptionsGet();
    assert(before.width == after.width && before.height == after.height && before.frame == after.frame);
    assert(before.integrator == after.integrator && before.temporal_frames == after.temporal_frames);
    assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty() && !*SceneEditorRenderLatestFinalId());
    fprintf(stderr, "Preview Range compact UI and shared MCP, cancel, accept, discard, final isolation: PASS\n");
}

static void animation_optical_preview_acceptance(SceneEditor *editor, const char *scene, bool reopen) {
    SceneEditorWorkspaceProfileSelect(editor, SCENE_WORKSPACE_RENDER);
    SDL_SetWindowSize(editor->window, 1024, 640);
    for (int i = 0; i < 3; ++i) { SDL_Delay(40); SceneEditorSessionRuntimeRender(editor); }
    unsigned long long revision = SceneEditorDocumentRevision();
    render_mcp_control(editor, "preview_toggle");
    json_object *status = wait_animation_preview(editor, "completed");
    if (reopen) {
        json_object *review = json_object_object_get(status, "review");
        assert(json_object_object_get(review, "accepted"));
        json_object_put(status);
        render_mcp_control(editor, "preview_optics");
        status = wait_animation_preview(editor, "completed");
        json_object *optical = json_object_object_get(status, "optical_review");
        assert(json_object_object_get(optical, "accepted") && !json_object_object_get(optical, "candidate"));
        SDL_Rect rect;
        assert(SceneEditorRenderPanelControl("preview_open", &rect));
        json_object_put(status);
        render_mcp_control(editor, "preview_transition");
        status = wait_animation_preview(editor, "completed");
        assert(json_object_object_get(json_object_object_get(status, "transition_review"), "accepted"));
        assert(SceneEditorRenderPanelControl("preview_open", &rect));
        json_object_put(status);
        fprintf(stderr, "Optical preview separate accepted reviews on native reopen: PASS\n");
        return;
    }
    json_object_put(status);
    assert(SceneEditorTimelineSeek(10));
    render_mcp_control(editor, "preview_set_in");
    assert(SceneEditorTimelineSeek(38));
    render_mcp_control(editor, "preview_set_out");
    for (int frame = 12; frame <= 36; frame += 12) {
        assert(SceneEditorTimelineSeek(frame));
        render_mcp_control(editor, "preview_pin");
    }
    render_mcp_control(editor, "preview_plan");
    json_object_put(wait_animation_preview(editor, "completed"));
    render_mcp_control(editor, "preview_start");
    status = wait_animation_preview(editor, "completed");
    json_object *motion = json_object_object_get(json_object_object_get(status, "review"), "candidate");
    assert(motion && json_object_to_file("optical-preview-motion.json", motion) == 0);
    json_object_put(status);
    render_mcp_control(editor, "preview_accept");
    json_object_put(wait_animation_preview(editor, "completed"));
    render_mcp_control(editor, "preview_optics");
    json_object_put(wait_animation_preview(editor, "completed"));
    render_mcp_control(editor, "preview_start");
    status = wait_animation_preview(editor, "completed");
    json_object *candidate = json_object_object_get(json_object_object_get(status, "optical_review"), "candidate");
    assert(candidate && json_object_array_length(json_object_object_get(candidate, "frames")) == 3);
    assert(json_object_to_file("optical-preview-ui.json", candidate) == 0);
    json_object_put(status);
    capture(editor, "optical-preview-compact.ppm");
    render_mcp_control(editor, "preview_accept");
    json_object_put(wait_animation_preview(editor, "completed"));
    render_mcp_control(editor, "preview_final_check");
    status = wait_animation_preview(editor, "completed");
    json_object *draft = json_object_object_get(status, "result");
    assert(draft && json_object_get_int(json_object_object_get(draft, "first")) == 10);
    assert(json_object_get_int(json_object_object_get(draft, "last")) == 38);
    json_object_put(status);
    render_mcp_control(editor, "preview_transition");
    json_object_put(wait_animation_preview(editor, "completed"));
    assert(SceneEditorTimelineSeek(24));
    SceneEditorSessionRuntimeRender(editor);
    render_mcp_control(editor, "preview_start");
    status = wait_animation_preview(editor, "completed");
    json_object *clip = json_object_object_get(json_object_object_get(status, "transition_review"), "candidate");
    assert(clip && json_object_get_int(json_object_object_get(clip, "frame_count")) == 5);
    assert(json_object_to_file("transition-preview-ui.json", clip) == 0);
    json_object_put(status);
    capture(editor, "transition-preview-compact.ppm");
    render_mcp_control(editor, "preview_accept");
    json_object_put(wait_animation_preview(editor, "completed"));

    const char *script = getenv("OPTIC_PREVIEW_MCP_TEST");
    assert(script);
    char *const args[] = {"python3", "-B", (char *)script, (char *)scene, "--optics", NULL};
    pid_t child;
    assert(!posix_spawnp(&child, "python3", NULL, NULL, args, environ));
    int result = 0;
    bool finished = false;
    Uint64 deadline = SDL_GetTicks64() + 90000;
    while (SDL_GetTicks64() < deadline) {
        SceneEditorAgentControlPoll();
        SceneEditorSessionRuntimeRender(editor);
        if (waitpid(child, &result, WNOHANG) == child) { finished = true; break; }
        SDL_Delay(10);
    }
    if (!finished) { kill(child, SIGTERM); waitpid(child, &result, 0); }
    assert(finished && WIFEXITED(result) && WEXITSTATUS(result) == 0);
    assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty() && !*SceneEditorRenderLatestFinalId());
    fprintf(stderr, "Optical preview compact UI, matched pins, separate acceptance and MCP refinement: PASS\n");
}
