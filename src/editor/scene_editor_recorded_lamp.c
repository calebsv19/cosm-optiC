#include "scene_editor_recorded_lamp.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_render_control.h"
#include "import/particle_recording.h"
#include "scene_editor_document_transaction.h"
#include <math.h>
#include <stdio.h>

static json_object *strata(void) {
  json_object *ext =
      json_object_object_get(document_authoring_root(), "extensions");
  json_object *ray = json_object_object_get(ext, "ray_tracing");
  json_object *profile = json_object_object_get(ray, "spectral_transport_v1");
  return json_object_object_get(json_object_object_get(profile, "surface_map"),
                                "sources");
}
bool SceneEditorRecordedLampPosition(double xyz[3]) {
  if (!ParticleRecordingActive())
    return false;
  json_object *sources = strata();
  if (!json_object_is_type(sources, json_type_array) ||
      !json_object_array_length(sources))
    return false;
  json_object *first = json_object_array_get_idx(sources, 0);
  json_object *origin = json_object_object_get(first, "origin_m");
  if (!json_object_is_type(origin, json_type_array) ||
      json_object_array_length(origin) != 3)
    return false;
  for (int i = 0; i < 3; i++) {
    json_object *value = json_object_array_get_idx(origin, i);
    if (!json_object_is_type(value, json_type_double) &&
        !json_object_is_type(value, json_type_int))
      return false;
    xyz[i] = json_object_get_double(value);
    if (!isfinite(xyz[i]))
      return false;
  }
  const char *shape[] = {"origin_m", "direction", "aperture_m",
                         "angular_radius_rad"};
  for (size_t i = 1; i < json_object_array_length(sources); i++) {
    json_object *s = json_object_array_get_idx(sources, i);
    for (size_t k = 0; k < sizeof(shape) / sizeof(shape[0]); k++)
      if (!json_object_equal(json_object_object_get(s, shape[k]),
                             json_object_object_get(first, shape[k])))
        return false;
  }
  return true;
}
bool SceneEditorRecordedLampMove(int axis, double metres,
                                 unsigned long long revision, char *message,
                                 size_t size) {
  double xyz[3];
  if (axis < 0 || axis > 2 || !isfinite(metres) ||
      revision != SceneEditorDocumentRevision() || SceneEditorRenderActive() ||
      !SceneEditorRecordedLampPosition(xyz) || !isfinite(xyz[axis] + metres)) {
    snprintf(message, size, "Choose an idle recorded shot with a single beam.");
    return false;
  }
  if (!document_begin_command(message, size))
    return false;
  json_object *sources = strata();
  for (size_t i = 0; i < json_object_array_length(sources); i++) {
    json_object *s = json_object_array_get_idx(sources, i),
                *v = json_object_new_double(xyz[axis] + metres);
    if (!v || json_object_array_put_idx(json_object_object_get(s, "origin_m"),
                                        axis, v) != 0) {
      if (v)
        json_object_put(v);
      document_rollback_command();
      snprintf(message, size, "Could not update the source positions.");
      return false;
    }
  }
  return document_finish_command(message, size);
}
