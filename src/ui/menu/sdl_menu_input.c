#include "menu_setup.h"
#ifdef __APPLE__
#include "platform/ray_tracing_macos_file_panel.h"
#endif
#include "menu_scene_metadata.h"
#include "menu_render_start.h"
#include "ui/menu_panel_chrome.h"
#include <limits.h>
#include "ui/menu_numeric_controls.h"
#include "ui/sdl_menu_input.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#include "app/animation.h"
#include "app/data_paths.h"
#include "config/config_manager.h"
#include "config/mesh_import_policy.h"
#include "editor/editor_mode_router.h"
#include "editor/scene_editor.h"
#include "engine/Render/render_font.h"
#include "engine/Render/render_pipeline.h"
#include "render/ray_tracing_integrator_catalog.h"
#include "import/runtime_scene_bridge.h"
#include "platform/ray_tracing_folder_picker.h"
#include "ui/menu_batch_panel.h"
#include "ui/menu_path_edit.h"
#include "app/scene_atmosphere_runtime.h"
#include "ui/menu_caustic_product.h"
#include "ui/menu_environment_settings.h"
#include "ui/menu_settings_lifecycle.h"
#include "ui/menu_resume_panel.h"
#include "ui/scene_source_ui_labels.h"
#include "ui/shared_theme_font_adapter.h"
#include "ui/text_zoom_shortcuts.h"
#include "ui/volume_source_ui_labels.h"

static bool point_in_rect(const SDL_Rect *rect, int x, int y) {
    if (!rect || rect->w <= 0 || rect->h <= 0) return false;
    return x >= rect->x && x < rect->x + rect->w &&
           y >= rect->y && y < rect->y + rect->h;
}

static bool path_edit_active(const MenuRuntimeState *state) {
    if (!state) return false;
    return state->editingInputRoot ||
           state->editingMeshAssetRoot ||
           state->editingOutputRoot ||
           menu_batch_panel_edit_active(state);
}

static bool scene_manifest_list_visible(const MenuRuntimeState *state) {
    return state &&
           (state->manifestDropdownOpen ||
            animation_config_space_mode_clamp(animSettings.spaceMode) == SPACE_MODE_3D);
}

static void begin_input_root_edit(MenuRuntimeState *state) {
    if (!state) return;
    state->editingInputRoot = true;
    state->editingMeshAssetRoot = false;
    state->editingOutputRoot = false;
    state->editingFrameDir = false;
    state->editingVideoOutputRoot = false;
    snprintf(state->pathInputBuffer, sizeof(state->pathInputBuffer), "%s", animSettings.inputRoot);
    menu_path_edit_begin(state);
}

static void begin_mesh_asset_root_edit(MenuRuntimeState *state) {
    if (!state) return;
    state->editingMeshAssetRoot = true;
    state->editingInputRoot = false;
    state->editingOutputRoot = false;
    state->editingFrameDir = false;
    state->editingVideoOutputRoot = false;
    snprintf(state->pathInputBuffer, sizeof(state->pathInputBuffer), "%s", animSettings.meshAssetRoot);
    menu_path_edit_begin(state);
}

static void begin_output_root_edit(MenuRuntimeState *state) {
    if (!state) return;
    state->editingOutputRoot = true;
    state->editingInputRoot = false;
    state->editingMeshAssetRoot = false;
    state->editingFrameDir = false;
    state->editingVideoOutputRoot = false;
    snprintf(state->pathInputBuffer, sizeof(state->pathInputBuffer), "%s", animSettings.outputRoot);
    menu_path_edit_begin(state);
}

static void apply_input_root(MenuRuntimeState *state, const char *path) {
    if (!state || !path || !path[0]) return;
    if (strlen(path)>=sizeof(animSettings.inputRoot)) {
        snprintf(state->statusLabel,sizeof(state->statusLabel),"Scene directory path is too long");
        state->statusExpireMs=SDL_GetTicks()+4000;
        return;
    }
    if (path!=animSettings.inputRoot)
        snprintf(animSettings.inputRoot, sizeof(animSettings.inputRoot), "%s", path);
    state->sceneFilter[0]=0;
    (void)setenv("RAY_TRACING_INPUT_ROOT", animSettings.inputRoot, 1);
    menu_state_refresh_manifest_options(state);
    menu_state_refresh_volume_options(state);
    SaveAnimationConfig();
    snprintf(state->statusLabel, sizeof(state->statusLabel), "Input root set");
    state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
    state->statusColor = (SDL_Color){120, 220, 180, 255};
    state->statusExpireMs = SDL_GetTicks() + 1800;
}

static void apply_mesh_asset_root(MenuRuntimeState *state, const char *path) {
    RuntimeSceneBridgePreflight summary = {0};
    if (!state || !path) return;
    if (path!=animSettings.meshAssetRoot)
        snprintf(animSettings.meshAssetRoot, sizeof(animSettings.meshAssetRoot), "%s", path);
    if (animSettings.meshAssetRoot[0]) {
        (void)setenv("RAY_TRACING_MESH_ASSET_ROOT", animSettings.meshAssetRoot, 1);
    } else {
        (void)unsetenv("RAY_TRACING_MESH_ASSET_ROOT");
    }
    SaveAnimationConfig();
    if (animSettings.sceneSource == SCENE_SOURCE_RUNTIME_SCENE &&
        animSettings.runtimeScenePath[0] != '\0') {
        (void)runtime_scene_bridge_apply_file(animSettings.runtimeScenePath, &summary);
    }
    snprintf(state->statusLabel, sizeof(state->statusLabel), "Mesh asset root set");
    state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
    state->statusColor = (SDL_Color){150, 210, 255, 255};
    state->statusExpireMs = SDL_GetTicks() + 1800;
}

static bool apply_output_root(MenuRuntimeState *state, const char *path) {
    return menu_path_edit_apply_output(state,path,false);
}

bool menu_input_begin_folder_picker(MenuRuntimeState* state,
                                    MenuFolderPickerTarget target,
                                    const char* prompt,
                                    const char* initial_path) {
    if (!state || target == MENU_FOLDER_PICKER_NONE) return false;
    if (state->folderPickerRequest.active) {
        snprintf(state->statusLabel, sizeof(state->statusLabel), "Folder chooser already open");
        state->statusColor = (SDL_Color){210, 210, 215, 255};
        state->statusExpireMs = SDL_GetTicks() + 1600;
        return false;
    }
    bool opened;
#ifdef __APPLE__
    if (target==MENU_FOLDER_PICKER_INPUT_ROOT) {
        opened=RayTracing_SceneFolderBegin(initial_path);
        state->folderPickerRequest.active=opened;
    } else
#endif
    {
        opened=RayTracing_FolderPicker_Begin(&state->folderPickerRequest, prompt, initial_path);
    }
    if (!opened) {
        snprintf(state->statusLabel, sizeof(state->statusLabel), "Folder chooser unavailable");
        state->statusColor = (SDL_Color){255, 170, 140, 255};
        state->statusExpireMs = SDL_GetTicks() + 2200;
        return false;
    }
    state->folderPickerTarget = target;
    snprintf(state->statusLabel, sizeof(state->statusLabel), "Folder chooser open");
    state->statusColor = (SDL_Color){210, 210, 215, 255};
    state->statusExpireMs = SDL_GetTicks() + 60000;
    return true;
}

bool menu_input_poll_folder_picker(MenuRuntimeState* state) {
    char selected[PATH_MAX];
    RayTracingFolderPickerResult result;
    MenuFolderPickerTarget target;
    if (!state || !state->folderPickerRequest.active) return false;
#ifdef __APPLE__
    if (state->folderPickerTarget==MENU_FOLDER_PICKER_INPUT_ROOT) {
        result=RayTracing_SceneFolderPoll(selected,sizeof(selected));
        state->folderPickerRequest.active=result==RAY_TRACING_FOLDER_PICKER_PENDING;
    } else
#endif
    result = RayTracing_FolderPicker_Poll(&state->folderPickerRequest,
                                          selected,
                                          sizeof(selected));
    if (result == RAY_TRACING_FOLDER_PICKER_PENDING) return false;
    target = state->folderPickerTarget;
    state->folderPickerTarget = MENU_FOLDER_PICKER_NONE;
    if (result == RAY_TRACING_FOLDER_PICKER_SELECTED) {
        if (target == MENU_FOLDER_PICKER_INPUT_ROOT) {
            apply_input_root(state, selected);
        } else if (target == MENU_FOLDER_PICKER_MESH_ASSET_ROOT) {
            apply_mesh_asset_root(state, selected);
        } else if (target == MENU_FOLDER_PICKER_OUTPUT_ROOT) {
            apply_output_root(state, selected);
        } else {
            menu_batch_panel_apply_picker_result(state, target, selected);
        }
    } else {
        snprintf(state->statusLabel,
                 sizeof(state->statusLabel),
                 "%s",
                 result == RAY_TRACING_FOLDER_PICKER_CANCELLED
                     ? "Folder chooser cancelled"
                     : "Folder chooser failed");
        state->statusColor = result == RAY_TRACING_FOLDER_PICKER_CANCELLED
                                 ? (SDL_Color){210, 210, 215, 255}
                                 : (SDL_Color){255, 170, 140, 255};
        state->statusExpireMs = SDL_GetTicks() + 1800;
    }
    return true;
}

void menu_input_cancel_folder_picker(MenuRuntimeState* state) {
    if (!state) return;
#ifdef __APPLE__
    if (state->folderPickerTarget==MENU_FOLDER_PICKER_INPUT_ROOT) {
        RayTracing_SceneFolderCancel();
        state->folderPickerRequest.active=false;
    } else
#endif
    RayTracing_FolderPicker_Cancel(&state->folderPickerRequest);
    state->folderPickerTarget = MENU_FOLDER_PICKER_NONE;
}

static bool finish_root_edit(MenuRuntimeState *state, bool apply) {
    if (!state) return false;
    if (menu_batch_panel_edit_active(state)) {
        return menu_batch_panel_finish_edit(state, apply);
    }
    if (apply) {
        if (state->editingInputRoot) {
            apply_input_root(state, state->pathInputBuffer);
        } else if (state->editingMeshAssetRoot) {
            apply_mesh_asset_root(state, state->pathInputBuffer);
        } else if (state->editingOutputRoot) {
            if (!apply_output_root(state, state->pathInputBuffer)) return false;
        }
    }
    state->editingInputRoot = false;
    state->editingMeshAssetRoot = false;
    state->editingOutputRoot = false;
    state->pathInputBuffer[0] = '\0';
    menu_path_edit_end(state);return true;
}

static bool finish_start_frame_edit(MenuRuntimeState *state, bool apply) {
    if (!state) return false;
    if (apply) {
        int value;
        MenuNumericSpec spec = {0, INT_MAX, 1, 1, 1, 0};
        if (!menu_numeric_parse(spec, state->inputBuffer, &value)) {
            snprintf(state->statusLabel, sizeof(state->statusLabel), "Enter a valid whole Start Frame number");
            state->statusColor = (SDL_Color){255, 110, 90, 255};
            state->statusExpireMs = SDL_GetTicks() + 4000;
            return false;
        }
        animSettings.startFrameIndex = value;
        menu_settings_lifecycle_commit(state, "menu_start_frame", false);
    }
    state->editingStartFrame = false;
    state->inputBuffer[0] = '\0';
    return true;
}

static bool handle_slider_click(SDL_Event* event,
                                const SliderLayout* layout,
                                MenuRuntimeState* state) {
    if (!event || !layout || !state) return false;
    int x = event->button.x;
    int y = event->button.y;
    if (!point_in_rect(&layout->panelRect, x, y)) return false;
    if (layout->panelRect.x == state->sliderPanelRect.x &&
        y < layout->panelRect.y + MENU_PANEL_CHROME_TITLE_BAND) return false;
    for (size_t i = 0; i < layout->count; i++) {
        const MenuSlider* slider = &layout->items[i];
        if (point_in_rect(&slider->hitRect, x, y)) {
            state->draggingSlider = true;
            state->selectedSlider = slider->value;
            state->selectedSliderMin = slider->min;
            state->selectedSliderMax = slider->max;
            state->sliderStartX = slider->trackRect.x;
            state->sliderWidth = slider->trackRect.w;

            MenuNumericSpec spec = menu_numeric_spec(state, slider->value, slider->min, slider->max);
            double percent = (double)(x - slider->trackRect.x) / slider->trackRect.w;
            menu_numeric_apply(state, slider->value, menu_numeric_normalize(spec,
                slider->min + percent * (slider->max - slider->min), true));
            return true;
        }
    }
    return false;
}

void menu_input_handle_key(SDL_Event* event,
                           bool* running,
                           TTF_Font** font,
                           MenuRuntimeState* state) {
    if (!event || !running || !font || !state) return;
    if (state->folderPickerRequest.active) return;
    if (menu_numeric_key(state, event)) return;
    if (menu_path_edit_key(state,event)) return;
    /* Text input owns the keyboard until committed or cancelled. */
    if (path_edit_active(state) || state->editingStartFrame || state->editingBounce || state->editingFrame) {
        SDL_Keycode key = event->key.keysym.sym;
        if (key != SDLK_BACKSPACE && key != SDLK_RETURN && key != SDLK_KP_ENTER &&
            key != SDLK_TAB && key != SDLK_ESCAPE) return;
    }
    SDL_Keymod mod = event->key.keysym.mod;
    bool ctrl_or_cmd = (mod & (KMOD_CTRL | KMOD_GUI)) != 0;
    bool shift = (mod & KMOD_SHIFT) != 0;
    bool zoom_changed = false;
    int zoom_step = 0;
    int zoom_percent = 100;

    if (ctrl_or_cmd && shift) {
        if (event->key.keysym.sym == SDLK_b) {
            (void)menu_input_begin_folder_picker(state,
                                                 MENU_FOLDER_PICKER_OUTPUT_ROOT,
                                                 "Choose optiC Output Root",
                                                 animSettings.outputRoot);
            return;
        }
        if (event->key.keysym.sym == SDLK_i) {
            begin_input_root_edit(state);
            return;
        }
        if (event->key.keysym.sym == SDLK_o) {
            begin_output_root_edit(state);
            return;
        }
        if (event->key.keysym.sym == SDLK_t) {
            ray_tracing_shared_theme_cycle_next();
            ray_tracing_shared_theme_save_persisted();
            menu_state_reload_font(font);
            return;
        }
        if (event->key.keysym.sym == SDLK_y) {
            ray_tracing_shared_theme_cycle_prev();
            ray_tracing_shared_theme_save_persisted();
            menu_state_reload_font(font);
            return;
        }
    }
    if (ctrl_or_cmd && event->key.keysym.sym == SDLK_b) {
        (void)menu_input_begin_folder_picker(state,
                                             MENU_FOLDER_PICKER_INPUT_ROOT,
                                             "Choose optiC Input Root",
                                             animSettings.inputRoot);
        return;
    }
    if (ray_tracing_text_zoom_apply_shortcut(event->key.keysym.sym,
                                             mod,
                                             &zoom_changed,
                                             &zoom_step,
                                             &zoom_percent)) {
        if (zoom_changed) {
            menu_state_reload_font(font);
        }
        snprintf(state->statusLabel, sizeof(state->statusLabel), "Text %d%%", zoom_percent);
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){120, 210, 240, 255};
        state->statusExpireMs = SDL_GetTicks() + 1700;
        (void)zoom_step;
        return;
    }

    switch (event->key.keysym.sym) {
        case SDLK_BACKSPACE:
            if (menu_batch_panel_edit_active(state)) {
                menu_batch_panel_backspace_edit(state);
                break;
            }
            if ((state->editingInputRoot ||
                 state->editingMeshAssetRoot ||
                 state->editingOutputRoot) &&
                strlen(state->pathInputBuffer) > 0) {
                state->pathInputBuffer[strlen(state->pathInputBuffer) - 1] = '\0';
                break;
            }
            if ((state->editingBounce || state->editingFrame || state->editingStartFrame) &&
                strlen(state->inputBuffer) > 0) {
                state->inputBuffer[strlen(state->inputBuffer) - 1] = '\0';
            }
            break;
        case SDLK_KP_ENTER:
        case SDLK_TAB:
        case SDLK_RETURN:
            if (path_edit_active(state)) {
                if (!finish_root_edit(state, true)) return;
                break;
            }
            if (state->editingStartFrame) {
                finish_start_frame_edit(state, true);
                break;
            }
            if (state->editingBounce || state->editingFrame) {
                int newValue;
                MenuNumericSpec spec = {0, state->editingBounce ? 100 : 5000, 1, 1, 1, 0};
                if (!menu_numeric_parse(spec, state->inputBuffer, &newValue)) break;
                if (state->editingBounce) animSettings.bounceLimit = newValue;
                if (state->editingFrame) animSettings.frameLimit = newValue;
            }
            state->editingBounce = false;
            state->editingFrame = false;
            state->inputBuffer[0] = '\0';
            menu_settings_lifecycle_commit(state, "menu_numeric_edit", false);
            break;
        case SDLK_ESCAPE:
            if (state->volumeDropdownOpen) {
                menu_state_set_volume_load_enabled(state, false);
                return;
            }
            if (path_edit_active(state)) {
                finish_root_edit(state, false);
                break;
            }
            if (state->editingStartFrame) {
                finish_start_frame_edit(state, false);
                break;
            }
            if (state->editingBounce || state->editingFrame) {
                state->editingBounce = state->editingFrame = false;
                state->inputBuffer[0] = '\0';
                break;
            }
            *running = false;
            break;
        case SDLK_i:
            animSettings.interactiveMode = true;
            animSettings.deepRenderMode = false;
            menu_settings_lifecycle_commit(state, "menu_interactive_shortcut", false);
            break;
        case SDLK_d:
            animSettings.deepRenderMode = true;
            animSettings.interactiveMode = false;
            menu_settings_lifecycle_commit(state, "menu_deep_render_shortcut", false);
            break;
        case SDLK_b:
            if (animSettings.deepRenderMode) {
                animSettings.bounceMode = !animSettings.bounceMode;
                menu_settings_lifecycle_commit(state, "menu_bounce_shortcut", false);
            }
            break;
        case SDLK_m:
            if (animSettings.deepRenderMode) {
                animSettings.autoMP4 = !animSettings.autoMP4;
                menu_settings_lifecycle_commit(state, "menu_auto_mp4_shortcut", false);
            }
            break;
        case SDLK_p:
            if (animSettings.deepRenderMode) {
                menu_setup_begin();
                state->activeView = MENU_VIEW_SCENE_EDITOR;
            }
            break;
        case SDLK_r:
            menu_state_reset_defaults(state);
            (void)refreshActiveFontFromAnimationConfig();
            menu_state_reload_font(font);
            menu_settings_lifecycle_commit(state, "menu_reset_defaults", false);
            break;
        default:
            break;
    }
}

void menu_input_handle_mouse_motion(SDL_Event* event, MenuRuntimeState* state) {
    if (!event || !state) return;
    if (state->folderPickerRequest.active) return;
    if (ray_tracing_menu_pane_host_splitter_drag_active(&state->menuPaneHost)) {
        if (ray_tracing_menu_pane_host_update_splitter_drag(&state->menuPaneHost,
                                                            (float)event->motion.x,
                                                            (float)event->motion.y)) {
            animSettings.menuPaneSceneWidth = state->menuPaneHost.target_scene_width;
            animSettings.menuPaneHealthWidth = state->menuPaneHost.target_health_width;
        }
        return;
    }
    for (int i = 0; i < MENU_SCROLL_COUNT; ++i)
        if (menu_scroll_event(&state->scrolls[i], event)) return;
    if (!state->draggingSlider)
        ray_tracing_menu_pane_host_update_pointer(&state->menuPaneHost,
            (float)event->motion.x, (float)event->motion.y);

    if (!state->draggingSlider || !state->selectedSlider) return;

    int x = event->motion.x;

    MenuNumericSpec spec = menu_numeric_spec(state, state->selectedSlider,
        state->selectedSliderMin, state->selectedSliderMax);
    double percent = (double)(x - state->sliderStartX) / state->sliderWidth;
    menu_numeric_apply(state, state->selectedSlider, menu_numeric_normalize(spec,
        spec.min + percent * (spec.max - spec.min), true));
}

void menu_input_handle_mouse_wheel(SDL_Event *event, MenuRuntimeState* state) {
    if (!event || !state) return;
    if (state->folderPickerRequest.active) return;
    for (int i = 0; i < MENU_SCROLL_COUNT; ++i)
        if (menu_scroll_event(&state->scrolls[i], event)) return;
}

void menu_input_handle_mouse_click(SDL_Event* event,
                                   bool* running,
                                   bool* menuExitedNormally,
                                   SDL_Renderer* renderer,
                                   TTF_Font** font,
                                   MenuRuntimeState* state) {
    (void)renderer;
    if (!event || !running || !menuExitedNormally || !font || !state || !*font) return;
    if (state->folderPickerRequest.active) return;

    MenuButtonLayout buttons;
    MenuScreenLayout screenLayout;
    SliderLayout layout;
    MenuBatchPanelLayout batchLayout;
    MenuResumePanelLayout resumeLayout;
    RenderContext* render_ctx = getRenderContext();
    int menu_width = 1200;
    int menu_height = 900;
    if (render_ctx && render_ctx->window) {
        SDL_GetWindowSize(render_ctx->window, &menu_width, &menu_height);
    }
    menu_layout_build_base(*font, state, menu_width, menu_height, &screenLayout);
    menu_render_build_button_layout(*font, state, &screenLayout, &buttons);
    menu_layout_finalize_with_buttons(&screenLayout, &buttons, state);
    menu_render_build_slider_layout(*font, state, &screenLayout, &layout);
    menu_batch_panel_build_layout(*font, state, &screenLayout, &batchLayout);
    menu_resume_panel_build_layout(*font, state, &screenLayout, &resumeLayout);
    int x = event->button.x;
    int y = event->button.y;
    if (event->button.button != SDL_BUTTON_LEFT) return;
    if (point_in_rect(&buttons.exitRect, x, y)) {
        (void)menu_numeric_finish(state, false);
        finish_root_edit(state, false);
        finish_start_frame_edit(state, false);
        state->editingBounce = state->editingFrame = false;
        *running = false;
        return;
    }
    /* A click commits the old field before another editor starts. */
    bool committing_root = (state->editingInputRoot && point_in_rect(&buttons.inputRootApplyRect,x,y)) ||
                           (state->editingMeshAssetRoot && point_in_rect(&buttons.meshAssetRootApplyRect,x,y));
    if (path_edit_active(state) && !finish_root_edit(state, true)) return;
    if (committing_root) return;
    if (state->editingStartFrame && !finish_start_frame_edit(state, true)) return;
    state->editingBounce = state->editingFrame = false;
    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER &&
        menu_numeric_click(event, &buttons.rendererControlSliders, state, *font)) return;
    if (menu_numeric_click(event, &layout, state, *font)) return;
    if (!menu_numeric_finish(state, true)) return;
    if (animSettings.spaceMode==SPACE_MODE_3D) {
        if (point_in_rect(&state->sceneFilterRect,x,y)) {
            state->filteringScenes=true;
            SDL_StartTextInput();
            return;
        }
        if (point_in_rect(&state->sceneClearRect,x,y)) {
            state->sceneFilter[0]=0;
            state->revealScene=true;
            state->manifestScroll=0;
            return;
        }
    }
    SDL_Rect info_header = screenLayout.renderInfoRect;
    info_header.h = MENU_PANEL_CHROME_TITLE_BAND;
    if (point_in_rect(&info_header, x, y)) {
        state->renderInfoExpanded = !state->renderInfoExpanded;
        return;
    }
    for (int i = 0; i < MENU_SCROLL_COUNT; ++i)
        if (menu_scroll_event(&state->scrolls[i], event)) return;
    if (ray_tracing_menu_pane_host_begin_splitter_drag(&state->menuPaneHost,
                                                       (float)event->button.x,
                                                       (float)event->button.y)) {
        state->draggingSlider = false;
        state->selectedSlider = NULL;
        return;
    }

    {
        int workspace_tab = menu_workspace_tab_at_point(&screenLayout.workspace, x, y);
        if (workspace_tab >= 0) {
            (void)menu_workspace_host_select(&state->menuWorkspaceHost,
                                             (MenuWorkspaceModule)workspace_tab);
            animSettings.menuWorkspaceModule =
                (int)state->menuWorkspaceHost.active_module;
            state->draggingSlider = false;
            state->selectedSlider = NULL;
            return;
        }
    }
    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER &&
        handle_slider_click(event, &buttons.rendererControlSliders, state)) {
        return;
    }
    if (handle_slider_click(event, &layout, state)) {
        return;
    }

    if (!state->volumeDropdownOpen && scene_manifest_list_visible(state)) {
        if (point_in_rect(&state->manifestPanelRect, x, y)) {

            if (state->manifestOptionCount > 0 && point_in_rect(&state->manifestListRect, x, y)) {
                int relativeY = y - state->manifestListRect.y + (int)state->manifestScroll;
                int visible_indices[SDL_MENU_MAX_MANIFEST_OPTIONS];
                int visible_count = 0;
                int row_idx = 0;
                int idx = -1;
                for (int i = 0; i < (int)state->manifestOptionCount; ++i) {
                    if (menu_state_manifest_option_visible(state, &state->manifestOptions[i])) {
                        visible_indices[visible_count++] = i;
                    }
                }
                row_idx = relativeY / (state->manifestItemHeight > 0 ? state->manifestItemHeight : SDL_MENU_MANIFEST_ITEM_HEIGHT);
                if (row_idx >= 0 && row_idx < visible_count) {
                    idx = visible_indices[row_idx];
                }
                if (idx >= 0 && idx < (int)state->manifestOptionCount) {
                    int source = animation_config_scene_source_clamp(state->manifestOptions[idx].source);
                    bool ok = AnimationSelectSceneSource(source,
                                                         state->manifestOptions[idx].path,
                                                         false);
                    if (ok) {
                        animSettings.reviewOpaque3D = false;
                        menu_apply_mesh_normal_default();
                        scene_source_ui_format_scene_select_status(source,
                                                                   state->manifestOptions[idx].path,
                                                                   state->statusLabel,
                                                                   sizeof(state->statusLabel));
                        SaveAnimationConfig();
                        state->statusColor = (SDL_Color){140, 220, 200, 255};
                    } else {
                        strncpy(state->statusLabel, "Scene selection failed", sizeof(state->statusLabel) - 1);
                        state->statusColor = (SDL_Color){240, 120, 120, 255};
                    }
                    state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
                    state->statusExpireMs = SDL_GetTicks() + 1800;
                    menu_state_sync_from_anim(state);
                    return;
                }
            }
            return;
        }
    }
    if (state->volumeDropdownOpen) {
        if (point_in_rect(&state->volumePanelRect, x, y)) {

            if (state->volumeOptionCount > 0 && point_in_rect(&state->volumeListRect, x, y)) {
                int relativeY = y - state->volumeListRect.y + (int)state->volumeScroll;
                int idx = relativeY / SDL_MENU_MANIFEST_ITEM_HEIGHT;
                if (idx >= 0 && idx < (int)state->volumeOptionCount) {
                    int kind = animation_config_volume_source_kind_clamp(state->volumeOptions[idx].kind);
                    bool ok = AnimationSelectVolumeSource(kind,
                                                          state->volumeOptions[idx].path,
                                                          true);
                    if (ok) {
                        volume_source_ui_format_attach_status(kind,
                                                              state->volumeOptions[idx].path,
                                                              true,
                                                              state->statusLabel,
                                                              sizeof(state->statusLabel));
                        menu_state_set_volume_load_enabled(state, false);
                        menu_settings_lifecycle_commit(state, "menu_volume_attach", true);
                        state->statusColor = (SDL_Color){140, 220, 200, 255};
                    } else {
                        strncpy(state->statusLabel, "Volume attach failed", sizeof(state->statusLabel) - 1);
                        state->statusColor = (SDL_Color){240, 120, 120, 255};
                    }
                    state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
                    state->statusExpireMs = SDL_GetTicks() + 1800;
                    menu_state_sync_from_anim(state);
                    return;
                }
            }
            return;
        }
    }

    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER &&
        point_in_rect(&buttons.rendererLightingTabRect, x, y)) {
        state->rendererControlsTab = MENU_RENDERER_CONTROLS_LIGHTING;
        state->draggingSlider = false;
        state->selectedSlider = NULL;
        return;
    }
    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER &&
        point_in_rect(&buttons.rendererPerformanceTabRect, x, y)) {
        state->rendererControlsTab = MENU_RENDERER_CONTROLS_PERFORMANCE;
        state->draggingSlider = false;
        state->selectedSlider = NULL;
        return;
    }
    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER &&
        point_in_rect(&buttons.rendererCausticsTabRect, x, y)) {
        state->rendererControlsTab = MENU_RENDERER_CONTROLS_CAUSTICS;
        state->draggingSlider = false;
        state->selectedSlider = NULL;
        return;
    }

    if (point_in_rect(&buttons.loadSceneRect, x, y)) {
        if (state->volumeDropdownOpen) {
            state->volumeOptionCount = 0;
            menu_state_refresh_volume_options(state);
            state->volumeScroll = 0;
            return;
        }
        if (animation_config_space_mode_clamp(animSettings.spaceMode) == SPACE_MODE_3D) {
            menu_state_refresh_manifest_options(state);
            state->manifestScroll = 0.0f;
            state->scrolls[MENU_SCROLL_SCENE].dragging = false;
            return;
        }
        menu_state_set_load_scene_enabled(state, !state->manifestDropdownOpen);
        return;
    }
    if (menu_scene_metadata_waiting() &&
        (point_in_rect(&buttons.attachVolumeRect,x,y) || point_in_rect(&buttons.volumeToggleRect,x,y) ||
         point_in_rect(&buttons.volumeClearRect,x,y) || point_in_rect(&buttons.sceneEditorRect,x,y) ||
         point_in_rect(&buttons.previewRect,x,y))) {
        snprintf(state->statusLabel,sizeof(state->statusLabel),"Waiting for scene access. Check folder permissions.");
        state->statusColor=(SDL_Color){255,196,96,255};
        state->statusExpireMs=SDL_GetTicks()+5000;
        return;
    }
    SceneAtmosphereAttachment saved_atmosphere;
    if (volume_source_ui_read_scene_attachment(&saved_atmosphere) &&
        (point_in_rect(&buttons.attachVolumeRect,x,y) || point_in_rect(&buttons.volumeToggleRect,x,y) ||
         point_in_rect(&buttons.volumeClearRect,x,y))) {
        if (point_in_rect(&buttons.volumeClearRect,x,y)) {
            state->activeView = MENU_VIEW_SCENE_EDITOR;
            return;
        }
        snprintf(state->statusLabel,sizeof(state->statusLabel),"Scene atmosphere owns this volume. Edit or remove it in Environment.");
        state->statusColor=(SDL_Color){160,210,255,255};state->statusExpireMs=SDL_GetTicks()+5000;
        return;
    }
    if (buttons.attachVolumeRect.w > 0 && point_in_rect(&buttons.attachVolumeRect, x, y)) {
        state->filteringScenes = false;
        SDL_StopTextInput();
        menu_state_set_volume_load_enabled(state, !state->volumeDropdownOpen);
        state->sharedControls.geometry_dirty = true;
        return;
    }
    if (buttons.volumeToggleRect.w > 0 && point_in_rect(&buttons.volumeToggleRect, x, y)) {
        if (animSettings.volumeSourcePath[0] &&
            animation_config_volume_source_kind_clamp(animSettings.volumeSourceKind) != VOLUME_SOURCE_NONE) {
            animSettings.volumeInteractionEnabled = !animSettings.volumeInteractionEnabled;
            menu_state_sync_from_anim(state);
            snprintf(state->statusLabel,
                     sizeof(state->statusLabel),
                     "Volume: %s",
                     animSettings.volumeInteractionEnabled ? "ON" : "OFF");
            state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
            state->statusColor = (SDL_Color){160, 210, 255, 255};
            state->statusExpireMs = SDL_GetTicks() + 1800;
            menu_settings_lifecycle_commit(state, "menu_volume_toggle", true);
        } else {
            menu_state_set_volume_load_enabled(state, true);
            strncpy(state->statusLabel, "Choose a volume from the library", sizeof(state->statusLabel) - 1);
            state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
            state->statusColor = (SDL_Color){240, 180, 120, 255};
            state->statusExpireMs = SDL_GetTicks() + 1800;
        }
        return;
    }
    if (buttons.volumeClearRect.w > 0 && point_in_rect(&buttons.volumeClearRect, x, y)) {
        menu_state_set_volume_load_enabled(state, false);
        AnimationClearVolumeSource();
        menu_state_sync_from_anim(state);
        menu_state_refresh_volume_options(state);
        strncpy(state->statusLabel, "Volume cleared", sizeof(state->statusLabel) - 1);
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){200, 180, 120, 255};
        state->statusExpireMs = SDL_GetTicks() + 1800;
        menu_settings_lifecycle_commit(state, "menu_volume_clear", true);
        return;
    }

    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_OUTPUT &&
        menu_batch_panel_handle_click(event, renderer, *font, state, &batchLayout)) {
        return;
    }

    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RUN &&
        menu_resume_panel_handle_click(event, state, &resumeLayout)) {
        return;
    }

    if (point_in_rect(&buttons.inputRootFolderRect, x, y)) {
        (void)menu_input_begin_folder_picker(state,
                                             MENU_FOLDER_PICKER_INPUT_ROOT,
                                             "Choose optiC Input Root",
                                             animSettings.inputRoot);
        return;
    }
    if (point_in_rect(&buttons.inputRootEditRect, x, y) || point_in_rect(&buttons.inputRootValueRect, x, y)) {
        begin_input_root_edit(state);
        return;
    }
    if (point_in_rect(&buttons.inputRootApplyRect, x, y)) {
        if (state->editingInputRoot) {
            if (!finish_root_edit(state, true)) return;
        } else {
            apply_input_root(state, animSettings.inputRoot);
        }
        return;
    }
    if (point_in_rect(&buttons.meshAssetRootFolderRect, x, y)) {
        (void)menu_input_begin_folder_picker(state,
                                             MENU_FOLDER_PICKER_MESH_ASSET_ROOT,
                                             "Choose optiC Mesh Asset Root",
                                             animSettings.meshAssetRoot);
        return;
    }
    if (point_in_rect(&buttons.meshAssetRootEditRect, x, y) ||
        point_in_rect(&buttons.meshAssetRootValueRect, x, y)) {
        begin_mesh_asset_root_edit(state);
        return;
    }
    if (point_in_rect(&buttons.meshAssetRootApplyRect, x, y)) {
        if (state->editingMeshAssetRoot) {
            if (!finish_root_edit(state, true)) return;
        } else {
            apply_mesh_asset_root(state, animSettings.meshAssetRoot);
        }
        return;
    }
    if (point_in_rect(&buttons.meshImportNormalPolicyRect, x, y)) {
        if (animSettings.meshImportNormalMode == RAY_TRACING_MESH_IMPORT_NORMAL_MODE_NONE) {
            animSettings.meshImportNormalMode = RAY_TRACING_MESH_IMPORT_NORMAL_MODE_SMOOTH;
        } else if (animSettings.meshImportNormalMode == RAY_TRACING_MESH_IMPORT_NORMAL_MODE_SMOOTH) {
            animSettings.meshImportNormalMode = RAY_TRACING_MESH_IMPORT_NORMAL_MODE_CREASE_AWARE;
        } else {
            animSettings.meshImportNormalMode = RAY_TRACING_MESH_IMPORT_NORMAL_MODE_NONE;
        }
        menu_apply_mesh_normal_default();
        menu_settings_lifecycle_commit(state, "menu_mesh_normal_policy", true);
        snprintf(state->statusLabel,
                 sizeof(state->statusLabel),
                 "Mesh normals · %s for rendering and imports",
                 ray_tracing_mesh_import_normal_mode_name(animSettings.meshImportNormalMode));
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){160, 210, 255, 255};
        state->statusExpireMs = SDL_GetTicks() + 2400;
        return;
    }

    if (point_in_rect(&buttons.interactiveRect, x, y)) {
        animSettings.interactiveMode = true;
        animSettings.deepRenderMode = false;
        menu_settings_lifecycle_commit(state, "menu_interactive_mode", false);
        return;
    }

    if (point_in_rect(&buttons.deepRenderRect, x, y)) {
        animSettings.deepRenderMode = true;
        animSettings.interactiveMode = false;
        menu_settings_lifecycle_commit(state, "menu_deep_render_mode", false);
        return;
    }

    if (animSettings.deepRenderMode) {
        if (point_in_rect(&buttons.bounceRect, x, y)) {
            animSettings.bounceMode = !animSettings.bounceMode;
            menu_settings_lifecycle_commit(state, "menu_bounce_mode", false);
            return;
        }

        if (point_in_rect(&buttons.asyncDeepRenderRect, x, y)) {
            if (animation_config_space_mode_clamp(animSettings.spaceMode)==SPACE_MODE_3D) {
                snprintf(state->statusLabel,sizeof(state->statusLabel),"Responsive rendering is automatic for supported static 3D scenes.");
                state->statusColor=(SDL_Color){160,210,255,255};state->statusExpireMs=SDL_GetTicks()+4000;
                return;
            }
            animSettings.asyncDeepRender = !animSettings.asyncDeepRender;
            menu_settings_lifecycle_commit(state, "menu_async_render", false);
            return;
        }

        if (point_in_rect(&buttons.autoMp4Rect, x, y)) {
            animSettings.autoMP4 = !animSettings.autoMP4;
            menu_settings_lifecycle_commit(state, "menu_auto_mp4", false);
            return;
        }

        if (point_in_rect(&buttons.sceneEditorRect, x, y)) {
            menu_setup_begin();
            state->activeView = MENU_VIEW_SCENE_EDITOR;
            return;
        }


    }

    if (point_in_rect(&buttons.spaceModeRect, x, y)) {
        const char* mode_status = NULL;
        menu_setup_begin();
        animSettings.spaceMode = (animSettings.spaceMode == SPACE_MODE_3D)
                                     ? SPACE_MODE_2D
                                     : SPACE_MODE_3D;
        menu_state_sync_from_anim(state);
        menu_state_refresh_manifest_options(state);
        menu_state_refresh_volume_options(state);
        if (state->manifestDropdownOpen) {
            state->manifestScroll = 0.0f;
            state->scrolls[MENU_SCROLL_SCENE].dragging = false;
        }
        if (animSettings.spaceMode != SPACE_MODE_3D) {
            state->volumeDropdownOpen = false;
        }
        if (state->volumeDropdownOpen) {
            state->volumeScroll = 0.0f;
            state->scrolls[MENU_SCROLL_VOLUME].dragging = false;
        }
        mode_status = EditorModeRouter_SpaceButtonLabel();
        snprintf(state->statusLabel,
                 sizeof(state->statusLabel),
                 "%s",
                 mode_status);
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){255, 220, 140, 255};
        state->statusExpireMs = SDL_GetTicks() + 2200;
        printf("Space Mode Toggled: %s\n", menu_space_mode_button_label());
        menu_settings_lifecycle_commit(state, "menu_space_mode", true);
        return;
    }

    if (point_in_rect(&buttons.causticModeRect, x, y)) {
        menu_caustic_product_select(
            &state->causticSettings,
            menu_caustic_product_next_mode(&state->causticSettings));
        menu_settings_lifecycle_commit(state, "menu_caustic_mode", true);
        return;
    }
    if (point_in_rect(&buttons.causticEngineRect, x, y)) {
        menu_caustic_product_select(
            &state->causticSettings,
            menu_caustic_product_mode(&state->causticSettings) ==
                    RUNTIME_CAUSTIC_PRODUCT_MODE_PHOTON_MAP
                ? RUNTIME_CAUSTIC_PRODUCT_MODE_REFERENCE_TRANSPORT
                : RUNTIME_CAUSTIC_PRODUCT_MODE_PHOTON_MAP);
        menu_settings_lifecycle_commit(state, "menu_caustic_engine", true);
        return;
    }
    if (point_in_rect(&buttons.causticSurfaceRect, x, y)) {
        state->causticSettings.surfaceCacheEnabled =
            !state->causticSettings.surfaceCacheEnabled;
        menu_settings_lifecycle_commit(state, "menu_caustic_surface_cache", true);
        return;
    }
    if (point_in_rect(&buttons.causticVolumeRect, x, y)) {
        state->causticSettings.volumeCacheEnabled =
            !state->causticSettings.volumeCacheEnabled;
        menu_settings_lifecycle_commit(state, "menu_caustic_volume_cache", true);
        return;
    }
    if (point_in_rect(&buttons.causticDebugSummaryRect, x, y)) {
        state->causticSettings.debugSummaryEnabled =
            !state->causticSettings.debugSummaryEnabled;
        menu_settings_lifecycle_commit(state, "menu_caustic_debug_summary", false);
        return;
    }
    if (point_in_rect(&buttons.causticDebugExportRect, x, y)) {
        state->causticSettings.debugExportEnabled =
            !state->causticSettings.debugExportEnabled;
        menu_settings_lifecycle_commit(state, "menu_caustic_debug_export", false);
        return;
    }

    if (point_in_rect(&buttons.falloffRect, x, y)) {
        animSettings.forwardFalloffMode = (animSettings.forwardFalloffMode + 1) % 3;
        menu_settings_lifecycle_commit(state, "menu_falloff_mode", true);
        return;
    }

    if (point_in_rect(&buttons.tileRect, x, y)) {
        animSettings.useTiledRenderer = !animSettings.useTiledRenderer;
        menu_settings_lifecycle_commit(state, "menu_tiled_renderer", true);
        return;
    }
    if (point_in_rect(&buttons.tilePreviewRect, x, y)) {
        animSettings.tilePreviewEnabled = !animSettings.tilePreviewEnabled;
        menu_settings_lifecycle_commit(state, "menu_tile_preview", true);
        return;
    }
    if (buttons.denoiseRect.w > 0 && point_in_rect(&buttons.denoiseRect, x, y)) {
        if (animSettings.temporalFrames3D <= 1) return;
        animSettings.disneyDenoiseEnabled = !animSettings.disneyDenoiseEnabled;
        snprintf(state->statusLabel,
                 sizeof(state->statusLabel),
                 "Disney Denoise: %s",
                 animSettings.disneyDenoiseEnabled ? "ON" : "OFF");
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){160, 210, 255, 255};
        state->statusExpireMs = SDL_GetTicks() + 1800;
        menu_settings_lifecycle_commit(state, "menu_disney_denoise", true);
        return;
    }
    if (point_in_rect(&buttons.topFillRect, x, y)) {
        const int next_mode =
            (animation_config_environment_light_mode_clamp(animSettings.environmentLightMode) + 1) %
            (ENVIRONMENT_LIGHT_MODE_AMBIENT + 1);
        (void)menu_environment_settings_set_light_mode(next_mode);
        SaveAnimationConfig();
        snprintf(state->statusLabel,
                 sizeof(state->statusLabel),
                 "Env Light: %s",
                 (animSettings.environmentLightMode == ENVIRONMENT_LIGHT_MODE_TOP_FILL)
                     ? "Top Fill"
                     : ((animSettings.environmentLightMode == ENVIRONMENT_LIGHT_MODE_AMBIENT)
                            ? "Ambient"
                            : "Off"));
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){160, 210, 255, 255};
        state->statusExpireMs = SDL_GetTicks() + 1800;
        menu_settings_lifecycle_commit(state, "menu_upscale_mode", true);
        return;
    }
    if (point_in_rect(&buttons.environmentPresetRect, x, y)) {
        const char* preset_label = "Sky";
        const int next_preset =
            (animation_config_environment_preset_clamp(animSettings.environmentPreset) + 1) %
            (ENVIRONMENT_PRESET_WARM_SKY + 1);
        (void)menu_environment_settings_set_preset(next_preset);
        SaveAnimationConfig();
        if (animSettings.environmentPreset == ENVIRONMENT_PRESET_NEUTRAL) {
            preset_label = "Neutral";
        } else if (animSettings.environmentPreset == ENVIRONMENT_PRESET_WARM_SKY) {
            preset_label = "Warm";
        }
        snprintf(state->statusLabel,
                 sizeof(state->statusLabel),
                 "Env Preset: %s",
                 preset_label);
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){160, 210, 255, 255};
        state->statusExpireMs = SDL_GetTicks() + 1800;
        return;
    }
    if (point_in_rect(&buttons.environmentBackgroundModeRect, x, y)) {
        const bool automatic = !animSettings.environmentBackgroundBrightnessAuto;
        (void)menu_environment_settings_set_background_auto(
            automatic,
            state->environmentBackgroundBrightnessSliderValue / 100.0);
        menu_state_sync_from_anim(state);
        SaveAnimationConfig();
        snprintf(state->statusLabel,
                 sizeof(state->statusLabel),
                 "Background: %s",
                 animSettings.environmentBackgroundBrightnessAuto ? "Auto" : "Custom");
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){160, 210, 255, 255};
        state->statusExpireMs = SDL_GetTicks() + 1800;
        return;
    }
    if (point_in_rect(&buttons.upscaleModeRect, x, y)) {
        if (animSettings.upscaleMode3D < RUNTIME_3D_UPSCALE_MODE_MIN ||
            animSettings.upscaleMode3D > RUNTIME_3D_UPSCALE_MODE_MAX) {
            animSettings.upscaleMode3D = RUNTIME_3D_UPSCALE_MODE_DEFAULT;
        } else {
            animSettings.upscaleMode3D =
                (animSettings.upscaleMode3D + 1) % (RUNTIME_3D_UPSCALE_MODE_MAX + 1);
        }
        snprintf(state->statusLabel,
                 sizeof(state->statusLabel),
                 "Upscale: %s",
                 (animSettings.upscaleMode3D == RUNTIME_3D_UPSCALE_MODE_NEAREST)
                     ? "Nearest"
                     : (animSettings.upscaleMode3D == RUNTIME_3D_UPSCALE_MODE_BILINEAR)
                           ? "Bilinear"
                           : "OFF");
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){160, 210, 255, 255};
        state->statusExpireMs = SDL_GetTicks() + 1800;
        return;
    }

    if (buttons.showLightHeight && point_in_rect(&buttons.lightHeightRect, x, y)) {
        double options[] = {2.0, 4.0, 6.0, 8.0, 10.0, 12.0, 16.0, 20.0};
        int count = (int)(sizeof(options) / sizeof(options[0]));
        int idx = 0;
        double current = animSettings.lightHeight;
        for (int i = 0; i < count; i++) {
            if (fabs(options[i] - current) < 1e-3) { idx = i; break; }
            if (options[i] > current) { idx = i; break; }
            idx = i;
        }
        idx = (idx + 1) % count;
        animSettings.lightHeight = options[idx];
        menu_settings_lifecycle_commit(state, "menu_light_height", true);
        return;
    }

    if (point_in_rect(&buttons.integratorRect, x, y)) {
        animSettings.reviewOpaque3D = false;
        RayTracingIntegratorCatalog_CycleActiveSelection(&animSettings);
        menu_state_sync_from_anim(state);
        menu_settings_lifecycle_commit(state, "menu_integrator", true);
        return;
    }

    if (buttons.showPathToggles) {
        if (point_in_rect(&buttons.pathRouletteRect, x, y)) {
            animSettings.pathRussianRoulette = !animSettings.pathRussianRoulette;
            menu_settings_lifecycle_commit(state, "menu_path_roulette", true);
            return;
        }
        if (point_in_rect(&buttons.pathBsdfRect, x, y)) {
            animSettings.bsdfModel = (animSettings.bsdfModel == 0) ? 1 : 0;
            menu_state_sync_from_anim(state);
            menu_settings_lifecycle_commit(state, "menu_bsdf_model", true);
            return;
        }
    }

    if (point_in_rect(&buttons.saveRect, x, y)) {
        if (path_edit_active(state)) {
            if (!finish_root_edit(state, true)) return;
        }
        if (state->editingStartFrame) {
            finish_start_frame_edit(state, true);
        }
        menu_state_apply_effective_render_recipe(state);
        bool saved = SaveAllSettingsChecked();
        strncpy(state->statusLabel, saved ? "Saved" : "Save failed; changes remain in memory. Retry Save.", sizeof(state->statusLabel) - 1);
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = saved ? (SDL_Color){120, 220, 120, 255} : (SDL_Color){255, 110, 90, 255};
        state->statusExpireMs = SDL_GetTicks() + (saved ? 2000 : 8000);
    }

    if (point_in_rect(&buttons.restoreRect, x, y)) {
        menu_state_reset_defaults(state);
        (void)refreshActiveFontFromAnimationConfig();
        menu_state_reload_font(font);
        menu_settings_lifecycle_commit(state, "menu_restore_defaults", false);
        strncpy(state->statusLabel, "Restored", sizeof(state->statusLabel) - 1);
        state->statusLabel[sizeof(state->statusLabel) - 1] = '\0';
        state->statusColor = (SDL_Color){200, 180, 120, 255};
        state->statusExpireMs = SDL_GetTicks() + 2000;
    }

    if (point_in_rect(&buttons.previewRect,x,y) || point_in_rect(&buttons.startRect,x,y))
        menu_setup_launch(state,running,menuExitedNormally,point_in_rect(&buttons.previewRect,x,y));
}

void menu_setup_launch(MenuRuntimeState *state,bool *running,bool *menuExitedNormally,bool preview) {
    if (preview) {
        if (path_edit_active(state)) {
            if (!finish_root_edit(state, true)) return;
        }
        if (state->editingStartFrame) {
            finish_start_frame_edit(state, true);
        }
        menu_state_sync_from_anim(state);
        menu_state_apply_effective_render_recipe(state);
        animSettings.previewMode = false;
        SaveAllSettings();
        SceneEditorSessionRequestPreviewOnBegin();
        animSettings.reviewOpaque3D = false;
        state->activeView = MENU_VIEW_SCENE_EDITOR;
        return;
    }

    {
        if (animSettings.deepRenderMode && animSettings.frameLimit == 0) {
            snprintf(state->statusLabel, sizeof(state->statusLabel),
                     "Frame Limit is 0; increase it to render");
            state->statusColor = (SDL_Color){255, 196, 96, 255};
            state->statusExpireMs = SDL_GetTicks() + 4000;
            return;
        }
        if (path_edit_active(state)) {
            if (!finish_root_edit(state, true)) return;
        }
        if (state->editingStartFrame) {
            finish_start_frame_edit(state, true);
        }
        menu_state_sync_from_anim(state);
        menu_state_apply_effective_render_recipe(state);
        if (animation_config_space_mode_clamp(animSettings.spaceMode)==SPACE_MODE_3D && animSettings.deepRenderMode)
            animSettings.asyncDeepRender = true;
        char problem[1536] = {0};
        animSettings.previewMode = false;
        if (!MenuValidateRenderStart(problem,sizeof(problem)) || !SaveAllSettingsChecked()) {
            if (!problem[0]) snprintf(problem,sizeof(problem),"Could not save settings. Check the runtime folder permissions and retry.");
            fprintf(stderr,"[menu] Start refused: %s\n",problem);
            snprintf(state->statusLabel,sizeof(state->statusLabel),"Start failed: %.72s",problem);
            state->statusColor = (SDL_Color){255,110,90,255};
            state->statusExpireMs = SDL_GetTicks()+12000;
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"optiC — Cannot start",problem,NULL);
            return;
        }
        AnimationPreserveCurrentEnvironmentOnNextInit();
        if (animSettings.spaceMode == SPACE_MODE_3D)
            fprintf(stderr, "[menu] mesh normal mode=%d crease=%.1f external_volume=%d\n",
                    animSettings.reviewNormals3D, animSettings.reviewCrease3D, animSettings.volumeInteractionEnabled);
        printf("[Menu] Start pressed: spaceMode=%d integrator2D=%d integrator3D=%d falloffMode=%d decay=%.2f softness=%.2f intensity=%.2f\n",
               animSettings.spaceMode,
               animSettings.integratorMode,
               animSettings.integratorMode3D,
               animSettings.forwardFalloffMode,
               animSettings.forwardDecay,
               animSettings.lightDecaySoftness,
               animSettings.lightIntensity);
        *menuExitedNormally = true;
        *running = false;
    }
}
