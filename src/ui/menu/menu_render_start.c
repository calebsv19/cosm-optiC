#include "menu_render_start.h"
#include "ui/volume_source_ui_labels.h"
#include "config/config_manager.h"
#include "import/runtime_scene_bridge.h"
#include "menu_scene_metadata.h"
#include "render/ray_tracing_integrator_catalog.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

bool MenuValidateRenderStart(char *message, size_t size) {
  bool spectral = animSettings.spaceMode == SPACE_MODE_3D && animSettings.deepRenderMode &&
                  animSettings.integratorMode3D == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
  if (spectral && !menu_scene_metadata_waiting()) {
    SceneAtmosphereAttachment atmosphere;
    bool owned = volume_source_ui_read_scene_attachment(&atmosphere);
    if (!owned && animSettings.volumeInteractionEnabled) {
      snprintf(message, size, "This attached volume needs Disney V2. Select Disney V2 in Run + Resume "
               "or turn Volume off to render in V3. The attachment will stay selected.");
      return false;
    }
  }
  if (animSettings.sceneSource == SCENE_SOURCE_RUNTIME_SCENE) {
    if (menu_scene_metadata_waiting()) {
      snprintf(message, size,
               "Waiting for the scene file. Check folder access, then retry or "
               "select another scene.\n\n%s",
               animSettings.runtimeScenePath);
      return false;
    }
    if (animSettings.spaceMode == SPACE_MODE_3D &&
        animSettings.deepRenderMode &&
        animSettings.integratorMode3D ==
            RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL) {
      json_object *root = json_object_from_file(animSettings.runtimeScenePath);
      MenuReview r = review_scene(root);
      if (root)
        json_object_put(root);
      SceneAtmosphereAttachment atmosphere;
      if (r.recipe.surface && volume_source_ui_read_scene_attachment(&atmosphere) && atmosphere.enabled) {
        snprintf(message, size, "This scene atmosphere needs Disney V2. Select Disney V2 in Run + Resume "
                 "or disable the atmosphere in Scene Editor > Environment.");
        return false;
      }
      if (r.recipe.authored && animSettings.reviewOpaque3D) {
        snprintf(
            message, size,
            "Scene profile changed. Reopen Render Setup and review the scene.");
        return false;
      }
    }
    RuntimeSceneBridgePreflight check = {0};
    if (!runtime_scene_bridge_preflight_file(animSettings.runtimeScenePath,
                                             &check)) {
      snprintf(message, size,
               "%s\n\n%s\n\nSelect a valid scene_runtime.json or repair the "
               "scene in the editor.",
               check.diagnostics[0] ? check.diagnostics
                                    : "Cannot read the selected scene.",
               animSettings.runtimeScenePath);
      return false;
    }
  }
  return true;
}

void MenuReportRenderFailure(const char *reason, int frame, bool spectral) {
  char message[2048];
  const char *hint = "";
  if (!reason || !*reason)
    reason = "Could not prepare the render.";
  bool compatible =
      spectral && (strstr(reason, "surface_path_v1") || strstr(reason, "V3:"));
  if (compatible) {
    if (strstr(reason, "budget"))
      hint = "Reduce V3 Samples per Pixel or Path Depth, or increase 3D Render Scale. "
             "Saved spectral "
             "profiles supply their own values.";
    else if (strstr(reason, "volume") || strstr(reason, "atmosphere"))
      hint = "Use Disney v2 for ordinary volumes or provide a supported "
             "spectral medium.";
    else if (strstr(reason, "material") || strstr(reason, "glass") ||
             strstr(reason, "transmission"))
      hint = "Check the saved profile and material overrides, or try a compatible "
             "spectral material.";
    else
      hint = "Review the spectral profile or try Disney v2.";
  }
  snprintf(message, sizeof(message), "Frame %d  /  %s\n\n%s\n\n%s%s", frame,
           animSettings.sceneSource == SCENE_SOURCE_RUNTIME_SCENE
               ? animSettings.runtimeScenePath
               : "Current scene",
           reason, hint,
           compatible ? "\n\nSelecting Disney v2 returns to the menu. Review "
                        "the frame count and "
                        "output folder before pressing Start again."
                      : "");
  SDL_MessageBoxButtonData buttons[] = {
      {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT |
           SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,
       0, "Back to menu"},
      {0, 1, "Select Disney v2"}};
  SDL_MessageBoxData box = {SDL_MESSAGEBOX_ERROR,
                            NULL,
                            "optiC — Render stopped",
                            message,
                            compatible ? 2 : 1,
                            buttons,
                            NULL};
  int choice = 0;
  if (SDL_ShowMessageBox(&box, &choice) != 0) {
    fprintf(stderr, "[render] dialog failed: %s\n", SDL_GetError());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "optiC — Render stopped",
                             message, NULL);
  } else if (compatible && choice == 1) {
    animSettings.integratorMode3D = RAY_TRACING_3D_INTEGRATOR_DISNEY_V2;
  }
}
