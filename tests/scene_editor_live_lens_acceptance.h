static void live_check(SceneEditor *editor, const char *name, SpectralLensModel model, double focus,
                       double iris) {
    Uint32 start = SDL_GetTicks();
    char diag[256];
    int previous = 0;
    while (SDL_GetTicks() - start < 45000) {
        SDL_PumpEvents();
        SceneEditorSessionRuntimeRender(editor);
        SDL_Delay(5);
        if (SceneEditorRenderActive())
            continue;
        const char *id = SceneEditorRenderLatestId();
        if (strncmp(id, "live-", 5))
            continue;
        json_object *job = SceneEditorRenderJobRead(id, true, diag, sizeof(diag));
        if (!job)
            continue;
        RuntimeSpectralCameraLens l;
        bool ok = RuntimeSpectralCameraLens_Parse(authoring_t1_member(job, "camera_lens"), &l);
        int spp = json_object_get_int(
            authoring_t1_member(authoring_t1_member(job, "settings"), "camera_samples_override"));
        bool good = json_object_get_boolean(authoring_t1_member(job, "artifact_integrity"));
        if (!good)
            fprintf(stderr, "live failed %s\n",
                    json_object_get_string(authoring_t1_member(job, "diagnostic")));
        assert(ok && good);
        bool matched = l.model == model && fabs(l.focus_distance_m - focus) < .0001 &&
                       fabs(l.aperture_diameter_m - iris) < 1e-7;
        if (matched && spp != previous) {
            fprintf(stderr, "LIVE %s %d spp %u ms %g m %g mm\n", name, spp, SDL_GetTicks() - start,
                    l.focus_distance_m, 1000 * l.aperture_diameter_m);
            previous = spp;
        }
        if (matched && spp == 24) {
            const char *path = json_object_get_string(authoring_t1_member(job, "image_path"));
            SDL_Surface *image = SDL_LoadBMP(path);
            assert(image);
            char out[128];
            snprintf(out, sizeof(out), "%s.bmp", name);
            assert(!SDL_SaveBMP(image, out));
            SDL_FreeSurface(image);
            json_object_put(job);
            SDL_Rect rect;
            assert(SceneEditorRenderPanelControl("focus_preview_image", &rect) && rect.w > 0);
            snprintf(out, sizeof(out), "%s.ppm", name);
            capture(editor, out);
            return;
        }
        json_object_put(job);
    }
    capture(editor, "failed.ppm");
    assert(!"live preview timeout");
}

static void live_drag(SceneEditor *editor, const char *control, int step) {
    SDL_Rect b;
    assert(SceneEditorRenderPanelControl(control, &b));
    SDL_Event e = {.type = SDL_MOUSEBUTTONDOWN};
    e.button.windowID = SDL_GetWindowID(editor->window);
    e.button.x = b.x + 4;
    e.button.y = b.y + 10;
    e.button.button = SDL_BUTTON_LEFT;
    SceneEditorSessionRuntimeHandleEvent(editor, &e);
    for (int i = 1; i <= 12; i++) {
        e.type = SDL_MOUSEMOTION;
        e.motion.state = SDL_BUTTON_LMASK;
        e.motion.x = b.x + 4 + step * i / 12;
        e.motion.y = b.y + 10;
        SceneEditorSessionRuntimeHandleEvent(editor, &e);
    }
    e.type = SDL_MOUSEBUTTONUP;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = b.x + 4 + step;
    e.button.y = b.y + 10;
    SceneEditorSessionRuntimeHandleEvent(editor, &e);
}
static void live_workflow(SceneEditor *editor, bool reopen) {
    SceneEditorWorkspaceProfileSelect(editor, SCENE_WORKSPACE_RENDER);
    lens_draw_settle(editor);
    render_mcp_control(editor, "toggle");
    render_mcp_control(editor, "mode");
    render_mcp_control(editor, "mode");
    lens_edit(editor, "width", "256");
    lens_edit(editor, "height", "256");
    render_mcp_control(editor, "lens");
    render_mcp_control(editor, "lens_original");
    render_mcp_control(editor, "lens_preview");
    if (reopen) {
        SDL_SetWindowSize(editor->window, 1024, 640);
        lens_draw_settle(editor);
        render_mcp_control(editor, "live_recall");
        live_check(editor, "recalled", SPECTRAL_SOLAR_III, .6, .028);
    } else {
        render_mcp_control(editor, "live_table");
        live_check(editor, "original", SPECTRAL_ORIGINAL, .6, .028);
        render_mcp_control(editor, "live_portrait");
        Uint32 wait = SDL_GetTicks();
        bool fine = false;
        while (SDL_GetTicks() - wait < 10000 && !fine) {
            SceneEditorSessionRuntimeRender(editor);
            if (SceneEditorRenderActive()) {
                char info[128];
                json_object *j =
                    SceneEditorRenderJobRead(SceneEditorRenderLatestId(), false, info, sizeof(info));
                if (j) {
                    fine = json_object_get_int(authoring_t1_member(authoring_t1_member(j, "settings"),
                                                                   "camera_samples_override")) == 24;
                    json_object_put(j);
                }
            }
            SDL_Delay(10);
        }
        assert(fine && SceneEditorRenderActive());
        char interrupted[64], diagnostic[128];
        snprintf(interrupted, sizeof(interrupted), "%s", SceneEditorRenderLatestId());
        live_drag(editor, "live_focus", 34);
        json_object *check = SceneEditorRenderJobRead(interrupted, false, diagnostic, sizeof(diagnostic));
        fprintf(stderr, "LIVE cancellation requested %s\n",
                check ? json_object_get_string(authoring_t1_member(check, "state")) : diagnostic);
        if (check)
            json_object_put(check);
        wait = SDL_GetTicks();
        while (SceneEditorRenderActive() && SDL_GetTicks() - wait < 10000) {
            SceneEditorRenderPoll();
            SDL_Delay(3);
        }
        json_object *canceled =
            SceneEditorRenderJobRead(interrupted, false, diagnostic, sizeof(diagnostic));
        fprintf(stderr, "LIVE terminal %s after %u ms\n",
                canceled ? json_object_get_string(authoring_t1_member(canceled, "state")) : diagnostic,
                SDL_GetTicks() - wait);
        assert(canceled &&
               !strcmp(json_object_get_string(authoring_t1_member(canceled, "state")), "canceled"));
        json_object_put(canceled);
        fprintf(stderr, "LIVE interrupted fine pass in %u ms\n", SDL_GetTicks() - wait);
        render_mcp_control(editor, "live_table");
        live_drag(editor, "live_focus", 34);
        wait = SDL_GetTicks();
        while (!strcmp(interrupted, SceneEditorRenderLatestId()) && SDL_GetTicks() - wait < 2000) {
            SceneEditorSessionRuntimeRender(editor);
            SDL_Delay(5);
        }
        assert(strcmp(interrupted, SceneEditorRenderLatestId()));
        live_check(editor, "original-focus", SPECTRAL_ORIGINAL, .3 * pow(100. / .3, 34. / 188), .028);
        live_drag(editor, "live_iris", 78);
        live_check(editor, "original-iris", SPECTRAL_ORIGINAL, .3 * pow(100. / .3, 34. / 188), .014);
        render_mcp_control(editor, "live_store");
        render_mcp_control(editor, "live_triplet");
        render_mcp_control(editor, "live_table");
        live_check(editor, "solar", SPECTRAL_SOLAR_III, .6, .028);
        render_mcp_control(editor, "live_store");
        render_mcp_control(editor, "live_store");
        live_drag(editor, "live_focus", 34);
        live_check(editor, "solar-focus", SPECTRAL_SOLAR_III, .3 * pow(100. / .3, 34. / 188), .028);
        live_drag(editor, "live_iris", 78);
        live_check(editor, "solar-iris", SPECTRAL_SOLAR_III, .3 * pow(100. / .3, 34. / 188), .014);
        render_mcp_control(editor, "live_recall");
        live_check(editor, "restored", SPECTRAL_SOLAR_III, .6, .028);
    }
    assert(!SceneEditorDocumentIsDirty() && !*SceneEditorRenderLatestFinalId());
    render_mcp_control(editor, "live_back");
    render_mcp_control(editor, "lens_apply");
    RuntimeSpectralCameraLens l;
    assert(SceneEditorSpectralLensRead(&l) && l.model == SPECTRAL_SOLAR_III && l.focus_distance_m == .6 &&
           l.aperture_diameter_m == .028);
    char message[256];
    assert(SceneEditorDocumentUndo(message, sizeof(message)));
    fprintf(stderr, "LIVE PASS\n");
}
