#pragma once
#include "config/config_manager.h"
#include "render/ray_tracing_integrator_catalog.h"
#include <json-c/json.h>
#include <string.h>

typedef struct {
  bool authored, surface;
  int samples, depth;
} RenderRecipe;

// Saved profiles own transport, even when their implicit defaults are used.
static inline RenderRecipe RenderRecipeResolve(json_object *root,
                                               const AnimationConfig *cfg) {
  json_object *ray = json_object_object_get(
                  json_object_object_get(root, "extensions"), "ray_tracing"),
              *p = NULL;
  if (!json_object_object_get_ex(ray, "spectral_transport_v1", &p))
    return (RenderRecipe){false, true, cfg->spectralSamples3D,
                          cfg->spectralDepth3D};
  json_object *q = json_object_object_get(p, "surface_path_v1");
  const char *quality =
      json_object_get_string(json_object_object_get(p, "quality_profile"));
  json_object *s = json_object_object_get(q, "samples"),
              *d = json_object_object_get(q, "max_depth");
  return (RenderRecipe){
      true, q || (quality && !strcmp(quality, "surface_path_v1")),
      s ? json_object_get_int(s) : 512, d ? json_object_get_int(d) : 12};
}
