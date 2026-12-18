#pragma once
#include "config/config_manager.h"

/* Rebuild only the expanded render triangles. The cached asset, its UVs and
 * geometric normals remain unchanged. Adjacency is by source vertex index. */
static bool review_mesh_normals(RuntimeTriangle3D *tri, int count,
                                const CoreMeshAssetRuntimeDocument *doc) {
  int mode = animSettings.reviewNormals3D;
  if (!mode || count <= 0)
    return true;
  if (mode == 1) {
    for (int i = 0; i < count; i++)
      tri[i].hasVertexNormals = false;
    return true;
  }
  size_t *heads = calloc(doc->vertex_count, sizeof(*heads));
  size_t *next = calloc((size_t)count * 3, sizeof(*next));
  if (!heads || !next) {
    free(heads);
    free(next);
    return false;
  }
  for (int i = 0; i < count; i++) {
    const CoreMeshAssetRuntimeTriangle *t =
        &doc->triangles[tri[i].localTriangleIndex];
    size_t idx[] = {t->a, t->b, t->c};
    for (size_t k = 0; k < 3; k++) {
      size_t n = 3 * (size_t)i + k;
      next[n] = heads[idx[k]];
      heads[idx[k]] = n + 1;
    }
  }
  double threshold =
      mode == 2 ? -1
                : cos(animSettings.reviewCrease3D * 3.141592653589793 / 180);
  for (int i = 0; i < count; i++) {
    const CoreMeshAssetRuntimeTriangle *t =
        &doc->triangles[tri[i].localTriangleIndex];
    size_t idx[] = {t->a, t->b, t->c};
    Vec3 *dst[] = {&tri[i].vertexNormal0, &tri[i].vertexNormal1,
                   &tri[i].vertexNormal2};
    for (int k = 0; k < 3; k++) {
      Vec3 sum = vec3(0, 0, 0);
      for (size_t j = heads[idx[k]]; j; j = next[j - 1]) {
        Vec3 n = tri[(j - 1) / 3].normal;
        if (vec3_dot(n, tri[i].normal) >= threshold - 1e-10)
          sum = vec3_add(sum, n);
      }
      *dst[k] = vec3_length(sum) > 1e-9 ? vec3_normalize(sum) : tri[i].normal;
    }
    tri[i].hasVertexNormals = true;
  }
  free(heads);
  free(next);
  return true;
}
