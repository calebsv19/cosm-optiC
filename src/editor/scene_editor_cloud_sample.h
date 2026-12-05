#pragma once
#include <json-c/json.h>
#include <stdbool.h>
#include <stdint.h>

enum { CLOUD_TRAIL_STEPS = 3 };

/* Immutable input for a worker. No editor pointers cross the thread boundary.
 */
typedef struct {
  char population[4096], field[4096], population_sha[65], field_sha[65];
  struct {
    char path[4096], sha[65];
  } trail[CLOUD_TRAIL_STEPS];
  int trail_count;
  bool include_trail;
  int step;
  double seconds;
} CloudSampleRequest;

typedef struct {
  CloudSampleRequest request;
  json_object *population, *trail[CLOUD_TRAIL_STEPS];
  bool trail_incomplete;
  int dims[3];
  double origin[3], spacing, reference_density, represented;
  float *columns[3]; /* Integral of relative density along the omitted axis,
                        metres. */
  double elapsed_ms;
  size_t projection_bytes;
  char error[160];
} CloudSample;

bool SceneEditorCloudRequest(const char *scene, json_object *frames,
                             int ordinal, bool trail, double seconds,
                             CloudSampleRequest *out);
void SceneEditorCloudLoad(CloudSample *sample);
void SceneEditorCloudFree(CloudSample *sample);
