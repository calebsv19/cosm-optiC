/* Private to scene_editor_focus_preview.c. The renderer and texture belong
   to the existing editor session. No render queue beyond the newest draft. */
#include "app/ray_tracing_durable_io.h"
#include <errno.h>
#include <sys/stat.h>
enum {
    BACK,
    PAIR,
    TRIPLET,
    FOCUS,
    IRIS,
    NEAR,
    TABLE,
    PORTRAIT,
    FAR_VIEW,
    SLOT,
    RECALL,
    STORE,
    REVERT,
    LIVE_COUNT
};
static const char *const live_names[] = {"back",     "pair", "triplet", "focus",  "iris",  "near",  "table",
                                         "portrait", "far",  "slot",    "recall", "store", "revert"};
static struct {
    bool open, pending, refine, dirty, failed, confirming;
    int drag, slot, spp;
    Uint32 changed, confirm_at, launched;
    unsigned long long revision;
    SceneEditorRenderOptions base;
    RuntimeSpectralCameraLens wanted, initial;
    SDL_Rect viewport, controls[LIVE_COUNT];
    char note[96], labels[3][64];
} live;

bool SceneEditorLiveLensBusy(void) {
    return live.open && (live.dirty || live.pending || live.refine || live.confirming);
}

static bool live_slot(RuntimeSpectralCameraLens *lens, bool save) {
    const char *scene = SceneEditorDocumentPath();
    const char *slash = scene ? strrchr(scene, '/') : NULL;
    char path[4096];
    if (!slash || slash - scene > 4000)
        return false;
    snprintf(path, sizeof(path), "%.*s/.optic-lens-%c-v1.json", (int)(slash - scene), scene,
             'A' + live.slot);
    struct stat st;
    bool exists = lstat(path, &st) == 0;
    if (!exists && errno != ENOENT)
        return false;
    if (exists) {
        if (!S_ISREG(st.st_mode) || st.st_size > 4096)
            return false;
        json_object *o = json_object_from_file(path);
        RuntimeSpectralCameraLens decoded = {0};
        bool ok = o && RuntimeSpectralCameraLens_Parse(o, &decoded) && decoded.model &&
                  RuntimeSpectralCameraLens_Valid(decoded);
        if (o)
            json_object_put(o);
        if (!ok)
            return false;
        if (!save) {
            *lens = decoded;
            return true;
        }
        if (!live.confirming || SDL_GetTicks() - live.confirm_at > 3000) {
            live.confirming = true;
            live.confirm_at = SDL_GetTicks();
            snprintf(live.note, sizeof(live.note), "Store again to overwrite %c", 'A' + live.slot);
            return true;
        }
    }
    if (!save || !RuntimeSpectralCameraLens_Valid(*lens))
        return false;
    RayTracingDurableOutput out;
    json_object *o = RuntimeSpectralCameraLens_JSON(*lens);
    if (!o)
        return false;
    bool ok = ray_tracing_durable_output_begin(&out, path);
    if (ok) {
        const char *bytes = json_object_to_json_string_ext(o, JSON_C_TO_STRING_PRETTY);
        if (!bytes || fputs(bytes, out.stream) < 0) {
            ray_tracing_durable_output_abort(&out);
            ok = false;
        } else
            ok = ray_tracing_durable_output_commit(&out);
    }
    json_object_put(o);
    live.confirming = false;
    if (ok)
        snprintf(live.note, sizeof(live.note), "Saved preset %c in scene folder", 'A' + live.slot);
    return ok;
}

bool SceneEditorLiveLensOpen(const SceneEditorRenderOptions *draft, RuntimeSpectralCameraLens lens) {
    if (!lens.model || !RuntimeSpectralCameraLens_Valid(lens) || SceneEditorRenderActive())
        return false;
    SceneEditorFocusPreviewClose();
    live.open = preview.open = live.dirty = true;
    live.base = *draft;
    live.initial = live.wanted = lens;
    live.revision = SceneEditorDocumentRevision();
    live.changed = SDL_GetTicks() - 60;
    return true;
}

static void live_tick(SDL_Renderer *r) {
    if (live.confirming && SDL_GetTicks() - live.confirm_at > 3000) {
        live.confirming = false;
        live.note[0] = 0;
    }
    if (live.revision != SceneEditorDocumentRevision() ||
        (*preview.job_id && strcmp(preview.job_id, SceneEditorRenderLatestId()))) {
        clear_image();
        live.failed = true;
        live.dirty = live.pending = live.refine = false;
        snprintf(live.note, sizeof(live.note), "Scene changed. Reopen Live.");
        return;
    }
    if (SceneEditorRenderActive())
        return;
    if (live.pending) {
        live.pending = false;
        if (!live.dirty || (live.drag && live.spp == 6)) {
            clear_image();
            read_preview(r);
            if (getenv("OPTIC_TEST_LIVE_TIMING"))
                fprintf(stderr, "Presented %d spp in %u ms, image %dx%d\n", live.spp,
                        SDL_GetTicks() - live.launched, preview.width, preview.height);
            if (!preview.image_ready) {
                live.failed = true;
                live.refine = false;
                snprintf(live.note, sizeof(live.note), "Preview failed. Change settings.");
                return;
            }
        }
    }
    Uint32 age = SDL_GetTicks() - live.changed;
    if (live.dirty ? (live.drag ? SDL_GetTicks() - live.launched < 70 : age < 45)
                   : (!live.refine || live.drag || age < 450))
        return;
    bool fine = !live.dirty;
    SceneEditorRenderOptions o = live.base;
    double scale = fmin(1, fmin((fine ? 256. : 100.) / o.width, (fine ? 144. : 56.) / o.height));
    o.width = lround(o.width * scale);
    o.height = lround(o.height * scale);
    if (!fine && (o.width < 16 || o.height < 16)) {
        live.dirty = false;
        live.refine = true;
        return;
    }
    o.lens_preview = o.lens_live = o.override_lens = true;
    o.lens = live.wanted;
    o.shutter = (SceneEditorShutter){0};
    o.temporal_frames = 1;
    o.spectral_camera_samples = fine ? 24 : 6;
    o.sample_sequence = 1;
    if (!o.spectral_workers || o.spectral_workers > 4)
        o.spectral_workers = 4;
    char id[64];
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    snprintf(id, sizeof(id), "live-%d-%lld-%ld", getpid(), (long long)now.tv_sec, now.tv_nsec);
    live.dirty = false;
    live.refine = !fine;
    if (!SceneEditorRenderStart(id, &o, live.revision, preview.message, sizeof(preview.message))) {
        live.failed = true;
        live.refine = false;
        snprintf(live.note, sizeof(live.note), "%.31s", preview.message);
        return;
    }
    strcpy(preview.job_id, id);
    preview.pending = live.pending = true;
    live.launched = SDL_GetTicks();
    live.spp = o.spectral_camera_samples;
    live.failed = false;
}

static void live_button(SDL_Renderer *r, int index, int x, int y, int w, const char *name, bool selected) {
    SDL_Rect b = {x, y, w, 23};
    live.controls[index] = b;
    SceneEditorSharedUiPanelButton(r, 6, 460 + index, b, name, selected, true);
}
static double focus_pos(double m) { return log(m / .30) / log(100. / .30); }
static void live_draw(SDL_Renderer *r, SDL_Rect v) {
    live_tick(r);
    live.viewport = v;
    SceneEditorSharedUiExclude(v);
    SDL_SetRenderDrawColor(r, 19, 23, 30, 255);
    SDL_RenderFillRect(r, &v);
    int x = v.x + 6, y = v.y + 6;
    SDL_Color ink = {224, 231, 239, 255};
    RuntimeSpectralCameraLens l = live.wanted;
    live_button(r, BACK, x, y, 96, "< Lens", false);
    live_button(r, REVERT, x + 100, y, 96, "Reset", false);
    live_button(r, PAIR, x, y + 27, 96, "Original", l.model == SPECTRAL_ORIGINAL);
    live_button(r, TRIPLET, x + 100, y + 27, 96, "Solar III", l.model == SPECTRAL_SOLAR_III);
    snprintf(live.labels[0], 64, "Focus   %.5g m", l.focus_distance_m);
    snprintf(live.labels[1], 64, "Iris   %.2f mm", 1000 * l.aperture_diameter_m);
    for (int i = 0; i < 2; i++) {
        int top = y + 54 + i * 39;
        scene_editor_shared_label_at(r, live.labels[i], x, top, ink, 12);
        SDL_Rect b = {x, top + 16, 196, 21};
        live.controls[FOCUS + i] = b;
        double t = i ? (l.aperture_diameter_m - .004) / .024 : focus_pos(l.focus_distance_m);
        SDL_Rect track = {x + 4, b.y + 8, 188, 4},
                 thumb = {x + (int)lround(188 * fmin(1, fmax(0, t))), b.y + 2, 8, 16};
        SDL_SetRenderDrawColor(r, 71, 85, 100, 255);
        SDL_RenderFillRect(r, &track);
        SDL_SetRenderDrawColor(r, 131, 210, 242, 255);
        SDL_RenderFillRect(r, &thumb);
    }
    live_button(r, NEAR, x, y + 134, 96, "Close-up", false);
    live_button(r, TABLE, x + 100, y + 134, 96, "Tabletop", false);
    live_button(r, PORTRAIT, x, y + 160, 96, "Portrait", false);
    live_button(r, FAR_VIEW, x + 100, y + 160, 96, "Distant", false);
    snprintf(live.labels[2], 64, "Slot %c", 'A' + live.slot);
    live_button(r, SLOT, x, y + 187, 60, live.labels[2], false);
    live_button(r, RECALL, x + 64, y + 187, 64, "Recall", false);
    live_button(r, STORE, x + 132, y + 187, 64, "Store", live.confirming);
    scene_editor_shared_label_at(r, live.note, x, y + 214, ink, 11);
    int width = v.w - 218, height = v.h - 40;
    if (width <= 0 || height <= 0)
        return;
    const char *status = live.failed                  ? "Unavailable"
                         : live.pending || live.dirty ? "Updating ..."
                         : live.refine                ? "Draft  /  6 spp"
                                                      : "Refined  /  24 spp";
    scene_editor_shared_label_at(r, status, x + 210, y, ink, 12);
    if (!preview.image_ready || preview.width <= 0 || preview.height <= 0)
        return;
    double scale = fmin((double)width / preview.width, (double)height / preview.height);
    int w = lround(preview.width * scale), h = lround(preview.height * scale);
    preview.image = (SDL_Rect){x + 206 + (width - w) / 2, y + 24 + (height - h) / 2, w, h};
#if USE_VULKAN
    vk_renderer_draw_texture(r, &preview.texture, NULL, &preview.image);
#else
    SDL_RenderCopy(r, preview.texture, NULL, &preview.image);
#endif
}
static void live_change(RuntimeSpectralCameraLens lens, SceneEditorRenderOptions *draft) {
    if (!RuntimeSpectralCameraLens_Valid(lens) || !lens.model)
        return;
    /* Never stall the next adjustment behind a superseded fine pass.
       Leave small moving drafts running so a drag still gets feedback. */
    if (live.pending && live.spp == 24 && !live.dirty && SceneEditorRenderActive() &&
        !strcmp(preview.job_id, SceneEditorRenderLatestId()))
        SceneEditorRenderCancel(preview.job_id, preview.message, sizeof(preview.message));
    live.wanted = draft->lens = lens;
    draft->override_lens = true;
    live.changed = SDL_GetTicks();
    live.dirty = true;
    live.failed = live.confirming = false;
    live.note[0] = 0;
}
static void live_slide(int x, SceneEditorRenderOptions *draft) {
    double t = fmin(1, fmax(0, (x - live.controls[live.drag].x - 4) / 188.));
    RuntimeSpectralCameraLens l = live.wanted;
    if (live.drag == FOCUS)
        l.focus_distance_m = .30 * pow(100. / .30, t);
    else
        l.aperture_diameter_m = (4 + lround(240 * t) / 10.) / 1000.;
    live_change(l, draft);
}
bool SceneEditorLiveLensSliderEvent(const SDL_Event *e) {
    if (!live.open) return false;
    if (live.drag && (e->type == SDL_MOUSEMOTION || e->type == SDL_MOUSEBUTTONUP))
        return true;
    if (e->type != SDL_MOUSEBUTTONDOWN || e->button.button != SDL_BUTTON_LEFT)
        return false;
    SDL_Point p = {e->button.x, e->button.y};
    return SDL_PointInRect(&p, &live.controls[FOCUS]) || SDL_PointInRect(&p, &live.controls[IRIS]);
}

static bool live_event(SDL_Event *e, SceneEditorRenderOptions *draft) {
    if (e->type == SDL_WINDOWEVENT && e->window.event == SDL_WINDOWEVENT_FOCUS_LOST)
        live.drag = 0;
    if (live.drag && e->type == SDL_MOUSEMOTION) {
        if (e->motion.state & SDL_BUTTON_LMASK)
            live_slide(e->motion.x, draft);
        else
            live.drag = 0;
        return true;
    }
    if (e->type == SDL_MOUSEBUTTONUP && live.drag) {
        live.drag = 0;
        return true;
    }
    bool escape = e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_ESCAPE;
    if (e->type == SDL_MOUSEMOTION || e->type == SDL_MOUSEBUTTONUP || e->type == SDL_MOUSEWHEEL) {
        SDL_Point cursor;
        if (e->type == SDL_MOUSEWHEEL)
            SDL_GetMouseState(&cursor.x, &cursor.y);
        else if (e->type == SDL_MOUSEMOTION)
            cursor = (SDL_Point){e->motion.x, e->motion.y};
        else
            cursor = (SDL_Point){e->button.x, e->button.y};
        return SDL_PointInRect(&cursor, &live.viewport);
    }
    if (!escape && e->type != SDL_MOUSEBUTTONDOWN)
        return false;
    SDL_Point p = {0};
    if (!escape) {
        p = (SDL_Point){e->button.x, e->button.y};
        if (!SDL_PointInRect(&p, &live.viewport))
            return false;
        if (e->button.button != SDL_BUTTON_LEFT)
            return true;
    }
    if (escape || SDL_PointInRect(&p, &live.controls[BACK])) {
        if (live.pending && SceneEditorRenderActive() &&
            !strcmp(preview.job_id, SceneEditorRenderLatestId()))
            SceneEditorRenderCancel(preview.job_id, preview.message, sizeof(preview.message));
        SceneEditorFocusPreviewClose();
        return true;
    }
    if (live.revision != SceneEditorDocumentRevision())
        return true;
    for (int i = 1; i < LIVE_COUNT; i++)
        if (SDL_PointInRect(&p, &live.controls[i])) {
            RuntimeSpectralCameraLens l = live.wanted;
            if (i != STORE)
                live.confirming = false;
            switch (i) {
            case PAIR:
                l.model = SPECTRAL_ORIGINAL;
                break;
            case TRIPLET:
                l.model = SPECTRAL_SOLAR_III;
                break;
            case FOCUS:
            case IRIS:
                live.drag = i;
                live_slide(p.x, draft);
                return true;
            case NEAR:
                l.focus_distance_m = .4;
                l.aperture_diameter_m = .01;
                break;
            case TABLE:
                l.focus_distance_m = .6;
                l.aperture_diameter_m = .028;
                break;
            case PORTRAIT:
                l.focus_distance_m = 2;
                l.aperture_diameter_m = .024;
                break;
            case FAR_VIEW:
                l.focus_distance_m = 100;
                l.aperture_diameter_m = .014;
                break;
            case REVERT:
                l = live.initial;
                break;
            case SLOT:
                live.slot = (live.slot + 1) % 3;
                live.note[0] = 0;
                return true;
            case STORE:
                if (!live_slot(&l, true))
                    snprintf(live.note, sizeof(live.note), "Cannot write preset");
                return true;
            case RECALL:
                if (!live_slot(&l, false)) {
                    snprintf(live.note, sizeof(live.note), "Empty or invalid preset");
                    return true;
                }
                break;
            }
            live_change(l, draft);
            if (i == REVERT)
                *draft = live.base;
            return true;
        }
    return true;
}
