#include "editor/scene_editor_cloud_view.h"
#include "../src/editor/scene_editor_recorded_lamp.h"
#include "editor/scene_editor_lighting.h"
#include <sys/resource.h>

static json_object *cloud_visible(SceneEditor *editor, int step) {
  Uint64 started = SDL_GetPerformanceCounter();
  Uint64 deadline = SDL_GetTicks64() + 15000;
  do {
    SceneEditorSessionRuntimeRender(editor);
    json_object *read = SceneEditorCloudRead();
    json_object *v = json_object_object_get(read, "visible_step");
    if (v && json_object_get_int(v) == step &&
        (!json_object_get_boolean(json_object_object_get(read, "trail")) ||
         json_object_get_boolean(
             json_object_object_get(read, "trail_ready")))) {
      double ms = 1000. * (SDL_GetPerformanceCounter() - started) /
                  SDL_GetPerformanceFrequency();
      printf(
          "Cloud visible step %d after %.3f ms (%lld loads, %lld cache hits)\n",
          step, ms,
          (long long)json_object_get_int64(
              json_object_object_get(read, "reads")),
          (long long)json_object_get_int64(
              json_object_object_get(read, "cache_hits")));
      json_object_object_add(read, "wait_ms", json_object_new_double(ms));
      return read;
    }
    json_object_put(read);
    SDL_Delay(4);
  } while (SDL_GetTicks64() < deadline);
  assert(!"cloud sample timed out");
  return NULL;
}
static void cloud_ui_click(SceneEditor *editor, int x, int y) {
  click(editor, (SDL_Rect){x, y, 1, 1});
  SceneEditorSessionRuntimeRender(editor);
}
static void cloud_check_job(SceneEditor *editor, const char *name, int step,
                            TimelineSample pin) {
  char why[256];
  assert(SceneEditorCloudPin(why, sizeof(why)));
  assert(SceneEditorTimelineSeek(
      1)); /* The still stays pinned when the playhead moves. */
  assert(SceneEditorCloudCheck(why, sizeof(why)));
  while (SceneEditorRenderActive()) {
    SceneEditorRenderPoll();
    SDL_Delay(5);
  }
  SceneEditorSessionRuntimeRender(editor);
  json_object *view = SceneEditorCloudRead();
  json_object *job = SceneEditorRenderJobRead(
      json_object_get_string(json_object_object_get(view, "job")), true, why,
      sizeof(why));
  assert(job && json_object_get_boolean(
                    json_object_object_get(job, "artifact_integrity")));
  json_object *obs = json_object_object_get(job, "recorded_observation");
  assert(obs &&
         json_object_get_int(json_object_object_get(obs, "step")) == step);
  json_object *frac = json_object_object_get(obs, "subframe");
  assert(json_object_get_int(json_object_object_get(obs, "frame")) ==
         pin.absolute_frame);
  assert(json_object_get_int64(json_object_array_get_idx(frac, 0)) ==
         pin.subframe_numerator);
  assert(json_object_get_int64(json_object_array_get_idx(frac, 1)) ==
         pin.subframe_denominator);
  assert(json_object_to_file(name, job) == 0);
  json_object_put(job);
  json_object_put(view);
}
static void cloud_acceptance(SceneEditor *editor, bool fractional) {
  choose_menu(editor, -1, SCENE_WORKSPACE_RENDER);
  if (fractional) {
    TimelineSample t = {2, 2, 5};
    assert(SceneEditorTimelineSeekSample(t));
    json_object_put(cloud_visible(editor, 10));
    cloud_check_job(editor, "fractional.json", 10, t);
    return;
  }
  SceneEditorPaneLayout l;
  assert(SceneEditorGetPaneLayout(&l));
  SDL_Rect vp = l.viewport_rect;
  const int steps[] = {0, 100, 300};
  json_object *metrics = json_object_new_array();
  for (int i = 0; i < 3; i++) {
    assert(SceneEditorTimelineSeek(steps[i] * 3 / 10));
    json_object *v = cloud_visible(editor, steps[i]);
    char path[4096];
    snprintf(path, sizeof(path), "%s", SceneEditorDocumentPath());
    char *leaf = strrchr(path, '/');
    assert(leaf);
    snprintf(leaf + 1, sizeof(path) - (leaf + 1 - path),
             "source/%d-population.json", steps[i]);
    json_object *pop = json_object_from_file(path);
    assert(pop);
    json_object *grid = json_object_object_get(pop, "grid"),
                *particles = json_object_object_get(pop, "particles");
    json_object *p = json_object_array_get_idx(particles, 0),
                *xyz = json_object_object_get(p, "position_m"),
                *origin = json_object_object_get(grid, "origin_m"),
                *dims = json_object_object_get(grid, "dimensions"),
                *rect = json_object_object_get(v, "plot");
    int xy[2];
    const int axes[] = {0, 2};
    for (int k = 0; k < 2; k++) {
      int a = axes[k];
      double spacing =
          json_object_get_double(json_object_object_get(grid, "spacing_m"));
      double cell =
          (json_object_get_double(json_object_array_get_idx(xyz, a)) -
           json_object_get_double(json_object_array_get_idx(origin, a))) /
              spacing +
          .5;
      double t = cell / json_object_get_int(json_object_array_get_idx(dims, a));
      xy[k] =
          json_object_get_int(json_object_array_get_idx(rect, k)) +
          lround((k ? 1 - t : t) *
                 json_object_get_int(json_object_array_get_idx(rect, k + 2)));
    }
    if (i == 0)
      cloud_ui_click(editor, xy[0], xy[1]);
    double wait_ms =
        json_object_get_double(json_object_object_get(v, "wait_ms"));
    json_object_put(v);
    v = SceneEditorCloudRead();
    json_object_object_add(v, "wait_ms", json_object_new_double(wait_ms));
    assert(json_object_equal(json_object_object_get(v, "selected_probe"), p));
    assert(fabs(json_object_get_double(
                    json_object_object_get(v, "represented_count")) -
                240000) < .1);
    json_object_array_add(metrics, v);
    json_object_put(pop);
    char image[64];
    snprintf(image, sizeof(image), "combined-%d.ppm", steps[i]);
    capture(editor, image);
  }
  cloud_ui_click(editor, vp.x + 40, vp.y + 89);
  json_object *v = SceneEditorCloudRead();
  assert(!strcmp(json_object_get_string(json_object_object_get(v, "view")),
                 "Probes"));
  json_object_put(v);
  cloud_ui_click(editor, vp.x + 100, vp.y + 89);
  capture(editor, "density.ppm");
  cloud_ui_click(editor, vp.x + 170, vp.y + 89);
  cloud_ui_click(editor, vp.x + 215, vp.y + 89);
  capture(editor, "orthogonal.ppm");
  cloud_ui_click(editor, vp.x + 470, vp.y + 89);
  v = cloud_visible(editor, 300);
  assert(json_object_get_boolean(json_object_object_get(v, "trail_ready")));
  json_object_put(v);
  capture(editor, "trail.ppm");
  cloud_ui_click(editor, vp.x + 470, vp.y + 89);
  /* Load in flight, a burst of reverse seeks, then a light edit and playback.
   */
  assert(SceneEditorTimelineSeek(87));
  SceneEditorSessionRuntimeRender(editor);
  for (int f = 84; f >= 0; f -= 3)
    assert(SceneEditorTimelineSeek(f));
  char why[256];
  assert(SceneEditorLightingEnvironmentValue("ambient_strength", .31));
  assert(SceneEditorDocumentUndo(why, sizeof(why)));
  json_object_put(cloud_visible(editor, 0));
  SceneEditorTimelineTogglePlaying();
  SDL_Delay(125);
  SceneEditorSessionRuntimeRender(editor);
  SceneEditorTimelinePause();
  assert(SceneEditorTimelineSeek(30));
  json_object_put(cloud_visible(editor, 100));
  assert(SceneEditorTimelineSeek(0));
  v = cloud_visible(editor, 0);
  json_object_array_add(metrics, v);
  struct rusage usage;
  assert(getrusage(RUSAGE_SELF, &usage) == 0);
  printf("Process peak RSS (platform ru_maxrss) %ld\n", usage.ru_maxrss);
  assert(json_object_to_file("measurements.json", metrics) == 0);
  json_object_put(metrics);
  cloud_check_job(editor, "zero.json", 0, (TimelineSample){0, 0, 1});
  assert(SceneEditorTimelineSeek(30));
  json_object_put(cloud_visible(editor, 100));
  cloud_check_job(editor, "one.json", 100, (TimelineSample){30, 0, 1});
}

static void recorded_lamp_acceptance(SceneEditor *editor) {
    choose_menu(editor,-1,SCENE_WORKSPACE_RENDER);
    assert(SceneEditorTimelineSeek(30));
    json_object_put(cloud_visible(editor,100));
    SceneEditorPaneLayout layout;
    assert(SceneEditorGetPaneLayout(&layout));
    SDL_Rect vp=layout.viewport_rect;
    cloud_ui_click(editor,vp.x+140,vp.y+55);
    double before[3],after[3];char why[256];
    assert(SceneEditorRecordedLampPosition(before));
    cloud_ui_click(editor,vp.x+64,vp.y+110);
    assert(SceneEditorRecordedLampPosition(after) && fabs(after[0]-before[0]-.01)<1e-12);
    assert(SceneEditorDocumentUndo(why,sizeof(why)));
    assert(SceneEditorRecordedLampPosition(after) && after[0]==before[0]);
    unsigned long long rev=SceneEditorDocumentRevision();
    assert(!SceneEditorRecordedLampMove(0,.14,rev-1,why,sizeof(why)));
    assert(SceneEditorRecordedLampMove(0,.14,rev,why,sizeof(why)));
    assert(SceneEditorDocumentSave(why,sizeof(why)));
    json_object_put(cloud_visible(editor,100));
    capture(editor,"beam-controls.ppm");
}
