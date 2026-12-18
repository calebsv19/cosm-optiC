#include "render/text_draw.h"
#include "menu_run_actions.h"
#include "menu_scene_metadata.h"
#include "ui/shared_theme_font_adapter.h"
#include "ui/menu_shared_controls.h"
#include "ui/menu_resume_panel.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/animation.h"
#include "config/config_manager.h"
#include "ui/menu_batch_panel.h"
#include "ui/menu_panel_chrome.h"
#include "ui/sdl_menu_render.h"

#define RESUME_PANEL_MIN_WIDTH 340
#define RESUME_PANEL_TARGET_WIDTH 432
#define RESUME_PANEL_INSET 12
#define RESUME_PANEL_ROW_HEIGHT 34
#define RESUME_PANEL_ROW_GAP 8
#define RESUME_PANEL_STATUS_HEIGHT 28

static bool point_in_rect(const SDL_Rect *rect, int x, int y) {
    if (!rect || rect->w <= 0 || rect->h <= 0) return false;
    return x >= rect->x && x <= rect->x + rect->w &&
           y >= rect->y && y <= rect->y + rect->h;
}

static void begin_resume_start_frame_edit(MenuRuntimeState *state) {
    if (!state) return;
    state->editingStartFrame = true;
    state->editingBounce = false;
    state->editingFrame = false;
    state->editingInputRoot = false;
    state->editingMeshAssetRoot = false;
    state->editingOutputRoot = false;
    state->editingFrameDir = false;
    state->editingVideoOutputRoot = false;
    state->inputBuffer[0] = '\0';
    snprintf(state->inputBuffer, sizeof(state->inputBuffer), "%d", animSettings.startFrameIndex);
}

static void set_resume_status(MenuRuntimeState *state, const char *label) {
    if (!state || !label) return;
    snprintf(state->statusLabel, sizeof(state->statusLabel), "%s", label);
    state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
    state->statusColor = (SDL_Color){160, 210, 255, 255};
    state->statusExpireMs = SDL_GetTicks() + 1800;
}

static void run_item(MenuResumePanelLayout *layout, SDL_Rect row, int col, int cols,
                     int action, bool selected, const char *label) {
    if (layout->count >= (int)SDL_arraysize(layout->items) ||
        row.y + row.h > layout->panelRect.y + layout->panelRect.h - 5) return;
    MenuRunItem *item = &layout->items[layout->count++];
    int width = (row.w + 6) / cols;
    item->rect = (SDL_Rect){row.x + col * width, row.y, width - 6, row.h};
    item->action = action;
    item->selected = selected;
    snprintf(item->label, sizeof(item->label), "%s", label);
}

static void build_run_items(MenuResumePanelLayout *layout) {
    if (animSettings.spaceMode != SPACE_MODE_3D) return;
    MenuReview review = {0};
    bool ready = menu_review_current(&review);
    bool v3 = animSettings.integratorMode3D == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
    bool v2 = animSettings.integratorMode3D == RAY_TRACING_3D_INTEGRATOR_DISNEY_V2;
    bool timeline = ready && review.frames > 0 && review.first >= 0 &&
                    review.fps >= 1 && review.fps <= 240;
    char label[96];
    SDL_Rect row = layout->nextExistingRect;
    row.y += row.h + 6;
    row.h = SDL_clamp((layout->panelRect.y + layout->panelRect.h - row.y) / 12 - 6, 26, 34);
    int step = row.h + 6;
    run_item(layout, row, 0, 2, RUN_STILL, animSettings.frameLimit == 1, "One frame");
    if (timeline) {
        snprintf(label, sizeof(label), "Timeline · %.2f fps", review.fps);
        run_item(layout, row, 1, 2, RUN_MATCH, false, label);
    } else {
        run_item(layout, row, 1, 2, 0, false, ready ? "No timeline" : "No scene timeline");
    }
    row.y += step + 4;
    run_item(layout, row, 0, 1, 0, false, "Render engine");
    row.y += step;
    run_item(layout, row, 0, 2, RUN_MODE + RAY_TRACING_3D_INTEGRATOR_DISNEY_V2, v2, "Disney V2");
    run_item(layout, row, 1, 2, RUN_MODE + RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL, v3, "Disney V3 Spectral");
    row.y += step;
    if (v3 && ready && review.recipe.authored) {
        if (review.recipe.surface)
            snprintf(label, sizeof(label), "Scene profile · %d spp · depth %d",
                     review.recipe.samples, review.recipe.depth);
        else snprintf(label, sizeof(label), "Scene profile controls spectral transport");
        run_item(layout, row, 0, 1, 0, false, label);
        row.y += step;
    } else if (v3 && ready) {
        int spp = animSettings.spectralSamples3D, depth = animSettings.spectralDepth3D;
        snprintf(label, sizeof(label), "%d samples per pixel · depth %d", spp, depth);
        run_item(layout, row, 0, 1, 0, false, label);
        row.y += step;
        run_item(layout, row, 0, 3, RUN_DRAFT, spp == 1 && depth == 3, "Draft");
        run_item(layout, row, 1, 3, RUN_BALANCED, spp == 8 && depth == 6, "Base");
        run_item(layout, row, 2, 3, RUN_FINAL, spp == 32 && depth == 8, "Fine");
        row.y += step;
        snprintf(label, sizeof(label), "EV %+d", animSettings.spectralEV3D);
        run_item(layout, row, 0, 5, 0, false, label);
        run_item(layout, row, 1, 5, RUN_EV_DOWN, false, "−");
        run_item(layout, row, 2, 5, RUN_EV_UP, false, "+");
        SDL_Rect layers = row;
        layers.x += 3 * ((row.w + 6) / 5);
        layers.w -= layers.x - row.x;
        run_item(layout, layers, 0, 1, RUN_COMPONENTS, animSettings.spectralComponents3D,
                 animSettings.spectralComponents3D ? "Layers on" : "Layers off");
        row.y += step;
        if (review.issues) {
            snprintf(label, sizeof(label), "%d legacy materials · %s · F2", review.issues,
                     animSettings.reviewOpaque3D ? "Opaque study" : "Preserved");
            run_item(layout, row, 0, 1, 0, false, label);
            row.y += step;
            run_item(layout, row, 0, 1, RUN_STUDY, animSettings.reviewOpaque3D,
                     animSettings.reviewOpaque3D ? "Opaque study on · new folder" : "Enable opaque study for this run");
            row.y += step;
        }
    } else if (v2) {
        snprintf(label, sizeof(label), "Depth %d · %d %s per frame",
                 animSettings.bounceDepth3D, animSettings.temporalFrames3D,
                     animSettings.temporalFrames3D == 1 ? "pass" : "passes");
        run_item(layout, row, 0, 1, 0, false, label);
        row.y += step;
    }
    run_item(layout, row, 0, 1, 0, false, "Mesh normals · this run only");
    row.y += step;
    const char *names[] = {"Authored", "Flat", "Smooth", "Crease"};
    for (int i = 0; i < 4; ++i)
        run_item(layout, row, i, 4, RUN_NORMAL + i, animSettings.reviewNormals3D == i, names[i]);
    if (animSettings.reviewNormals3D == 3) {
        row.y += step;
        snprintf(label, sizeof(label), "Angle %.0f°", animSettings.reviewCrease3D);
        run_item(layout, row, 0, 3, 0, false, label);
        run_item(layout, row, 1, 3, RUN_ANGLE_DOWN, false, "−5°");
        run_item(layout, row, 2, 3, RUN_ANGLE_UP, false, "+5°");
    }
}

void menu_resume_panel_build_layout(TTF_Font* font,
                                    const MenuRuntimeState* state,
                                    const MenuScreenLayout* screen_layout,
                                    MenuResumePanelLayout* out_layout) {
    MenuResumePanelLayout layout;
    int content_x;
    int content_y;
    int content_w;
    int half_w;

    (void)font;
    (void)state;
    memset(&layout, 0, sizeof(layout));
    if (!screen_layout || screen_layout->centerResumeRect.w <= 0 ||
        screen_layout->centerResumeRect.h <= 0) {
        if (out_layout) *out_layout = layout;
        return;
    }

    layout.panelRect = screen_layout->centerResumeRect;
    if (layout.panelRect.w > RESUME_PANEL_TARGET_WIDTH) {
        layout.panelRect.x += (layout.panelRect.w - RESUME_PANEL_TARGET_WIDTH) / 2;
        layout.panelRect.w = RESUME_PANEL_TARGET_WIDTH;
    }
    if (layout.panelRect.w < RESUME_PANEL_MIN_WIDTH) {
        layout.panelRect.w = screen_layout->centerResumeRect.w;
    }

    content_x = layout.panelRect.x + RESUME_PANEL_INSET;
    content_y = layout.panelRect.y + MENU_PANEL_CHROME_TITLE_BAND + 10;
    content_w = layout.panelRect.w - RESUME_PANEL_INSET * 2;
    half_w = (content_w - RESUME_PANEL_ROW_GAP) / 2;
    if (half_w < 120) half_w = 120;

    layout.statusRect = (SDL_Rect){content_x, content_y, content_w, RESUME_PANEL_STATUS_HEIGHT};
    content_y += RESUME_PANEL_STATUS_HEIGHT + RESUME_PANEL_ROW_GAP;
    layout.resumeToggleRect = (SDL_Rect){content_x, content_y, half_w, RESUME_PANEL_ROW_HEIGHT};
    layout.startFrameRect = (SDL_Rect){
        content_x + content_w - half_w,
        content_y,
        half_w,
        RESUME_PANEL_ROW_HEIGHT
    };
    content_y += RESUME_PANEL_ROW_HEIGHT + RESUME_PANEL_ROW_GAP;
    layout.nextExistingRect = (SDL_Rect){content_x, content_y, content_w, RESUME_PANEL_ROW_HEIGHT};

    build_run_items(&layout);
    if (out_layout) {
        *out_layout = layout;
    }
}

bool menu_resume_panel_handle_click(const SDL_Event* event,
                                    MenuRuntimeState* state,
                                    const MenuResumePanelLayout* layout) {
    int x;
    int y;
    char status[64];

    if (!event || !state || !layout || event->type != SDL_MOUSEBUTTONDOWN) return false;
    x = event->button.x;
    y = event->button.y;
    if (!point_in_rect(&layout->panelRect, x, y)) return false;

    for (int i = 0; i < layout->count; ++i) {
        const MenuRunItem *item = &layout->items[i];
        if (item->action && point_in_rect(&item->rect, x, y)) {
            menu_run_action(item->action, state);
            return true;
        }
    }

    if (point_in_rect(&layout->resumeToggleRect, x, y)) {
        animSettings.resumeFromExistingFrames = !animSettings.resumeFromExistingFrames;
        state->editingStartFrame = false;
        state->inputBuffer[0] = '\0';
        menu_batch_panel_refresh(state);
        return true;
    }

    if (point_in_rect(&layout->startFrameRect, x, y)) {
        animSettings.resumeFromExistingFrames = false;
        begin_resume_start_frame_edit(state);
        return true;
    }

    if (point_in_rect(&layout->nextExistingRect, x, y)) {
        animSettings.resumeFromExistingFrames = false;
        animSettings.startFrameIndex = state->exportBatchStatus.next_frame_index;
        state->editingStartFrame = false;
        state->inputBuffer[0] = '\0';
        snprintf(status, sizeof(status), "Start frame set to %d", animSettings.startFrameIndex);
        set_resume_status(state, status);
        return true;
    }

    return false;
}

void menu_resume_panel_render(SDL_Renderer* renderer,
                              TTF_Font* font,
                              MenuRuntimeState* state,
                              const MenuResumePanelLayout* layout) {
    char status_value[96];
    char resume_label[64];
    char start_label[64];
    char next_label[64];

    if (!renderer || !font || !state || !layout || layout->panelRect.w <= 0 ||
        layout->panelRect.h <= 0) {
        return;
    }

    menu_panel_chrome_draw(renderer, font, &layout->panelRect, "Frame Resume", true);

    snprintf(status_value,
             sizeof(status_value),
             "%zu saved · next %d",
             state->exportBatchStatus.frame_count,
             state->exportBatchStatus.next_frame_index);
    menu_render_draw_root_row(renderer,
                              font,
                              &layout->statusRect,
                              "Frames",
                              status_value,
                              false);

    snprintf(resume_label,
             sizeof(resume_label),
             "Resume: %s",
             animSettings.resumeFromExistingFrames ? "ON" : "OFF");
    if (state->editingStartFrame && state->inputBuffer[0] != '\0') {
        snprintf(start_label, sizeof(start_label), "Start: %s", state->inputBuffer);
    } else {
        snprintf(start_label, sizeof(start_label), "Start: %d", animSettings.startFrameIndex);
    }
    snprintf(next_label,
             sizeof(next_label),
             "Use next frame · %d",
             state->exportBatchStatus.next_frame_index);

    menu_shared_controls_button(state, MENU_CONTROL_resume_resumeToggleRect, renderer, font, &layout->resumeToggleRect,
                                 resume_label,
                                 animSettings.resumeFromExistingFrames);
    menu_shared_controls_button(state, MENU_CONTROL_resume_startFrameRect, renderer, font, &layout->startFrameRect,
                                 start_label,
                                 state->editingStartFrame || !animSettings.resumeFromExistingFrames);
    menu_shared_controls_button(state, MENU_CONTROL_resume_nextExistingRect, renderer, font, &layout->nextExistingRect, next_label, false);
    RayTracingThemePalette palette = {0};
    ray_tracing_shared_theme_resolve_palette(&palette);
    for (int i = 0; i < layout->count; ++i) {
        const MenuRunItem *item = &layout->items[i];
        if (item->action) {
            menu_shared_controls_button(state, MENU_CONTROL_runAction + item->action,
                                        renderer, font, &item->rect, item->label, item->selected);
        } else {
            char fit[96];
            int height = 16;
            ray_tracing_text_line_height(renderer, font, &height);
            menu_render_fit_text_to_width(font, item->label, item->rect.w - 6, fit, sizeof(fit));
            menu_render_draw_text_color(renderer, font, item->rect.x + 3,
                                        item->rect.y + (item->rect.h - height) / 2,
                                        palette.text_primary, fit);
        }
    }
}
