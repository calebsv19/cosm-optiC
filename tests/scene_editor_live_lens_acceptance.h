#include "render/runtime_spectral_lens_bench.h"
#include "render/runtime_spectral_lens_resolution.h"
static void check_lens_diagram(RuntimeSpectralCameraLens *lens, const SpectralLensBench *bench, const char *name) {
    static SpectralLensDiagram d;
    for (int edge=0; edge<=1; ++edge) {
        assert(RuntimeSpectralLensDiagram(lens,edge,&d));
        assert(d.film_z_mm==bench->film_z_mm);
        SpectralLensSpot ref=edge ? bench->edge : bench->center;
        assert(d.bands[1].spot.rms_mm==ref.rms_mm && d.bands[1].spot.accepted==ref.accepted);
        for(int k=0;k<3;k++){
            const SpectralLensBand *band=&d.bands[k];
            assert(band->spot.accepted && band->spot.accepted<=LENS_BENCH_GRID*LENS_BENCH_GRID);
            for(int i=0;i<LENS_BENCH_RAYS;i++){
                const LensMeridianRay *ray=&band->rays[i];
                assert(ray->count>0 && ray->count<=2*SPECTRAL_LENS_ELEMENTS+2);
                if(ray->reached_film){
                    LensMeridianPoint last=ray->vertices[ray->count-1];
                    assert(last.z==d.film_z_mm);
                    bool found=false;
                    for(unsigned j=0;j<band->spot.accepted;j++)
                        found |= band->hits[j].x==last.x && band->hits[j].y==0;
                    assert(found);
                }
            }
            fprintf(stderr,"SPOT %s %d %.0f %.12g %.12g %u\n",name,edge,band->nm,band->spot.rms_mm,
                    band->centroid_x,band->spot.accepted);
        }
    }
}

static void live_check(SceneEditor *editor, const char *name, SpectralLensModel model, double focus,
                       double iris) {
    Uint32 start = SDL_GetTicks();
    char diag[256];
    static char accepted_id[256];
    int previous = 0;
    while (SDL_GetTicks() - start < 45000) {
        SDL_PumpEvents();
        SceneEditorSessionRuntimeRender(editor);
        SDL_Delay(5);
        if (SceneEditorRenderActive())
            continue;
        const char *id = SceneEditorRenderLatestId();
        if (strncmp(id, "live-", 5) || !strcmp(id, accepted_id))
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
            snprintf(accepted_id, sizeof(accepted_id), "%s", id);
            if (!strcmp(name,"thicker") || !strcmp(name,"assembled") || !strcmp(name,"custom-size")) {
                json_object *saved=RuntimeSpectralCameraLens_JSON(l);
                assert(saved && !json_object_to_file(!strcmp(name,"thicker") ? "accepted.json" : name,saved));
                json_object_put(saved);
            }
            if (!strncmp(name,"focus-nm-",9)) {
                assert(SpectralFocusNm(&l.definition) == atoi(name+9));
                SpectralColorMaps cm;
                SpectralLensMTF poly;
                assert(RuntimeSpectralColorMaps(&l,&cm));
                assert(RuntimeSpectralColorMTF(&l,8,8,20,LENS_POLY,&poly));
                assert(cm.maps[LENS_LATERAL].spots[0][0].rms_mm < 1e-10);
                assert(cm.maps[LENS_AXIAL].spots[0][0].rms_mm > 0);
                fprintf(stderr,"COLOR %s %.10g %.10g %.10g %.10g %.10g\n",name,
                        cm.maps[LENS_POLY].spots[8][8].rms_mm,cm.maps[LENS_LATERAL].spots[8][8].rms_mm,
                        cm.maps[LENS_AXIAL].spots[8][8].rms_mm,poly.radial[50],poly.transverse[50]);
            }
            SpectralLensBench b;
            assert(RuntimeSpectralLensMeasure(&l, &b));
            if (!strcmp(name, "dispersion")) assert(l.definition.dispersion_scale[0] == 0);
            if (l.definition.sensor_width_mm) {
                SpectralLensCoverage c;
                assert(RuntimeSpectralLensCoverage(&l, &c));
                assert(c.profile[0] == 1 && c.diameter_mm > 0 && c.corner.accepted && c.chief_valid);
                if (!strncmp(name,"mtf-",4) || !strcmp(name,"full") || !strcmp(name,"large")) {
                    SpectralSharpnessMap map;
                    SpectralLensMTF response;
                    assert(RuntimeSpectralSharpnessMap(&l,&map));
                    assert(map.spots[0][0].rms_mm == b.center.rms_mm);
                    assert(map.spots[LENS_FIELD_HALF][LENS_FIELD_HALF].rms_mm == c.corner.rms_mm);
                    assert(RuntimeSpectralLensMTF(&l,LENS_FIELD_HALF,LENS_FIELD_HALF,20,&response));
                    assert(response.radial[0]==1 && response.transverse[0]==1);
                    fprintf(stderr,"MTF %s %.10g %.10g\n",name,response.radial[50],response.transverse[50]);
                }
                if (!strcmp(name, "full")) {
                    RuntimeSpectralCameraLens probe = l;
                    SpectralLensCoverage other;
                    probe.definition.sensor_width_mm = 24;
                    probe.definition.sensor_height_mm = 36;
                    assert(RuntimeSpectralLensCoverage(&probe, &other));
                    assert(fabs(other.corner_light - c.corner_light) < 1e-6);
                    assert(fabs(other.corner.rms_mm - c.corner.rms_mm) < 1e-6);
                    probe.definition.sensor_width_mm = probe.definition.sensor_height_mm = 200;
                    assert(RuntimeSpectralLensCoverage(&probe, &other));
                    assert(other.diameter_mm == c.diameter_mm && other.corner_light < .5);
                    probe.definition.sensor_height_mm = 0;
                    assert(!RuntimeSpectralLensCoverage(&probe, &other));
                }
                fprintf(stderr, "COVER %s %g %g %.9g %.9g %.9g %.9g %.9g\n", name, c.width_mm,
                        c.height_mm, c.diameter_mm, c.edge_light, c.corner_light, c.corner.rms_mm,
                        c.corner_distortion_pct);
            }
            check_lens_diagram(&l,&b,name);
            fprintf(stderr, "BENCH %s %.12g %.12g %.12g %.12g %u %u\n", name, b.effective_mm,
                    b.film_z_mm, b.center.rms_mm, b.edge.rms_mm, b.center.accepted, b.edge.accepted);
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
static void live_design(SceneEditor *editor, bool solar) {
    if (solar) {
        SDL_SetWindowSize(editor->window, 1024, 640);
        lens_draw_settle(editor);
        render_mcp_control(editor,"live_triplet");
    }
    SpectralLensModel model=solar?SPECTRAL_SOLAR_III:SPECTRAL_ORIGINAL;
    render_mcp_control(editor,"live_table");
    render_mcp_control(editor,"live_section_open");
    live_check(editor,"standard",model,.6,.028);
    render_mcp_control(editor,"live_section_coverage");
    lens_draw_settle(editor);
    capture(editor,"automatic.ppm");
    render_mcp_control(editor,"live_section_build");
    render_mcp_control(editor,"live_build_gate");
    live_check(editor,"full",SPECTRAL_PRESCRIPTION,.6,.028);
    char prior[256];
    snprintf(prior,sizeof(prior),"%s",SceneEditorRenderLatestId());
    render_mcp_control(editor,"live_section_mtf");
    lens_draw_settle(editor);
    capture(editor,"mtf-corner.ppm");
    const char *bands[]={"poly","lateral","axial","blue","red","green"};
    for(int k=0;k<6;k++){
        render_mcp_control(editor,"live_section_channel");
        lens_draw_settle(editor);
        char file[64];
        snprintf(file,sizeof(file),"color-%s.ppm",bands[k]);
        capture(editor,file);
    }
    render_mcp_control(editor,"live_section_map");
    lens_draw_settle(editor);
    capture(editor,"mtf-center.ppm");
    render_mcp_control(editor,"live_section_location");
    render_mcp_control(editor,"live_section_range");
    lens_draw_settle(editor);
    capture(editor,"mtf-side.ppm");
    render_mcp_control(editor,"live_section_location");
    render_mcp_control(editor,"live_section_range");
    render_mcp_control(editor,"live_section_range");
    assert(!strcmp(prior,SceneEditorRenderLatestId()));
    render_mcp_control(editor,"live_section_channel");
    const char *focus[]={"focus-nm-450","focus-nm-650","focus-nm-546"};
    for(int k=0;k<3;k++){
        render_mcp_control(editor,"live_section_focus_nm");
        live_check(editor,focus[k],SPECTRAL_PRESCRIPTION,.6,.028);
    }
    for(int k=0;k<5;k++) render_mcp_control(editor,"live_section_channel");
    const char *stops[]={"mtf-14","mtf-8","mtf-4","mtf-28"};
    for(int j=0;j<4;j++){
        render_mcp_control(editor,"live_section_stop");
        live_check(editor,stops[j],SPECTRAL_PRESCRIPTION,.6,((double[]){.014,.008,.004,.028})[j]);
    }
    render_mcp_control(editor,"live_section_coverage");
    render_mcp_control(editor,"live_build_gate");
    live_check(editor,"aps",SPECTRAL_PRESCRIPTION,.6,.028);
    const char *formats[] = {"mft","medium","square","large","auto","full-again","aps-again"};
    for (int j=0;j<7;++j) {
        render_mcp_control(editor,"live_build_gate");
        live_check(editor,formats[j],SPECTRAL_PRESCRIPTION,.6,.028);
        if (!strcmp(formats[j],"large")) {
            render_mcp_control(editor,"live_section_mtf");
            render_mcp_control(editor,"live_section_range");
            render_mcp_control(editor,"live_section_range");
            lens_draw_settle(editor);
            capture(editor,"mtf-large.ppm");
            render_mcp_control(editor,"live_section_coverage");
        }
        if (solar && !strcmp(formats[j], "large")) {
            SDL_SetWindowSize(editor->window, 1280, 800);
            lens_draw_settle(editor);
            capture(editor, "large-wide.ppm");
            render_mcp_control(editor,"live_section_mtf");
            lens_draw_settle(editor);
            capture(editor,"mtf-large-wide.ppm");
            render_mcp_control(editor,"live_section_coverage");
            SDL_SetWindowSize(editor->window, 1024, 640);
            lens_draw_settle(editor);
        }
    }
    render_mcp_control(editor,"live_build_w_up");
    render_mcp_control(editor,"live_build_h_down");
    live_check(editor,"custom-size",SPECTRAL_PRESCRIPTION,.6,.028);
    render_mcp_control(editor,"live_build_new");
    render_mcp_control(editor,"live_build_remove");
    live_check(editor,"single",SPECTRAL_PRESCRIPTION,.6,.028);
    render_mcp_control(editor,"live_build_copy");
    render_mcp_control(editor,"live_build_neg");
    render_mcp_control(editor,"live_build_left");
    live_check(editor,"assembled",SPECTRAL_PRESCRIPTION,.6,.028);
    render_mcp_control(editor,"live_build_right");
    render_mcp_control(editor,"live_build_remove");
    render_mcp_control(editor,"live_build_pos");
    live_check(editor,"positive",SPECTRAL_PRESCRIPTION,.6,.028);
    render_mcp_control(editor,"live_section_reset");
    render_mcp_control(editor,"live_section_build");
    live_check(editor,"unbuilt",model,.6,.028);
    render_mcp_control(editor,"live_section_coverage");
    render_mcp_control(editor,"live_section_field_angle");
    render_mcp_control(editor,"live_section_paths");
    lens_draw_settle(editor);
    capture(editor,"film.ppm");
    render_mcp_control(editor,"live_section_band");
    lens_draw_settle(editor);
    capture(editor,"blue.ppm");
    render_mcp_control(editor,"live_section_band");
    render_mcp_control(editor,"live_section_band");
    render_mcp_control(editor,"live_section_band");
    render_mcp_control(editor,"live_section_next");
    live_drag(editor,"live_section_value",-100);
    live_check(editor,"dispersion",SPECTRAL_PRESCRIPTION,.6,.028);
    render_mcp_control(editor,"live_section_reset");
    render_mcp_control(editor,"live_section_prev");
    live_check(editor,"reset-index",model,.6,.028);
    live_drag(editor,"live_section_value",40);
    live_check(editor,"changed",SPECTRAL_PRESCRIPTION,.6,.028);
    render_mcp_control(editor,"live_section_done");
    render_mcp_control(editor,"live_store");
    render_mcp_control(editor,"live_section_open");
    render_mcp_control(editor,"live_section_element");
    render_mcp_control(editor,"live_section_face");
    for(int i=0;i<5;i++) render_mcp_control(editor,"live_section_next");
    render_mcp_control(editor,"live_section_plus");
    render_mcp_control(editor,"live_section_done");
    render_mcp_control(editor,"live_slot");
    render_mcp_control(editor,"live_store");
    render_mcp_control(editor,solar?"live_triplet":"live_pair");
    render_mcp_control(editor,"live_section_open");
    live_drag(editor,"live_section_graph",2);
    live_check(editor,"thicker",SPECTRAL_PRESCRIPTION,.6,.028);
    /* Every event in this drag would put the back face through the front. */
    live_drag(editor,"live_section_value",-4800);
    render_mcp_control(editor,"live_section_done");
    render_mcp_control(editor,"live_slot");
    render_mcp_control(editor,"live_store");
    render_mcp_control(editor,"live_slot");
    render_mcp_control(editor,"live_slot");
    render_mcp_control(editor,solar?"live_triplet":"live_pair");
    render_mcp_control(editor,"live_section_open");
    render_mcp_control(editor,"live_section_plus");
    render_mcp_control(editor,"live_section_reset");
    live_check(editor,"restored",model,.6,.028);
    render_mcp_control(editor,"live_section_done");
    render_mcp_control(editor,"live_recall");
    live_check(editor,"curved",SPECTRAL_PRESCRIPTION,.6,.028);
    render_mcp_control(editor,"live_back");
    render_mcp_control(editor,"lens_apply");
    RuntimeSpectralCameraLens lens;
    assert(SceneEditorSpectralLensRead(&lens) && lens.model==SPECTRAL_PRESCRIPTION);
    const SpectralPrescription *ref=RuntimeSpectralLensPreset(model);
    assert(fabs(lens.definition.ior_546[0]-ref->ior_546[0]-.04)<1e-10);
    if (solar) assert(fabs(lens.definition.faces[3].a-ref->faces[3].a-.01)<1e-10);
    else assert(lens.definition.faces[3].sphere==ref->faces[3].sphere+1);
    char message[256];
    assert(SceneEditorDocumentUndo(message,sizeof(message)));
    fprintf(stderr,"DESIGN PASS\n");
}

static void live_workflow(SceneEditor *editor, bool reopen, bool custom, const char *mode) {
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
    if (!strncmp(mode,"--live-design-",14)) {
        live_design(editor,!strcmp(mode,"--live-design-solar"));
        return;
    }
    if (custom) {
        render_mcp_control(editor, "live_recall");
        live_check(editor, "definition", SPECTRAL_PRESCRIPTION, .6, .028);
        render_mcp_control(editor, "live_slot");
        render_mcp_control(editor, "live_store");
        live_drag(editor, "live_focus", 34);
        live_check(editor, "definition-focus", SPECTRAL_PRESCRIPTION, .3 * pow(100. / .3, 34. / 188), .028);
        live_drag(editor, "live_iris", 78);
        live_check(editor, "definition-iris", SPECTRAL_PRESCRIPTION, .3 * pow(100. / .3, 34. / 188), .014);
        render_mcp_control(editor, "live_triplet");
        render_mcp_control(editor, "live_recall");
        live_check(editor, "definition-recalled", SPECTRAL_PRESCRIPTION, .6, .028);
    } else if (reopen) {
        SDL_SetWindowSize(editor->window, 1024, 640);
        lens_draw_settle(editor);
        render_mcp_control(editor, "live_recall");
        live_check(editor, "recalled", SPECTRAL_SOLAR_III, .6, .028);
    } else {
        render_mcp_control(editor, "live_table");
        live_check(editor, "original", SPECTRAL_ORIGINAL, .6, .028);
        render_mcp_control(editor, "live_editable");
        live_check(editor, "editable", SPECTRAL_PRESCRIPTION, .6, .028);
        render_mcp_control(editor, "live_pair");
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
    assert(SceneEditorSpectralLensRead(&l) && l.model == (custom ? SPECTRAL_PRESCRIPTION : SPECTRAL_SOLAR_III) && l.focus_distance_m == .6 &&
           l.aperture_diameter_m == .028);
    char message[256];
    assert(SceneEditorDocumentUndo(message, sizeof(message)));
    fprintf(stderr, "LIVE PASS\n");
}
