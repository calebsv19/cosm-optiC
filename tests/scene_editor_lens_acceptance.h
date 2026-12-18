#include "editor/scene_editor_spectral_profile.h"

static void lens_edit(SceneEditor *editor, const char *name, const char *value) {
    render_mcp_control(editor, name);
    authoring_text(editor, value);
    assert(!SceneEditorRenderPanelDraftActive());
    SceneEditorSessionRuntimeRender(editor);
}

static void lens_capture_new_job(SceneEditor *editor, FILE *jobs, const char *name,
                                 bool override, double focus, double diameter) {
    char diagnostic[256];
    render_mcp_control(editor, "start");
    assert(SceneEditorRenderActive());
    render_mcp_wait(editor);
    render_mcp_control(editor, "results");
    assert(SceneEditorRenderPanelResultVerified());
    const char *id = SceneEditorRenderLatestId();
    json_object *job = SceneEditorRenderJobRead(id, true, diagnostic, sizeof(diagnostic));
    assert(job && json_object_get_boolean(authoring_t1_member(job, "artifact_integrity")));
    RuntimeSpectralCameraLens lens;
    assert(RuntimeSpectralCameraLens_Parse(authoring_t1_member(job, "camera_lens"), &lens));
    assert(lens.focus_distance_m == focus && lens.aperture_diameter_m == diameter);
    json_object *settings = authoring_t1_member(job, "settings");
    assert(json_object_object_get_ex(settings, "camera_lens_override", NULL) == override);
    json_object_put(job);
    assert(fprintf(jobs, "%s %s\n", name, id) > 0 && fflush(jobs) == 0);
}

static void lens_draw_settle(SceneEditor *editor) {
    for (int i = 0; i < 3; ++i) {
        SDL_PumpEvents();
        SceneEditorSessionRuntimeRender(editor);
        SDL_Delay(35);
    }
}

static void lens_set_thin(SceneEditor *editor) {
    render_mcp_control(editor, "lens");
    render_mcp_control(editor, "lens_mode");
    lens_edit(editor, "lens_focus", "5.1");
    lens_edit(editor, "lens_aperture", "100");
}

static void lens_workflow(SceneEditor *editor, bool reopen) {
    char diagnostic[256];
    RuntimeSpectralCameraLens lens;
    assert(SceneEditorSpectralLensRead(&lens));
    if (reopen) {
        assert(lens.focus_distance_m == 5.1 && lens.aperture_diameter_m == .1);
        assert(!SceneEditorDocumentIsDirty());
        return;
    }
    assert(lens.aperture_diameter_m == 0);
    const unsigned long long revision = SceneEditorDocumentRevision();
    SDL_Rect rect, original_start, lens_start, viewport;
    SceneEditorPaneLayout layout;
    SceneEditorWorkspaceProfileSelect(editor, SCENE_WORKSPACE_RENDER);
    lens_draw_settle(editor);
    render_mcp_control(editor, "toggle");
    assert(!SceneEditorRenderPanelControl("lens", &rect));
    render_mcp_control(editor, "mode");
    assert(!SceneEditorRenderPanelControl("lens", &rect));
    render_mcp_control(editor, "mode");
    lens_edit(editor, "width", "256");
    lens_edit(editor, "height", "144");
    lens_edit(editor, "frame", "24");
    lens_edit(editor, "temporal_frames", "32");
    assert(SceneEditorRenderPanelControl("start", &original_start));
    capture(editor, "render-settings.ppm");

    FILE *jobs = fopen("lens-jobs.txt", "w");
    assert(jobs);
    lens_capture_new_job(editor, jobs, "still-inherited-off", false, 0, 0);
    lens_set_thin(editor);
    assert(SceneEditorRenderPanelControl("start", &lens_start));
    assert(original_start.x == lens_start.x && original_start.y >= lens_start.y);
    assert(!SceneEditorRenderPanelControl("width", &rect));
    assert(SceneEditorGetPaneLayout(&layout));
    viewport = layout.viewport_rect;
    capture(editor, "lens-panel.ppm");

    SDL_SetWindowSize(editor->window, 1024, 640);
    lens_draw_settle(editor);
    assert(SceneEditorGetPaneLayout(&layout) && layout.viewport_rect.w <= viewport.w);
    assert(SceneEditorRenderPanelControl("panel", &rect));
    assert(SDL_IntersectRect(&rect, &layout.viewport_rect, &lens_start) && SDL_RectEquals(&rect, &lens_start));
    capture(editor, "lens-panel-compact.ppm");
    render_mcp_control(editor, "lens_aperture");
    authoring_text(editor, "0");
    assert(SceneEditorRenderPanelDraftActive());
    SDL_Event escape = {.type = SDL_KEYDOWN};
    escape.key.keysym.sym = SDLK_ESCAPE;
    assert(SceneEditorRenderPanelEvent(&escape));
    assert(!SceneEditorRenderPanelDraftActive());
    lens_capture_new_job(editor, jobs, "still-override-thin", true, 5.1, .1);
    render_mcp_control(editor, "lens");
    render_mcp_control(editor, "lens_mode");
    render_mcp_control(editor, "lens_mode");
    assert(!SceneEditorRenderPanelControl("lens_focus", &rect));
    lens_capture_new_job(editor, jobs, "still-override-off", true, 0, 0);

    render_mcp_control(editor, "shutter_mode");
    lens_edit(editor, "shutter_duration", "1/24");
    lens_edit(editor, "shutter_strata", "8");
    lens_edit(editor, "temporal_frames", "4");
    lens_capture_new_job(editor, jobs, "physical-inherited-off", false, 0, 0);
    render_mcp_control(editor, "shutter_mode");
    lens_edit(editor, "shutter_duration", "1/24");
    lens_edit(editor, "shutter_strata", "8");
    lens_edit(editor, "temporal_frames", "4");
    lens_set_thin(editor);
    lens_capture_new_job(editor, jobs, "physical-override-thin", true, 5.1, .1);
    render_mcp_control(editor, "shutter_mode");
    lens_edit(editor, "shutter_duration", "1/24");
    lens_edit(editor, "shutter_strata", "8");
    lens_edit(editor, "temporal_frames", "4");
    render_mcp_control(editor, "lens");
    render_mcp_control(editor, "lens_mode");
    render_mcp_control(editor, "lens_mode");
    lens_capture_new_job(editor, jobs, "physical-override-off", true, 0, 0);
    assert(SceneEditorDocumentRevision() == revision && !SceneEditorDocumentIsDirty());

    lens_set_thin(editor);
    render_mcp_control(editor, "lens_use_default");
    assert(!SceneEditorRenderPanelControl("lens_focus", &rect));
    render_mcp_control(editor, "lens_mode");
    lens_edit(editor, "lens_focus", "5.1");
    lens_edit(editor, "lens_aperture", "100");
    render_mcp_control(editor, "lens_apply");
    assert(SceneEditorDocumentIsDirty() && SceneEditorSpectralLensRead(&lens));
    assert(lens.focus_distance_m == 5.1 && lens.aperture_diameter_m == .1);
    assert(SceneEditorDocumentUndo(diagnostic, sizeof(diagnostic)));
    assert(SceneEditorSpectralLensRead(&lens) && lens.aperture_diameter_m == 0);
    assert(SceneEditorDocumentRedo(diagnostic, sizeof(diagnostic)));
    assert(SceneEditorSpectralLensRead(&lens) && lens.aperture_diameter_m == .1);
    assert(SceneEditorChromeActionsSaveAuthoring());
    render_mcp_control(editor, "lens_back");
    lens_edit(editor, "temporal_frames", "32");
    lens_capture_new_job(editor, jobs, "still-saved-thin", false, 5.1, .1);
    render_mcp_control(editor, "lens");
    render_mcp_control(editor, "lens_mode");
    lens_capture_new_job(editor, jobs, "still-saved-override-off", true, 0, 0);
    assert(SceneEditorSpectralLensRead(&lens) && lens.aperture_diameter_m == .1);
    assert(!SceneEditorDocumentIsDirty());
    assert(fclose(jobs) == 0);
    fprintf(stderr, "Lens sub-panel normal/compact, static/physical override, scene history and save PASS\n");
}

/* Exercise the actual SDL buttons, save, relaunch and render from the saved scene. */
static void solar_workflow(SceneEditor *editor, bool reopen) {
    RuntimeSpectralCameraLens lens;
    assert(SceneEditorSpectralLensRead(&lens));
    assert(lens.model == (reopen ? SPECTRAL_SOLAR_III : SPECTRAL_STANDARD));
    SceneEditorWorkspaceProfileSelect(editor, SCENE_WORKSPACE_RENDER);
    lens_draw_settle(editor);
    render_mcp_control(editor,"toggle");
    render_mcp_control(editor,"mode");
    render_mcp_control(editor,"mode");
    lens_edit(editor,"width","160");
    lens_edit(editor,"height","112");
    lens_edit(editor,"frame","24");
    lens_edit(editor,"temporal_frames","24");
    FILE *jobs=fopen(reopen ? "reopen.txt" : "solar.txt","w");
    assert(jobs);
    if(reopen) {
        lens_capture_new_job(editor,jobs,"reopened",false,4,.028);
    } else {
        render_mcp_control(editor,"lens");
        render_mcp_control(editor,"lens_original");
        lens_edit(editor,"lens_focus","4");
        lens_edit(editor,"lens_aperture","28");
        render_mcp_control(editor,"lens_apply");
        assert(SceneEditorSpectralLensRead(&lens) && lens.model==SPECTRAL_ORIGINAL);
        lens_draw_settle(editor);
        capture(editor,"original.ppm");
        assert(SceneEditorChromeActionsSaveAuthoring());
        lens_capture_new_job(editor,jobs,"original",false,4,.028);
        render_mcp_control(editor,"lens");
        render_mcp_control(editor,"lens_solar_iii");
        lens_draw_settle(editor);
        capture(editor,"solar-iii.ppm");
        render_mcp_control(editor,"lens_apply");
        assert(SceneEditorSpectralLensRead(&lens) && lens.model==SPECTRAL_SOLAR_III);
        char message[256];
        assert(SceneEditorDocumentUndo(message,sizeof(message)));
        assert(SceneEditorSpectralLensRead(&lens) && lens.model==SPECTRAL_ORIGINAL);
        assert(SceneEditorDocumentRedo(message,sizeof(message)));
        assert(SceneEditorSpectralLensRead(&lens) && lens.model==SPECTRAL_SOLAR_III);
        assert(SceneEditorChromeActionsSaveAuthoring());
        lens_capture_new_job(editor,jobs,"solar-iii",false,4,.028);
    }
    assert(!fclose(jobs));
    fprintf(stderr,"Solar native workflow PASS\n");
}
