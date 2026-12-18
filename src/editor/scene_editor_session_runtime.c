#include "scene_editor_cloud_view.h"
#include "editor/scene_editor_shared_ui.h"
#include "scene_editor_rigid_panel.h"
#include "scene_editor_animation_preview.h"
#include "editor/scene_editor_scene_commands.h"
#include "editor/scene_editor_render_control.h"
#include "scene_editor_focus_preview.h"
#include "editor/scene_editor_atmosphere_panel.h"
#include "editor/scene_editor_agent_control.h"
#include "editor/scene_editor_motion_paths.h"
#include "editor/scene_editor_render_authoring.h"
#include "editor/scene_editor_camera_inspector.h"
#include "editor/camera_editor.h"
#include "editor/scene_editor_light_authoring.h"
#include "editor/scene_editor_camera_authoring.h"
#include "editor/scene_editor_surface_material_panel.h"
#include "editor/scene_editor_rename.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_mesh_preview_store.h"
#include "editor/scene_editor_mesh_preview_render.h"
#include "editor/scene_editor_lifecycle.h"
#include "editor/scene_editor_object_move_gizmo.h"
#include "editor/scene_editor_workspace_profile.h"
#include "editor/scene_editor_sidebar.h"
#include "editor/scene_editor_session_runtime.h"

#include <stdint.h>
#include "kit_ui_window_sdl.h"

#include "app/scene_loop_diag.h"
#include "app/scene_loop_policy.h"
#include "editor/material_editor_authored_texture_binding.h"
#include "editor/scene_editor_chrome_shell.h"
#include "editor/scene_editor_internal.h"
#include "editor/scene_editor_light_timeline.h"
#include "editor/scene_editor_timeline.h"
#include "editor/scene_editor_transform_panel.h"
#include "editor/scene_editor_viewport_render.h"
#include "editor/scene_editor_atmosphere_preview.h"
#include "editor/scene_editor_atmosphere_viewport.h"
#include "editor/scene_editor_atmosphere_inspector.h"
#include "engine/Render/render_pipeline.h"
#include "scene/object_manager.h"

static void scene_editor_session_runtime_drain_input(SceneEditor* editor) {
    SceneEditorInputRouterCallbacks callbacks = {0};
    callbacks = SceneEditorBuildInputRouterCallbacks(editor);
    SceneEditorInputRouterDrain(&callbacks);
}

static void scene_editor_session_runtime_update_dirty_objects(void) {
    for (int i = 0; i < sceneSettings.objectCount; ++i) {
        SceneObject* obj = &sceneSettings.sceneObjects[i];
        if (IsObjectDirty(obj)) {
            UpdateObject(obj);
        }
    }
}

static void scene_editor_session_runtime_prepare_frame(SceneEditor* editor) {
    /* A hidden or collapsed inspector must never retain last frame hit targets. */
    SceneEditorSurfaceMaterialPanelInvalidateControls();
    SceneEditorRigidPanelClearControls();
    SceneEditorAtmospherePanelBeginFrame();
    (void)SceneEditorAgentControlPoll();
    SceneEditorRenderPoll();
    SceneEditorPreviewPoll();
    if(!SceneEditorRenderActive()) SceneEditorAtmospherePreviewTick();
    static unsigned long long preview_revision;
    unsigned long long revision=SceneEditorDocumentRevision();
    if (SceneEditorDocumentIsOpen() && revision!=preview_revision) {
        /* Document commands rebuild runtime instances. Publish their new meshes
           to the editor as well, including import, transform, Undo and Redo. */
        SceneEditorMeshDisplayMode retained_mode = SceneEditorMeshPreviewModeGet();
        SceneEditorMeshPreviewRenderReset(editor->renderer);
        SceneEditorMeshPreviewModeSet(retained_mode);
        SceneEditorMeshPreviewStorePrepare(ray_tracing_runtime_mesh_assets_last());
        SceneEditorTransformPanelFrameReadyImport();
        preview_revision=revision;
    }

    RayTracingThemePalette palette = {0};
    setRenderContext(editor->renderer, editor->window,
                     sceneSettings.windowWidth, sceneSettings.windowHeight);
    palette = SceneEditorChromeShellResolvePalette();
    render_set_clear_color(editor->renderer,
                           palette.background_fill.r,
                           palette.background_fill.g,
                           palette.background_fill.b,
                           255);
}

static void scene_timeline_sync_tool_selection(SceneEditor* editor) {
    if(SceneEditorWorkspaceProfileGet()!=SCENE_WORKSPACE_RENDER || SceneEditorMotionPathPanelActive()) return;
    TimelineTrack track;TimelineRate rate;TimelineRange range;TimelineSample sample;
    if(!SceneEditorTimelineSelectedTrack(&track,&rate,&range,&sample)) return;
    int mode=!strncmp(track.target_id,"camera/",7)?EDITOR_MODE_CAMERA:
        !strncmp(track.target_id,"light/",6)?EDITOR_MODE_PATH:editor->currentMode;
    if(mode!=editor->currentMode) {
        SceneEditorCameraGestureCancel();SceneEditorLightGestureCancel();
        SceneEditorCameraInspectorReset();
        editor->currentMode=mode;animSettings.editorMode=mode;
    }
}
void SceneEditorSessionReleaseRenderInput(void) {
    SceneEditorRenderPanelReleaseFocus();
    if (SceneEditorCameraInspectorActive()) SceneEditorCameraInspectorReset();
    SceneEditorRenderAuthoringReleaseFocus();
    SceneEditorTimelineReleaseFocus();
}

void SceneEditorSessionRuntimeHandleEvent(SceneEditor* editor, SDL_Event* event) {
    SceneEditorInputRouterCallbacks callbacks = {0};
    if (!editor || !event) {
        return;
    }
    if (SceneEditorSharedUiFilter(editor, event)) return;
    if (kit_ui_window_event_invalidates_sdl(event)) SceneEditorSessionReleaseRenderInput();
    if (SceneEditorSharedUiRoute(editor, event)) return;
    if (SceneEditorSceneDialogEvent(event)) return;
    if (SceneEditorLifecycleClosePending() && SceneEditorLifecycleHandleEvent(editor, event)) return;
    if (SceneEditorRenameActive() && SceneEditorRenameHandleEvent(event)) return;
    if (SceneEditorRenderPanelEvent(event)) return;
    if(SceneEditorRenderActive()) {
        if(event->type==SDL_DROPFILE) {SDL_free(event->drop.file);event->drop.file=NULL;}
        bool close_requested=event->type==SDL_QUIT || (event->type==SDL_WINDOWEVENT && event->window.event==SDL_WINDOWEVENT_CLOSE && editor->window && event->window.windowID==SDL_GetWindowID(editor->window));
        if(close_requested) SceneEditorRenderShutdown(); /* Continue through the ordinary unsaved-scene close flow. */
        else return;
    }
    if (SceneEditorCloudEvent(event)) return;
    scene_timeline_sync_tool_selection(editor);
    if(SceneEditorAtmosphereViewportEvent(event,editor->window)) return;
    if(SceneEditorAtmosphereInspectorEvent(event)) return;
    if(SceneEditorAtmospherePanelEvent(event)) return;
    if(CameraEditorLegacyGestureActive() && (event->type==SDL_MOUSEMOTION ||
       event->type==SDL_MOUSEBUTTONUP || (event->type==SDL_KEYDOWN && event->key.keysym.sym==SDLK_ESCAPE))) {
        HandleCameraEditorEvents(event);return;
    }
    if(event->type==SDL_KEYDOWN && event->key.keysym.sym==SDLK_ESCAPE && SceneEditorCameraGestureActive()) {
        SceneEditorCameraGestureCancel();return;
    }
    if(event->type==SDL_KEYDOWN && event->key.keysym.sym==SDLK_ESCAPE && SceneEditorLightGestureActive()) {
        SceneEditorLightGestureCancel();return;
    }
    if(editor->currentMode==EDITOR_MODE_MATERIAL && SceneEditorSurfaceMaterialPanelActive() &&
       SceneEditorSurfaceMaterialPanelEvent(event,MaterialEditorResolveFocusedObjectIndex())) return;
    if (SceneEditorTransformPanelImportHandleEvent(event)) return;
    if(SceneEditorWorkspaceProfileMenuOpen() && SceneEditorWorkspaceProfileHandleEvent(editor,event)) return;
    if(SceneEditorRenderAuthoringEvent(editor,event)) return;
    if(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_RENDER && !SceneEditorRenderAuthoringTiming()) {
        SceneEditorPaneLayout camera_layout;
        if(SceneEditorGetPaneLayout(&camera_layout) && SceneEditorCameraInspectorEvent(event,&camera_layout)) return;
    }
    if (editor->currentMode==EDITOR_MODE_MATERIAL && MaterialEditorHandlePopupEvent(event)) return;
    if (SceneEditorWorkspaceProfileMenuOpen() && SceneEditorWorkspaceProfileHandleEvent(editor,event)) return;
    if (SceneEditorObjectMoveGizmoHandleEvent(event, editor->window)) return;
    if (SceneEditorLifecycleHandleEvent(editor,event)) return;
    if (SceneEditorRenameHandleEvent(event)) return;
    if (event->type == SDL_DROPFILE) {
        if (!SceneEditorTransformPanelInteractionActive())
            (void)SceneEditorTransformPanelStageImportSTL(event->drop.file);
        SDL_free(event->drop.file);
        event->drop.file = NULL;
        return;
    }
    if (MaterialEditorAuthoredTextureBindingPickerActive() &&
        (event->type == SDL_KEYDOWN ||
         event->type == SDL_KEYUP ||
         event->type == SDL_TEXTINPUT ||
         event->type == SDL_MOUSEBUTTONDOWN ||
         event->type == SDL_MOUSEBUTTONUP ||
         event->type == SDL_MOUSEMOTION ||
         event->type == SDL_MOUSEWHEEL)) {
        return;
    }
    SceneEditorTransformPanelReleaseFocusForEvent(event);
    if (SceneEditorWorkspaceProfileHandleEvent(editor, event)) return;
    if (SceneEditorSidebarTextActive() && SceneEditorSidebarHandleEvent(event)) return;
    if (editor->currentMode == EDITOR_MODE_OBJECT &&
        SceneEditorWorkspaceProfileGet() != SCENE_WORKSPACE_ENVIRONMENT &&
        SceneEditorSidebarInspectorEventVisible(event) &&
        SceneEditorTransformPanelHandleEvent(editor,event)) {
        return;
    }
    if (SceneEditorTransformPanelInteractionActive()) {
        return;
    }
    if (editor->currentMode==EDITOR_MODE_MATERIAL && event->type==SDL_MOUSEWHEEL &&
        SceneEditorSurfaceMaterialPanelEvent(event,MaterialEditorResolveFocusedObjectIndex())) return;
    if (SceneEditorSidebarHandleEvent(event)) return;
    {
        SceneEditorPaneLayout layout;
        if (SceneEditorGetPaneLayout(&layout) &&
            ((SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_RENDER || SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_ENVIRONMENT)
                ? SceneEditorTimelineHandleEvent(event,&layout)
                : SceneEditorLightTimelineHandleEvent(event,
                                                SceneEditorGetPaneHost(),
                                                &layout,
                                                SceneEditorGetViewportNavState()))) {
            scene_timeline_sync_tool_selection(editor);
    if(SceneEditorAtmospherePanelEvent(event)) return;
            return;
        }
    }
    if (SceneEditorHandlePaneSplitterEvent(editor, event)) {
        return;
    }
    callbacks = SceneEditorBuildInputRouterCallbacks(editor);
    SceneEditorInputRouterHandleEvent(event, &callbacks);
}

void SceneEditorSessionRuntimeRenderWithPostDraw(SceneEditor* editor,
                                                 SceneEditorSessionPostDrawFn post_draw,
                                                 void* context) {
    if (!editor || !editor->running || !editor->window || !editor->renderer) {
        if (editor) {
            editor->running = false;
        }
        sceneEditorExitFlag = true;
        return;
    }

    scene_editor_session_runtime_drain_input(editor);
    if (!editor->running || sceneEditorExitFlag) {
        return;
    }
    if(!SceneEditorRenderActive() && (SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_RENDER || SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_ENVIRONMENT)) (void)SceneEditorTimelineAdvance();
    else if(!SceneEditorRenderActive()) (void)SceneEditorLightTimelineAdvancePlayback();

    SceneEditorSyncWindowSize(editor);
    scene_editor_session_runtime_update_dirty_objects();
    scene_editor_session_runtime_prepare_frame(editor);
    if (!render_begin_frame()) {
        if (render_device_lost()) {
            editor->running = false;
            sceneEditorExitFlag = true;
        }
        return;
    }

    SceneEditorSharedUiBegin(editor);
    if(!SceneEditorRenderActive()) SceneEditorViewportRenderDraw(editor->renderer,
                                  editor->currentMode,
                                  RenderSceneDigestOverlay);
    if(!SceneEditorRenderActive()) RenderSceneButtons(editor->renderer);
    {
        SceneEditorPaneLayout layout;
        if (!SceneEditorRenderActive() && SceneEditorGetPaneLayout(&layout)) {
            if(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_RENDER) {
                if(!SceneEditorRenderAuthoringTiming()) SceneEditorCameraInspectorRender(editor->renderer,&layout);
                SceneEditorRenderAuthoringDraw(editor,&layout);
                SceneEditorTimelineRender(editor->renderer,&layout);
            }
            else if(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_ENVIRONMENT) SceneEditorTimelineRender(editor->renderer,&layout);
            else SceneEditorLightTimelineRenderPanel(editor->renderer, &layout);
        }
    }
    if (post_draw) {
        post_draw(editor, editor->renderer, context);
    }
    {
        SceneEditorPaneLayout layout;
        if (SceneEditorGetPaneLayout(&layout))
            SceneEditorTransformPanelRenderImportOverlay(editor->renderer,layout.viewport_rect);
    }
    SceneEditorWorkspaceProfileRenderOverlay(editor->renderer);
    SceneEditorRenderPanelDraw(editor->renderer);
    SceneEditorLifecycleRender(editor->renderer);
    SceneEditorSceneDialogDraw(editor->renderer);
    SceneEditorRenameRender(editor->renderer);
    SceneEditorSharedUiEnd();
    render_end_frame();
}

void SceneEditorSessionRuntimeRender(SceneEditor* editor) {
    SceneEditorSessionRuntimeRenderWithPostDraw(editor, NULL, NULL);
}

void SceneEditorSessionRuntimeLoop(SceneEditor* editor) {
    SDL_Event event;
    uint64_t perf_freq = SDL_GetPerformanceFrequency();
    bool frame_dirty = true;
    Uint32 last_render_ms = 0u;

    if (!editor || !editor->window || !editor->renderer) {
        return;
    }
    sceneEditorExitFlag = false;

    while (editor->running && !sceneEditorExitFlag) {
        if (!editor->window || !editor->renderer) {
            editor->running = false;
            sceneEditorExitFlag = true;
            break;
        }
        {
            uint64_t frame_begin_counter = SDL_GetPerformanceCounter();
            uint32_t wait_blocked_ms = 0u;
            uint32_t wait_call_count = 0u;
            bool heartbeat_due = false;

            if (!frame_dirty) {
                SceneLoopWaitPolicyInput wait_input = {
                    .high_intensity_mode = false,
                    .interaction_active = SceneEditorLiveLensBusy() || SceneEditorSessionInteractionActive(editor),
                    .background_busy = false,
                    .resize_pending = false,
                };
                int wait_timeout_ms = scene_loop_compute_wait_timeout_ms(&wait_input);
                if (wait_timeout_ms > 0) {
                    uint64_t wait_start = SDL_GetPerformanceCounter();
                    int wait_result = SDL_WaitEventTimeout(&event, wait_timeout_ms);
                    uint64_t wait_end = SDL_GetPerformanceCounter();
                    if (perf_freq > 0u && wait_end >= wait_start) {
                        uint64_t blocked_ms = ((wait_end - wait_start) * 1000u) / perf_freq;
                        if (blocked_ms > (uint64_t)UINT32_MAX) {
                            blocked_ms = (uint64_t)UINT32_MAX;
                        }
                        wait_blocked_ms += (uint32_t)blocked_ms;
                    }
                    wait_call_count += 1u;
                    if (wait_result == 1) {
                        frame_dirty = true;
                        SceneEditorSessionRuntimeHandleEvent(editor, &event);
                    }
                }
            }

            SceneEditorSyncWindowSize(editor);
            while (SDL_PollEvent(&event)) {
                frame_dirty = true;
                SceneEditorSessionRuntimeHandleEvent(editor, &event);
                if (sceneEditorExitFlag) {
                    break;
                }
            }
            scene_editor_session_runtime_drain_input(editor);
            if (sceneEditorExitFlag || !editor->running) {
                if (perf_freq > 0u) {
                    double frame_elapsed_sec =
                        (double)(SDL_GetPerformanceCounter() - frame_begin_counter) / (double)perf_freq;
                    scene_loop_diag_tick(frame_elapsed_sec, wait_blocked_ms, wait_call_count);
                }
                break;
            }
            if ((SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_RENDER || SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_ENVIRONMENT) ? SceneEditorTimelineAdvance() : SceneEditorLightTimelineAdvancePlayback()) {
                frame_dirty = true;
            }
            if (SceneEditorSurfaceMaterialPanelPoll()) frame_dirty = true;
            if (SceneEditorAgentControlPoll()) frame_dirty = true;
            if(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_ENVIRONMENT && SceneEditorAtmospherePreviewPending()) frame_dirty=true;
            if (MaterialEditorAuthoredTextureBindingPoll()) {
                frame_dirty = true;
            }
            if (SceneEditorTransformPanelPoll()) {
                frame_dirty = true;
            }

            heartbeat_due = (last_render_ms == 0u) ||
                            ((Uint32)(SDL_GetTicks() - last_render_ms) >= (SceneEditorLiveLensBusy() ? 20u : 250u));
            if (!frame_dirty && !heartbeat_due) {
                if (perf_freq > 0u) {
                    double frame_elapsed_sec =
                        (double)(SDL_GetPerformanceCounter() - frame_begin_counter) / (double)perf_freq;
                    scene_loop_diag_tick(frame_elapsed_sec, wait_blocked_ms, wait_call_count);
                }
                continue;
            }

            scene_editor_session_runtime_update_dirty_objects();
            scene_editor_session_runtime_prepare_frame(editor);
            if (!render_begin_frame()) {
                if (render_device_lost()) {
                    editor->running = false;
                    sceneEditorExitFlag = true;
                }
                frame_dirty = true;
                if (perf_freq > 0u) {
                    double frame_elapsed_sec =
                        (double)(SDL_GetPerformanceCounter() - frame_begin_counter) / (double)perf_freq;
                    scene_loop_diag_tick(frame_elapsed_sec, wait_blocked_ms, wait_call_count);
                }
                continue;
            }

            SceneEditorSharedUiBegin(editor);
            if(!SceneEditorRenderActive()) SceneEditorViewportRenderDraw(editor->renderer,
                                          editor->currentMode,
                                          RenderSceneDigestOverlay);
            if(!SceneEditorRenderActive()) RenderSceneButtons(editor->renderer);
            {
                SceneEditorPaneLayout layout;
                if (!SceneEditorRenderActive() && SceneEditorGetPaneLayout(&layout)) {
                    if(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_RENDER) {
                if(!SceneEditorRenderAuthoringTiming()) SceneEditorCameraInspectorRender(editor->renderer,&layout);
                SceneEditorRenderAuthoringDraw(editor,&layout);
                SceneEditorTimelineRender(editor->renderer,&layout);
            }
            else if(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_ENVIRONMENT) SceneEditorTimelineRender(editor->renderer,&layout);
            else SceneEditorLightTimelineRenderPanel(editor->renderer, &layout);
                    SceneEditorTransformPanelRenderImportOverlay(editor->renderer,layout.viewport_rect);
                }
            }

            SceneEditorWorkspaceProfileRenderOverlay(editor->renderer);
            SceneEditorRenderPanelDraw(editor->renderer);
    SceneEditorLifecycleRender(editor->renderer);
    SceneEditorSceneDialogDraw(editor->renderer);
    SceneEditorRenameRender(editor->renderer);
            SceneEditorSharedUiEnd();
            render_end_frame();
            frame_dirty = false;
            last_render_ms = SDL_GetTicks();
            if (perf_freq > 0u) {
                double frame_elapsed_sec =
                    (double)(SDL_GetPerformanceCounter() - frame_begin_counter) / (double)perf_freq;
                scene_loop_diag_tick(frame_elapsed_sec, wait_blocked_ms, wait_call_count);
            }
        }
    }

    DestroySceneEditor(editor);
}
