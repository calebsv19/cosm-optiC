#pragma once
#include "config/render_review.h"
#include "material/material.h"
#include <stdio.h>
#define REVIEW_ROWS 24
typedef struct {
  char scene[144], camera[96], preset[64], issue[REVIEW_ROWS][144];
  int objects, lights, cameras, issues, frames, first;
  double fps, ambient;
  RenderRecipe recipe;
} MenuReview;
static inline int review_count(json_object *a) {
  return json_object_is_type(a, json_type_array)
             ? (int)json_object_array_length(a)
             : 0;
}
static inline const char *review_string(json_object *o, const char *k) {
  json_object *s = json_object_object_get(o, k);
  return json_object_is_type(s, json_type_string) ? json_object_get_string(s)
                                                  : "";
}
static inline MenuReview review_scene(json_object *root) {
  MenuReview r = {0};
  // No mutable desktop state on the metadata thread.
  const AnimationConfig defaults = {0};
  r.recipe = RenderRecipeResolve(root, &defaults);
  json_object *ray = json_object_object_get(
      json_object_object_get(root, "extensions"), "ray_tracing");
  json_object *a = json_object_object_get(ray, "authoring"),
              *rows = json_object_object_get(a, "object_materials");
  json_object *timeline = json_object_object_get(a, "scene_timeline"),
              *range = json_object_object_get(timeline, "range"),
              *rate = json_object_object_get(timeline, "rate");
  json_object *cameras = json_object_object_get(root, "cameras"),
              *objects = json_object_object_get(root, "objects");
  r.objects = review_count(objects);
  r.lights = review_count(json_object_object_get(root, "lights"));
  r.cameras = review_count(cameras);
  r.frames = json_object_get_int(json_object_object_get(range, "frame_count"));
  r.first = json_object_get_int(json_object_object_get(range, "start_frame"));
  double den =
      json_object_get_double(json_object_object_get(rate, "denominator"));
  if (den > 0)
    r.fps =
        json_object_get_double(json_object_object_get(rate, "numerator")) / den;
  r.ambient = json_object_get_double(json_object_object_get(
      json_object_object_get(a, "environment"), "ambient_strength"));
  snprintf(r.scene, sizeof(r.scene), "%s", review_string(root, "scene_id"));
  snprintf(r.preset, sizeof(r.preset), "%s",
           review_string(ray, "editor_render_integrator_v1"));
  if (r.cameras)
    snprintf(r.camera, sizeof(r.camera), "%s",
             review_string(json_object_array_get_idx(cameras, 0), "label"));
  if (r.recipe.authored)
    return r;
  for (int i = 0; i < review_count(rows); i++) {
    json_object *m = json_object_array_get_idx(rows, i),
                *alpha = json_object_object_get(m, "alpha");
    if (!alpha)
      alpha = json_object_object_get(m, "transparency");
    int id = json_object_get_int(json_object_object_get(m, "material_id"));
    bool glass = (id == MATERIAL_PRESET_TRANSPARENT &&
                  (!alpha || json_object_get_double(alpha) > 0)) ||
                 json_object_get_boolean(
                     json_object_object_get(m, "glass_transport_override")) ||
                 json_object_object_get(m, "glass_transmission");
    bool emit = json_object_get_double(
                    json_object_object_get(m, "emissive_strength")) > 0 ||
                (!json_object_object_get(m, "emissive_strength") &&
                 id == MATERIAL_PRESET_EMISSIVE);
    if (!glass && !emit)
      continue;
    if (r.issues++ >= REVIEW_ROWS)
      continue;
    const char *key = review_string(m, "object_id"), *mesh = "";
    for (int j = 0; j < r.objects; j++) {
      json_object *o = json_object_array_get_idx(objects, j);
      if (strcmp(review_string(o, "object_id"), key))
        continue;
      mesh = review_string(
          json_object_object_get(json_object_object_get(o, "extensions"),
                                 "line_drawing"),
          "mesh_asset_id");
      if (!strncmp(mesh, "imported_", 9))
        mesh += 9;
      break;
    }
    snprintf(r.issue[r.issues - 1], sizeof(r.issue[0]), "%.32s   %s%s   %.70s",
             key, glass ? "Glass" : "",
             emit ? (glass ? " + emission" : "Emission") : "", mesh);
  }
  return r;
}
