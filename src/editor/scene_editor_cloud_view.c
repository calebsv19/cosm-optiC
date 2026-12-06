#include "scene_editor_cloud_view.h"
#include "scene_editor_recorded_lamp.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_render_control.h"
#include "editor/scene_editor_shared_ui.h"
#include "editor/scene_editor_timeline.h"
#include "editor/scene_editor_typography.h"
#include "editor/scene_editor_workspace_profile.h"
#include "import/particle_recording.h"
#include "scene_editor_animation_preview.h"
#include "scene_editor_cloud_sample.h"
#include "scene_editor_document_transaction.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum {
  PROBES,
  DENSITY,
  BOTH,
  AXIS,
  PIN,
  CHECK,
  TRAIL,
  OPEN_STILL,
  FLOOR,
  SCENE,
  LAMP, LAMP_X_MINUS, LAMP_X_PLUS, LAMP_Y_MINUS, LAMP_Y_PLUS, LAMP_Z_MINUS, LAMP_Z_PLUS,
  BUTTON_COUNT
};
static const int axes[][2] = {{1, 2}, {0, 2}, {0, 1}};
static const char *planes[] = {"YZ", "XZ", "XY"};
static struct {
  char path[4096], replay[65], feedback[192], job[64];
  char image[4096];
  bool job_checked;
  char *selected;
  int mode, axis, ordinal;
  bool scene, valid, pinned, trail, lamp_open, coating;
  TimelineSample time, pin;
  unsigned long long revision, pin_revision;
  SDL_Rect buttons[BUTTON_COUNT], plot;
  double requested_seconds;
  SDL_Thread *thread;
  SDL_atomic_t done;
  CloudSample *loading, *visible, *previous;
  VkRendererTexture texture;
  VkRenderer *owner;
  int texture_width, texture_height;
  bool uploaded, upload_failed;
  SDL_Rect viewport;
  unsigned loads, hits, discarded;
} view = {.mode = BOTH, .axis = 1, .ordinal = -1};
static json_object *get(json_object *o, const char *k) {
  return json_object_object_get(o, k);
}
static const char *str(json_object *o, const char *k) {
  return json_object_get_string(get(o, k));
}
static double component(json_object *a, int i) {
  return json_object_get_double(json_object_array_get_idx(a, i));
}
static bool same_time(TimelineSample a, TimelineSample b) {
  return a.absolute_frame == b.absolute_frame &&
         a.subframe_numerator == b.subframe_numerator &&
         a.subframe_denominator == b.subframe_denominator;
}
static void drop_texture(void) {
  if (view.owner) {
    vk_renderer_wait_idle(view.owner);
    vk_renderer_texture_destroy(view.owner, &view.texture);
    view.owner = NULL;
  }
  view.uploaded = view.upload_failed = false;
}
void SceneEditorCloudShutdown(void) {
  if (view.thread)
    SDL_WaitThread(view.thread, NULL);
  SceneEditorCloudFree(view.loading);
  SceneEditorCloudFree(view.visible);
  SceneEditorCloudFree(view.previous);
  SDL_free(view.selected);
  drop_texture();
  memset(&view, 0, sizeof(view));
  view.mode = BOTH;
  view.axis = 1;
  view.ordinal = -1;
}
static int worker(void *p) {
  SceneEditorCloudLoad(p);
  SDL_AtomicSet(&view.done, 1);
  return 0;
}
static bool matches(const CloudSample *s, json_object *row) {
  return s && row && (!view.trail || s->request.include_trail) &&
         !strcmp(s->request.field_sha, str(row, "field_sha256")) &&
         !strcmp(s->request.population_sha, str(row, "population_sha256")) &&
         s->request.step == json_object_get_int(get(row, "step"));
}
static json_object *requested(void) {
  json_object *b = ParticleRecordingActive();
  TimelineSample now;
  if (!b || !SceneEditorTimelineCurrentSample(&now))
    return NULL;
  unsigned long long rev = SceneEditorDocumentRevision();
  if (!view.valid || !same_time(now, view.time) || rev != view.revision) {
    RayEvaluatedSceneSnapshot snap;
    view.valid = false;
    if (!SceneEditorTimelineCopyEvaluated(&snap) || !snap.has_sequence)
      return NULL;
    view.ordinal = ParticleRecordingIndex(b, snap.sequence.simulation_time);
    view.revision = rev;
    view.time = now;
    view.valid = view.ordinal >= 0;
    if (view.pinned && rev != view.pin_revision) {
      view.pinned = false;
      snprintf(view.feedback, sizeof(view.feedback),
               "Scene changed. Pin the edited shot again.");
    }
  }
  if (!view.valid)
    return NULL;
  json_object *row = json_object_array_get_idx(get(b, "frames"), view.ordinal),
              *dt = get(b, "step_seconds");
  view.requested_seconds = json_object_get_int64(get(row, "step")) *
                           json_object_get_double(get(dt, "numerator")) /
                           json_object_get_double(get(dt, "denominator"));
  return row;
}
static void update(json_object *row) {
  if (view.thread && SDL_AtomicGet(&view.done)) {
    SDL_WaitThread(view.thread, NULL);
    view.thread = NULL;
    if (matches(view.loading, row)) {
      SceneEditorCloudFree(view.previous);
      view.previous = view.visible;
      view.visible = view.loading;
      view.uploaded = view.upload_failed = false;
    } else {
      SceneEditorCloudFree(view.loading);
      view.discarded++;
    }
    view.loading = NULL;
  }
  if (!row || matches(view.visible, row))
    return;
  if (matches(view.previous, row)) {
    CloudSample *v = view.previous;
    view.previous = view.visible;
    view.visible = v;
    view.hits++;
    view.uploaded = view.upload_failed = false;
    return;
  }
  if (view.thread)
    return;
  CloudSample *v = calloc(1, sizeof(*v));
  if (!v || !SceneEditorCloudRequest(view.path,
                                     get(ParticleRecordingActive(), "frames"),
                                     view.ordinal, view.trail,
                                     view.requested_seconds, &v->request)) {
    free(v);
    snprintf(view.feedback, sizeof(view.feedback),
             "Could not resolve recorded assets.");
    return;
  }
  view.loading = v;
  SDL_AtomicSet(&view.done, 0);
  view.thread = SDL_CreateThread(worker, "optiC cloud", v);
  if (view.thread)
    view.loads++;
  else {
    free(v);
    view.loading = NULL;
    snprintf(view.feedback, sizeof(view.feedback),
             "Could not start cloud reader.");
  }
}
static json_object *array3(double a, double b, double c) {
  json_object *out = json_object_new_array();
  json_object_array_add(out, json_object_new_double(a));
  json_object_array_add(out, json_object_new_double(b));
  json_object_array_add(out, json_object_new_double(c));
  return out;
}
json_object *SceneEditorCloudObservation(const RayEvaluatedSceneSnapshot *s) {
  json_object *b = ParticleRecordingActive();
  if (!b || !s || !s->has_sequence)
    return NULL;
  json_object *result = ParticleRecordingSample(b, s->sequence.simulation_time);
  if (!result)
    return NULL;
  TimelineSample at = s->frame.sample;
  json_object_object_add(result, "frame",
                         json_object_new_int64(at.absolute_frame));
  json_object *fraction = json_object_new_array();
  json_object_array_add(fraction, json_object_new_int64(at.subframe_numerator));
  json_object_array_add(fraction,
                        json_object_new_int64(at.subframe_denominator));
  json_object_object_add(result, "subframe", fraction);
  json_object_object_add(result, "phase_sha256",
                         json_object_get(get(b, "phase_sha256")));
  json_object_object_add(result, "replay_sha256",
                         json_object_get(get(b, "replay_sha256")));
  json_object_object_add(result, "camera_id",
                         json_object_new_string(s->camera.target_id));
  json_object_object_add(
      result, "camera_position_m",
      array3(s->camera.position.x, s->camera.position.y, s->camera.position.z));
  json_object_object_add(result, "yaw_pitch_fov",
                         array3(s->camera.yaw_radians, s->camera.pitch_radians,
                                s->camera.fov_y_degrees));
  json_object_object_add(result, "zoom",
                         json_object_new_double(s->camera.zoom));
  json_object_object_add(result, "light_id",
                         json_object_new_string(s->light.runtime_light_id));
  json_object_object_add(
      result, "light_position_m",
      array3(s->light.position.x, s->light.position.y, s->light.position.z));
  json_object_object_add(result, "light_intensity",
                         json_object_new_double(s->light.intensity));
  json_object *ray =
      get(get(document_authoring_root(), "extensions"), "ray_tracing");
  json_object *sources =
                  get(get(get(ray, "spectral_transport_v1"), "surface_map"),
                      "sources"),
              *copy = NULL;
  if (!sources || json_object_deep_copy(sources, &copy, NULL)) {
    json_object_put(result);
    return NULL;
  }
  json_object_object_add(result, "spectral_sources", copy);
  return result;
}
bool SceneEditorCloudPin(char *message, size_t size) {
  if (!ParticleRecordingActive() ||
      strcmp(view.path, SceneEditorDocumentPath()) ||
      !matches(view.visible, requested()) || view.visible->error[0]) {
    snprintf(message, size, "Wait for the requested sample to appear.");
    return false;
  }
  view.pin = view.time;
  view.pin_revision = view.revision;
  view.pinned = true;
  snprintf(message, size, "Pinned %.3f s at frame %lld + %u/%u",
           view.visible->request.seconds, (long long)view.pin.absolute_frame,
           view.pin.subframe_numerator, view.pin.subframe_denominator);
  return true;
}
bool SceneEditorCloudCheck(char *message, size_t size) {
  if (!view.pinned || strcmp(view.path, SceneEditorDocumentPath()) ||
      view.pin_revision != SceneEditorDocumentRevision()) {
    snprintf(message, size,
             "Pin the current shot before running an optical check.");
    return false;
  }
  static unsigned serial;
  char id[64];
  snprintf(id, sizeof(id), "cloud-%lld-%d-%u", (long long)time(NULL),
           (int)getpid(), ++serial);
  if (!SceneEditorCloudRender(id, view.pin, view.pin_revision, message, size))
    return false;
  strcpy(view.job, id);
  view.job_checked = false;
  view.image[0] = 0;
  snprintf(message, size, "Rendering pinned frame %lld.",
           (long long)view.pin.absolute_frame);
  return true;
}
static void make_texture(SDL_Renderer *r, const CloudSample *v) {
  int h = axes[view.axis][1], w = axes[view.axis][0], nx = v->dims[w],
      ny = v->dims[h];
  if (view.owner && (view.owner != r || nx != view.texture_width ||
                     ny != view.texture_height))
    drop_texture();
  json_object *floor = get(v->population,"floor_state"), *cells = get(floor,"relative_loading");
  int side = json_object_get_int(get(floor,"side"));
  bool coating = view.coating && view.axis==2 && side>0 && side<=32 &&
                 json_object_is_type(cells,json_type_array) && json_object_array_length(cells)==(size_t)side*side;
  double x0=json_object_get_double(get(floor,"x_m")), y0=json_object_get_double(get(floor,"y_m"));
  double dx=json_object_get_double(get(floor,"dx_m")), dy=json_object_get_double(get(floor,"dy_m"));
  uint8_t *pixels = malloc((size_t)nx * ny * 4);
  if (pixels) {
    for (int y = 0; y < ny; y++) {
      uint8_t *dest = pixels + 4 * nx * (ny - 1 - y);
      for (int x = 0; x < nx; x++) {
        double t =
            fmin(1., log1p(v->columns[view.axis][y * nx + x]) / log(101.));
        if (coating && dx>0 && dy>0) {
          double u=(v->origin[0]+x*v->spacing-x0)/dx, vcoord=(v->origin[1]+y*v->spacing-y0)/dy;
          if (u>=0 && u<side && vcoord>=0 && vcoord<side) {
            double load=json_object_get_double(json_object_array_get_idx(cells,(int)vcoord*side+(int)u));
            double amount=fmin(1,fabs(load-1));
            const uint8_t neutral[]={128,138,147}, low[]={190,87,44}, high[]={46,186,160};
            const uint8_t *color=load<1 ? low : high;
            for (int channel=0;channel<3;channel++)
              *dest++=lround(neutral[channel]*(1-amount)+color[channel]*amount);
            *dest++=255;
            continue;
          }
        }
        *dest++ = 14 + lround(168 * t * t);
        *dest++ = 23 + lround(190 * t);
        *dest++ = 32 + lround(186 * t);
        *dest++ = 255;
      }
    }
    if (view.owner)
      view.uploaded =
          vk_renderer_texture_update_rgba_subrect(
              r, &view.texture, pixels, nx * 4, 0, 0, nx, ny) == VK_SUCCESS;
    else if (vk_renderer_texture_create_from_rgba(
                 r, pixels, nx, ny, VK_FILTER_NEAREST, &view.texture) ==
             VK_SUCCESS) {
      view.uploaded = true;
      view.owner = r;
      view.texture_width = nx;
      view.texture_height = ny;
    }
    free(pixels);
  }
  if (!view.uploaded) {
    view.upload_failed = true;
    snprintf(view.feedback, sizeof(view.feedback),
             "Could not display the density projection.");
  }
}
static SDL_Point point(const CloudSample *s, json_object *p) {
  int a = axes[view.axis][0], b = axes[view.axis][1];
  json_object *pos = get(p, "position_m");
  double x = (component(pos, a) - s->origin[a]) / s->spacing + .5;
  double y = (component(pos, b) - s->origin[b]) / s->spacing + .5;
  return (SDL_Point){view.plot.x + lround(x * view.plot.w / s->dims[a]),
                     view.plot.y + view.plot.h -
                         lround(y * view.plot.h / s->dims[b])};
}
static void draw_trail(SDL_Renderer *renderer, CloudSample *sample) {
  if (!view.trail || !view.selected || !sample->request.include_trail)
    return;
  SDL_Point previous = {0};
  bool have_previous = false;
  SDL_SetRenderDrawColor(renderer, 242, 164, 72, 255);
  for (int i = 0; i <= sample->request.trail_count; i++) {
    json_object *pop = i == sample->request.trail_count ? sample->population
                                                        : sample->trail[i];
    json_object *probes = pop ? get(pop, "particles") : NULL;
    bool found = false;
    for (size_t j = 0; probes && j < json_object_array_length(probes); j++) {
      json_object *p = json_object_array_get_idx(probes, j);
      if (strcmp(str(p, "id"), view.selected))
        continue;
      SDL_Point current = point(sample, p);
      if (have_previous)
        SDL_RenderDrawLine(renderer, previous.x, previous.y, current.x,
                           current.y);
      previous = current;
      found = true;
      break;
    }
    have_previous = found;
  }
}
static void label(SDL_Renderer *r, SDL_Rect rect, const char *s, SDL_Color c) {
  SceneEditorLabelLeft(r, rect, s, c);
}
static void plot(SDL_Renderer *r, SDL_Rect area, CloudSample *s) {
  int w = s->dims[axes[view.axis][0]], h = s->dims[axes[view.axis][1]];
  double scale = fmin((double)area.w / w, (double)area.h / h);
  view.plot = (SDL_Rect){0, 0, lround(w * scale), lround(h * scale)};
  view.plot.x = area.x + (area.w - view.plot.w) / 2;
  view.plot.y = area.y + (area.h - view.plot.h) / 2;
  SDL_SetRenderDrawColor(r, 14, 23, 32, 255);
  SDL_RenderFillRect(r, &view.plot);
  if (view.mode != PROBES) {
    if (!view.uploaded && !view.upload_failed)
      make_texture(r, s);
    if (view.uploaded)
      vk_renderer_draw_texture(r, &view.texture, NULL, &view.plot);
  }
  SDL_SetRenderDrawColor(r, 63, 85, 96, 255);
  SDL_RenderDrawRect(r, &view.plot);
  if (view.mode == DENSITY)
    return;
  draw_trail(r, s);
  json_object *probes = get(s->population, "particles");
  for (size_t i = 0; i < json_object_array_length(probes); i++) {
    json_object *p = json_object_array_get_idx(probes, i);
    SDL_Point at = point(s, p);
    bool sel = view.selected && !strcmp(view.selected, str(p, "id"));
    SDL_SetRenderDrawColor(r, 12, 20, 25, 255);
    SDL_Rect border = {at.x - 5, at.y - 5, 11, 11};
    SDL_RenderDrawRect(r, &border);
    SDL_SetRenderDrawColor(r, sel ? 255 : 237, sel ? 196 : 245, sel ? 83 : 248,
                           255);
    SDL_Rect mark = {at.x - 4, at.y - 4, 9, 9};
    SDL_RenderDrawRect(r, &mark);
    SDL_RenderDrawPoint(r, at.x, at.y);
    if (sel) {
      SDL_Rect ring = {at.x - 7, at.y - 7, 15, 15};
      SDL_RenderDrawRect(r, &ring);
    }
  }
}
static void selected_label(char *out, size_t size, CloudSample *s) {
  json_object *probes = get(s->population, "particles");
  for (size_t i = 0; view.selected && i < json_object_array_length(probes);
       i++) {
    json_object *p = json_object_array_get_idx(probes, i);
    if (strcmp(view.selected, str(p, "id")))
      continue;
    json_object *v = get(p, "velocity_m_s");
    snprintf(out, size,
             "Probe %s   ·   r %.3g µm   ·   %.0f represented   ·   v (%.3g, "
             "%.3g, %.3g) m/s",
             view.selected, 1e6 * json_object_get_double(get(p, "radius_m")),
             json_object_get_double(get(p, "optical_multiplicity")),
             component(v, 0), component(v, 1), component(v, 2));
    return;
  }
  snprintf(out, size, "%zu probes   ·   %.0f represented",
           json_object_array_length(probes), s->represented);
}
json_object *SceneEditorCloudRead(void) {
  json_object *o = json_object_new_object();
  if (!ParticleRecordingActive() || !view.valid ||
      strcmp(view.path, SceneEditorDocumentPath()))
    return o;
  json_object_object_add(o, "requested_seconds",
                         json_object_new_double(view.requested_seconds));
  json_object_object_add(o, "requested_ordinal",
                         json_object_new_int(view.ordinal));
  json_object_object_add(o, "reads", json_object_new_int64(view.loads));
  json_object_object_add(o, "cache_hits", json_object_new_int64(view.hits));
  json_object_object_add(o, "discarded", json_object_new_int64(view.discarded));
  json_object_object_add(o, "trail", json_object_new_boolean(view.trail));
  json_object_object_add(o, "plane", json_object_new_string(planes[view.axis]));
  json_object_object_add(o, "view",
                         json_object_new_string(view.scene          ? "Scene"
                                                : view.mode == BOTH ? "Both"
                                                : view.mode == DENSITY
                                                    ? "Density"
                                                    : "Probes"));
  CloudSample *s = view.visible;
  if (!s || s->error[0]) {
    if (s)
      json_object_object_add(o, "error", json_object_new_string(s->error));
    return o;
  }
  json_object_object_add(o, "trail_ready",
                         json_object_new_boolean(s->request.include_trail &&
                                                 !s->trail_incomplete));
  json_object *floor_state=get(s->population,"floor_state");
  if (floor_state) {
    json_object_object_add(o,"patch",json_object_get(get(floor_state,"patch")));
    json_object_object_add(o,"mass",json_object_get(get(floor_state,"mass")));
    json_object_object_add(o,"floor_load_visible",json_object_new_boolean(view.coating && view.axis==2));
    SDL_Rect button=view.buttons[FLOOR];
    if (button.w>0) {
      json_object *center=json_object_new_array();
      json_object_array_add(center,json_object_new_int(button.x+button.w/2));
      json_object_array_add(center,json_object_new_int(button.y+button.h/2));
      json_object_object_add(o,"floor_button_center",center);
    }
  }
  json_object_object_add(o, "visible_step",
                         json_object_new_int(s->request.step));
  json_object_object_add(o, "visible_seconds",
                         json_object_new_double(s->request.seconds));
  json_object_object_add(o, "field_sha256",
                         json_object_new_string(s->request.field_sha));
  json_object_object_add(o, "population_sha256",
                         json_object_new_string(s->request.population_sha));
  json_object_object_add(o, "load_ms", json_object_new_double(s->elapsed_ms));
  json_object_object_add(o, "projection_bytes",
                         json_object_new_int64(s->projection_bytes));
  json_object_object_add(o, "represented_count",
                         json_object_new_double(s->represented));
  json_object *area = json_object_new_array();
  int rect[] = {view.plot.x, view.plot.y, view.plot.w, view.plot.h};
  for (int i = 0; i < 4; i++)
    json_object_array_add(area, json_object_new_int(rect[i]));
  json_object_object_add(o, "plot", area);
  if (view.selected) {
    json_object *probes = get(s->population, "particles");
    for (size_t i = 0; i < json_object_array_length(probes); i++) {
      json_object *p = json_object_array_get_idx(probes, i);
      if (!strcmp(view.selected, str(p, "id"))) {
        json_object_object_add(o, "selected_probe", json_object_get(p));
        break;
      }
    }
  }
  if (view.job[0])
    json_object_object_add(o, "job", json_object_new_string(view.job));
  return o;
}
bool SceneEditorCloudOwnsViewport(SDL_Rect area) {
  return ParticleRecordingActive() &&
         SceneEditorWorkspaceProfileGet() == SCENE_WORKSPACE_RENDER &&
         !view.scene && area.w >= 260 && area.h >= 200;
}
bool SceneEditorCloudDraw(SDL_Renderer *r, SDL_Rect vp) {
  memset(view.buttons, 0, sizeof(view.buttons));
  view.plot = (SDL_Rect){0};
  json_object *b = ParticleRecordingActive();
  if (!b || SceneEditorWorkspaceProfileGet() != SCENE_WORKSPACE_RENDER ||
      vp.w < 260 || vp.h < 200)
    return false;
  const char *path = SceneEditorDocumentPath(), *sha = str(b, "replay_sha256");
  if (strcmp(view.path, path) || strcmp(view.replay, sha)) {
    SceneEditorCloudShutdown();
    snprintf(view.path, sizeof(view.path), "%s", path);
    snprintf(view.replay, sizeof(view.replay), "%s", sha);
  }
  view.viewport = vp;
  if (!view.scene) {
    SDL_SetRenderDrawColor(r, 17, 24, 31, 255);
    SDL_RenderFillRect(r, &vp);
  }
  view.buttons[SCENE] = (SDL_Rect){vp.x + 8, vp.y + 44, 92, 25};
  SceneEditorSharedUiPanelButton(r, 19, SCENE + 1, view.buttons[SCENE],
                                 view.scene ? "Cloud view" : "Scene view",
                                 false, true);
  if (view.scene)
    return false;
  json_object *row = requested();
  update(row);
  int x = vp.x + 8, y = vp.y + 77;
  double lamp[3];
  if (SceneEditorRecordedLampPosition(lamp)) {
    view.buttons[LAMP]=(SDL_Rect){vp.x+104,vp.y+44,83,25};
    SceneEditorSharedUiPanelButton(r,19,LAMP+1,view.buttons[LAMP],"Beam lamp",view.lamp_open,true);
    if (view.lamp_open) {
      char pos[128];
      snprintf(pos,sizeof(pos),"Origin (m)   X %.3f   Y %.3f   Z %.3f",lamp[0],lamp[1],lamp[2]);
      label(r,(SDL_Rect){x,y,vp.w-16,20},pos,(SDL_Color){221,233,238,255});
      y+=23;
      const char *buttons[]={"X−","X+","Y−","Y+","Z−","Z+"};
      for (int i=0;i<6;i++) {
        view.buttons[LAMP_X_MINUS+i]=(SDL_Rect){x+i*39,y,36,24};
        SceneEditorSharedUiPanelButton(r,19,LAMP_X_MINUS+i+1,view.buttons[LAMP_X_MINUS+i],buttons[i],false,true);
      }
      y+=27;
      label(r,(SDL_Rect){x,y,vp.w-16,18},"Step 1 cm   ·   Shift 10 cm",(SDL_Color){158,183,197,255});
      y+=21;
    }
  }
  if (view.job[0] && !view.job_checked && !SceneEditorRenderActive()) {
    char why[256] = {0};
    json_object *job =
        SceneEditorRenderJobRead(view.job, true, why, sizeof(why));
    bool ok = job && json_object_get_boolean(get(job, "artifact_integrity")) &&
              str(job, "image_path");
    if (ok)
      snprintf(view.image, sizeof(view.image), "%s", str(job, "image_path"));
    snprintf(view.feedback, sizeof(view.feedback),
             ok ? "Pinned still ready · %s" : "Optical check failed · %.120s",
             ok                              ? view.job
             : job && str(job, "diagnostic") ? str(job, "diagnostic")
                                             : why);
    if (job)
      json_object_put(job);
    view.job_checked = true;
  }
  const char *names[] = {"Probes",          "Density",      "Both",
                         planes[view.axis], "Pin playhead", "Optical check",
                         "Trail",           "Open still", "Floor load"};
  int widths[] = {62, 68, 49, 44, 94, 99, 46, 76, 83};
  for (int i = 0; i < SCENE; i++) {
    if (i == FLOOR && !get(ParticleRecordingActive(),"floor_motion_v1")) continue;
    if (i == OPEN_STILL && !view.image[0])
      continue;
    if (x + widths[i] > vp.x + vp.w - 8) {
      y += 29;
      x = vp.x + 8;
    }
    view.buttons[i] = (SDL_Rect){x, y, widths[i], 25};
    x += widths[i] + 4;
    bool ready = matches(view.visible, row) && !view.visible->error[0];
    SceneEditorSharedUiPanelButton(r, 19, i + 1, view.buttons[i], names[i],
                                   i == view.mode || (i == TRAIL && view.trail) || (i == FLOOR && view.coating),
                                   i == PIN ? ready
                                            : i != CHECK || view.pinned);
  }
  SDL_Color ink = {221, 233, 238, 255}, muted = {158, 183, 197, 255};
  char info[320];
  CloudSample *s = view.visible;
  if (s && !s->error[0])
    snprintf(info, sizeof(info), "Visible %.3f s   ·   Requested %.3f s",
             s->request.seconds, view.requested_seconds);
  else
    snprintf(info, sizeof(info), "Loading %.3f s", view.requested_seconds);
  if (s && !s->error[0] && get(s->population,"floor_state")) {
    json_object *f=get(s->population,"floor_state"), *m=get(f,"mass");
    snprintf(info,sizeof(info),"%s  %.3f ms   |   Floor %.4f mg   Air %.4f mg   Returned %.4f mg",
      str(f,"patch"),1000*s->request.seconds,1e6*json_object_get_double(get(m,"attached_kg")),
      1e6*json_object_get_double(get(m,"airborne_kg")),1e6*json_object_get_double(get(m,"returned_on_patch_kg")));
  }
  label(r, (SDL_Rect){vp.x + 12, y + 29, vp.w - 24, 22}, info, ink);
  SDL_Rect area = {vp.x + 20, y + 58, vp.w - 40, vp.y + vp.h - y - 130};
  if (s && !s->error[0] && area.h >= 12) {
    plot(r, area, s);
    selected_label(info, sizeof(info), s);
    label(r, (SDL_Rect){vp.x + 12, vp.y + vp.h - 65, vp.w - 24, 21}, info, ink);
    snprintf(
        info, sizeof(info),
        "%s projection   ·   %.3g m grid   ·   Full scale %.3g particles/m² "
        "(log)",
        planes[view.axis], s->spacing, 100 * s->reference_density);
    if (view.coating && view.axis==2 && get(s->population,"floor_state"))
      snprintf(info,sizeof(info),"Surface loading   ·   Rust: depleted   Gray: initial   Teal: 2× initial or higher");
    label(r, (SDL_Rect){vp.x + 12, vp.y + vp.h - 43, vp.w - 24, 20}, info,
          muted);
  }
  label(r, (SDL_Rect){vp.x + 12, vp.y + vp.h - 22, vp.w - 24, 20},
        s && s->error[0] ? s->error
        : view.trail && s && s->trail_incomplete
            ? "Trail has a missing or changed sample."
            : view.feedback,
        muted);
  return true;
}
bool SceneEditorCloudEvent(const SDL_Event *e) {
  if (e->type != SDL_MOUSEBUTTONDOWN || e->button.button != SDL_BUTTON_LEFT ||
      !ParticleRecordingActive() ||
      SceneEditorWorkspaceProfileGet() != SCENE_WORKSPACE_RENDER ||
      SceneEditorWorkspaceProfileMenuOpen() ||
      strcmp(view.path, SceneEditorDocumentPath()))
    return false;
  SDL_Point at = {e->button.x, e->button.y};
  for (int i = 0; i < BUTTON_COUNT; i++)
    if (SDL_PointInRect(&at, &view.buttons[i])) {
      if (i == LAMP) view.lamp_open=!view.lamp_open;
      else if (i>=LAMP_X_MINUS && i<=LAMP_Z_PLUS) {
        int k=i-LAMP_X_MINUS;
        double step=(SDL_GetModState() & KMOD_SHIFT) ? .10 : .01;
        SceneEditorRecordedLampMove(k/2,(k%2 ? step : -step),SceneEditorDocumentRevision(),view.feedback,sizeof(view.feedback));
      } else if (i <= BOTH) {
        if (view.coating) view.uploaded=view.upload_failed=false;
        view.coating=false;
        view.mode=i;
      }
      else if (i == FLOOR) {
        view.coating=!view.coating;
        view.axis=2; view.mode=DENSITY;
        view.uploaded=view.upload_failed=false;
      } else if (i == AXIS) {
        view.coating=false;
        view.axis = (view.axis + 1) % 3;
        view.uploaded = view.upload_failed = false;
      } else if (i == SCENE)
        view.scene = !view.scene;
      else if (i == TRAIL)
        view.trail = !view.trail;
      else if (i == PIN)
        SceneEditorCloudPin(view.feedback, sizeof(view.feedback));
      else if (i == OPEN_STILL) {
        if (view.image[0] && !SceneEditorPreviewOpenLocalFile(view.image))
          snprintf(view.feedback, sizeof(view.feedback),
                   "Could not open the still.");
      } else if (i == CHECK)
        SceneEditorCloudCheck(view.feedback, sizeof(view.feedback));
      return true;
    }
  CloudSample *s = view.visible;
  if (view.scene || view.mode == DENSITY || !SDL_PointInRect(&at, &view.plot) ||
      !matches(s, requested()) || s->error[0])
    return !view.scene && SDL_PointInRect(&at, &view.viewport);
  json_object *probes = get(s->population, "particles");
  const char *chosen = NULL, *first = NULL;
  bool after_selected = false;
  int best = 82;
  for (size_t i = 0; i < json_object_array_length(probes); i++) {
    json_object *p = json_object_array_get_idx(probes, i);
    SDL_Point q = point(s, p);
    int dx = q.x - at.x, dy = q.y - at.y;
    if (abs(dx) > 9 || abs(dy) > 9)
      continue;
    int d = dx * dx + dy * dy;
    if (d < best) {
      first = chosen = str(p, "id");
      best = d;
      after_selected = false;
    } else if (d == best && after_selected) {
      chosen = str(p, "id");
      after_selected = false;
    }
    if (d == best && view.selected && !strcmp(str(p, "id"), view.selected)) {
      chosen = first;
      after_selected = true;
    }
  }
  if (chosen) {
    char *copy = SDL_strdup(chosen);
    if (copy) {
      SDL_free(view.selected);
      view.selected = copy;
    }
  }
  return true;
}
