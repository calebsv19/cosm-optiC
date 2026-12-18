#include "ui/menu_shared_controls.h"
#include "ui/sdl_menu_render.h"
#include "ui/menu/sdl_menu_render_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app/animation.h"
#include "app/scene_atmosphere_runtime.h"
#include "config/config_manager.h"
#include "config/mesh_import_policy.h"
#include "editor/editor_mode_router.h"
#include "engine/Render/render_font.h"
#include "engine/Render/render_pipeline.h"
#include "render/ray_tracing_integrator_catalog.h"
#include "menu_scene_metadata.h"
#include "render/ray_tracing_mode_backend.h"
#include "render/render_helper.h"
#include "render/text_draw.h"
#include "render/text_upload_policy.h"
#include "ui/menu_batch_panel.h"
#include "ui/volume_source_ui_labels.h"
#include "ui/menu_caustic_product.h"
#include "ui/menu_environment_settings.h"
#include "ui/menu_settings_readback.h"
#include "ui/menu_resume_panel.h"
#include "ui/menu_panel_chrome.h"
#include "ui/menu/workspace_authoring/ray_tracing_workspace_authoring_overlay.h"
#include "ui/shared_theme_font_adapter.h"

#define MENU_WIDTH 1200
#define MENU_HEIGHT 900
#define MENU_MARGIN_X 30
#define MENU_MARGIN_Y 30
#define TOGGLE_BUTTON_WIDTH 200
#define TOGGLE_BUTTON_HEIGHT 50
#define TOGGLE_BUTTON_MARGIN_X MENU_MARGIN_X
#define TOGGLE_BUTTON_MARGIN_Y MENU_MARGIN_Y
#define TOGGLE_BUTTON_SPACING 10
#define SUBSETTING_BUTTON_WIDTH 175
#define SUBSETTING_BUTTON_HEIGHT 40
#define SUBSETTING_BUTTON_MARGIN_X (MENU_MARGIN_X + 10)
#define BOTTOM_BUTTON_SPACING 10
#define BOTTOM_BUTTON_WIDTH_START 200
#define BOTTOM_BUTTON_HEIGHT_START 50
#define BOTTOM_BUTTON_MARGIN_Y_START (MENU_HEIGHT -MENU_MARGIN_Y - BOTTOM_BUTTON_HEIGHT_START)
#define BOTTOM_BUTTON_WIDTH_EXIT 180
#define BOTTOM_BUTTON_HEIGHT_EXIT 40
#define BOTTOM_BUTTON_MARGIN_X_EXIT (MENU_MARGIN_X)
#define BOTTOM_BUTTON_MARGIN_Y_EXIT (MENU_HEIGHT -MENU_MARGIN_Y - BOTTOM_BUTTON_HEIGHT_EXIT)
#define BOTTOM_BUTTON_WIDTH_PREVIEW 180
#define BOTTOM_BUTTON_HEIGHT_PREVIEW 40
#define BOTTOM_BUTTON_MARGIN_X_PREVIEW (MENU_MARGIN_X)
#define BOTTOM_BUTTON_MARGIN_Y_PREVIEW (BOTTOM_BUTTON_MARGIN_Y_EXIT - BOTTOM_BUTTON_HEIGHT_PREVIEW - BOTTOM_BUTTON_SPACING)
#define BOTTOM_BUTTON_WIDTH_RESTORE 180
#define BOTTOM_BUTTON_HEIGHT_RESTORE 40
#define BOTTOM_BUTTON_MARGIN_Y_RESTORE (MENU_HEIGHT -MENU_MARGIN_Y - BOTTOM_BUTTON_HEIGHT_RESTORE)
#define BOTTOM_BUTTON_WIDTH_SAVE 100
#define BOTTOM_BUTTON_HEIGHT_SAVE 40
#define BOTTOM_BUTTON_MARGIN_Y_SAVE (MENU_HEIGHT -MENU_MARGIN_Y - BOTTOM_BUTTON_HEIGHT_RESTORE)
#define SLIDER_WIDTH 250
#define SLIDER_HEIGHT 8
#define SLIDER_SPACING 10
#define SLIDER_MARGIN_X (MENU_WIDTH - SLIDER_WIDTH - MENU_MARGIN_X - 40)
#define SLIDER_MARGIN_Y MENU_MARGIN_Y
#define FORWARD_FALLOFF_BUTTON_WIDTH 200
#define FORWARD_FALLOFF_BUTTON_HEIGHT 40
#define FORWARD_FALLOFF_BUTTON_SPACING 10
#define SLIDER_SECTION_GAP 30
#define TILE_BUTTON_WIDTH 200
#define TILE_BUTTON_HEIGHT 40
#define INTEGRATOR_BUTTON_WIDTH 220
#define INTEGRATOR_BUTTON_HEIGHT 40
#define PATH_TOGGLE_WIDTH 180
#define PATH_TOGGLE_HEIGHT 35
#define PATH_TOGGLE_SPACING 10
#define LOAD_SCENE_BUTTON_WIDTH INTEGRATOR_BUTTON_WIDTH
#define LOAD_SCENE_BUTTON_HEIGHT 36
#define LOAD_SCENE_BUTTON_X TOGGLE_BUTTON_MARGIN_X
#define LOAD_SCENE_BUTTON_SPACING 20
#define ROOT_ROW_HEIGHT 34
#define ROOT_ROW_SPACING 8
#define ROOT_CTRL_BUTTON_W 56

static const char* menu_upscale_mode_button_label(void) {
    switch ((Runtime3DUpscaleMode)animSettings.upscaleMode3D) {
        case RUNTIME_3D_UPSCALE_MODE_NEAREST:
            return "Upscale: Nearest";
        case RUNTIME_3D_UPSCALE_MODE_BILINEAR:
            return "Upscale: Bilinear";
        case RUNTIME_3D_UPSCALE_MODE_OFF:
        default:
            return "Upscale: OFF";
    }
}

static const char* menu_environment_preset_button_label(void) {
    switch ((EnvironmentPreset)animSettings.environmentPreset) {
        case ENVIRONMENT_PRESET_NEUTRAL:
            return "Preset: Neutral";
        case ENVIRONMENT_PRESET_WARM_SKY:
            return "Preset: Warm";
        case ENVIRONMENT_PRESET_SKY:
        default:
            return "Preset: Sky";
    }
}

static const char* menu_environment_light_button_label(void) {
    if (animSettings.environmentLightMode == ENVIRONMENT_LIGHT_MODE_TOP_FILL) {
        return "Env: Top Fill";
    }
    if (animSettings.environmentLightMode == ENVIRONMENT_LIGHT_MODE_AMBIENT) {
        return "Env: Ambient";
    }
    return "Env: Off";
}

static Uint8 menu_environment_preview_channel(double value) {
    if (!isfinite(value) || value <= 0.0) return 0;
    if (value >= 1.0) return 255;
    return (Uint8)lround(value * 255.0);
}

static void menu_render_draw_background_preview(SDL_Renderer* renderer,
                                                const SDL_Rect* button_rect) {
    MenuEnvironmentRuntimeReadback readback = {0};
    SDL_Rect swatch;
    if (!renderer || !button_rect || button_rect->w < 48 || button_rect->h < 18) return;
    menu_environment_settings_readback(&readback);
    swatch.w = 28;
    swatch.h = button_rect->h - 12;
    if (swatch.h > 18) swatch.h = 18;
    swatch.x = button_rect->x + button_rect->w - swatch.w - 8;
    swatch.y = button_rect->y + (button_rect->h - swatch.h) / 2;
    SDL_SetRenderDrawColor(renderer,
                           menu_environment_preview_channel(
                               readback.backgroundPreviewColorR),
                           menu_environment_preview_channel(
                               readback.backgroundPreviewColorG),
                           menu_environment_preview_channel(
                               readback.backgroundPreviewColorB),
                           255);
    SDL_RenderFillRect(renderer, &swatch);
    SDL_SetRenderDrawColor(renderer, 235, 235, 235, 255);
    SDL_RenderDrawRect(renderer, &swatch);
}

static const char* menu_forward_falloff_button_label(void) {
    if (animSettings.forwardFalloffMode == FORWARD_FALLOFF_MODE_LINEAR) {
        return "Falloff: Linear";
    }
    if (animSettings.forwardFalloffMode == FORWARD_FALLOFF_MODE_NONE) {
        return "Falloff: None";
    }
    return "Falloff: Quadratic";
}

static const char* menu_render_compact_status_value(const char* label) {
    const char* colon;
    if (!label) return "Unknown";
    colon = strchr(label, ':');
    if (!colon) return label;
    ++colon;
    while (*colon == ' ') ++colon;
    return colon[0] ? colon : label;
}

static void menu_render_draw_render_information(
    SDL_Renderer* renderer,
    TTF_Font* font,
    const SDL_Rect* rect,
    const MenuRuntimeState* state,
    const RayTracingRuntimeRoute* route,
    const RayTracingSceneDigestStatus* digest,
    bool has_shared_palette,
    const RayTracingThemePalette* palette) {
    MenuSettingsRuntimeReadback readback = {0};
    SDL_Color muted = has_shared_palette
                          ? palette->text_muted
                          : (SDL_Color){210, 210, 210, 255};
    SDL_Color warning = {255, 196, 96, 255};
    SDL_Color route_color = {255, 220, 140, 240};
    SDL_Color line_colors[5];
    char lines[5][192];
    char fitted[192];
    int line_height = 18;
    int content_x;
    int content_y;
    int content_w;
    bool high_cost;
    size_t i;

    if (!renderer || !font || !rect || !state || !route || !digest ||
        rect->w <= 0 || rect->h <= MENU_PANEL_CHROME_TITLE_BAND) {
        return;
    }
    if (has_shared_palette) route_color = palette->accent_primary;
    if (!ray_tracing_text_line_height(renderer, font, &line_height) ||
        line_height < 12) {
        line_height = 18;
    }
    menu_panel_chrome_draw(renderer, font, rect, state->renderInfoExpanded ? "Render Info [-]" : "Render Info [+]", false);
    menu_settings_runtime_readback(&readback);
    high_cost = animSettings.transmissionSamples3D > 8 ||
                animSettings.secondaryDiffuseSamples3D > 16 ||
                animSettings.temporalFrames3D > 8 ||
                state->causticSettings.sampleBudget > 10000;

    snprintf(lines[0],
             sizeof(lines[0]),
             "Integrator %s | Caustics %s",
             menu_render_compact_status_value(
                 RayTracingModeBackend_IntegratorStatusLabel(route)),
             RuntimeCausticMode3D_Label(state->causticSettings.mode));
    snprintf(lines[1],
             sizeof(lines[1]),
             "%s T%d S%d F%d P%d",
             high_cost ? "Cost warning" : "Samples",
             animSettings.transmissionSamples3D,
             animSettings.secondaryDiffuseSamples3D,
             animSettings.temporalFrames3D,
             state->causticSettings.sampleBudget);
    snprintf(lines[2],
             sizeof(lines[2]),
             "Config %dx%d | %d rays",
             readback.configuredWidth,
             readback.configuredHeight,
             readback.configuredRayCount);
    snprintf(lines[3],
             sizeof(lines[3]),
             "Runtime %dx%d | %d rays | %s",
             readback.runtimeWidth,
             readback.runtimeHeight,
             readback.runtimeRayCount,
             menu_settings_applied_state_label(readback.appliedState));
    const bool native = animSettings.spaceMode == SPACE_MODE_3D;
    const bool spectral = native && animSettings.integratorMode3D == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
    if (spectral) {
        MenuReview review = {0};
        bool authored = menu_review_current(&review) && review.recipe.authored;
        high_cost = false;
        snprintf(lines[0], sizeof(lines[0]), "Disney V3 Spectral · %s", authored ? "Scene profile" : "Menu");
        snprintf(lines[1], sizeof(lines[1]), "Sampling is per pixel");
        snprintf(lines[2], sizeof(lines[2]), "%d × %d · %d fps", readback.configuredWidth,
                 readback.configuredHeight, animSettings.fps);
        if (authored && !review.recipe.surface)
            snprintf(lines[3], sizeof(lines[3]), "V3 · Scene profile");
        else
            snprintf(lines[3], sizeof(lines[3]), "%s · %d SPP · depth %d",
                     authored ? "Profile" : "V3", authored ? review.recipe.samples : animSettings.spectralSamples3D,
                     authored ? review.recipe.depth : animSettings.spectralDepth3D);
    } else if (native) {
        if (RayTracingIntegratorCatalog_UsesTemporalPasses(animSettings.integratorMode3D)) {
            snprintf(lines[1], sizeof(lines[1]), "%d secondary · %d transmission",
                     animSettings.secondaryDiffuseSamples3D, animSettings.transmissionSamples3D);
            snprintf(lines[3], sizeof(lines[3]), "Depth %d · %d %s per frame",
                     animSettings.bounceDepth3D, animSettings.temporalFrames3D,
                     animSettings.temporalFrames3D == 1 ? "pass" : "passes");
        } else {
            high_cost = false;
            snprintf(lines[1], sizeof(lines[1]), "Direct lighting");
            snprintf(lines[3], sizeof(lines[3]), "Single pass per frame");
        }
    } else {
        high_cost = false;
        snprintf(lines[0], sizeof(lines[0]), "%s", RayTracingModeBackend_IntegratorStatusLabel(route));
        snprintf(lines[1], sizeof(lines[1]), "Bounce limit %d", animSettings.bounceLimit);
    }
    if (!digest->valid) {
        snprintf(lines[4],
                 sizeof(lines[4]),
                 "Route %s | scene digest pending",
                 RayTracingModeBackend_Name(route));
    } else {
        snprintf(lines[4],
                 sizeof(lines[4]),
                 "Route %s | prim%d plane%d prism%d",
                 RayTracingModeBackend_Name(route),
                 digest->digestPrimitiveCount,
                 digest->planePrimitiveCount,
                 digest->rectPrismPrimitiveCount);
    }
    line_colors[0] = muted;
    line_colors[1] = high_cost ? warning : muted;
    line_colors[2] = muted;
    line_colors[3] =
        native || readback.appliedState == MENU_SETTINGS_APPLIED_STATE_APPLIED
            ? muted
            : warning;
    line_colors[4] = route_color;

    content_x = rect->x + MENU_PANEL_CHROME_INSET;
    content_y = rect->y + MENU_PANEL_CHROME_TITLE_BAND + 4;
    content_w = rect->w - MENU_PANEL_CHROME_INSET * 2;
    for (i = 0u; i < (state->renderInfoExpanded ? 5u : 2u); ++i) {
        size_t row = state->renderInfoExpanded ? i : i == 0 ? 2u : 3u;
        menu_render_fit_text_to_width(
            font, lines[row], content_w, fitted, sizeof(fitted));
        menu_render_draw_text_color(renderer,
                                    font,
                                    content_x,
                                    content_y + (int)i * line_height,
                                    line_colors[row],
                                    fitted);
    }
}

void menu_render_frame(SDL_Renderer* renderer,
                       TTF_Font* font,
                       MenuRuntimeState* state,
                       const RayTracingWorkspaceAuthoringHostState* authoring_host) {
    RayTracingThemePalette palette = {0};
    const bool has_shared_palette = ray_tracing_shared_theme_resolve_palette(&palette);
    MenuButtonLayout buttons;
    MenuScreenLayout screenLayout;
    SliderLayout sliderLayout;
    MenuBatchPanelLayout batchPanel;
    MenuResumePanelLayout resumePanel;
    RayTracingRuntimeRoute route;
    RayTracingSceneDigestStatus digestStatus;
    RenderContext* render_ctx = NULL;
    int menu_width = MENU_WIDTH;
    int menu_height = MENU_HEIGHT;
    if (!state) return;
    for (int i = 0; i < MENU_SCROLL_COUNT; ++i) state->scrolls[i].visible = false;

    render_ctx = getRenderContext();
    if (render_ctx && render_ctx->window) {
        SDL_GetWindowSize(render_ctx->window, &menu_width, &menu_height);
    }
    menu_layout_build_base(font, state, menu_width, menu_height, &screenLayout);
    menu_render_build_button_layout(font, state, &screenLayout, &buttons);
    menu_layout_finalize_with_buttons(&screenLayout, &buttons, state);
    menu_render_build_slider_layout(font, state, &screenLayout, &sliderLayout);
    menu_batch_panel_build_layout(font, state, &screenLayout, &batchPanel);
    menu_resume_panel_build_layout(font, state, &screenLayout, &resumePanel);
    route = RayTracingModeBackend_ResolveRoute();
    digestStatus = RayTracingModeBackend_BuildSceneDigestStatus(&route);

    if (has_shared_palette) {
        render_set_clear_color(renderer,
                               palette.background_fill.r, palette.background_fill.g,
                               palette.background_fill.b, palette.background_fill.a);
    } else {
        render_set_clear_color(renderer, 0, 0, 0, 255);
    }
    if (!render_begin_frame()) {
        return;
    }

    menu_shared_controls_begin(state);
    menu_panel_chrome_draw(renderer, font, &screenLayout.leftPanelRect, "Scene + Mode", true);
    menu_panel_chrome_draw(renderer, font, &screenLayout.workspace.frame_rect, NULL, false);
    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER) {
        menu_panel_chrome_draw(renderer, font, &screenLayout.centerControlsRect, "Render Recipe", false);
    }
    menu_panel_chrome_draw(renderer, font, &screenLayout.routeStackRect, "Runtime Route", false);
    menu_panel_chrome_draw(renderer, font, &screenLayout.bottomActionRowRect, NULL, false);
    {
        RayTracingMenuPaneSplitterVisual splitters[RAY_TRACING_MENU_PANE_SPLITTER_CAP];
        uint32_t splitter_count = ray_tracing_menu_pane_host_splitter_visuals(
            &state->menuPaneHost,
            splitters,
            RAY_TRACING_MENU_PANE_SPLITTER_CAP);
        uint32_t splitter_index;
        for (splitter_index = 0u; splitter_index < splitter_count; ++splitter_index) {
            SDL_Color splitter_color = has_shared_palette
                                           ? palette.panel_border
                                           : (SDL_Color){72, 76, 86, 255};
            if (splitters[splitter_index].hovered) {
                splitter_color = has_shared_palette
                                     ? palette.accent_primary
                                     : (SDL_Color){125, 155, 215, 255};
            }
            if (splitters[splitter_index].active) {
                splitter_color = has_shared_palette
                                     ? palette.accent_primary
                                     : (SDL_Color){170, 205, 255, 255};
            }
            SDL_SetRenderDrawColor(renderer,
                                   splitter_color.r,
                                   splitter_color.g,
                                   splitter_color.b,
                                   splitter_color.a);
            SDL_RenderFillRect(renderer, &splitters[splitter_index].rect);
        }
    }

    menu_shared_controls_button(state, MENU_CONTROL_interactiveRect, renderer, font, &buttons.interactiveRect, "Interactive Mode", animSettings.interactiveMode);
    menu_shared_controls_button(state, MENU_CONTROL_deepRenderRect, renderer, font, &buttons.deepRenderRect,
                                 animation_config_space_mode_clamp(animSettings.spaceMode) == SPACE_MODE_3D
                                     ? "3D Render"
                                     : "Deep Render",
                                 animSettings.deepRenderMode);
    menu_shared_controls_button(state, MENU_CONTROL_asyncDeepRenderRect, renderer, font, &buttons.asyncDeepRenderRect,
                                 animation_config_space_mode_clamp(animSettings.spaceMode)==SPACE_MODE_3D ? "Async: Auto" : "Async Render",
                                 animation_config_space_mode_clamp(animSettings.spaceMode)==SPACE_MODE_3D || animSettings.asyncDeepRender);
    menu_shared_controls_button(state, MENU_CONTROL_bounceRect, renderer, font, &buttons.bounceRect,
                                 animation_config_space_mode_clamp(animSettings.spaceMode) == SPACE_MODE_3D
                                     ? "Bounce"
                                     : "Bounce Mode",
                                 animSettings.bounceMode);
    menu_shared_controls_button(state, MENU_CONTROL_autoMp4Rect, renderer, font, &buttons.autoMp4Rect, "Auto MP4", animSettings.autoMP4);

    const RayTracingIntegratorMenuState integrator_menu =
        RayTracingIntegratorCatalog_BuildMenuState(&animSettings);
    menu_shared_controls_button(state, MENU_CONTROL_integratorRect, renderer, font, &buttons.integratorRect, integrator_menu.buttonLabel, true);

    if (buttons.showPathToggles) {
        menu_shared_controls_button(state, MENU_CONTROL_pathRouletteRect, renderer, font, &buttons.pathRouletteRect,
                                     animSettings.pathRussianRoulette ? "Roulette: ON" : "Roulette: OFF",
                                     animSettings.pathRussianRoulette);
        const char* bsdfLabel = (animSettings.bsdfModel == 0) ? "BSDF: Lambert" : "BSDF: GGX";
        menu_shared_controls_button(state, MENU_CONTROL_pathBsdfRect, renderer, font, &buttons.pathBsdfRect, bsdfLabel, animSettings.bsdfModel != 0);
    }

    char manifestLabel[160];
    const bool sceneListVisible =
        state->manifestDropdownOpen ||
        animation_config_space_mode_clamp(animSettings.spaceMode) == SPACE_MODE_3D;
    menu_render_format_manifest_button_label(state, manifestLabel, sizeof(manifestLabel));
    if (animSettings.spaceMode==SPACE_MODE_3D) {
        int x=buttons.inputRootValueRect.x;
        char selected[256]="", title[300];
        if (animSettings.sceneSource==SCENE_SOURCE_RUNTIME_SCENE)
            menu_state_build_manifest_label(animSettings.runtimeScenePath,selected,sizeof(selected));
        snprintf(title,sizeof(title),"%s",*selected?selected:"Scene library");
        if (state->volumeDropdownOpen) snprintf(title,sizeof(title),"Choose a volume");
        menu_render_fit_text_to_width(font,title,buttons.loadSceneRect.x-x-8,title,sizeof(title));
        menu_render_draw_text_color(renderer,font,x+2,buttons.loadSceneRect.y+8,palette.text_primary,title);
        snprintf(manifestLabel,sizeof(manifestLabel),"Refresh");
    }
    menu_shared_controls_button(state, MENU_CONTROL_loadSceneRect, renderer, font, &buttons.loadSceneRect, manifestLabel, sceneListVisible && animSettings.spaceMode!=SPACE_MODE_3D);
    if (sceneListVisible && !state->volumeDropdownOpen) {
        menu_render_draw_manifest_dropdown(renderer, font, state, &buttons, &screenLayout);
    } else {
        state->sceneFilterRect = state->sceneClearRect = (SDL_Rect){0};
        state->manifestPanelRect = (SDL_Rect){0, 0, 0, 0};
        state->manifestListRect = (SDL_Rect){0, 0, 0, 0};
        state->manifestScrollbarRect = (SDL_Rect){0, 0, 0, 0};
        state->manifestScrollbarVisible = false;
        state->manifestThumbHeight = 0.0f;
        state->manifestTrackHeight = 0.0f;
    }
    if (animSettings.spaceMode==SPACE_MODE_3D) {
        char caption[64]="Scene folder";
        menu_render_fit_text_to_width(font,caption,buttons.inputRootEditRect.x-buttons.inputRootValueRect.x-6,caption,sizeof(caption));
        menu_render_draw_text_color(renderer,font,buttons.inputRootValueRect.x+2,buttons.inputRootEditRect.y+8,palette.text_primary,caption);
    }
    menu_render_draw_root_row(renderer, font, &buttons.inputRootValueRect,
                              animSettings.spaceMode==SPACE_MODE_3D?"":"Input Root",
                              state->editingInputRoot ? state->pathInputBuffer : animSettings.inputRoot,
                              state->editingInputRoot);
    menu_shared_controls_button(state, MENU_CONTROL_inputRootEditRect, renderer, font, &buttons.inputRootEditRect, "Edit", state->editingInputRoot);
    menu_shared_controls_button(state, MENU_CONTROL_inputRootFolderRect, renderer, font, &buttons.inputRootFolderRect, "Folder", false);
    menu_shared_controls_button(state, MENU_CONTROL_inputRootApplyRect, renderer, font, &buttons.inputRootApplyRect, "Apply", false);
    menu_render_draw_root_row(renderer, font, &buttons.meshAssetRootValueRect,
                              state->editingMeshAssetRoot ? "" : "Mesh",
                              state->editingMeshAssetRoot ? state->pathInputBuffer :
                                  (animSettings.meshAssetRoot[0] ? animSettings.meshAssetRoot : "Default"),
                              state->editingMeshAssetRoot);
    menu_shared_controls_button(state, MENU_CONTROL_meshAssetRootEditRect, renderer, font, &buttons.meshAssetRootEditRect, "Edit", state->editingMeshAssetRoot);
    menu_shared_controls_button(state, MENU_CONTROL_meshAssetRootFolderRect, renderer, font, &buttons.meshAssetRootFolderRect, "Folder", false);
    menu_shared_controls_button(state, MENU_CONTROL_meshAssetRootApplyRect, renderer, font, &buttons.meshAssetRootApplyRect, "Apply", false);
    {
        char mesh_policy_label[96];
        ray_tracing_mesh_import_policy_format_label(&animSettings,
                                                    mesh_policy_label,
                                                    sizeof(mesh_policy_label));
        menu_shared_controls_button(state, MENU_CONTROL_meshImportNormalPolicyRect, renderer, font, &buttons.meshImportNormalPolicyRect,
                                     mesh_policy_label,
                                     animSettings.reviewNormals3D == animSettings.meshImportNormalMode + 1);
    }
    if (buttons.attachVolumeRect.w > 0 && buttons.attachVolumeRect.h > 0) {
        SceneAtmosphereAttachment saved_atmosphere;
        bool scene_atmosphere = volume_source_ui_read_scene_attachment(&saved_atmosphere);
        char volumeLabel[160];
        menu_render_format_volume_button_label(state, volumeLabel, sizeof(volumeLabel));
        menu_render_fit_text_to_width(font, volumeLabel, buttons.attachVolumeRect.w - 16,
                                      volumeLabel, sizeof(volumeLabel));
        menu_shared_controls_button(state, MENU_CONTROL_attachVolumeRect, renderer, font, &buttons.attachVolumeRect, volumeLabel, state->volumeDropdownOpen);
        if (state->volumeDropdownOpen) {
            menu_render_draw_volume_dropdown(renderer, font, state, &buttons, &screenLayout);
        } else {
            state->volumePanelRect = (SDL_Rect){0, 0, 0, 0};
            state->volumeListRect = (SDL_Rect){0, 0, 0, 0};
            state->volumeScrollbarRect = (SDL_Rect){0, 0, 0, 0};
            state->volumeScrollbarVisible = false;
            state->volumeThumbHeight = 0.0f;
            state->volumeTrackHeight = 0.0f;
        }
        menu_shared_controls_button(state, MENU_CONTROL_volumeToggleRect, renderer, font, &buttons.volumeToggleRect,
                                     scene_atmosphere ? (saved_atmosphere.enabled ? "Atmosphere: ON" : "Atmosphere: OFF") : animSettings.volumeInteractionEnabled ? "Volume: ON"
                                                                          : "Volume: OFF",
                                     scene_atmosphere ? saved_atmosphere.enabled : animSettings.volumeInteractionEnabled);
        menu_shared_controls_button(state, MENU_CONTROL_volumeClearRect, renderer, font, &buttons.volumeClearRect, scene_atmosphere ? "Edit scene" : "Clear Volume", false);
        // Scene metadata must never overwrite the external source summary cache.
        const char *line1 = state->volumeSummaryLine1;
        const char *line2 = state->volumeSummaryLine2;
        if (scene_atmosphere) {
            line1 = saved_atmosphere.enabled ? "Scene atmosphere enabled" : "Scene atmosphere disabled";
            line2 = "Edit in Scene Editor > Environment";
        }
        MenuReview volume_review = {0};
        if (animSettings.integratorMode3D == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL &&
            (scene_atmosphere ? saved_atmosphere.enabled && menu_review_current(&volume_review) &&
                                volume_review.recipe.surface : animSettings.volumeInteractionEnabled))
            line2 = "Switch to Disney V2 for this volume";
        if (line1[0]) {
            SDL_Color summary_color = has_shared_palette ? palette.text_muted
                                                         : (SDL_Color){210, 210, 210, 255};
            int summary_x = buttons.attachVolumeRect.x + 4;
            int summary_y = buttons.volumeToggleRect.y + buttons.volumeToggleRect.h + 8;
            int summary_line_height = 18;
            (void)ray_tracing_text_line_height(renderer, font, &summary_line_height);
            int summary_w = screenLayout.leftPanelRect.x + screenLayout.leftPanelRect.w - summary_x - 18;
            char summary_fit[192];
            menu_render_fit_text_to_width(font,
                                          line1,
                                          summary_w,
                                          summary_fit,
                                          sizeof(summary_fit));
            menu_render_draw_text_color(renderer, font, summary_x, summary_y, summary_color, summary_fit);
            if (line2[0]) {
                menu_render_fit_text_to_width(font,
                                              line2,
                                              summary_w,
                                              summary_fit,
                                              sizeof(summary_fit));
                menu_render_draw_text_color(renderer,
                                            font,
                                            summary_x,
                                            summary_y + summary_line_height + 2,
                                            summary_color,
                                            summary_fit);
            }
        }
    } else {
        state->volumePanelRect = (SDL_Rect){0, 0, 0, 0};
        state->volumeListRect = (SDL_Rect){0, 0, 0, 0};
        state->volumeScrollbarRect = (SDL_Rect){0, 0, 0, 0};
        state->volumeScrollbarVisible = false;
        state->volumeThumbHeight = 0.0f;
        state->volumeTrackHeight = 0.0f;
    }
    {
        int module_index;
        for (module_index = 0;
             module_index < MENU_WORKSPACE_MODULE_COUNT;
             ++module_index) {
            menu_shared_controls_button(state, MENU_CONTROL_WORKSPACE + (unsigned)module_index,
                renderer,
                font,
                &screenLayout.workspace.tab_rects[module_index],
                menu_workspace_module_label((MenuWorkspaceModule)module_index),
                state->menuWorkspaceHost.active_module ==
                    (MenuWorkspaceModule)module_index);
        }
    }
    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER) {
        menu_shared_controls_button(state, MENU_CONTROL_rendererLightingTabRect, renderer, font, &buttons.rendererLightingTabRect,
                                     "Lighting",
                                     state->rendererControlsTab == MENU_RENDERER_CONTROLS_LIGHTING);
        menu_shared_controls_button(state, MENU_CONTROL_rendererPerformanceTabRect, renderer, font, &buttons.rendererPerformanceTabRect,
                                     "Performance",
                                     state->rendererControlsTab == MENU_RENDERER_CONTROLS_PERFORMANCE);
        if (buttons.rendererCausticsTabRect.w > 0)
            menu_shared_controls_button(state, MENU_CONTROL_rendererCausticsTabRect, renderer, font, &buttons.rendererCausticsTabRect,
                                     "Caustic / Photon",
                                     state->rendererControlsTab == MENU_RENDERER_CONTROLS_CAUSTICS);
    }
    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER &&
        state->rendererControlsTab == MENU_RENDERER_CONTROLS_CAUSTICS) {
        char mode_label[96];
        char engine_label[96];
        const char* product_label = menu_caustic_product_label(&state->causticSettings);
        (void)snprintf(mode_label,
                       sizeof(mode_label),
                       "System: %s",
                       product_label);
        (void)snprintf(engine_label,
                       sizeof(engine_label),
                       "Transport: %s",
                       RuntimeCausticTransportEngine3D_Label(
                           state->causticSettings.transportEngine));
        menu_shared_controls_button(state, MENU_CONTROL_causticModeRect, renderer, font, &buttons.causticModeRect,
                                     mode_label,
                                     state->causticSettings.mode != RUNTIME_CAUSTIC_MODE_OFF);
        menu_shared_controls_button(state, MENU_CONTROL_causticEngineRect, renderer, font, &buttons.causticEngineRect,
                                     engine_label,
                                     state->causticSettings.transportEngine ==
                                         RUNTIME_CAUSTIC_TRANSPORT_ENGINE_PHOTON_MAP);
        menu_shared_controls_button(state, MENU_CONTROL_causticSurfaceRect, renderer, font, &buttons.causticSurfaceRect,
                                     state->causticSettings.surfaceCacheEnabled
                                         ? "Surface Cache: ON"
                                         : "Surface Cache: OFF",
                                     state->causticSettings.surfaceCacheEnabled);
        menu_shared_controls_button(state, MENU_CONTROL_causticVolumeRect, renderer, font, &buttons.causticVolumeRect,
                                     state->causticSettings.volumeCacheEnabled
                                         ? "Volume Cache: ON"
                                         : "Volume Cache: OFF",
                                     state->causticSettings.volumeCacheEnabled);
        menu_shared_controls_button(state, MENU_CONTROL_causticDebugSummaryRect, renderer, font, &buttons.causticDebugSummaryRect,
                                     state->causticSettings.debugSummaryEnabled
                                         ? "Summary: ON"
                                         : "Summary: OFF",
                                     state->causticSettings.debugSummaryEnabled);
        menu_shared_controls_button(state, MENU_CONTROL_causticDebugExportRect, renderer, font, &buttons.causticDebugExportRect,
                                     state->causticSettings.debugExportEnabled
                                         ? "Debug Export: ON"
                                         : "Debug Export: OFF",
                                     state->causticSettings.debugExportEnabled);
    } else if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER &&
        state->rendererControlsTab == MENU_RENDERER_CONTROLS_PERFORMANCE) {
        const char* tileButtonLabel =
            animSettings.useTiledRenderer ? "Tile Renderer: ON" : "Tile Renderer: OFF";
        const char* previewLabel =
            animSettings.tilePreviewEnabled ? "Tile Preview: ON" : "Tile Preview: OFF";
        const char* denoiseLabel = animSettings.temporalFrames3D <= 1
                                       ? "Denoise needs 2+ passes"
                                       : animSettings.disneyDenoiseEnabled
                                       ? "Disney Denoise: ON"
                                       : "Disney Denoise: OFF";
        menu_shared_controls_button(state, MENU_CONTROL_tileRect, renderer, font, &buttons.tileRect,
                                     tileButtonLabel,
                                     animSettings.useTiledRenderer);
        menu_shared_controls_button(state, MENU_CONTROL_tilePreviewRect, renderer, font, &buttons.tilePreviewRect,
                                     previewLabel,
                                     animSettings.tilePreviewEnabled);
        if (buttons.denoiseRect.w > 0)
            menu_shared_controls_button(state, MENU_CONTROL_denoiseRect, renderer, font, &buttons.denoiseRect,
                                     denoiseLabel,
                                     animSettings.temporalFrames3D > 1 && animSettings.disneyDenoiseEnabled);
        menu_shared_controls_button(state, MENU_CONTROL_upscaleModeRect, renderer, font, &buttons.upscaleModeRect,
                                     menu_upscale_mode_button_label(),
                                     animSettings.upscaleMode3D != RUNTIME_3D_UPSCALE_MODE_OFF);
    } else if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER) {
        menu_shared_controls_button(state, MENU_CONTROL_topFillRect, renderer, font, &buttons.topFillRect,
                                     menu_environment_light_button_label(),
                                     animSettings.environmentLightMode != ENVIRONMENT_LIGHT_MODE_OFF);
        menu_shared_controls_button(state, MENU_CONTROL_environmentPresetRect, renderer, font, &buttons.environmentPresetRect,
                                     menu_environment_preset_button_label(),
                                     animSettings.environmentPreset != ENVIRONMENT_PRESET_NEUTRAL);
        menu_shared_controls_button(state, MENU_CONTROL_falloffRect, renderer, font, &buttons.falloffRect,
                                     menu_forward_falloff_button_label(),
                                     animSettings.forwardFalloffMode != FORWARD_FALLOFF_MODE_QUADRATIC);
        menu_shared_controls_button(state, MENU_CONTROL_environmentBackgroundModeRect, renderer, font, &buttons.environmentBackgroundModeRect,
                                     animSettings.environmentBackgroundBrightnessAuto
                                         ? "BG: Auto"
                                         : "BG: Custom",
                                     !animSettings.environmentBackgroundBrightnessAuto);
        menu_render_draw_background_preview(renderer,
                                            &buttons.environmentBackgroundModeRect);
    }
    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RENDER) {
        if (state->rendererControlsTab == MENU_RENDERER_CONTROLS_LIGHTING) {
            MenuEnvironmentRuntimeReadback environment_readback = {0};
            char fitted_readback[192];
            const int readback_x = buttons.topFillRect.x;
            const int readback_y = buttons.environmentBackgroundModeRect.y +
                                   buttons.environmentBackgroundModeRect.h + 6;
            const int readback_w = buttons.environmentBackgroundModeRect.x +
                                   buttons.environmentBackgroundModeRect.w -
                                   readback_x;
            SDL_Color readback_color = has_shared_palette
                                           ? palette.text_muted
                                           : (SDL_Color){210, 210, 210, 255};
            menu_environment_settings_readback(&environment_readback);
            if (!environment_readback.runtimeApplied) {
                readback_color = (SDL_Color){255, 196, 96, 255};
            }
            int line_height = 18;
            ray_tracing_text_line_height(renderer, font, &line_height);
            char *second = strstr(environment_readback.summary, " | BG ");
            if (second) {
                *second = 0;
                second += 3;
            }
            menu_render_fit_text_to_width(font, environment_readback.summary, readback_w,
                                          fitted_readback, sizeof(fitted_readback));
            menu_render_draw_text_color(renderer, font, readback_x, readback_y, readback_color, fitted_readback);
            if (second) {
                menu_render_fit_text_to_width(font, second, readback_w, fitted_readback, sizeof(fitted_readback));
                menu_render_draw_text_color(renderer, font, readback_x, readback_y + line_height + 2,
                                            readback_color, fitted_readback);
            }
        }
        menu_render_draw_slider_items(renderer,
                                      font,
                                      state,
                                      &buttons.rendererControlSliders,
                                      NULL);
    }

    menu_render_draw_sliders(renderer, font, state, &sliderLayout);
    menu_render_draw_render_information(renderer,
                                        font,
                                        &screenLayout.renderInfoRect,
                                        state,
                                        &route,
                                        &digestStatus,
                                        has_shared_palette,
                                        &palette);
    if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_OUTPUT) {
        menu_batch_panel_render(renderer, font, state, &batchPanel);
    } else if (state->menuWorkspaceHost.active_module == MENU_WORKSPACE_RUN) {
        menu_resume_panel_render(renderer, font, state, &resumePanel);
    }

    menu_shared_controls_button(state, MENU_CONTROL_sceneEditorRect, renderer, font, &buttons.sceneEditorRect, "Scene Editor", false);
    menu_shared_controls_button(state, MENU_CONTROL_spaceModeRect, renderer, font, &buttons.spaceModeRect,
                                 menu_space_mode_button_label(),
                                 animSettings.spaceMode == SPACE_MODE_3D);

    menu_shared_controls_button(state, MENU_CONTROL_saveRect, renderer, font, &buttons.saveRect, "Save", false);
    menu_shared_controls_button(state, MENU_CONTROL_restoreRect, renderer, font, &buttons.restoreRect, "Restore Defaults", false);
    menu_shared_controls_button(state, MENU_CONTROL_previewRect, renderer, font, &buttons.previewRect, "Preview", animSettings.previewMode);
    menu_shared_controls_button(state, MENU_CONTROL_exitRect, renderer, font, &buttons.exitRect, "Close", false);

    menu_shared_controls_button(state, MENU_CONTROL_startRect, renderer, font,
        &buttons.startRect, "Start", false);

    Uint32 now = SDL_GetTicks();
    if (state->statusExpireMs > now) {
        double remaining = (double)(state->statusExpireMs - now);
        double frac = remaining / 1500.0;
        if (frac < 0.0) frac = 0.0;
        if (frac > 1.0) frac = 1.0;
        SDL_Color c = state->statusColor;
        int alpha = (int)lrint((double)c.a * frac);
        if (alpha < 5) {
            state->statusExpireMs = 0;
        } else {
            c.a = (Uint8)alpha;
            int textX = buttons.saveRect.x + buttons.saveRect.w + 15;
            int textY = buttons.saveRect.y + (buttons.saveRect.h / 2) - 10;
            menu_render_draw_text_color(renderer, font, textX, textY, c, state->statusLabel);
        }
    }

    ray_tracing_workspace_authoring_overlay_draw(renderer,
                                                 font,
                                                 authoring_host,
                                                 menu_width,
                                                 menu_height,
                                                 NULL);
    menu_shared_controls_end(state);
    render_end_frame();
}
