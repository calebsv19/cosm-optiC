#include "scene_editor_cloud_sample.h"
#include "app/ray_tracing_sha256.h"
#include "app/scene_atmosphere_assets.h"
#include "import/fluid_volume_header_3d.h"
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static json_object *get(json_object *o, const char *k) {
  return json_object_object_get(o, k);
}
static const char *str(json_object *o, const char *k) {
  return json_object_get_string(get(o, k));
}

bool SceneEditorCloudRequest(const char *scene, json_object *frames,
                             int ordinal, bool trail, double seconds,
                             CloudSampleRequest *out) {
  json_object *row = json_object_array_get_idx(frames, ordinal);
  char root[4096];
  if (!row || !scene ||
      snprintf(root, sizeof(root), "%s", scene) >= (int)sizeof(root))
    return false;
  char *slash = strrchr(root, '/');
  if (!slash)
    return false;
  *slash = 0;
  const char *p = str(row, "population_sha256"), *f = str(row, "field_sha256");
  if (!ray_tracing_sha256_is_valid_hex(p) ||
      !ray_tracing_sha256_is_valid_hex(f) ||
      !SceneAtmosphereAssetPath(scene, str(row, "population_path"), root,
                                out->population, sizeof(out->population), NULL,
                                0) ||
      !SceneAtmosphereAssetPath(scene, str(row, "field_path"), root, out->field,
                                sizeof(out->field), NULL, 0))
    return false;
  out->include_trail = trail;
  if (trail) {
    int start = ordinal > CLOUD_TRAIL_STEPS ? ordinal - CLOUD_TRAIL_STEPS : 0;
    for (int i = start; i < ordinal; i++) {
      json_object *prior = json_object_array_get_idx(frames, i);
      const char *sha = str(prior, "population_sha256");
      int slot = out->trail_count++;
      if (ray_tracing_sha256_is_valid_hex(sha) &&
          SceneAtmosphereAssetPath(scene, str(prior, "population_path"), root,
                                   out->trail[slot].path,
                                   sizeof(out->trail[slot].path), NULL, 0))
        strcpy(out->trail[slot].sha, sha);
    }
  }
  strcpy(out->population_sha, p);
  strcpy(out->field_sha, f);
  out->step = json_object_get_int(get(row, "step"));
  out->seconds = seconds;
  return true;
}

/* Hash the bytes actually consumed. Include the producer's auxiliary VF3D
 * planes in the seal. */
static unsigned char *read_sealed(const char *path, const char *expected,
                                  size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  long n = -1;
  if (!fseek(f, 0, SEEK_END))
    n = ftell(f);
  unsigned char *data = NULL;
  if (n > 0 && n <= 64 * 1024 * 1024 && !fseek(f, 0, SEEK_SET))
    data = malloc((size_t)n + 1);
  char hash[65];
  if (data &&
      (fread(data, 1, n, f) != (size_t)n || fgetc(f) != EOF || ferror(f) ||
       !ray_tracing_sha256_bytes(data, n, hash) || strcmp(hash, expected))) {
    free(data);
    data = NULL;
  }
  fclose(f);
  if (data) {
    data[n] = 0;
    *size = n;
  }
  return data;
}
static bool project(CloudSample *s, const unsigned char *bytes, size_t size) {
  VolumeFrameHeaderVf3dV1 h;
  if (size < sizeof(h))
    return false;
  memcpy(&h, bytes, sizeof(h));
  if (h.magic != 0x56463344 || h.version != 1 ||
      h.frame_index != (uint64_t)s->request.step || h.grid_w < 3 ||
      h.grid_h < 3 || h.grid_d < 3 || !isfinite(h.voxel_size) || h.voxel_size <= 0)
    return false;
  /* Preserve the cell and projection storage of the original 129-cubed
   * limit while allowing an elongated recorded volume. Check the product
   * before casting any untrusted dimension or adding pairwise products. */
  uint64_t xy = (uint64_t)h.grid_w * h.grid_h;
  if (xy > (129u * 129u * 129u) / h.grid_d ||
      xy + (uint64_t)h.grid_w * h.grid_d + (uint64_t)h.grid_h * h.grid_d >
          3u * 129u * 129u)
    return false;
  int nx = h.grid_w, ny = h.grid_h, nz = h.grid_d;
  if (size != sizeof(h) + (size_t)nx * ny * nz * 21)
    return false;
  s->dims[0] = nx;
  s->dims[1] = ny;
  s->dims[2] = nz;
  s->origin[0] = h.origin_x;
  s->origin[1] = h.origin_y;
  s->origin[2] = h.origin_z;
  s->spacing = h.voxel_size;
  size_t sizes[3] = {(size_t)ny * nz, (size_t)nx * nz, (size_t)nx * ny};
  for (int axis = 0; axis < 3; axis++) {
    s->columns[axis] = calloc(sizes[axis], sizeof(float));
    if (!s->columns[axis])
      return false;
    s->projection_bytes += sizes[axis] * sizeof(float);
  }
  double integral = 0;
  const unsigned char *cursor = bytes + sizeof(h);
  for (int z = 0; z < nz; z++)
    for (int y = 0; y < ny; y++)
      for (int x = 0; x < nx; x++, cursor += sizeof(float)) {
        float density;
        memcpy(&density, cursor, sizeof(density));
        if (!isfinite(density) || density < 0)
          return false;
        float column = density * h.voxel_size;
        s->columns[0][z * ny + y] += column;
        s->columns[1][z * nx + x] += column;
        s->columns[2][y * nx + x] += column;
        integral += density;
      }
  s->represented = integral * pow(s->spacing, 3) * s->reference_density;
  return true;
}
void SceneEditorCloudLoad(CloudSample *s) {
  Uint64 start = SDL_GetPerformanceCounter();
  size_t n = 0;
  unsigned char *bytes =
      read_sealed(s->request.population, s->request.population_sha, &n);
  if (bytes) {
    s->population = json_tokener_parse((char *)bytes);
    free(bytes);
  }
  if (!s->population ||
      !json_object_is_type(get(s->population, "particles"), json_type_array))
    strcpy(s->error, "Population is missing or has changed.");
  else {
    s->reference_density = json_object_get_double(
        get(get(s->population, "grid"), "reference_number_density_per_m3"));
    bytes = read_sealed(s->request.field, s->request.field_sha, &n);
    if (!bytes || !project(s, bytes, n))
      strcpy(s->error, "Density field is missing, changed or invalid.");
    free(bytes);
  }
  for (int i = 0; !s->error[0] && i < s->request.trail_count; i++) {
    if (s->request.trail[i].sha[0]) {
      bytes =
          read_sealed(s->request.trail[i].path, s->request.trail[i].sha, &n);
      if (bytes) {
        s->trail[i] = json_tokener_parse((char *)bytes);
        free(bytes);
      }
    }
    if (!s->trail[i])
      s->trail_incomplete = true;
  }
  s->elapsed_ms = 1000. * (SDL_GetPerformanceCounter() - start) /
                  SDL_GetPerformanceFrequency();
}
void SceneEditorCloudFree(CloudSample *s) {
  if (!s)
    return;
  if (s->population)
    json_object_put(s->population);
  for (int i = 0; i < s->request.trail_count; i++)
    if (s->trail[i])
      json_object_put(s->trail[i]);
  for (int i = 0; i < 3; i++)
    free(s->columns[i]);
  free(s);
}
