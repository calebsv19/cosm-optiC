#include "scene_editor_focus_preview.h"

#include "editor/scene_editor_document.h"
#include "editor/scene_editor_timeline.h"
#include "editor/scene_editor_shared_text.h"
#include "editor/scene_editor_shared_ui.h"
#include "render/render_helper.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static struct {
    bool open, armed, pending, image_ready;
    int width, height, frame;
    unsigned long long revision;
    RuntimeSpectralCameraLens lens;
    char job_id[64], message[160];
    SDL_Rect back, pick, refresh, key, image;
    SDL_Renderer *renderer;
#if USE_VULKAN
    VkRendererTexture texture;
#else
    SDL_Texture *texture;
#endif
} preview;

static void clear_image(void) {
    if (preview.image_ready) {
#if USE_VULKAN
        vk_renderer_queue_texture_destroy(preview.renderer, &preview.texture);
#else
        SDL_DestroyTexture(preview.texture);
#endif
    }
    memset(&preview.texture, 0, sizeof(preview.texture));
    preview.image_ready = false;
    preview.image = (SDL_Rect){0};
}

static void read_preview(SDL_Renderer *);
#include "scene_editor_live_lens.h"
bool SceneEditorLiveLensActive(void) {return live.open;}
bool SceneEditorFocusPreviewIsOpen(void) { return preview.open; }

void SceneEditorFocusPreviewClose(void) {
    clear_image();
    memset(&preview, 0, sizeof(preview));
    memset(&live, 0, sizeof(live));
    memset(&section, 0, sizeof(section));
}

bool SceneEditorFocusPreviewOpen(const SceneEditorRenderOptions *draft, bool pick,
                                 char *diagnostic, size_t size) {
    SceneEditorRenderOptions options = *draft;
    const double scale = fmin(1, fmin(320.0 / draft->width, 144.0 / draft->height));
    options.width = (int)lround(draft->width * scale);
    options.height = (int)lround(draft->height * scale);
    if (options.width < 16 || options.height < 16) {
        snprintf(diagnostic, size, "Frame aspect is too narrow for this preview.");
        return false;
    }
    options.lens_preview = true;
    options.shutter = (SceneEditorShutter){0};
    options.spectral_camera_samples = 24;
    /* Match the sampling stream across focus previews of the same pose. */
    options.sample_sequence = 1;
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    char id[64];
    snprintf(id, sizeof(id), "lens-%d-%lld-%ld", getpid(), (long long)now.tv_sec, now.tv_nsec);
    if (!SceneEditorRenderStart(id, &options, SceneEditorDocumentRevision(), diagnostic, size))
        return false;
    clear_image();
    snprintf(preview.job_id, sizeof(preview.job_id), "%s", id);
    preview.open = preview.pending = true;
    preview.armed = pick;
    preview.width = options.width;
    preview.height = options.height;
    preview.frame = options.frame;
    preview.revision = SceneEditorDocumentRevision();
    preview.message[0] = 0;
    return true;
}

static bool upload_image(SDL_Renderer *renderer, const char *path) {
    if (!path) return false;
    SDL_Surface *image = SDL_LoadBMP(path);
    if (!image) return false;
#if USE_VULKAN
    const bool uploaded = vk_renderer_upload_sdl_surface_with_filter(
        renderer, image, &preview.texture, VK_FILTER_LINEAR) == VK_SUCCESS;
#else
    preview.texture = SDL_CreateTextureFromSurface(renderer, image);
    const bool uploaded = preview.texture != NULL;
#endif
    if(uploaded) {preview.width=image->w;preview.height=image->h;}
    SDL_FreeSurface(image);
    return uploaded;
}

static bool retire_stale_preview(void) {
    if (preview.revision == SceneEditorDocumentRevision() &&
        !strcmp(preview.job_id, SceneEditorRenderLatestId())) return false;
    clear_image();
    preview.key = (SDL_Rect){0};
    preview.pending = false;
    preview.armed = false;
    snprintf(preview.message, sizeof(preview.message), "Scene or render changed. Refresh preview.");
    return true;
}

static void read_preview(SDL_Renderer *renderer) {
    if (!preview.pending || SceneEditorRenderActive()) return;
    preview.pending = false;
    json_object *job = SceneEditorRenderJobRead(preview.job_id, true, preview.message, sizeof(preview.message));
    if (!job) return;
    json_object *integrity = json_object_object_get(job, "artifact_integrity");
    json_object *lens = json_object_object_get(job, "camera_lens");
    json_object *image = json_object_object_get(job, "image_path");
    preview.image_ready = json_object_get_boolean(integrity) &&
        RuntimeSpectralCameraLens_Parse(lens, &preview.lens) &&
        upload_image(renderer, json_object_get_string(image));
    preview.renderer = renderer;
    if (!preview.image_ready)
        snprintf(preview.message, sizeof(preview.message), "Preview unavailable. Refresh to retry.");
    json_object_put(job);
}

void SceneEditorFocusPreviewDraw(SDL_Renderer *renderer, SDL_Rect panel) {
    if(live.open){live_draw(renderer,panel);return;}
    const bool stale = retire_stale_preview();
    if (!stale) read_preview(renderer);
    const bool active = SceneEditorRenderActive();
    preview.back = (SDL_Rect){panel.x+8, panel.y+8, 111, 28};
    preview.pick = (SDL_Rect){panel.x+125, panel.y+8, 111, 28};
    preview.refresh = (SDL_Rect){panel.x+242, panel.y+8, 108, 28};
    SceneEditorSharedUiPanelButton(renderer, 6, 430, preview.back, "< Lens settings", false, !active);
    SceneEditorSharedUiPanelButton(renderer, 6, 431, preview.pick,
                                  preview.armed ? "Click a surface" : "Pick Focus",
                                  preview.armed, preview.image_ready && !active);
    SceneEditorSharedUiPanelButton(renderer, 6, 432, preview.refresh,
                                  active ? "Cancel" : "Refresh", false, true);
    preview.key = (SDL_Rect){0};
    if (preview.image_ready && preview.lens.aperture_diameter_m > 0) {
        preview.key = (SDL_Rect){panel.x+242, panel.y+187, 108, 28};
        SceneEditorSharedUiPanelButton(renderer, 6, 433, preview.key, "Key Focus", false, !active);
    }
    if (preview.image_ready) {
        preview.image = (SDL_Rect){panel.x+(panel.w-preview.width)/2,
                                   panel.y+40+(144-preview.height)/2,
                                   preview.width, preview.height};
#if USE_VULKAN
        vk_renderer_draw_texture(renderer, &preview.texture, NULL, &preview.image);
#else
        SDL_RenderCopy(renderer, preview.texture, NULL, &preview.image);
#endif
    }
    char label[96] = "";
    if (active && !stale) snprintf(label, sizeof(label), "Rendering quick preview...");
    else if (preview.image_ready && preview.lens.aperture_diameter_m > 0)
        snprintf(label, sizeof(label), "Frame %d  |  %.3f m  |  Shutter off", preview.frame, preview.lens.focus_distance_m);
    else if (preview.image_ready) snprintf(label, sizeof(label), "Lens Off  |  24 spp  |  Shutter off");
    const SDL_Color color = {225,230,240,255};
    if (*label) scene_editor_shared_label_at(renderer, label, panel.x+8, panel.y+186, color, 12);
    if (*preview.message)
        scene_editor_shared_label_at(renderer, preview.message, panel.x+8, panel.y+203, color, 12);
}

bool SceneEditorFocusPreviewControl(const char *name, SDL_Rect *out) {
    if (!preview.open) return false;
    if(live.open && !strncmp(name,"live_",5)) {
        for(int i=0;i<LIVE_COUNT;i++)if(!strcmp(name+5,live_names[i])) {
            *out=live.controls[i];return out->w>0;
        }
        return false;
    }
    if (!strcmp(name, "focus_preview_back")) *out = preview.back;
    else if (!strcmp(name, "focus_preview_pick")) *out = preview.pick;
    else if (!strcmp(name, "focus_preview_refresh")) *out = preview.refresh;
    else if (!strcmp(name, "focus_preview_key")) *out = preview.key;
    else if (!strcmp(name, "focus_preview_image")) *out = preview.image;
    else return false;
    return out->w > 0;
}

bool SceneEditorFocusPreviewEvent(SDL_Event *event, SceneEditorRenderOptions *draft,
                                  RuntimeSpectralCameraLens starter) {
    if (!preview.open) return false;
    if(live.open)return live_event(event,draft);
    (void)retire_stale_preview();
    const bool active = SceneEditorRenderActive();
    if (event->type == SDL_KEYDOWN && event->key.keysym.sym == SDLK_ESCAPE) {
        if (event->key.repeat) return true;
        if (active) SceneEditorRenderCancel(preview.job_id, preview.message, sizeof(preview.message));
        else if (preview.armed) preview.armed = false;
        else SceneEditorFocusPreviewClose();
        return true;
    }
    if (event->type != SDL_MOUSEBUTTONDOWN || event->button.button != SDL_BUTTON_LEFT) return false;
    const SDL_Point cursor = {event->button.x, event->button.y};
    if (SDL_PointInRect(&cursor, &preview.back)) {
        if (!active) SceneEditorFocusPreviewClose();
        return true;
    }
    if (SDL_PointInRect(&cursor, &preview.refresh)) {
        if (active) SceneEditorRenderCancel(preview.job_id, preview.message, sizeof(preview.message));
        else SceneEditorFocusPreviewOpen(draft, preview.armed, preview.message, sizeof(preview.message));
        return true;
    }
    if (SDL_PointInRect(&cursor, &preview.pick)) {
        if (!active && preview.image_ready) {
            preview.armed = !preview.armed;
            preview.message[0] = 0;
        }
        return true;
    }
    if (SDL_PointInRect(&cursor, &preview.key)) {
        if (!active && SceneEditorTimelineKeyFocus(preview.frame, preview.lens.focus_distance_m,
                                                   preview.revision, preview.message, sizeof(preview.message))) {
            draft->override_lens = false;
            char keyed[160];
            snprintf(keyed,sizeof(keyed),"%s",preview.message);
            if (SceneEditorFocusPreviewOpen(draft,false,preview.message,sizeof(preview.message)))
                snprintf(preview.message,sizeof(preview.message),"%s",keyed);
        }
        return true;
    }
    if (SDL_PointInRect(&cursor, &preview.image)) {
        if (!preview.armed || active) return true;
        double depth;
        const int x = (cursor.x-preview.image.x)*preview.width/preview.image.w;
        const int y = (cursor.y-preview.image.y)*preview.height/preview.image.h;
        if (SceneEditorRenderPickFocus(preview.job_id, draft->frame, x, y, &depth,
                                      preview.message, sizeof(preview.message))) {
            RuntimeSpectralCameraLens lens = preview.lens.aperture_diameter_m > 0 ? preview.lens : starter;
            lens.focus_distance_m = depth;
            if (RuntimeSpectralCameraLens_Valid(lens)) {
                draft->lens = lens;
                draft->override_lens = true;
                SceneEditorFocusPreviewOpen(draft, false, preview.message, sizeof(preview.message));
            } else snprintf(preview.message, sizeof(preview.message), "Focus distance is out of range.");
        }
        return true;
    }
    return false;
}
