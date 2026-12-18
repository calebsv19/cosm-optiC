#include "menu_setup.h"
#include "menu_scene_metadata.h"
#include "ui/menu_numeric_controls.h"
#include "ui/sdl_menu.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "app/animation.h"
#include "app/data_paths.h"
#include "app/ray_tracing_build_identity.h"
#include "app/scene_loop_diag.h"
#include "app/scene_loop_policy.h"
#include "app/starter_scene_startup.h"
#include "config/config_manager.h"
#include "editor/material_editor_face_preview.h"
#include "editor/scene_editor.h"
#include "editor/material_editor_authored_texture_binding.h"
#include "editor/scene_editor_surface_material_panel.h"
#include "editor/scene_editor_transform_panel.h"
#include "engine/Render/render_font.h"
#include "engine/Render/render_pipeline.h"
#include "render/font_runtime.h"
#include "render/text_draw.h"
#include "render/text_font_cache.h"
#include "render/vk_shared_device.h"
#include "ui/shared_theme_font_adapter.h"
#include "ui/menu_shared_controls.h"
#include "ui/menu_batch_panel.h"
#include "ui/menu_path_edit.h"
#include "ui/menu/workspace_authoring/ray_tracing_workspace_authoring_overlay.h"
#include "ui/menu/workspace_authoring/ray_tracing_workspace_authoring_host.h"
#include "ui/sdl_menu_input.h"
#include "ui/sdl_menu_render.h"
#include "ui/menu_settings_lifecycle.h"
#include "ui/sdl_menu_state.h"

#if defined(__linux__)
#define MENU_WIDTH 1024
#define MENU_HEIGHT 700
#define MENU_MIN_WIDTH 960
#define MENU_MIN_HEIGHT 640
#else
#define MENU_WIDTH 1200
#define MENU_HEIGHT 900
#define MENU_MIN_WIDTH 1080
#define MENU_MIN_HEIGHT 760
#endif
#define MENU_IDLE_HEARTBEAT_MS 250u

#if USE_VULKAN
static VkRenderer g_menu_renderer_storage;
#endif

typedef struct MenuAuthoringSceneEditorDrawContext {
    TTF_Font* font;
    RayTracingWorkspaceAuthoringHostState* host;
} MenuAuthoringSceneEditorDrawContext;

static void menu_sync_authoring_canvas_panel(
    RayTracingWorkspaceAuthoringHostState* host) {
    SceneEditorPaneLayout layout;
    SDL_Rect panel;
    if (!host || !SceneEditorGetPaneLayout(&layout)) return;
    panel = layout.center_pane_rect;
    panel.x += 10;
    panel.y += 10;
    panel.w -= 20;
    panel.h -= 20;
    if (panel.w < 0) panel.w = 0;
    if (panel.h < 0) panel.h = 0;
    ray_tracing_workspace_authoring_host_set_canvas_panel(host, &panel);
}

static void menu_authoring_scene_editor_post_draw(SceneEditor* editor,
                                                  SDL_Renderer* renderer,
                                                  void* context) {
    MenuAuthoringSceneEditorDrawContext* draw_context =
        (MenuAuthoringSceneEditorDrawContext*)context;
    SceneEditorPaneLayout pane_layout;
    SceneEditorPaneLayout* pane_layout_ptr = NULL;
    int width = 0;
    int height = 0;

    if (!editor || !editor->window || !renderer || !draw_context || !draw_context->host) {
        return;
    }
    SDL_GetWindowSize(editor->window, &width, &height);
    ray_tracing_workspace_authoring_host_set_viewport(draw_context->host, width, height);
    menu_sync_authoring_canvas_panel(draw_context->host);
    if (SceneEditorGetPaneLayout(&pane_layout)) {
        pane_layout_ptr = &pane_layout;
    }
    ray_tracing_workspace_authoring_overlay_draw(renderer,
                                                 draw_context->font,
                                                 draw_context->host,
                                                 width,
                                                 height,
                                                 pane_layout_ptr);
}

static void menu_refresh_render_context(SDL_Window* window, SDL_Renderer* renderer) {
    int window_width = MENU_WIDTH;
    int window_height = MENU_HEIGHT;

    if (!window || !renderer) {
        return;
    }
    SDL_GetWindowSize(window, &window_width, &window_height);
    if (window_width <= 0) {
        window_width = MENU_WIDTH;
    }
    if (window_height <= 0) {
        window_height = MENU_HEIGHT;
    }
    setRenderContext(renderer, window, window_width, window_height);
}

static bool initialize_menu(SDL_Window** window,
                            SDL_Renderer** renderer,
                            TTF_Font** font,
                            MenuRuntimeState* state) {
    RayTracingStarterSceneStartup starter_scene_startup;
    char program_root[PATH_MAX] = {0};
    char runtime_config_path[PATH_MAX] = {0};
    char starter_scene_error[256] = {0};
    char window_title[192] = {0};
    struct stat runtime_config_info;
    bool has_persisted_animation_config = false;
    bool open_starter_scene_editor = false;

    if (!window || !renderer || !font || !state) return false;

    ray_tracing_shared_theme_load_persisted();
    ray_tracing_shared_font_load_persisted();

    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        printf("SDL Initialization Failed: %s\n", SDL_GetError());
        return false;
    }

    if (!ray_tracing_font_runtime_init()) {
        printf("TTF Initialization Failed: %s\n", TTF_GetError());
        SDL_Quit();
        return false;
    }

    ray_tracing_build_identity_format_window_title(
        window_title, sizeof(window_title), "RayTracing Menu");
    *window = SDL_CreateWindow(window_title,
                               SDL_WINDOWPOS_CENTERED,
                               SDL_WINDOWPOS_CENTERED,
                               MENU_WIDTH,
                               MENU_HEIGHT,
                               SDL_WINDOW_SHOWN | SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE |
                                   SDL_WINDOW_ALLOW_HIGHDPI);
    if (!*window) {
        printf("Window Creation Failed: %s\n", SDL_GetError());
        ray_tracing_font_runtime_shutdown();
        SDL_Quit();
        return false;
    }
    SDL_SetWindowMinimumSize(*window, MENU_MIN_WIDTH, MENU_MIN_HEIGHT);

#if USE_VULKAN
    VkRendererConfig cfg;
    vk_renderer_config_set_defaults(&cfg);
    cfg.enable_validation = SDL_FALSE;
    cfg.clear_color[0] = 0.0f;
    cfg.clear_color[1] = 0.0f;
    cfg.clear_color[2] = 0.0f;
    cfg.clear_color[3] = 1.0f;

    if (!vk_shared_device_init(*window, &cfg)) {
        printf("vk_shared_device_init failed.\n");
        SDL_DestroyWindow(*window);
        ray_tracing_font_runtime_shutdown();
        SDL_Quit();
        return false;
    }

    VkRendererDevice* shared_device = vk_shared_device_get();
    if (!shared_device) {
        printf("vk_shared_device_get failed.\n");
        SDL_DestroyWindow(*window);
        ray_tracing_font_runtime_shutdown();
        SDL_Quit();
        return false;
    }

    VkResult init = vk_renderer_init_with_device(&g_menu_renderer_storage, shared_device, *window, &cfg);
    if (init != VK_SUCCESS) {
        printf("vk_renderer_init failed: %d\n", init);
        SDL_DestroyWindow(*window);
        ray_tracing_font_runtime_shutdown();
        SDL_Quit();
        return false;
    }
    *renderer = (SDL_Renderer*)&g_menu_renderer_storage;
    vk_renderer_set_logical_size((VkRenderer*)*renderer, (float)MENU_WIDTH, (float)MENU_HEIGHT);
#else
    *renderer = SDL_CreateRenderer(*window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!*renderer) {
        printf("Renderer Creation Failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(*window);
        ray_tracing_font_runtime_shutdown();
        SDL_Quit();
        return false;
    }
#endif

    if (ray_tracing_find_program_root(program_root, sizeof(program_root)) &&
        snprintf(runtime_config_path,
                 sizeof(runtime_config_path),
                 "%s/data/runtime/animation_config.json",
                 program_root) < (int)sizeof(runtime_config_path)) {
        has_persisted_animation_config =
            stat(runtime_config_path, &runtime_config_info) == 0 &&
            S_ISREG(runtime_config_info.st_mode);
    }

    LoadAnimationConfig();
    LoadSceneConfig();
    if (program_root[0] &&
        ray_tracing_starter_scene_startup_evaluate(program_root,
                                                   has_persisted_animation_config,
                                                   animSettings.runtimeScenePath,
                                                   &starter_scene_startup,
                                                   starter_scene_error,
                                                   sizeof(starter_scene_error))) {
        if (starter_scene_startup.shouldActivate) {
            animSettings.spaceMode = (SpaceMode)starter_scene_startup.preferredSpaceMode;
            animSettings.editorMode = starter_scene_startup.preferredEditorMode;
            animSettings.sceneSource = SCENE_SOURCE_RUNTIME_SCENE;
            animSettings.useFluidScene = false;
            animSettings.fluidManifest[0] = '\0';
            (void)snprintf(animSettings.runtimeScenePath,
                           sizeof(animSettings.runtimeScenePath),
                           "%s",
                           starter_scene_startup.runtimeScenePath);
            SaveAnimationConfig();
            open_starter_scene_editor = starter_scene_startup.shouldOpenSceneEditor;
            printf("INFO: Activated starter scene profile: %s\n",
                   animSettings.runtimeScenePath);
        }
    } else if (program_root[0]) {
        fprintf(stderr,
                "WARN: Starter scene profile was not applied: %s\n",
                starter_scene_error[0] ? starter_scene_error : "unknown error");
    }
    ApplyAnimationWindowSizeOverride();
    animSettings.previewMode = false;

    menu_state_init(state);
    if (open_starter_scene_editor) {
        state->activeView = MENU_VIEW_SCENE_EDITOR;
    }
    menu_refresh_render_context(*window, *renderer);
    ray_tracing_font_runtime_attach_renderer(*renderer);

    *font = NULL;
    menu_state_reload_font(font);
    if (!*font) {
        printf("Font Loading Failed: %s\n", TTF_GetError());
        MaterialEditorFacePreviewDetachRenderer(*renderer);
#if USE_VULKAN
        vk_renderer_wait_idle((VkRenderer*)*renderer);
        vk_renderer_shutdown_surface((VkRenderer*)*renderer);
#else
        SDL_DestroyRenderer(*renderer);
#endif
        SDL_DestroyWindow(*window);
        ray_tracing_font_runtime_detach_renderer(*renderer);
        ray_tracing_font_runtime_shutdown();
        SDL_Quit();
        return false;
    }

    return true;
}

static void shutdown_menu(SDL_Window* window,
                          SDL_Renderer* renderer,
                          TTF_Font* font,
                          bool keep_running_engine) {
    (void)keep_running_engine;
    ray_tracing_font_runtime_detach_renderer(renderer);
    setRenderContext(NULL, NULL, 0, 0);

    if (renderer) {
        MaterialEditorFacePreviewDetachRenderer(renderer);
        ray_tracing_text_reset_renderer(renderer);
#if USE_VULKAN
        vk_renderer_wait_idle((VkRenderer*)renderer);
        vk_renderer_shutdown_surface((VkRenderer*)renderer);
#else
        SDL_DestroyRenderer(renderer);
#endif
    }
    if (window) {
        SDL_DestroyWindow(window);
    }
    (void)font;
    shutdownFontSystem();
#if USE_VULKAN
    vk_shared_device_shutdown();
#endif
    SDL_Quit();
}

static bool menu_event_is_host_window_close(SDL_Window* window, const SDL_Event* event) {
    Uint32 window_id = 0;
    if (!window || !event) return false;
    if (event->type != SDL_WINDOWEVENT || event->window.event != SDL_WINDOWEVENT_CLOSE) {
        return false;
    }
    window_id = SDL_GetWindowID(window);
    if (window_id == 0) return false;
    return event->window.windowID == window_id;
}

static uint32_t menu_elapsed_ms(uint64_t start, uint64_t end, uint64_t frequency) {
    uint64_t elapsed_ms = 0u;
    if (frequency == 0u || end < start) return 0u;
    elapsed_ms = ((end - start) * 1000u) / frequency;
    if (elapsed_ms > (uint64_t)UINT32_MAX) return UINT32_MAX;
    return (uint32_t)elapsed_ms;
}

static bool menu_state_interaction_active(const MenuRuntimeState* state) {
    if (!state) return false;
    return state->sharedControls.surface.interaction.pointer_owned ||
           state->sharedControls.surface.interaction.armed_key != KIT_UI_INTERACTION_KEY_NONE ||
           ray_tracing_menu_pane_host_splitter_drag_active(&state->menuPaneHost) ||
           state->numericEdit.active ||
           state->scrolls[MENU_SCROLL_SCENE].dragging ||
           state->scrolls[MENU_SCROLL_VOLUME].dragging ||
           state->scrolls[MENU_SCROLL_SETTINGS].dragging ||
           state->scrolls[MENU_SCROLL_CONTROLS].dragging ||
           state->draggingSlider ||
           state->editingBounce ||
           state->editingFrame ||
           state->editingStartFrame ||
           state->editingInputRoot ||
           state->editingMeshAssetRoot ||
           state->editingOutputRoot ||
           menu_batch_panel_edit_active(state);
}

static bool menu_workspace_authoring_apply_pending_visuals(
    TTF_Font** font,
    RayTracingWorkspaceAuthoringHostState* authoring_host) {
    bool dirty = false;
    if (!authoring_host) return false;
    if (authoring_host->font_theme_needs_font_reload) {
        if (font) {
            (void)menu_state_reload_font(font);
        }
        authoring_host->font_theme_needs_font_reload = 0u;
        dirty = true;
    }
    if (authoring_host->font_theme_needs_theme_apply) {
        authoring_host->font_theme_needs_theme_apply = 0u;
        dirty = true;
    }
    if (ray_tracing_workspace_authoring_host_consume_accepted_font_theme_changes(authoring_host)) {
        SaveAnimationConfig();
        ray_tracing_shared_theme_save_persisted();
        ray_tracing_shared_font_save_persisted();
        dirty = true;
    }
    return dirty;
}

static bool menu_process_event(SDL_Window* window,
                               SDL_Renderer* renderer,
                               TTF_Font** font,
                               MenuRuntimeState* menu_state,
                               SceneEditor* scene_editor,
                               bool* scene_editor_session_active,
                               RayTracingWorkspaceAuthoringHostState* authoring_host,
                               bool* running,
                               bool* menu_exited_normally,
                               const SDL_Event* event) {
    SDL_Event mutable_event;
    bool dirty = false;
    if (!window || !renderer || !font || !menu_state || !scene_editor || !authoring_host ||
        !scene_editor_session_active || !running || !menu_exited_normally || !event) {
        return false;
    }

    mutable_event = *event;
    if (menu_shared_controls_filter_window(menu_state,window,&mutable_event)) return true;
    {
        int authoring_width = 0;
        int authoring_height = 0;
        SDL_GetWindowSize(window, &authoring_width, &authoring_height);
        ray_tracing_workspace_authoring_host_set_viewport(authoring_host,
                                                          authoring_width,
                                                          authoring_height);
        menu_sync_authoring_canvas_panel(authoring_host);
    }
    if (mutable_event.type == SDL_QUIT ||
        menu_event_is_host_window_close(window, &mutable_event)) {
        *menu_exited_normally = false;
        *running = false;
        return false;
    }

    if (menu_state->filteringScenes) {
        if (mutable_event.type==SDL_TEXTINPUT) {
            size_t used=strlen(menu_state->sceneFilter), add=strlen(mutable_event.text.text);
            if (used+add<sizeof(menu_state->sceneFilter))
                memcpy(menu_state->sceneFilter+used,mutable_event.text.text,add+1);
            menu_state->manifestScroll=0;
            return true;
        }
        if (mutable_event.type==SDL_KEYDOWN) {
            SDL_Keycode key=mutable_event.key.keysym.sym;
            size_t n=strlen(menu_state->sceneFilter);
            if (key==SDLK_BACKSPACE && n) {
                do { --n; } while(n && ((unsigned char)menu_state->sceneFilter[n]&0xc0)==0x80);
                menu_state->sceneFilter[n]=0;
                menu_state->manifestScroll=0;
            }
            if (key==SDLK_ESCAPE) {
                menu_state->sceneFilter[0]=0;
                menu_state->revealScene=true;
            }
            if (key!=SDLK_ESCAPE && key!=SDLK_RETURN && key!=SDLK_KP_ENTER && key!=SDLK_TAB &&
                !(mutable_event.key.keysym.mod&(KMOD_CTRL|KMOD_GUI))) return true;
            menu_state->filteringScenes=false;
            SDL_StopTextInput();
            if (!(mutable_event.key.keysym.mod&(KMOD_CTRL|KMOD_GUI))) return true;
        }
        if (mutable_event.type==SDL_MOUSEBUTTONDOWN ||
            (mutable_event.type==SDL_WINDOWEVENT && mutable_event.window.event==SDL_WINDOWEVENT_FOCUS_LOST)) {
            menu_state->filteringScenes=false;
            SDL_StopTextInput();
        }
    }
    if (menu_state->activeView == MENU_VIEW_MAIN &&
        menu_setup_event(&mutable_event,font,menu_state,running,menu_exited_normally)) return true;
    if (menu_state->activeView == MENU_VIEW_MAIN && menu_state->numericEdit.active) {
        if (mutable_event.type == SDL_KEYDOWN) {
            (void)menu_numeric_key(menu_state, &mutable_event);
            return true;
        }
        if (mutable_event.type == SDL_TEXTINPUT) {
            (void)menu_numeric_insert(&menu_state->numericEdit, mutable_event.text.text);
            menu_state->numericEdit.blinkEpoch = SDL_GetTicks();
            return true;
        }
    }
    const bool legacy_text_edit = menu_state->activeView == MENU_VIEW_MAIN &&
        (menu_state->editingBounce || menu_state->editingFrame || menu_state->editingStartFrame ||
         menu_state->editingInputRoot || menu_state->editingMeshAssetRoot ||
         menu_state->editingOutputRoot || menu_batch_panel_edit_active(menu_state));
    if (legacy_text_edit && mutable_event.type == SDL_KEYDOWN) {
        menu_input_handle_key(&mutable_event, running, font, menu_state);
        return true;
    }
    if (!(legacy_text_edit && mutable_event.type == SDL_TEXTINPUT) &&
        ray_tracing_workspace_authoring_host_handle_sdl_event(
            authoring_host,
            &mutable_event,
            menu_state_interaction_active(menu_state))) {
        menu_shared_controls_cancel(menu_state);
        (void)menu_workspace_authoring_apply_pending_visuals(font, authoring_host);
        return true;
    }

    if (menu_state->activeView == MENU_VIEW_SCENE_EDITOR) {
        if (*scene_editor_session_active) {
            SceneEditorSessionHandleEvent(scene_editor, &mutable_event);
            dirty = true;
            if (SceneEditorSessionWantsExit(scene_editor)) {
                menu_state_refresh_manifest_options(menu_state);
                SceneEditorSessionEnd(scene_editor);
                *scene_editor_session_active = false;
                menu_state->activeView = MENU_VIEW_MAIN;
                (void)menu_state_reload_font(font);
            }
        }
        return dirty;
    }

    SDL_Event activation;
    if (menu_shared_controls_route(menu_state,&mutable_event,&activation)) {
        if (activation.type==SDL_MOUSEBUTTONDOWN) {
            menu_input_handle_mouse_click(&activation,running,menu_exited_normally,renderer,font,menu_state);
            menu_state->sharedControls.geometry_dirty=true;
            if (menu_state->activeView!=MENU_VIEW_MAIN) menu_shared_controls_cancel(menu_state);
        }
        return true;
    }

    switch (mutable_event.type) {
        case SDL_KEYDOWN:
            if (menu_state->sharedControls.surface.interaction.captured_id || menu_state->sharedControls.surface.interaction.key_owner_id)
                menu_shared_controls_cancel(menu_state);
            menu_input_handle_key(&mutable_event, running, font, menu_state);
            return true;
        case SDL_MOUSEBUTTONDOWN:
            menu_input_handle_mouse_click(&mutable_event,
                                          running,
                                          menu_exited_normally,
                                          renderer,
                                          font,
                                          menu_state);
            return true;
        case SDL_MOUSEBUTTONUP:
            if (mutable_event.button.button != SDL_BUTTON_LEFT) return false;
            for (int i = 0; i < MENU_SCROLL_COUNT; ++i)
                (void)menu_scroll_event(&menu_state->scrolls[i], &mutable_event);
            if (menu_state->draggingSlider && menu_state->selectedSlider) {
                menu_settings_lifecycle_commit_slider_release(
                    menu_state, menu_state->selectedSlider);
            } else if (ray_tracing_menu_pane_host_splitter_drag_active(
                           &menu_state->menuPaneHost)) {
                menu_settings_lifecycle_commit(
                    menu_state, "menu_pane_splitter_release", false);
            }
            ray_tracing_menu_pane_host_end_splitter_drag(&menu_state->menuPaneHost);
            menu_state->draggingSlider = false;
            menu_state->selectedSlider = NULL;
            return true;
        case SDL_MOUSEWHEEL:
            menu_input_handle_mouse_wheel(&mutable_event, menu_state);
            return true;
        case SDL_MOUSEMOTION:
            menu_input_handle_mouse_motion(&mutable_event, menu_state);
            return true;
        case SDL_TEXTINPUT:
            if (menu_batch_panel_append_text(menu_state, mutable_event.text.text)) {
                return true;
            }
            if (menu_state->editingInputRoot || menu_state->editingMeshAssetRoot || menu_state->editingOutputRoot) {
                return menu_path_edit_insert(menu_state,mutable_event.text.text);
            } else if (menu_state->editingBounce ||
                       menu_state->editingFrame ||
                       menu_state->editingStartFrame) {
                if (strlen(menu_state->inputBuffer) + strlen(mutable_event.text.text) < sizeof(menu_state->inputBuffer)) {
                    strcat(menu_state->inputBuffer, mutable_event.text.text);
                    return true;
                }
            }
            return false;
        case SDL_WINDOWEVENT:
            if (mutable_event.window.windowID == SDL_GetWindowID(window) &&
                mutable_event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                (void)menu_numeric_finish(menu_state, false);
                for (int i = 0; i < MENU_SCROLL_COUNT; ++i)
                    (void)menu_scroll_event(&menu_state->scrolls[i], &mutable_event);
                ray_tracing_menu_pane_host_end_splitter_drag(&menu_state->menuPaneHost);
                menu_state->draggingSlider = false;
                menu_state->selectedSlider = NULL;
                return true;
            }
            if (mutable_event.window.windowID == SDL_GetWindowID(window) &&
                (mutable_event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                 mutable_event.window.event == SDL_WINDOWEVENT_RESIZED ||
                 mutable_event.window.event == SDL_WINDOWEVENT_EXPOSED ||
                 mutable_event.window.event == SDL_WINDOWEVENT_SHOWN ||
                 mutable_event.window.event == SDL_WINDOWEVENT_HIDDEN ||
                 mutable_event.window.event == SDL_WINDOWEVENT_MINIMIZED ||
                 mutable_event.window.event == SDL_WINDOWEVENT_RESTORED ||
                 mutable_event.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED)) {
                menu_refresh_render_context(window, renderer);
                return true;
            }
            return false;
        default:
            return false;
    }
}

static void menu_record_loop_diag(uint64_t frame_begin_counter,
                                  uint64_t performance_frequency,
                                  uint32_t wait_blocked_ms,
                                  uint32_t wait_call_count) {
    if (performance_frequency == 0u) return;
    {
        uint64_t frame_end_counter = SDL_GetPerformanceCounter();
        double frame_elapsed_sec = (double)(frame_end_counter - frame_begin_counter) /
                                   (double)performance_frequency;
        scene_loop_diag_tick(frame_elapsed_sec, wait_blocked_ms, wait_call_count);
    }
}

bool RunMenu(void) {
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    TTF_Font *font = NULL;
    MenuRuntimeState menuState;
    SceneEditor sceneEditor;
    RayTracingWorkspaceAuthoringHostState authoringHost;
    bool sceneEditorSessionActive = false;
    memset(&sceneEditor, 0, sizeof(sceneEditor));
    ray_tracing_workspace_authoring_host_reset(&authoringHost);

    if (!initialize_menu(&window, &renderer, &font, &menuState)) {
        return false;
    }

    // The original workspace is the landing page on launch and after a render.
    menu_setup_begin();
    bool running = true;
    bool menuExitedNormally = false;
    SDL_Event event;
    bool frame_dirty = true;
    Uint32 last_render_ms = 0u;
    const uint64_t perf_freq = SDL_GetPerformanceFrequency();

    while (running) {
        frame_dirty |= menu_scene_metadata_poll(menuState.catalogRefreshPending);
        frame_dirty |= menu_state_poll_catalog(&menuState);
        uint64_t frame_begin_counter = SDL_GetPerformanceCounter();
        uint32_t wait_blocked_ms = 0u;
        uint32_t wait_call_count = 0u;

        if (!frame_dirty) {
            SceneLoopWaitPolicyInput wait_input = {
                .high_intensity_mode = false,
                .interaction_active = menu_state_interaction_active(&menuState) ||
                                      (sceneEditorSessionActive &&
                                       SceneEditorSessionInteractionActive(&sceneEditor)),
                .background_busy = false,
                .resize_pending = false,
            };
            int wait_timeout_ms = scene_loop_compute_wait_timeout_ms(&wait_input);
            if (wait_timeout_ms > 0) {
                uint64_t wait_start = SDL_GetPerformanceCounter();
                int wait_result = SDL_WaitEventTimeout(&event, wait_timeout_ms);
                uint64_t wait_end = SDL_GetPerformanceCounter();
                wait_blocked_ms += menu_elapsed_ms(wait_start, wait_end, perf_freq);
                wait_call_count += 1u;
                if (wait_result == 1) {
                    frame_dirty |= menu_process_event(window,
                                                      renderer,
                                                      &font,
                                                      &menuState,
                                                      &sceneEditor,
                                                      &sceneEditorSessionActive,
                                                      &authoringHost,
                                                      &running,
                                                      &menuExitedNormally,
                                                      &event);
                }
            }
        }
        while (running && SDL_PollEvent(&event)) {
            frame_dirty |= menu_process_event(window,
                                              renderer,
                                              &font,
                                              &menuState,
                                              &sceneEditor,
                                              &sceneEditorSessionActive,
                                              &authoringHost,
                                              &running,
                                              &menuExitedNormally,
                                              &event);
        }
        if (menuState.numericEdit.active && SDL_GetTicks() - last_render_ms >= 100)
            frame_dirty = true;
        frame_dirty |= menu_input_poll_folder_picker(&menuState);
        frame_dirty |= MaterialEditorAuthoredTextureBindingPoll();
        if (sceneEditorSessionActive) {
            frame_dirty |= SceneEditorSurfaceMaterialPanelPoll();
            frame_dirty |= SceneEditorTransformPanelPoll();
        }
        if (!running) {
            menu_record_loop_diag(frame_begin_counter, perf_freq, wait_blocked_ms, wait_call_count);
            break;
        }

        {
            bool heartbeat_due = (last_render_ms == 0u) ||
                                 ((Uint32)(SDL_GetTicks() - last_render_ms) >= MENU_IDLE_HEARTBEAT_MS);
            bool rendered = false;
            if (!frame_dirty && !heartbeat_due) {
                menu_record_loop_diag(frame_begin_counter, perf_freq, wait_blocked_ms, wait_call_count);
                continue;
            }

            menu_refresh_render_context(window, renderer);
            if (menuState.activeView == MENU_VIEW_SCENE_EDITOR) {
                if (!sceneEditorSessionActive) {
                    if (SceneEditorSessionBegin(&sceneEditor, renderer, window)) {
                        sceneEditorSessionActive = true;
                    } else {
                        menuState.activeView = MENU_VIEW_MAIN;
                        snprintf(menuState.statusLabel, sizeof(menuState.statusLabel), "%s", "Scene editor init failed");
                        menuState.statusLabel[sizeof(menuState.statusLabel) - 1] = '\0';
                        menuState.statusColor = (SDL_Color){255, 170, 140, 255};
                        menuState.statusExpireMs = SDL_GetTicks() + 2200;
                        frame_dirty = true;
                    }
                }
                if (sceneEditorSessionActive) {
                    MenuAuthoringSceneEditorDrawContext authoring_draw_context = {
                        .font = font,
                        .host = &authoringHost
                    };
                    SceneEditorSessionRenderWithPostDraw(&sceneEditor,
                                                         menu_authoring_scene_editor_post_draw,
                                                         &authoring_draw_context);
                    rendered = true;
                    if (SceneEditorSessionWantsExit(&sceneEditor)) {
                        SceneEditorSessionEnd(&sceneEditor);
                        sceneEditorSessionActive = false;
                        menuState.activeView = MENU_VIEW_MAIN;
                        (void)menu_state_reload_font(&font);
                        frame_dirty = true;
                    }
                }
            }
            if (!rendered) {
                if (menu_setup_visible()) {
                    int w,h;
                    SDL_GetWindowSize(window,&w,&h);
                    if (render_begin_frame()) {
                        menu_shared_controls_begin(&menuState);
                        menu_setup_draw(renderer,font,&menuState,w,h);
                        menu_shared_controls_end(&menuState);
                        render_end_frame();
                    }
                } else menu_render_frame(renderer, font, &menuState, &authoringHost);
            }
            if (render_device_lost()) {
                running = false;
                menuExitedNormally = false;
            }
            if (running) {
                frame_dirty = false;
                last_render_ms = SDL_GetTicks();
            }
            menu_record_loop_diag(frame_begin_counter, perf_freq, wait_blocked_ms, wait_call_count);
        }
    }

    if (sceneEditorSessionActive) {
        SceneEditorSessionEnd(&sceneEditor);
    }
    menu_input_cancel_folder_picker(&menuState);
    (void)menu_numeric_finish(&menuState, false);
    if (ray_tracing_workspace_authoring_host_active(&authoringHost)) {
        (void)ray_tracing_workspace_authoring_host_cancel_preview(&authoringHost);
    }
    menu_scene_metadata_end();
    shutdown_menu(window, renderer, font, menuExitedNormally);
    ray_tracing_shared_theme_save_persisted();
    ray_tracing_shared_font_save_persisted();
    SaveAllSettings();
    return menuExitedNormally;
}
