#pragma once
#include "core_authored_surface_sampling.h"
/* Private, full-resolution mask for offline stock derivation. Caller frees the pyramid. */
bool RuntimeSurfaceExposureDecode(const char *path,const char *sha,CoreAuthoredSurfacePyramid *out);
#include "render/runtime_material_payload_3d.h"
#include "core_authored_surface_graph.h"
/* Immutable resources prepared with the retained scene. No shading-time IO. */
bool RuntimeSurfaceSamplingActive(int index);
int RuntimeSurfaceSamplingPreparedScorePasses(int index);
/* Source-presence gate: a neutral center sample does not prove constant normals. */
bool RuntimeSurfaceSamplingNormalResponseActive(int index);
bool RuntimeSurfaceSamplingResolve(const HitInfo3D *hit, RuntimeMaterialPayload3D *payload);
bool RuntimeSurfaceSamplingApply(const HitInfo3D *hit, RuntimeMaterialPayload3D *payload);
bool RuntimeSurfaceSamplingCoordinates(const HitInfo3D *hit, double uv[2], double dx[2],
                                       double dy[2], Vec3 *du, Vec3 *dv);
unsigned long long RuntimeSurfaceSamplingBuildCount(void);
size_t RuntimeSurfaceSamplingPreparedBytes(void);

/* Application-owned immutable cache. Bytes count unique resident pyramids;
 * live bytes include all active, validating and staged generation references.
 * Temporary decoder/build scratch is not resident cache storage. */
typedef struct RuntimeSurfaceSamplingCacheStats {
    unsigned long long cache_hits, decodes, image_builds, program_builds, evictions;
    size_t bytes, live_bytes, entries, live_entries, budget_bytes;
} RuntimeSurfaceSamplingCacheStats;
void RuntimeSurfaceSamplingGetCacheStats(RuntimeSurfaceSamplingCacheStats *out);
void RuntimeSurfaceSamplingResetCacheStats(void);
void RuntimeSurfaceSamplingPurgeUnusedResources(void);
/* Test controls never evict referenced resources; reset requires no live resources. */
bool RuntimeSurfaceSamplingSetCacheBudgetForTests(size_t bytes);
bool RuntimeSurfaceSamplingCacheResetForTests(void);
/* Explicit scene-file context for relative resources. NULL clears the context.
 * File entry points scope this automatically; JSON-only callers must opt in.
 * Relative channels cannot escape the scene's parent directory. */
bool RuntimeSurfaceSamplingSetScenePathContext(const char *scene_path);
const char *RuntimeSurfaceSamplingScenePathContext(void);

/* T3: image inputs precede graph evaluation; basis response follows it once. */
bool RuntimeSurfaceSamplingGraphInputs(const HitInfo3D*,const CoreSurfaceGraph*,CoreSurfaceGraphInputs*);
bool RuntimeSurfaceSamplingApplyResponse(const HitInfo3D*,RuntimeMaterialPayload3D*);

void RuntimeSurfaceCameraDetailView(Vec3 eye,double zoom,double pixels_per_unit,int lane);
void RuntimeSurfaceCameraDetailEndEditor(void);

bool RuntimeSurfaceCameraDetailPending(void);
#include "render/runtime_camera_3d_rays.h"
void RuntimeSurfaceCameraDetailProject(const RuntimeCameraProjector3D *view,double zoom);
void RuntimeSurfaceCameraDetailWorkerBegin(void);

/* Additional top interface over an opaque graph. Optical depth is one-way. */
typedef struct {
    double coverage,roughness,f0,depth,level;
} RuntimeFinishCoat;
bool RuntimeSurfaceFinishCoat(const HitInfo3D *hit,RuntimeFinishCoat *out);
