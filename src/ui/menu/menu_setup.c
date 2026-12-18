#include "menu_run_actions.h"
#include "render/runtime_native_3d_prepare_cache.h"
#include "menu_setup.h"
#include "config/mesh_import_policy.h"
#include "app/animation.h"
#include "engine/Render/render_pipeline.h"
#include "menu_scene_metadata.h"
#include "render/text_draw.h"
#include "ui/menu_panel_chrome.h"
#include "ui/menu_shared_controls.h"
#include "ui/shared_theme_font_adapter.h"
#include <stdarg.h>
#include <strings.h>
enum {
  ADV = 1,
  SAVE = 2,
  REFRESH = 3,
  PREV = 4,
  NEXT = 5,
  PREVIEW = 6,
  EDITOR = 7,
  START = 8,
  SCALE = 12,
  LESS = 18,
  MORE = 19,
  DEPTH_DOWN = 20,
  DEPTH_UP = 21,
  ISSUE_BACK = 22,
  ISSUE_NEXT = 23,
  CLEAR = 24,
  V2DOWN = 25,
  V2UP = 26,
  TEMP_DOWN = 27,
  TEMP_UP = 28,
  THEME = 50,
  SCENE = 100,
};
static struct {
  bool visible;
  char query[64];
  int page, issue;
  uint64_t revision;
} ui;
static SDL_Color ink, muted, mint, amber;
typedef struct {
  SDL_Renderer *renderer;
  TTF_Font *font;
  float scale;
  MenuRuntimeState *state;
} Canvas;
static int text_width(Canvas c, const char *title) {
  int width = 0, h = 0;
  ray_tracing_text_measure_utf8(c.renderer, c.font, title, &width, &h);
  return width + 26;
}
static void label(Canvas c, int x, int y, int width, SDL_Color color,
                  const char *format, ...) {
  char s[PATH_MAX], fit[PATH_MAX];
  va_list ap;
  va_start(ap, format);
  vsnprintf(s, sizeof(s), format, ap);
  va_end(ap);
  menu_render_fit_text_to_width(c.font, s, width, fit, sizeof(fit));
  menu_render_draw_text_color(c.renderer, c.font, x, (int)(y * c.scale), color,
                              fit);
}
static void button(Canvas c, int x, int y, int w, int action, bool active,
                   const char *title) {
  int height = 0, tw = 0;
  ray_tracing_text_measure_utf8(c.renderer, c.font, title, &tw, &height);
  int h = SDL_clamp(height + 12, 28, (int)(37 * c.scale));
  SDL_Rect box = {x, (int)((y + 18) * c.scale) - h / 2, w, h};
  if (!action) {
    label(c, x + 8, y + 8, w - 16, muted, "%s", title);
    return;
  }
  unsigned key =
      action == START ? MENU_CONTROL_startRect : MENU_CONTROL_SETUP + action;
  menu_shared_controls_button(c.state, key, c.renderer, c.font, &box, title,
                              active);
}
static void action_right(Canvas c, int *right, int y, int action,
                         const char *title, int cap) {
  int width = SDL_min(text_width(c, title), cap);
  *right -= width;
  button(c, *right, y, width, action, false, title);
  *right -= 8;
}
static bool matches(const char *name) {
  for (; *name; name++)
    if (!strncasecmp(name, ui.query, strlen(ui.query)))
      return true;
  return !*ui.query;
}
static void scene_name(const char *path, char *name, size_t size) {
  char copy[PATH_MAX];
  snprintf(copy, sizeof(copy), "%s", path);
  char *end = strrchr(copy, '/');
  if (end && !strcmp(end + 1, "scene_runtime.json"))
    *end = 0;
  char *part = strrchr(copy, '/');
  snprintf(name, size, "%s", part ? part + 1 : copy);
}
static void library(Canvas c, MenuRuntimeState *state, int w, int h) {
  label(c, 32, 99, w - 48, mint, "SCENE LIBRARY");
  label(c, 32, 137, w - 48, ink, "%s",
        ui.query[0] ? ui.query : "Type to filter scenes");
  int ids[SDL_MENU_MAX_MANIFEST_OPTIONS],
      total = 0, per = SDL_clamp((h - 340) / 43, 1, 20);
  for (size_t i = 0; i < state->manifestOptionCount; i++) {
    if (state->manifestOptions[i].source != SCENE_SOURCE_RUNTIME_SCENE)
      continue;
    char name[PATH_MAX];
    scene_name(state->manifestOptions[i].path, name, sizeof(name));
    if (matches(name))
      ids[total++] = (int)i;
  }
  ui.page = SDL_clamp(ui.page, 0, total ? (total - 1) / per : 0);
  for (int j = 0; j < per && j + ui.page * per < total; j++) {
    int i = ids[j + ui.page * per];
    const char *path = state->manifestOptions[i].path;
    char name[PATH_MAX];
    scene_name(path, name, sizeof(name));
    button(c, 26, 175 + j * 43, w - 36, SCENE + i,
           !strcmp(path, animSettings.runtimeScenePath), name);
  }
  label(c, 32, h - 156, w - 44, muted, "%d scenes    %d / %d", total,
        ui.page + 1, total ? (total - 1) / per + 1 : 1);
  button(c, 26, h - 116, 63, PREV, false, "Prev");
  button(c, 95, h - 116, 63, NEXT, false, "Next");
  button(c, 164, h - 116, w - 174, CLEAR, false, "Clear filter");
}
static void inspect(Canvas c, int x, int w, const MenuReview *r, bool ready) {
  label(c, x, 99, w, mint, "SCENE  /  RUNTIME");
  label(c, x, 139, w, ink, "%s",
        ready                           ? r->scene
        : menu_scene_metadata_waiting() ? "Reading scene..."
                                        : "Select a runtime scene");
  if (!ready)
    return;
  label(c, x, 180, w, muted, "Objects   %d      Lights   %d      Cameras   %d",
        r->objects, r->lights, r->cameras);
  label(c, x, 214, w, ink, "Camera 1    %s", r->camera);
  label(c, x, 248, w, ink, "Scene ambient    %.3f", r->ambient);
  label(c, x, 282, w, ink, "Timeline    %d frames    %.2f fps", r->frames,
        r->fps);
  label(c, x, 316, w, muted, "Editor preset    %s",
        *r->preset ? r->preset : "Unspecified");
  label(c, x, 376, w, mint, "V3  /  MATERIAL REVIEW");
  if (r->recipe.authored) {
    label(c, x, 417, w, ink, "Saved spectral profile");
    label(c, x, 451, w, muted, "Native validation on launch");
  } else if (!r->issues)
    label(c, x, 417, w, ink, "No legacy glass or emission");
  else {
    label(c, x, 417, w, ink, "%d legacy materials   /   %s", r->issues,
          animSettings.reviewOpaque3D ? "Study enabled" : "Preserved");
    int n = SDL_min(REVIEW_ROWS, r->issues);
    ui.issue = SDL_clamp(ui.issue, 0, (n - 1) / 4);
    for (int j = 0; j < 4 && ui.issue * 4 + j < n; j++)
      label(c, x, 453 + j * 32, w, ink, "%s", r->issue[ui.issue * 4 + j]);
    if (n > 4) {
      button(c, x, 584, 75, ISSUE_BACK, false, "Back");
      button(c, x + 82, 584, 76, ISSUE_NEXT, false, "More");
    }
    if (r->issues > n)
      label(c, x + 164, 587, w - 164, amber, "First %d", n);
    label(c, x, 632, w, muted, "V3 converts legacy RGB at render time.");
    label(c, x, 664, w, muted, "Study drops glass and emission.");
    if (animSettings.integratorMode3D ==
        RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL)
      button(c, x, 704, w, RUN_STUDY, animSettings.reviewOpaque3D,
             animSettings.reviewOpaque3D ? "Disable opaque study"
                                         : "Enable opaque study");
  }
}
static void settings(Canvas c, int x, int w, MenuReview *r) {
  int m = animSettings.integratorMode3D;
  bool v3 = m == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
  label(c, x, 99, w, mint, "RENDER ENGINE");
  button(c, x, 137, w, RUN_MODE + 6, v3, "Disney V3   /   Spectral");
  button(c, x, 182, w, RUN_MODE + 5, m == 5, "Disney V2   /   Legacy");
  button(c, x, 227, w, RUN_MODE, m == 0, "Direct light");
  label(c, x, 282, w, mint, "%s",
        v3 ? (r->recipe.authored ? "SCENE PROFILE" : "MENU SAMPLING")
           : "RENDER SETTINGS");
  if (v3 && !r->recipe.authored) {
    int t = (w - 12) / 3;
    button(c, x, 320, t, RUN_DRAFT, false, "Draft");
    button(c, x + t + 6, 320, t, RUN_BALANCED, false, "Base");
    button(c, x + 2 * t + 12, 320, t, RUN_FINAL, false, "Fine");
    label(c, x, 374, w - 100, ink, "SPP    %d",
          animSettings.spectralSamples3D);
    label(c, x, 418, w - 100, ink, "Depth    %d", animSettings.spectralDepth3D);
    for (int j = 0; j < 2; j++) {
      button(c, x + w - 92, 365 + j * 44, 42, j ? DEPTH_DOWN : LESS, false,
             "-");
      button(c, x + w - 44, 365 + j * 44, 42, j ? DEPTH_UP : MORE, false, "+");
    }
  } else if (v3) {
    if (r->recipe.surface)
      label(c, x, 330, w, ink, "%d spp    depth %d", r->recipe.samples,
            r->recipe.depth);
    label(c, x, 383, w, muted, "Scene owns transport");
  } else {
    if (m == RAY_TRACING_3D_INTEGRATOR_DISNEY_V2) {
      label(c, x, 330, w - 100, ink, "Bounce depth   %d",
            animSettings.bounceDepth3D);
      label(c, x, 374, w - 100, ink, "Passes/frame   %d",
            animSettings.temporalFrames3D);
      for (int j = 0; j < 2; j++) {
        button(c, x + w - 92, 321 + j * 44, 42, j ? TEMP_DOWN : V2DOWN, false,
               "-");
        button(c, x + w - 44, 321 + j * 44, 42, j ? TEMP_UP : V2UP, false, "+");
      }
    } else
      label(c, x, 330, w, ink, "%s",
            RayTracingIntegratorCatalog_3DStatusLabel(m));
    label(c, x, 422, w, muted, "More settings in Advanced");
  }
  label(c, x, 475, w, mint, "MESH NORMALS  /  THIS RUN");
  const char *names[] = {"Authored", "Flat", "Smooth", "Crease"};
  for (int i = 0; i < 4; i++)
    button(c, x + (i % 2) * (w / 2 + 3), 510 + (i / 2) * 43, w / 2 - 3,
           RUN_NORMAL + i, animSettings.reviewNormals3D == i, names[i]);
  if (animSettings.reviewNormals3D == 3) {
    label(c, x, 605, w - 100, ink, "Angle   %.0f deg",
          animSettings.reviewCrease3D);
    button(c, x + w - 92, 597, 42, RUN_ANGLE_DOWN, false, "-");
    button(c, x + w - 44, 597, 42, RUN_ANGLE_UP, false, "+");
  }
  char scale[64] = "HiDPI";
  if (animSettings.renderScale3D)
    snprintf(scale, sizeof(scale), "1/%d scale", animSettings.renderScale3D);
  if (v3 && !r->recipe.authored) {
    button(c, x, 650, w / 2 - 3, SCALE, false, scale);
    button(c, x + w / 2 + 3, 650, w / 2 - 3, RUN_COMPONENTS,
           animSettings.spectralComponents3D,
           animSettings.spectralComponents3D ? "Layers on" : "Layers off");
    if (animSettings.reviewNormals3D != 3) {
      label(c, x, 605, w - 100, ink, "Exposure   %+d EV",
            animSettings.spectralEV3D);
      button(c, x + w - 92, 597, 42, RUN_EV_DOWN, false, "-");
      button(c, x + w - 44, 597, 42, RUN_EV_UP, false, "+");
    }
  } else
    button(c, x, 650, w, SCALE, false, scale);
  button(c, x, 704, w / 2 - 3, RUN_STILL, animSettings.frameLimit == 1,
         "One frame");
  button(c, x + w / 2 + 3, 704, w / 2 - 3, r->frames ? RUN_MATCH : 0, false,
         "Timeline");
}
/* Import policy stays persistent. Only the expanded triangles for this
 * desktop session receive the override, never the source mesh or sidecar. */
void menu_apply_mesh_normal_default(void) {
  ray_tracing_mesh_import_policy_normalize(&animSettings);
  switch (animSettings.meshImportNormalMode) {
    case RAY_TRACING_MESH_IMPORT_NORMAL_MODE_SMOOTH: animSettings.reviewNormals3D = 2; break;
    case RAY_TRACING_MESH_IMPORT_NORMAL_MODE_CREASE_AWARE: animSettings.reviewNormals3D = 3; break;
    default: animSettings.reviewNormals3D = 1; break;
  }
  animSettings.reviewCrease3D = animSettings.meshImportCreaseAngleDegrees;
  RuntimeNative3DPreparedSceneMarkDirty("menu_mesh_default");
}
void menu_setup_begin(void) {
  memset(&ui, 0, sizeof(ui));
  ui.visible = false;
  animSettings.reviewOpaque3D = false;
  menu_apply_mesh_normal_default();
}
bool menu_setup_visible(void) { return ui.visible; }
void menu_setup_draw(SDL_Renderer *renderer, TTF_Font *font,
                     MenuRuntimeState *state, int width, int height) {
  Canvas c = {renderer, font, 1, state};
  RayTracingThemePalette palette = {0};
  ray_tracing_shared_theme_resolve_palette(&palette);
  ink = palette.text_primary;
  muted = palette.text_muted;
  mint = palette.accent_primary;
  amber = palette.text_primary;
  ui.revision = state->catalogRevision;
  int l = width * 29 / 100, b = width * 70 / 100;
  MenuReview r = {0};
  bool ready = menu_review_current(&r);
  SDL_Color bg = palette.background_fill;
  SDL_SetRenderDrawColor(renderer, bg.r, bg.g, bg.b, bg.a);
  SDL_Rect back = {0, 0, width, height};
  SDL_RenderFillRect(renderer, &back);
  label(c, 30, 27, width - 525, ink, "optiC    /    Render Setup");
  const char *path = animSettings.frameDir;
  size_t len = strlen(path);
  label(c, 30, 49, width - 525, muted, "Output    %s%s", len > 60 ? "..." : "",
        len > 60 ? path + len - 60 : path);
  int right = width - 18;
  action_right(c, &right, 17, ADV, "Advanced   F2", 157);
  action_right(c, &right, 17, SAVE, "Save", 85);
  action_right(c, &right, 17, REFRESH, "Refresh", 100);
  char theme[80] = "";
  ray_tracing_shared_theme_current_preset(theme, sizeof(theme));
  char theme_label[100];
  snprintf(theme_label, sizeof(theme_label), "Theme   %s", theme);
  action_right(c, &right, 17, THEME, theme_label, 140);
  SDL_Rect panels[] = {{16, 76, l - 16, height - 145},
                       {l + 12, 76, b - l - 24, height - 145},
                       {b, 76, width - b - 16, height - 145}};
  for (int i = 0; i < 3; i++)
    menu_panel_chrome_draw(renderer, font, &panels[i], NULL, false);
  library(c, state, l, height);
  c.scale = SDL_min(1.0f, (height - 78) / 746.0f);
  inspect(c, l + 30, b - l - 60, &r, ready);
  settings(c, b + 17, width - b - 50, &r);
  c.scale = 1;
  if (state->statusExpireMs > SDL_GetTicks())
    label(c, 26, height - 53, width - 595, state->statusColor, "%s",
          state->statusLabel);
  else
    label(c, 26, height - 53, width - 595, ink,
          "%d x %d logical    /    Frames   %d    /    %.2f fps",
          sceneSettings.windowWidth, sceneSettings.windowHeight,
          animSettings.frameLimit,
          animSettings.frameDuration > 0 ? 1 / animSettings.frameDuration : 0);
  right = width - 18;
  action_right(c, &right, height - 56, ready ? START : 0,
               animSettings.reviewOpaque3D ? "Study in new folder"
                                             : "Start render",
               205);
  action_right(c, &right, height - 56, ready ? PREVIEW : 0, "Editor preview",
               170);
  action_right(c, &right, height - 56, ready ? EDITOR : 0, "Scene editor", 146);
}
static void notice(MenuRuntimeState *state, const char *text) {
  snprintf(state->statusLabel, sizeof(state->statusLabel), "%s", text);
  state->statusExpireMs = SDL_GetTicks() + 3800;
  state->statusColor = amber;
}
static void activate(int a, MenuRuntimeState *state, bool *running,
                     bool *normal) {
  MenuReview r = {0};
  bool ready = menu_review_current(&r);
  if (a >= SCENE) {
    int i = a - SCENE;
    if (ui.revision != state->catalogRevision ||
        i >= (int)state->manifestOptionCount)
      return;
    animSettings.reviewOpaque3D = false;
    menu_apply_mesh_normal_default();
    ui.issue = 0;
    if (!AnimationSelectSceneSource(SCENE_SOURCE_RUNTIME_SCENE,
                                    state->manifestOptions[i].path, false))
      notice(state, "Scene selection failed");
    else {
      menu_scene_metadata_poll(true);
      SaveAnimationConfig();
    }
  } else if (a == RUN_EV_DOWN || a == RUN_EV_UP)
    animSettings.spectralEV3D =
        SDL_clamp(animSettings.spectralEV3D + (a == RUN_EV_UP ? 1 : -1), -8, 8);
  else if (a == RUN_COMPONENTS)
    animSettings.spectralComponents3D = !animSettings.spectralComponents3D;
  else if (a >= RUN_NORMAL && a < RUN_NORMAL + 4) {
    animSettings.reviewNormals3D = a - RUN_NORMAL;
    RuntimeNative3DPreparedSceneMarkDirty("menu_mesh_override");
  }
  else if (a >= RUN_MODE && a < RUN_NORMAL) {
    animSettings.integratorMode3D = a - RUN_MODE;
    animSettings.reviewOpaque3D = false;
  } else
    switch (a) {
    case ADV:
      ui.visible = false;
      break;
    case SAVE:
      notice(state, SaveAllSettingsChecked()
                        ? "Saved settings. Study and normals are temporary."
                        : "Save failed");
      break;
    case REFRESH:
      animSettings.reviewOpaque3D = false;
      menu_state_refresh_manifest_options(state);
      menu_scene_metadata_poll(true);
      break;
    case PREV:
      ui.page--;
      break;
    case NEXT:
      ui.page++;
      break;
    case ISSUE_BACK:
      ui.issue--;
      break;
    case ISSUE_NEXT:
      ui.issue++;
      break;
    case CLEAR:
      ui.query[0] = 0;
      ui.page = 0;
      break;
    case PREVIEW:
    case EDITOR:
      if (!ready)
        return;
      animSettings.reviewOpaque3D = false;
      if (a == PREVIEW)
        menu_setup_launch(state, running, normal, true);
      else
        state->activeView = MENU_VIEW_SCENE_EDITOR;
      break;
    case START:
      if (!ready)
        return;
      animSettings.interactiveMode = false;
      animSettings.deepRenderMode = true;
      fprintf(stderr,
              "[setup] scene=%s engine=%d opaque=%d normals=%d crease=%.1f\n",
              animSettings.runtimeScenePath, animSettings.integratorMode3D,
              animSettings.reviewOpaque3D, animSettings.reviewNormals3D,
              animSettings.reviewCrease3D);
      menu_setup_launch(state, running, normal, false);
      return;
    case RUN_STUDY:
      if (ready && !r.recipe.authored && r.issues &&
          animSettings.integratorMode3D == 6)
        animSettings.reviewOpaque3D = !animSettings.reviewOpaque3D;
      break;
    case RUN_MATCH:
      if (ready && r.frames > 0 && r.first >= 0 && r.fps >= 1 && r.fps <= 240) {
        animSettings.startFrameIndex = r.first;
        animSettings.frameLimit = r.frames;
        animSettings.fps = (int)(r.fps + 0.5);
        animSettings.frameDuration = 1 / r.fps;
        animSettings.resumeFromExistingFrames = false;
      } else
        notice(state, "No supported timeline rate");
      break;
    case RUN_STILL:
      animSettings.startFrameIndex = 0;
      animSettings.frameLimit = 1;
      animSettings.resumeFromExistingFrames = false;
      break;
    case SCALE:
      animSettings.renderScale3D =
          animSettings.renderScale3D >= 4 ? 0 : animSettings.renderScale3D + 1;
      break;
    case RUN_DRAFT:
    case RUN_BALANCED:
    case RUN_FINAL:
      animSettings.spectralSamples3D = a == RUN_DRAFT ? 1 : a == RUN_BALANCED ? 8 : 32;
      animSettings.spectralDepth3D = a == RUN_DRAFT ? 3 : a == RUN_BALANCED ? 6 : 8;
      break;
    case V2DOWN:
    case V2UP:
      animSettings.bounceDepth3D =
          SDL_clamp(animSettings.bounceDepth3D + (a == V2UP ? 1 : -1), 1, 64);
      break;
    case TEMP_DOWN:
    case TEMP_UP:
      animSettings.temporalFrames3D = SDL_clamp(
          animSettings.temporalFrames3D + (a == TEMP_UP ? 1 : -1), 1, 32);
      break;
    case RUN_ANGLE_DOWN:
    case RUN_ANGLE_UP:
      animSettings.reviewCrease3D = SDL_clamp(
          animSettings.reviewCrease3D + (a == RUN_ANGLE_UP ? 5 : -5), 1, 179);
      RuntimeNative3DPreparedSceneMarkDirty("menu_crease_angle");
      break;
    case LESS:
    case MORE:
      animSettings.spectralSamples3D = SDL_clamp(
          animSettings.spectralSamples3D + (a == MORE ? 1 : -1), 1, 512);
      break;
    case DEPTH_DOWN:
    case DEPTH_UP:
      animSettings.spectralDepth3D = SDL_clamp(
          animSettings.spectralDepth3D + (a == DEPTH_UP ? 1 : -1), 1, 12);
      break;
    }
  menu_state_sync_from_anim(state);
}
void menu_run_action(int action, MenuRuntimeState *state) {
  // Only settings are shared. Launch and editor transitions own their event loop.
  switch (action) {
    case RUN_STILL:
    case RUN_MATCH:
      state->editingStartFrame = false;
      state->inputBuffer[0] = 0;
      break;
    case RUN_STUDY:
    case RUN_DRAFT:
    case RUN_BALANCED:
    case RUN_FINAL:
    case RUN_COMPONENTS:
    case RUN_EV_DOWN:
    case RUN_EV_UP:
    case RUN_ANGLE_DOWN:
    case RUN_ANGLE_UP:
    case RUN_MODE + RAY_TRACING_3D_INTEGRATOR_DISNEY_V2:
    case RUN_MODE + RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL:
    case RUN_NORMAL:
    case RUN_NORMAL + 1:
    case RUN_NORMAL + 2:
    case RUN_NORMAL + 3:
      break;
    default:
      return;
  }
  activate(action, state, NULL, NULL);
  RuntimeNative3DPreparedSceneMarkDirty("menu_run_options");
  state->sharedControls.geometry_dirty = true;
}

bool menu_setup_event(SDL_Event *e, TTF_Font **font, MenuRuntimeState *state,
                      bool *running, bool *normal) {
  if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_F2 &&
      !e->key.repeat && animSettings.spaceMode == SPACE_MODE_3D) {
    if (ui.visible)
      activate(ADV, state, running, normal);
    else {
      memset(&ui, 0, sizeof(ui));
      ui.visible = true;
    }
    state->sharedControls.geometry_dirty = true;
    return true;
  }
  if (!ui.visible)
    return false;
  if (e->type == SDL_KEYDOWN && (e->key.keysym.mod & (KMOD_CTRL | KMOD_GUI)) &&
      (e->key.keysym.sym == SDLK_t || e->key.keysym.sym == SDLK_y ||
       e->key.keysym.sym == SDLK_EQUALS || e->key.keysym.sym == SDLK_MINUS ||
       e->key.keysym.sym == SDLK_0)) {
    menu_input_handle_key(e, running, font, state);
    return true;
  }
  SDL_Event activation;
  unsigned key;
  if (menu_shared_controls_route_key(state, e, &activation, &key)) {
    if (key == MENU_CONTROL_SETUP + THEME) {
      ray_tracing_shared_theme_cycle_next();
      ray_tracing_shared_theme_save_persisted();
      menu_state_reload_font(font);
    } else if (key == MENU_CONTROL_startRect)
      activate(START, state, running, normal);
    else if (key > MENU_CONTROL_SETUP)
      activate((int)key - MENU_CONTROL_SETUP, state, running, normal);
    if (key)
      state->sharedControls.geometry_dirty = true;
    return true;
  }
  if (e->type == SDL_KEYDOWN) {
    int k = e->key.keysym.sym;
    size_t n = strlen(ui.query);
    if (k == SDLK_ESCAPE)
      activate(ADV, state, running, normal);
    else if (k == SDLK_BACKSPACE && n) {
      ui.query[n - 1] = 0;
      ui.page = 0;
    } else if (k >= 32 && k < 127 && n + 1 < sizeof(ui.query) &&
               !(e->key.keysym.mod & (KMOD_CTRL | KMOD_GUI | KMOD_ALT))) {
      ui.query[n] = (char)k;
      ui.query[n + 1] = 0;
      ui.page = 0;
    }
  } else if (e->type == SDL_MOUSEWHEEL)
    ui.page -= SDL_clamp(e->wheel.y, -1, 1);
  return true;
}
