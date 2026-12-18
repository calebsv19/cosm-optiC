#include "ui/menu_shared_controls.h"
#include "ui/menu_batch_panel.h"
#include "ui/menu_numeric_controls.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/animation.h"
#include "config/config_manager.h"
#include "config/core/config_runtime_paths.h"
#include "platform/ray_tracing_folder_picker.h"
#include "ui/menu_panel_chrome.h"
#include "ui/menu_scene_project_summary.h"
#include "ui/menu_worker_export.h"
#include "ui/sdl_menu_input.h"
#include "ui/menu_path_edit.h"
#include "ui/sdl_menu_render.h"
#include "ui/shared_theme_font_adapter.h"

#define BATCH_PANEL_MIN_HEIGHT 150
#define BATCH_PANEL_MAX_HEIGHT 324
#define BATCH_PANEL_MIN_WIDTH 340
#define BATCH_PANEL_TARGET_WIDTH 432
#define BATCH_PANEL_INSET 12
#define BATCH_PANEL_ROW_HEIGHT 34
#define BATCH_PANEL_ROW_GAP 8
#define BATCH_PANEL_CTRL_BUTTON_W 56
#define BATCH_PANEL_ACTION_HEIGHT 34
#define BATCH_PANEL_ACTION_W 118
#define BATCH_PANEL_HEADER_TEXT_OFFSET_Y 4
#define BATCH_PANEL_HEADER_DIVIDER_GAP 20
#define BATCH_PANEL_HEADER_TO_ROWS_GAP 8

static bool point_in_rect(const SDL_Rect *rect, int x, int y) {
    if (!rect) return false;
    return x >= rect->x && x <= rect->x + rect->w &&
           y >= rect->y && y <= rect->y + rect->h;
}

static void set_status(MenuRuntimeState *state,
                       const char *label,
                       SDL_Color color,
                       Uint32 ttl_ms) {
    if (!state || !label) return;
    snprintf(state->statusLabel, sizeof(state->statusLabel), "%s", label);
    state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
    state->statusColor = color;
    state->statusExpireMs = SDL_GetTicks() + ttl_ms;
}

static void clear_batch_edit_flags(MenuRuntimeState *state) {
    if (!state) return;
    state->editingFrameDir = false;
    state->editingVideoOutputRoot = false;
}

static void begin_frame_dir_edit(MenuRuntimeState *state) {
    if (!state) return;
    clear_batch_edit_flags(state);
    state->editingInputRoot = false;
    state->editingMeshAssetRoot = false;
    state->editingOutputRoot = false;
    state->editingFrameDir = true;
    snprintf(state->pathInputBuffer, sizeof(state->pathInputBuffer), "%s", animSettings.frameDir);
    menu_path_edit_begin(state);
}

static void begin_video_root_edit(MenuRuntimeState *state) {
    if (!state) return;
    clear_batch_edit_flags(state);
    state->editingInputRoot = false;
    state->editingMeshAssetRoot = false;
    state->editingOutputRoot = false;
    state->editingVideoOutputRoot = true;
    snprintf(state->pathInputBuffer, sizeof(state->pathInputBuffer), "%s", animSettings.videoOutputRoot);
    menu_path_edit_begin(state);
}

static bool apply_frame_dir(MenuRuntimeState *state, const char *path) {
    return menu_path_edit_apply_output(state,path,true);
}

static void apply_video_root(MenuRuntimeState *state, const char *path) {
    if (!state || !path || !path[0]) return;
    snprintf(animSettings.videoOutputRoot, sizeof(animSettings.videoOutputRoot), "%s", path);
    (void)setenv("RAY_TRACING_VIDEO_OUTPUT_ROOT", animSettings.videoOutputRoot, 1);
    menu_batch_panel_refresh(state);
    set_status(state, "Video root set", (SDL_Color){120, 200, 240, 255}, 1800);
}

void menu_batch_panel_apply_picker_result(MenuRuntimeState* state,
                                          MenuFolderPickerTarget target,
                                          const char* path) {
    if (target == MENU_FOLDER_PICKER_FRAME_DIR) {
        apply_frame_dir(state, path);
    } else if (target == MENU_FOLDER_PICKER_VIDEO_ROOT) {
        apply_video_root(state, path);
    }
}

static void set_export_action_status(MenuRuntimeState *state,
                                     const RayTracingRenderExportStatus *status,
                                     bool ok) {
    SDL_Color color = ok ? (SDL_Color){120, 220, 180, 255}
                         : (SDL_Color){255, 170, 140, 255};
    if (!state || !status) return;
    set_status(state,
               status->message[0] ? status->message : (ok ? "Done" : "Batch action failed"),
               color,
               ok ? 2200u : 2600u);
}

typedef struct {
    SDL_Renderer *renderer;
    TTF_Font *font;
    MenuRuntimeState *state;
} MenuBatchVideoProgressContext;

static void menu_batch_panel_progress_repaint(const RayTracingRenderExportStatus *status,
                                              void *user_data) {
    MenuBatchVideoProgressContext *ctx = (MenuBatchVideoProgressContext *)user_data;
    if (!ctx || !ctx->renderer || !ctx->font || !ctx->state || !status) return;
    ctx->state->exportBatchStatus = *status;
    set_status(ctx->state,
               status->message,
               (SDL_Color){160, 210, 255, 255},
               60000u);
    SDL_PumpEvents();
    menu_render_frame(ctx->renderer, ctx->font, ctx->state, NULL);
}

static const char* path_basename(const char *path) {
    const char *cursor = NULL;
    if (!path || !path[0]) return "";
    cursor = strrchr(path, '/');
    return cursor ? cursor + 1 : path;
}

void menu_batch_panel_build_layout(TTF_Font* font,
                                   const MenuRuntimeState* state,
                                   const MenuScreenLayout* screen_layout,
                                   MenuBatchPanelLayout* out_layout) {
    MenuBatchPanelLayout layout;
    int value_width = 0;
    int row_y = 0;
    int footer_y = 0;
    (void)font;
    (void)state;

    memset(&layout, 0, sizeof(layout));
    if (!screen_layout || !out_layout) return;

    layout.panelRect = screen_layout->centerBatchRect;
    if (layout.panelRect.w > BATCH_PANEL_TARGET_WIDTH) {
        layout.panelRect.x += (layout.panelRect.w - BATCH_PANEL_TARGET_WIDTH) / 2;
        layout.panelRect.w = BATCH_PANEL_TARGET_WIDTH;
    }
    if (layout.panelRect.w < BATCH_PANEL_MIN_WIDTH) {
        layout.panelRect.w = screen_layout->centerBatchRect.w;
    }
    if (layout.panelRect.h > BATCH_PANEL_MAX_HEIGHT) {
        layout.panelRect.h = BATCH_PANEL_MAX_HEIGHT;
    }
    if (layout.panelRect.h < BATCH_PANEL_MIN_HEIGHT) {
        layout.panelRect.h = BATCH_PANEL_MIN_HEIGHT;
    }

    value_width = layout.panelRect.w - (BATCH_PANEL_CTRL_BUTTON_W * 3) - 10 - BATCH_PANEL_INSET * 2;
    if (value_width < 1) value_width = 1;

    layout.videoFileLabelRect = (SDL_Rect){
        layout.panelRect.x + BATCH_PANEL_INSET,
        layout.panelRect.y + MENU_PANEL_CHROME_TITLE_BAND + BATCH_PANEL_HEADER_TEXT_OFFSET_Y,
        layout.panelRect.w - BATCH_PANEL_INSET * 2,
        16
    };
    layout.headerDividerRect = (SDL_Rect){
        layout.panelRect.x + BATCH_PANEL_INSET,
        layout.videoFileLabelRect.y + BATCH_PANEL_HEADER_DIVIDER_GAP,
        layout.panelRect.w - BATCH_PANEL_INSET * 2,
        1
    };

    row_y = layout.headerDividerRect.y + BATCH_PANEL_HEADER_TO_ROWS_GAP;
    layout.frameDirValueRect = (SDL_Rect){layout.panelRect.x + BATCH_PANEL_INSET,
                                          row_y,
                                          value_width,
                                          BATCH_PANEL_ROW_HEIGHT};
    layout.frameDirEditRect = (SDL_Rect){layout.frameDirValueRect.x + layout.frameDirValueRect.w + 4,
                                         row_y,
                                         BATCH_PANEL_CTRL_BUTTON_W,
                                         BATCH_PANEL_ROW_HEIGHT};
    layout.frameDirFolderRect = (SDL_Rect){layout.frameDirEditRect.x + BATCH_PANEL_CTRL_BUTTON_W + 3,
                                           row_y,
                                           BATCH_PANEL_CTRL_BUTTON_W,
                                           BATCH_PANEL_ROW_HEIGHT};
    layout.frameDirApplyRect = (SDL_Rect){layout.frameDirFolderRect.x + BATCH_PANEL_CTRL_BUTTON_W + 3,
                                          row_y,
                                          BATCH_PANEL_CTRL_BUTTON_W,
                                          BATCH_PANEL_ROW_HEIGHT};

    row_y += BATCH_PANEL_ROW_HEIGHT + BATCH_PANEL_ROW_GAP;
    layout.videoRootValueRect = (SDL_Rect){layout.panelRect.x + BATCH_PANEL_INSET,
                                           row_y,
                                           value_width,
                                           BATCH_PANEL_ROW_HEIGHT};
    layout.videoRootEditRect = (SDL_Rect){layout.videoRootValueRect.x + layout.videoRootValueRect.w + 4,
                                          row_y,
                                          BATCH_PANEL_CTRL_BUTTON_W,
                                          BATCH_PANEL_ROW_HEIGHT};
    layout.videoRootFolderRect = (SDL_Rect){layout.videoRootEditRect.x + BATCH_PANEL_CTRL_BUTTON_W + 3,
                                            row_y,
                                            BATCH_PANEL_CTRL_BUTTON_W,
                                            BATCH_PANEL_ROW_HEIGHT};
    layout.videoRootApplyRect = (SDL_Rect){layout.videoRootFolderRect.x + BATCH_PANEL_CTRL_BUTTON_W + 3,
                                           row_y,
                                           BATCH_PANEL_CTRL_BUTTON_W,
                                           BATCH_PANEL_ROW_HEIGHT};

    row_y += BATCH_PANEL_ROW_HEIGHT + BATCH_PANEL_ROW_GAP;
    layout.sceneProjectValueRect = (SDL_Rect){layout.panelRect.x + BATCH_PANEL_INSET,
                                              row_y,
                                              layout.panelRect.w - BATCH_PANEL_INSET * 2,
                                              BATCH_PANEL_ROW_HEIGHT};

    row_y += BATCH_PANEL_ROW_HEIGHT + BATCH_PANEL_ROW_GAP;
    layout.workerPackageValueRect = (SDL_Rect){layout.panelRect.x + BATCH_PANEL_INSET,
                                               row_y,
                                               layout.panelRect.w - BATCH_PANEL_INSET * 2 - BATCH_PANEL_ACTION_W - 8,
                                               BATCH_PANEL_ROW_HEIGHT};
    layout.workerExportRect = (SDL_Rect){layout.panelRect.x + layout.panelRect.w - BATCH_PANEL_INSET - BATCH_PANEL_ACTION_W,
                                         row_y,
                                         BATCH_PANEL_ACTION_W,
                                         BATCH_PANEL_ROW_HEIGHT};

    footer_y = row_y + BATCH_PANEL_ROW_HEIGHT + BATCH_PANEL_ROW_GAP;
    int left = layout.panelRect.x + BATCH_PANEL_INSET;
    int width = layout.panelRect.w - 2 * BATCH_PANEL_INSET;
    int fps_width = SDL_min(width / 2, 116);
    layout.frameCountValueRect = (SDL_Rect){left, footer_y, width - fps_width - 8, BATCH_PANEL_ACTION_HEIGHT};
    layout.fpsValueRect = (SDL_Rect){left + width - fps_width, footer_y, fps_width, BATCH_PANEL_ACTION_HEIGHT};
    footer_y += BATCH_PANEL_ACTION_HEIGHT + BATCH_PANEL_ROW_GAP;
    int action_width = SDL_min((width - 8) / 2, BATCH_PANEL_ACTION_W);
    layout.makeVideoRect = (SDL_Rect){left + width - action_width, footer_y, action_width, BATCH_PANEL_ACTION_HEIGHT};
    layout.clearFramesRect = (SDL_Rect){layout.makeVideoRect.x - 8 - action_width, footer_y, action_width, BATCH_PANEL_ACTION_HEIGHT};

    *out_layout = layout;
}

void menu_batch_panel_refresh(MenuRuntimeState* state) {
    if (!state) return;
    state->catalogRefreshPending = true;
    state->exportBatchPending = true;
}

bool menu_batch_panel_edit_active(const MenuRuntimeState* state) {
    if (!state) return false;
    return state->editingFrameDir || state->editingVideoOutputRoot;
}

bool menu_batch_panel_finish_edit(MenuRuntimeState* state, bool apply) {
    if (!state) return false;
    if (apply) {
        if (state->editingFrameDir) {
            if (!apply_frame_dir(state, state->pathInputBuffer)) return false;
        } else if (state->editingVideoOutputRoot) {
            apply_video_root(state, state->pathInputBuffer);
        }
    }
    clear_batch_edit_flags(state);
    state->pathInputBuffer[0] = '\0';
    menu_path_edit_end(state);return true;
}

void menu_batch_panel_backspace_edit(MenuRuntimeState* state) {
    size_t len = 0;
    if (!menu_batch_panel_edit_active(state)) return;
    len = strlen(state->pathInputBuffer);
    if (len > 0u) {
        state->pathInputBuffer[len - 1u] = '\0';
    }
}

bool menu_batch_panel_append_text(MenuRuntimeState* state, const char* text) {
    return menu_batch_panel_edit_active(state) && menu_path_edit_insert(state,text);
}

void menu_batch_panel_build_frame_count_label(const MenuRuntimeState* state,
                                              char* out,
                                              size_t out_size) {
    if (!out || out_size == 0u) return;
    if (!state) {
        snprintf(out, out_size, "Frames: ?");
        return;
    }
    if (state->exportBatchPending) {
        snprintf(out, out_size, "Frames: scanning...");
        return;
    }
    if (state->exportBatchStatus.code == RAY_TRACING_RENDER_EXPORT_FRAME_DIR_INVALID) {
        snprintf(out, out_size, "Frames: ?");
        return;
    }
    snprintf(out, out_size, "Frames: %zu", state->exportBatchStatus.frame_count);
}

bool menu_batch_panel_handle_click(const SDL_Event* event,
                                   SDL_Renderer* renderer,
                                   TTF_Font* font,
                                   MenuRuntimeState* state,
                                   const MenuBatchPanelLayout* layout) {
    int x = 0;
    int y = 0;
    RayTracingRenderExportStatus status = {0};
    MenuBatchVideoProgressContext progress_ctx = {0};
    bool ok = false;
    if (!event || !state || !layout) return false;

    x = event->button.x;
    y = event->button.y;
    progress_ctx.renderer = renderer;
    progress_ctx.font = font;
    progress_ctx.state = state;

    if (point_in_rect(&layout->fpsValueRect, x, y)) {
        MenuNumericEdit *edit = &state->numericEdit;
        menu_numeric_begin(edit, &animSettings.fps, menu_numeric_spec(state, &animSettings.fps, 1, 240));
        edit->ownsTextInput = !SDL_IsTextInputActive();
        edit->anchor = 0;
        edit->cursor = strlen(edit->text);
        edit->blinkEpoch = SDL_GetTicks();
        SDL_StartTextInput();
        SDL_SetTextInputRect(&layout->fpsValueRect);
        return true;
    }
    if (point_in_rect(&layout->frameDirValueRect, x, y)) {
        if (event->button.clicks >= 2) {
            (void)menu_input_begin_folder_picker(state,
                                                 MENU_FOLDER_PICKER_FRAME_DIR,
                                                 "Choose render frames root",
                                                 animSettings.frameDir);
        } else {
            begin_frame_dir_edit(state);
        }
        return true;
    }
    if (point_in_rect(&layout->videoRootValueRect, x, y)) {
        if (event->button.clicks >= 2) {
            (void)menu_input_begin_folder_picker(state,
                                                 MENU_FOLDER_PICKER_VIDEO_ROOT,
                                                 "Choose video output root",
                                                 animSettings.videoOutputRoot);
        } else {
            begin_video_root_edit(state);
        }
        return true;
    }
    if (point_in_rect(&layout->frameDirEditRect, x, y)) {
        begin_frame_dir_edit(state);
        return true;
    }
    if (point_in_rect(&layout->videoRootEditRect, x, y)) {
        begin_video_root_edit(state);
        return true;
    }
    if (point_in_rect(&layout->frameDirFolderRect, x, y)) {
        (void)menu_input_begin_folder_picker(state,
                                             MENU_FOLDER_PICKER_FRAME_DIR,
                                             "Choose render frames root",
                                             animSettings.frameDir);
        return true;
    }
    if (point_in_rect(&layout->videoRootFolderRect, x, y)) {
        (void)menu_input_begin_folder_picker(state,
                                             MENU_FOLDER_PICKER_VIDEO_ROOT,
                                             "Choose video output root",
                                             animSettings.videoOutputRoot);
        return true;
    }
    if (point_in_rect(&layout->frameDirApplyRect, x, y)) {
        if (state->editingFrameDir) {
            menu_batch_panel_finish_edit(state, true);
        } else {
            apply_frame_dir(state, animSettings.frameDir);
        }
        return true;
    }
    if (point_in_rect(&layout->videoRootApplyRect, x, y)) {
        if (state->editingVideoOutputRoot) {
            menu_batch_panel_finish_edit(state, true);
        } else {
            apply_video_root(state, animSettings.videoOutputRoot);
        }
        return true;
    }
    if (point_in_rect(&layout->clearFramesRect, x, y)) {
        if (menu_batch_panel_edit_active(state)) {
            menu_batch_panel_finish_edit(state, true);
        }
        ok = ray_tracing_render_export_clear_active_frames(&status);
        menu_batch_panel_refresh(state);
        set_export_action_status(state, &status, ok);
        return true;
    }
    if (point_in_rect(&layout->makeVideoRect, x, y)) {
        if (menu_batch_panel_edit_active(state)) {
            menu_batch_panel_finish_edit(state, true);
        }
        ok = ray_tracing_render_export_make_video_with_progress(&status,
                                                                menu_batch_panel_progress_repaint,
                                                                &progress_ctx);
        menu_batch_panel_refresh(state);
        set_export_action_status(state, &status, ok);
        return true;
    }
    if (point_in_rect(&layout->workerExportRect, x, y)) {
        RayTracingMenuWorkerExportStatus worker_status = {0};
        SDL_Color color;
        if (menu_batch_panel_edit_active(state)) {
            menu_batch_panel_finish_edit(state, true);
        }
        ok = ray_tracing_menu_worker_export_scene_only(&worker_status);
        color = ok ? (SDL_Color){120, 220, 180, 255}
                   : (SDL_Color){255, 170, 140, 255};
        set_status(state,
                   worker_status.message[0] ? worker_status.message
                                            : (ok ? "Worker export ready" : "Worker export failed"),
                   color,
                   ok ? 2600u : 3200u);
        return true;
    }
    return false;
}

void menu_batch_panel_render(SDL_Renderer* renderer,
                             TTF_Font* font,
                             MenuRuntimeState* state,
                             const MenuBatchPanelLayout* layout) {
    RayTracingThemePalette palette = {0};
    const bool has_shared_palette = ray_tracing_shared_theme_resolve_palette(&palette);
    char frame_count[64];
    char fps_label[32];
    char video_file[80];
    RayTracingMenuSceneProjectSummary scene_project_summary;
    SDL_Rect divider;
    SDL_Color info_color;
    if (!renderer || !font || !state || !layout) return;

    menu_panel_chrome_draw(renderer, font, &layout->panelRect, "Data I/O + Batch", true);

    info_color = has_shared_palette ? palette.text_muted : (SDL_Color){180, 180, 180, 255};
    snprintf(video_file,
             sizeof(video_file),
             "Video file: %s",
             path_basename(state->exportBatchStatus.video_output_path[0]
                               ? state->exportBatchStatus.video_output_path
                               : "output.mp4"));
    menu_render_fit_text_to_width(font,
                                  video_file,
                                  layout->panelRect.w - BATCH_PANEL_INSET * 2,
                                  video_file,
                                  sizeof(video_file));
    menu_render_draw_text_color(renderer,
                                font,
                                layout->videoFileLabelRect.x,
                                layout->videoFileLabelRect.y,
                                info_color,
                                video_file);
    divider = layout->headerDividerRect;
    if (has_shared_palette) {
        SDL_SetRenderDrawColor(renderer,
                               palette.panel_border.r, palette.panel_border.g,
                               palette.panel_border.b, 220);
    } else {
        SDL_SetRenderDrawColor(renderer, 92, 96, 108, 255);
    }
    SDL_RenderFillRect(renderer, &divider);

    menu_render_draw_root_row(renderer,
                              font,
                              &layout->frameDirValueRect,
                              state->editingFrameDir ? "" : "Frames",
                              state->editingFrameDir ? state->pathInputBuffer : animSettings.frameDir,
                              state->editingFrameDir);
    menu_shared_controls_button(state, MENU_CONTROL_batch_frameDirEditRect, renderer, font, &layout->frameDirEditRect, "Edit", state->editingFrameDir);
    menu_shared_controls_button(state, MENU_CONTROL_batch_frameDirFolderRect, renderer, font, &layout->frameDirFolderRect, "Folder", false);
    menu_shared_controls_button(state, MENU_CONTROL_batch_frameDirApplyRect, renderer, font, &layout->frameDirApplyRect, "Apply", false);

    menu_render_draw_root_row(renderer,
                              font,
                              &layout->videoRootValueRect,
                              state->editingVideoOutputRoot ? "" : "Video",
                              state->editingVideoOutputRoot ? state->pathInputBuffer : animSettings.videoOutputRoot,
                              state->editingVideoOutputRoot);
    menu_shared_controls_button(state, MENU_CONTROL_batch_videoRootEditRect, renderer, font, &layout->videoRootEditRect, "Edit", state->editingVideoOutputRoot);
    menu_shared_controls_button(state, MENU_CONTROL_batch_videoRootFolderRect, renderer, font, &layout->videoRootFolderRect, "Folder", false);
    menu_shared_controls_button(state, MENU_CONTROL_batch_videoRootApplyRect, renderer, font, &layout->videoRootApplyRect, "Apply", false);

    memset(&scene_project_summary, 0, sizeof(scene_project_summary));
    (void)ray_tracing_menu_scene_project_summary_current(&scene_project_summary);
    menu_render_draw_root_row(renderer,
                              font,
                              &layout->sceneProjectValueRect,
                              scene_project_summary.label[0] ? scene_project_summary.label : "Scene Project",
                              scene_project_summary.detail[0] ? scene_project_summary.detail : "No scene project",
                              false);

    menu_render_draw_root_row(renderer,
                              font,
                              &layout->workerPackageValueRect,
                              "Queue",
                              "Scene-only",
                              false);
    menu_shared_controls_button(state, MENU_CONTROL_batch_workerExportRect, renderer, font, &layout->workerExportRect, "Export Queue", true);

    menu_batch_panel_build_frame_count_label(state, frame_count, sizeof(frame_count));
    menu_render_draw_root_row(renderer,
                              font,
                              &layout->frameCountValueRect,
                              "Frames",
                              frame_count + strlen("Frames: "),
                              false);
    bool editing_fps = state->numericEdit.active && state->numericEdit.target == &animSettings.fps;
    if (editing_fps)
        snprintf(fps_label, sizeof(fps_label), "FPS: %.20s", state->numericEdit.text);
    else
        snprintf(fps_label, sizeof(fps_label), "FPS: %.2f",
                 animSettings.frameDuration > 0 ? 1.0 / animSettings.frameDuration : animSettings.fps);
    menu_shared_controls_button(state, MENU_CONTROL_batch_fpsValueRect, renderer, font, &layout->fpsValueRect, fps_label, editing_fps);
    menu_shared_controls_button(state, MENU_CONTROL_batch_clearFramesRect, renderer, font, &layout->clearFramesRect, "Clear Frames", false);
    menu_shared_controls_button(state, MENU_CONTROL_batch_makeVideoRect, renderer, font, &layout->makeVideoRect, "Make Video", true);
}
