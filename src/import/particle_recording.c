#include "import/particle_recording.h"
#include "particle_powder_spectrum.h"
#include "particle_thin_layer.h"
#include "animation/sequence_time.h"
#include "app/ray_tracing_sha256.h"
#include "app/scene_atmosphere_assets.h"
#include "import/scene_timeline_document_io.h"
#include "import/sequence_clock_json.h"
#include <limits.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static json_object *active;
static json_object *get(json_object *o, const char *key) {
  return json_object_object_get(o, key);
}
static const char *str(json_object *o, const char *key) {
  json_object *v = get(o, key);
  return json_object_is_type(v, json_type_string) ? json_object_get_string(v)
                                                  : "";
}
static bool integer(json_object *o, const char *key, int64_t min, int64_t max) {
  json_object *v = get(o, key);
  return json_object_is_type(v, json_type_int) &&
         json_object_get_int64(v) >= min && json_object_get_int64(v) <= max;
}
static json_object *author(json_object *scene) {
  return get(get(get(scene, "extensions"), "ray_tracing"), "authoring");
}
json_object *ParticleRecordingBinding(json_object *scene) {
  return get(author(scene), "particle_recording");
}
void ParticleRecordingSet(json_object *binding) {
  if (active)
    json_object_put(active);
  active = json_object_get(binding);
}
json_object *ParticleRecordingActive(void) { return active; }
static bool fail(char *message, size_t size, const char *reason) {
  if (message && size)
    snprintf(message, size, "Particle recording: %s", reason);
  return false;
}
static bool asset(const char *scene, json_object *row, const char *path_key,
                  const char *hash_key, char resolved[4096]) {
  const char *path = str(row, path_key), *hash = str(row, hash_key);
  if (!*path || strlen(hash) != 64 || strspn(hash, "0123456789abcdef") != 64)
    return false;
  if (!scene || !*scene)
    return true;
  char root[4096], actual[65];
  if (snprintf(root, sizeof(root), "%s", scene) >= (int)sizeof(root))
    return false;
  char *end = strrchr(root, '/');
  if (end)
    *end = 0;
  else
    strcpy(root, ".");
  return SceneAtmosphereAssetPath(scene, path, root, resolved, 4096, NULL, 0) &&
         ray_tracing_sha256_file(resolved, actual) && !strcmp(hash, actual);
}
static SequenceTime step_time(json_object *binding) {
  json_object *dt = get(binding, "step_seconds");
  return (SequenceTime){json_object_get_uint64(get(dt, "numerator")),
                        json_object_get_uint64(get(dt, "denominator"))};
}
int ParticleRecordingIndex(json_object *binding, SequenceTime time) {
  if (!binding)
    return -1;
  json_object *rows = get(binding, "frames");
  int lo = 0, hi = (int)json_object_array_length(rows);
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    uint64_t step = json_object_get_uint64(
        get(json_object_array_get_idx(rows, mid), "step"));
    SequenceTime at;
    if (SequenceTimeMultiply((SequenceTime){step, 1}, step_time(binding),
                             &at) != SEQUENCE_OK)
      return -1;
    if (SequenceTimeCompare(at, time) <= 0)
      lo = mid + 1;
    else
      hi = mid;
  }
  return lo - 1;
}
json_object *ParticleRecordingSample(json_object *binding, SequenceTime time) {
  int i = ParticleRecordingIndex(binding, time);
  if (i < 0)
    return NULL;
  json_object *row = json_object_array_get_idx(get(binding, "frames"), i),
              *sample = NULL;
  if (json_object_deep_copy(row, &sample, NULL) != 0)
    return NULL;
  int64_t step = json_object_get_int64(get(row, "step"));
  SequenceTime t;
  if (SequenceTimeMultiply((SequenceTime){step, 1}, step_time(binding), &t) !=
      SEQUENCE_OK) {
    json_object_put(sample);
    return NULL;
  }
  json_object_object_add(sample, "ordinal", json_object_new_int(i));
  json_object_object_add(
      sample, "time_s",
      json_object_new_double((double)t.numerator / t.denominator));
  if (get(binding, "step_ticks"))
    json_object_object_add(
        sample, "native_tick",
        json_object_new_int64(
            step * json_object_get_int64(get(binding, "step_ticks"))));
  return sample;
}
bool ParticleRecordingValidate(json_object *scene, const char *path,
                               char *message, size_t size) {
  json_object *a = author(scene), *b = ParticleRecordingBinding(scene);
  if (!b)
    return true;
  json_object *rows = get(b, "frames"),
              *ray = get(get(scene, "extensions"), "ray_tracing");
  json_object *vol =
      get(get(ray, "spectral_transport_v1"), "participating_volume_v1");
  json_object *shutter = get(a, "shutter_volume"),
              *pins = get(shutter, "frames"), *dt = get(b, "step_seconds");
  char file[4096], population_path[4096];
  SequenceClock clock;
  if (strcmp(str(b, "schema"), "optic_particle_recording_v1") ||
      get(a, "sequence_volume") || get(a, "atmosphere_attachment") ||
      get(ray, "rigid_result") ||
      !SequenceClockFromJson(get(a, "sequence"), &clock) ||
      strcmp(clock.source.id, str(scene, "scene_id")) ||
      strcmp(clock.source.revision, str(b, "replay_sha256")) ||
      !integer(dt, "numerator", 1, INT_MAX) ||
      !integer(dt, "denominator", 1, INT_MAX) ||
      !integer(b, "selected_frame", clock.range.start_frame,
               clock.range.start_frame +
                   (int64_t)(clock.range.frame_count - 1)) ||
      (get(b, "step_ticks") && !integer(b, "step_ticks", 1, INT_MAX)) ||
      (get(b, "cursor_denominator") &&
       (!integer(b, "cursor_denominator", 1, UINT32_MAX) ||
        !integer(b, "cursor_numerator", 0,
                 json_object_get_int64(get(b, "cursor_denominator")) - 1))) ||
      !*str(b, "material") || !json_object_is_type(rows, json_type_array) ||
      json_object_array_length(rows) < 2 ||
      json_object_array_length(rows) > 128 ||
      !json_object_is_type(pins, json_type_array) ||
      json_object_array_length(rows) != json_object_array_length(pins) ||
      strcmp(str(vol, "kind"), "vf3d_density") ||
      strcmp(str(b, "phase_path"), str(vol, "mie_phase_path")) ||
      strcmp(str(shutter, "mie_phase_sha256"), str(b, "phase_sha256")) ||
      !asset(path, b, "phase_path", "phase_sha256", file) ||
      !asset(path, b, "replay_path", "replay_sha256", file))
    return fail(message, size,
                "invalid source, clock, selected frame or phase table");
  json_object *timeline = get(a, "scene_timeline"),
              *rate = get(timeline, "rate"), *span = get(timeline, "range");
  if (!integer(rate, "numerator", clock.rate.frames_per_second_numerator,
               clock.rate.frames_per_second_numerator) ||
      !integer(rate, "denominator", clock.rate.frames_per_second_denominator,
               clock.rate.frames_per_second_denominator) ||
      !integer(span, "start_frame", clock.range.start_frame,
               clock.range.start_frame) ||
      !integer(span, "frame_count", clock.range.frame_count,
               clock.range.frame_count) ||
      !integer(get(shutter, "rate"), "numerator", step_time(b).denominator,
               step_time(b).denominator) ||
      !integer(get(shutter, "rate"), "denominator", step_time(b).numerator,
               step_time(b).numerator))
    return fail(message, size,
                "timeline or shutter clock differs from the recording");
  json_object *replay = path && *path ? json_object_from_file(file) : NULL;
  json_object *source_rows = get(replay, "frames");
  bool ok = !path || !*path ||
            (json_object_is_type(source_rows, json_type_array) &&
             json_object_array_length(source_rows) ==
                 json_object_array_length(rows) &&
             !strcmp(str(replay, "phase_sha256"), str(b, "phase_sha256")));
  json_object *floor = get(b,"floor_motion_v1");
  if (ok && replay) {
    bool floor_index = !strcmp(str(replay,"schema"),"optic_floor_replay_index_v1");
    ok = floor_index == (floor != NULL);
    if (floor_index && ok) {
      ok = json_object_is_type(floor,json_type_object) &&
           !strcmp(str(floor,"pose_sha256"),str(replay,"pose_sha256")) &&
           !strcmp(str(floor,"motion_sha256"),str(replay,"motion_sha256")) &&
           asset(path,floor,"pose_path","pose_sha256",file) &&
           asset(path,floor,"motion_path","motion_sha256",file);
    }
  }
  int64_t previous = -1;
  size_t i = 0;
  for (; ok && i < json_object_array_length(rows); ++i) {
    json_object *row = json_object_array_get_idx(rows, i),
                *pin = json_object_array_get_idx(pins, i);
    int64_t step = json_object_get_int64(get(row, "step"));
    ok = integer(row, "step", previous + 1, INT_MAX) &&
         (i || (step == 0 &&
                !strcmp(str(vol, "source_path"), str(row, "field_path")))) &&
         integer(pin, "tick", step, step) &&
         !strcmp(str(row, "field_path"), str(pin, "path")) &&
         !strcmp(str(row, "field_sha256"), str(pin, "sha256")) &&
         asset(path, row, "field_path", "field_sha256", file) &&
         asset(path, row, "population_path", "population_sha256",
               population_path) &&
         asset(path, row, "manifest_path", "manifest_sha256", file);
    if (ok && replay) {
      json_object *src = json_object_array_get_idx(source_rows, i),
                  *manifest = json_object_from_file(file);
      json_object *files = get(manifest, "files");
      ok = manifest && integer(src, "step", step, step) &&
           fabs(json_object_get_double(get(src, "physical_seconds")) -
                (double)step * step_time(b).numerator /
                    step_time(b).denominator) < 1e-10 &&
           !strcmp(str(row, "manifest_sha256"), str(src, "manifest_sha256")) &&
           !strcmp(str(row, "checkpoint_sha256"),
                   str(src, "checkpoint_sha256")) &&
           !strcmp(str(files, "density.vf3d"), str(row, "field_sha256")) &&
           !strcmp(str(files, "population.json"),
                   str(row, "population_sha256")) &&
           !strcmp(str(files, "phase.txt"), str(b, "phase_sha256"));
      if (ok && i == 0) {
        json_object *pop = json_object_from_file(population_path);
        json_object *probes = get(pop, "particles"),
                    *bounds = get(b, "bounds_m");
        ok = json_object_is_type(probes, json_type_array) &&
             integer(b, "probe_count", json_object_array_length(probes),
                     json_object_array_length(probes)) &&
             json_object_equal(get(b, "material"),
                               get(pop, "optical_material")) &&
             json_object_equal(get(b, "represented_count"),
                               get(pop, "represented_count")) &&
             json_object_is_type(bounds, json_type_array) &&
             json_object_array_length(bounds) == 2 &&
             json_object_equal(json_object_array_get_idx(bounds, 0),
                               get(pop, "bounds_min_m")) &&
             json_object_equal(json_object_array_get_idx(bounds, 1),
                               get(pop, "bounds_max_m"));
        if (pop)
          json_object_put(pop);
      }
      if (manifest)
        json_object_put(manifest);
    }
    previous = step;
  }
  if (replay)
    json_object_put(replay);
  if (ok) {
    SequenceTime last, limit;
    if (clock.source.first_tick ||
        SequenceTimeMultiply((SequenceTime){previous, 1}, step_time(b),
                             &last) != SEQUENCE_OK ||
        SequenceTimeMultiply(
            (SequenceTime){clock.source.last_tick, 1},
            (SequenceTime){clock.source.rate.frames_per_second_denominator,
                           clock.source.rate.frames_per_second_numerator},
            &limit) != SEQUENCE_OK ||
        SequenceTimeCompare(last, limit))
      return fail(message, size,
                  "recorded time extent differs from the sequence");
  }
  if (!ok) {
    if (message && size)
      snprintf(
          message, size,
          "Particle recording: sample %zu missing, changed or inconsistent",
          i ? i - 1 : 0);
    return false;
  }
  return true;
}
static bool finite_number(json_object *value, double *out) {
  if (!json_object_is_type(value,json_type_double) && !json_object_is_type(value,json_type_int))
    return false;
  *out=json_object_get_double(value);
  return isfinite(*out);
}

static bool decode_floor(json_object *state, RuntimeSpectralFloor *floor) {
  if (!integer(state,"side",1,SPECTRAL_FLOOR_MAX_SIDE)) return false;
  floor->n=json_object_get_int(get(state,"side"));
  json_object *center=get(state,"center_m"), *cells=get(state,"relative_loading");
  if (!json_object_is_type(center,json_type_array) || json_object_array_length(center)!=3 ||
      !json_object_is_type(cells,json_type_array) || json_object_array_length(cells)!=(size_t)floor->n*floor->n ||
      !finite_number(get(state,"x_m"),&floor->x) || !finite_number(get(state,"y_m"),&floor->y) ||
      !finite_number(get(state,"dx_m"),&floor->dx) || !(floor->dx>0) ||
      !finite_number(get(state,"dy_m"),&floor->dy) || !(floor->dy>0) ||
      !finite_number(get(state,"radius_m"),&floor->radius) || !(floor->radius>0)) return false;
  double pos[3];
  for (int i=0;i<3;i++)
    if (!finite_number(json_object_array_get_idx(center,i),pos+i)) return false;
  floor->center=vec3(pos[0],pos[1],pos[2]);
  json_object *base=get(state,"substrate_reflectance");
  floor->uniform_substrate=base!=NULL;
  if (base && (!finite_number(base,&floor->base_reflectance) || floor->base_reflectance<0 ||
               floor->base_reflectance>1)) return false;
  json_object *color=get(state,"ball_albedo_rgb");
  floor->ball_albedo=vec3(0,0,0);
  if (color) {
    if (!json_object_is_type(color,json_type_array) || json_object_array_length(color)!=3) return false;
    for (int i=0;i<3;i++)
      if (!finite_number(json_object_array_get_idx(color,i),pos+i) || pos[i]<0 || pos[i]>1) return false;
    floor->ball_albedo=vec3(pos[0],pos[1],pos[2]);
  }
  for (int i=0;i<floor->n*floor->n;i++) {
    double value;
    if (!finite_number(json_object_array_get_idx(cells,i),&value) || value<0 || value>FLT_MAX) return false;
    floor->loading[i]=(float)value;
  }
  return true;
}

/* A separate fine map lets older recordings keep their original matte floor. */
static bool decode_coating(json_object *state, RuntimeSpectralFloor *floor,
                           RuntimeSpectralCoating **owned, RuntimePowderSpectrum *spectrum) {
  json_object *map = get(state, "powder_coating_v1");
  if (!map) return true;
  if (!integer(map, "side", 2, 256) || !PowderSpectrumDecode(map, spectrum)) return false;
  int side = json_object_get_int(get(map, "side"));
  size_t count = (size_t)side * side;
  double ref;
  json_object *values = get(map, "projected_area_ratio");
  if (!finite_number(get(map, "reference_area_per_volume_m_inv"), &ref) || ref <= 0 ||
      !json_object_is_type(values, json_type_array) || json_object_array_length(values) != count)
    return false;
  RuntimeSpectralCoating *coating = malloc(sizeof(*coating) + count * sizeof(float));
  if (!coating) return false;
  coating->side = side;
  coating->reference_area_density = ref;
  for (size_t i = 0; i < count; ++i) {
    double area;
    if (!finite_number(json_object_array_get_idx(values, i), &area) || area < 0 || area > FLT_MAX) {
      free(coating);
      return false;
    }
    coating->area_ratio[i] = (float)area;
  }
  *owned = coating;
  floor->coating = coating;
  return true;
}

static bool load_floor(const char *path, RuntimeSpectralFloor *floor, RuntimeSpectralCoating **owned,
                       RuntimePowderSpectrum *spectrum, bool *fluid_support, RuntimeThinLayer **layer) {
  json_object *population=json_object_from_file(path);
  json_object *state = get(population,"floor_state");
  json_object *flag = NULL;
  bool ok = decode_floor(state,floor);
  if (ok && json_object_object_get_ex(state,"fluid_support_v1",&flag)) {
    ok = json_object_is_type(flag,json_type_boolean);
    if (ok && json_object_get_boolean(flag)) {
      ok = fluid_support != NULL;
      if (ok) *fluid_support = true;
    }
  }
  json_object *thin = NULL;
  if (ok && json_object_object_get_ex(state,"thin_layer_v1",&thin))
    ok = layer && fluid_support && *fluid_support && DecodeThinLayer(thin,floor,layer);
  ok = ok && decode_coating(state,floor,owned,spectrum);
  if (!ok && layer) {free(*layer); *layer=NULL;}
  if (population) json_object_put(population);
  return ok;
}

bool ParticleRecordingApply(const SequenceEvaluation *at,
                            const char *scene_path,
                            RuntimeSpectralPencil *profile, RuntimeSpectralCoating **owned_coating,
                            char *message,
                            size_t size) {
  return ParticleRecordingApplyWithPowder(at, scene_path, profile, owned_coating, NULL, NULL, NULL, message, size);
}

bool ParticleRecordingApplyWithPowder(const SequenceEvaluation *at, const char *scene_path,
                                      RuntimeSpectralPencil *profile, RuntimeSpectralCoating **owned_coating,
                                      RuntimePowderSpectrum *spectrum, bool *fluid_support, RuntimeThinLayer **layer,
                                      char *message, size_t size) {
  if (layer) *layer = NULL;
  if (fluid_support) *fluid_support = false;
  if (spectrum) *spectrum = (RuntimePowderSpectrum){0};
  RuntimeSpectralVolumeConfig *volume = &profile->volume;
  if (!active || !volume->kind)
    return true;
  int index = at ? ParticleRecordingIndex(active, at->simulation_time) : -1;
  if (index < 0 || strcmp(at->source.revision, str(active, "replay_sha256")) ||
      !scene_path || !*scene_path)
    return fail(message, size, "no selected sample");
  json_object *row = json_object_array_get_idx(get(active, "frames"), index);
  char field[4096], phase[4096], population[4096];
  if (!asset(scene_path, row, "field_path", "field_sha256", field) ||
      !asset(scene_path, row, "population_path", "population_sha256",
             population) ||
      !asset(scene_path, active, "phase_path", "phase_sha256", phase))
    return fail(message, size, "selected sample changed after admission");
  if (get(active, "floor_motion_v1") && !load_floor(population,&profile->floor,owned_coating,spectrum,fluid_support,layer))
    return fail(message,size,"invalid floor state");
  strcpy(volume->path, field);
  strcpy(volume->mie_phase_path, phase);
  volume->frame_index = json_object_get_int(get(row, "step"));
  return true;
}
