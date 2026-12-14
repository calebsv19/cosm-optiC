#ifndef RENDER_RUNTIME_RAY_3D_H
#define RENDER_RUNTIME_RAY_3D_H

#include <fisics/extensions.h>

#include <stdbool.h>
#include <stdint.h>

#include "render/runtime_scene_3d.h"

/*
 * Finite numeric stand-in for an unbounded scene ray.  Transport code must
 * not substitute view- or room-scale distances here: reflected and
 * transmitted geometry can legitimately lie well beyond the camera's local
 * framing.  Keeping the sentinel finite also preserves stable BVH interval
 * arithmetic and transformed-instance remapping.
 */
#define RUNTIME_RAY_3D_UNBOUNDED_SCENE_DISTANCE 1.0e6

typedef struct {
    Vec3 origin;
    Vec3 direction;
    bool hasDifferentials, footprintUnbounded;
    bool footprintTransported; /* bounded ideal-secondary footprint */
    Vec3 directionDx, directionDy; /* absolute adjacent ray directions */
    bool hasDifferentialOrigins;
    Vec3 originDx, originDy; /* absolute origins; otherwise use central origin */
} Ray3D;

typedef struct {
    double t;
    Vec3 position;
    /* Borrowed for local probes during shading. Never retained by a graph. */
    const RuntimeScene3D *probeScene;
    /* Compatibility alias for shadingNormal. */
    Vec3 normal;
    Vec3 geometricNormal;
    Vec3 shadingNormal;
    bool hasUnperturbedShadingNormal;
    Vec3 unperturbedShadingNormal;
    int triangleIndex;
    int localTriangleIndex;
    int primitiveIndex;
    int sceneObjectIndex;
    bool hasCurveTangent;
    Vec3 curveTangent;
    double curveU;
    double curveRadius;
    int curvePrimitiveIndex;
    int curveStrandIndex;
    int curveSegmentIndex;
    int curveSceneInstanceIndex;
    RuntimePrimitive3DSourceRef source;
    double baryU;
    double baryV;
    double baryW;
    bool hasSurfaceUV, hasSurfaceTangent;
    char uvSetId[64];
    double surfaceUV[2], surfaceHandedness;
    Vec3 surfaceTangent;
    bool hasSurfaceDifferentials, hasPixelFootprint, footprintUnbounded;
    Vec3 surfaceDpDu, surfaceDpDv, pixelDpDx, pixelDpDy;
    bool hasIncidentDifferentials, constantShadingNormal;
    /* World-space affine vertex-normal field, before normalization, shared
     * by reflection and optical continuation. */
    bool hasReflectionNormalField;
    Vec3 reflectionNormalValue, reflectionNormalGradient[3];
    /* Boundary winding survives face-forward shading; occupies existing bool padding. */
    bool hasBoundaryOrientation, boundaryEntering;
    bool footprintTransported;
    Vec3 incidentDirection, incidentDirectionDx, incidentDirectionDy;
    bool hasObjectTextureCoord;
    Vec3 objectTextureCoord;
    bool hasProceduralSurfaceMaterial;
    RuntimeSurfaceMaterialVertex3D proceduralSurfaceMaterial;
    bool hasRegionMaterial;
    int regionMaterialId;
    bool hasRegionAuthoredMaterial;
    ProceduralSolidAuthoredMaterialSurfaceV1 regionAuthoredMaterial;
    const ProceduralSolidMaterialRuntimeProgramV1
        *proceduralSolidMaterialRuntimeProgram;
} HitInfo3D;

typedef enum RuntimeRay3DTraceRoute {
    RUNTIME_RAY_3D_TRACE_ROUTE_FLATTENED_BVH = 0,
    RUNTIME_RAY_3D_TRACE_ROUTE_TLAS_BLAS_PARITY = 1,
    RUNTIME_RAY_3D_TRACE_ROUTE_TLAS_BLAS = 2
} RuntimeRay3DTraceRoute;

typedef struct RuntimeRay3DRouteStats {
    RuntimeRay3DTraceRoute requestedRoute;
    RuntimeRay3DTraceRoute activeRoute;
    bool traceContextStatsOwned;
    bool sceneAccelerationTraceCallbackBound;
    uint64_t traceCalls;
    uint64_t flattenedTraceCalls;
    uint64_t tlasTraceCalls;
    uint64_t tlasTraceHits;
    uint64_t tlasTraceMisses;
    uint64_t tlasTraceUnready;
    uint64_t tlasTraceUnsupported;
    uint64_t tlasTraceErrors;
    uint64_t accelerationFailureCalls;
    uint64_t flattenedFallbackCalls;
    uint64_t parityCheckedRays;
    uint64_t parityMismatches;
    char lastAccelerationFailureStatus[32];
    char lastParityMismatchReason[128];
} RuntimeRay3DRouteStats;

typedef int (*RuntimeRay3DSceneAccelerationTraceFirstHitFn)(
    const RuntimeScene3D* scene,
    const Ray3D* ray,
    FISICS_DIM(length) FISICS_UNIT(meter) double t_min,
    FISICS_DIM(length) FISICS_UNIT(meter) double t_max,
    HitInfo3D* out_hit);

typedef struct RuntimeRay3DTraceContext {
    RuntimeRay3DTraceRoute requestedRoute;
    RuntimeRay3DTraceRoute activeRoute;
    RuntimeRay3DSceneAccelerationTraceFirstHitFn sceneAccelerationTraceFirstHit;
    RuntimeRay3DRouteStats routeStats;
} RuntimeRay3DTraceContext;

Ray3D RuntimeRay3D_Make(Vec3 origin, Vec3 direction);
Ray3D RuntimeRay3D_MakeOffset(Vec3 origin,
                              Vec3 normal,
                              Vec3 direction,
                              FISICS_DIM(length) FISICS_UNIT(meter) double epsilon);
#define RUNTIME_RAY_3D_IDEAL_FOOTPRINT_VERSION 1
typedef enum {
    RUNTIME_RAY_IDEAL_REFLECTION, RUNTIME_RAY_IDEAL_REFRACTION, RUNTIME_RAY_IDEAL_STRAIGHT
} RuntimeRay3DIdealFootprintEvent;
/* Preserves central ray exactly. Failure clears differential flags and marks
 * unbounded. Caller must exclude stochastic/rough events and material microdetail. */
bool RuntimeRay3D_TransportIdealFootprint(const HitInfo3D* hit, Vec3 normal,
    RuntimeRay3DIdealFootprintEvent event, double eta_from, double eta_to, Ray3D* io_ray);
void RuntimeRay3D_SetReflectionNormalField(const RuntimeTriangle3D* triangle, HitInfo3D* hit);
/* Shared opaque-reflection geometry. Neighbor normals include smooth-normal
 * variation. Refusal leaves the central ray intact and clears stale footprint. */
bool RuntimeRay3D_NormalFootprintNeighbors(const HitInfo3D* hit, Vec3 normal,
    Vec3 neighbor_normals[2]);
bool RuntimeRay3D_ReflectionFootprintNeighbors(const HitInfo3D* hit, Vec3 normal,
    Ray3D* io_ray, Vec3 neighbor_normals[2]);
bool RuntimeRay3D_TransportReflectionFootprint(const HitInfo3D* hit, Vec3 normal, Ray3D* io_ray);
/* Coherent per-sample footprint for the existing bounded rough-direction cone.
   Constant-normal ideal eligibility is retained; unsupported samples fail broad. */
bool RuntimeRay3D_TransportSampledFootprint(const HitInfo3D* hit, Vec3 normal,
    RuntimeRay3DIdealFootprintEvent event, double eta_from, double eta_to,
    Vec3 ideal_direction, Ray3D* sampled_ray);

void HitInfo3D_Reset(HitInfo3D* hit);
Vec3 HitInfo3D_OffsetNormal(const HitInfo3D* hit);
Vec3 HitInfo3D_BoundaryNormal(const HitInfo3D* hit);
/*
 * Returns the BRDF normal for a direction while preserving the geometric
 * surface's lit hemisphere.  This prevents a coarse triangle with smooth
 * vertex normals from producing a false, diagonal light terminator.
 */
Vec3 HitInfo3D_ShadingNormalForDirection(const HitInfo3D* hit, Vec3 direction);
/*
 * Returns the closest shading normal to Ns whose perfect reflection of the
 * incoming view ray exits the geometric Ng hemisphere.  Ng remains the ray
 * offset/intersection authority; this helper only constrains BRDF reflection.
 */
Vec3 HitInfo3D_ShadingNormalForReflection(const HitInfo3D* hit, Vec3 view_direction);
void RuntimeRay3D_ResolveTriangleNormals(const RuntimeTriangle3D* triangle,
                                        const Ray3D* ray,
                                        double bary_u,
                                        double bary_v,
                                        double bary_w,
                                        Vec3* out_geometric_normal,
                                        Vec3* out_shading_normal);

/* Scoped per tracing thread. Return the previous edge convention for restoration. */
bool RuntimeRay3D_SetInclusiveTriangleEdges(bool enabled);
bool RuntimeRay3D_IntersectTriangle(const Ray3D* ray,
                                    const RuntimeTriangle3D* triangle,
                                    int triangle_index,
                                    FISICS_DIM(length) FISICS_UNIT(meter) double t_min,
                                    FISICS_DIM(length) FISICS_UNIT(meter) double t_max,
                                    HitInfo3D* out_hit);

bool RuntimeRay3D_TraceSceneFirstHit(const RuntimeScene3D* scene,
                                     const Ray3D* ray,
                                     FISICS_DIM(length) FISICS_UNIT(meter) double t_min,
                                     FISICS_DIM(length) FISICS_UNIT(meter) double t_max,
                                     HitInfo3D* out_hit);
bool RuntimeRay3D_TraceSceneFirstHitWithContext(RuntimeRay3DTraceContext* context,
                                                const RuntimeScene3D* scene,
                                                const Ray3D* ray,
                                                FISICS_DIM(length) FISICS_UNIT(meter) double t_min,
                                                FISICS_DIM(length) FISICS_UNIT(meter) double t_max,
                                                HitInfo3D* out_hit);

const char* RuntimeRay3DTraceRouteLabel(RuntimeRay3DTraceRoute route);
RuntimeRay3DTraceRoute RuntimeRay3D_DefaultTraceRoute(void);
RuntimeRay3DTraceRoute RuntimeRay3D_CurrentTraceRoute(void);
void RuntimeRay3DTraceContext_Init(RuntimeRay3DTraceContext* context);
void RuntimeRay3DTraceContext_SetTraceRoute(RuntimeRay3DTraceContext* context,
                                            RuntimeRay3DTraceRoute route);
void RuntimeRay3DTraceContext_SetSceneAccelerationTraceFirstHit(
    RuntimeRay3DTraceContext* context,
    RuntimeRay3DSceneAccelerationTraceFirstHitFn trace_first_hit);
void RuntimeRay3DTraceContext_ResetRouteStats(RuntimeRay3DTraceContext* context);
void RuntimeRay3DTraceContext_SnapshotRouteStats(
    const RuntimeRay3DTraceContext* context,
    RuntimeRay3DRouteStats* out_stats);
void RuntimeRay3D_SetSceneAccelerationTraceFirstHit(
    RuntimeRay3DSceneAccelerationTraceFirstHitFn trace_first_hit);
void RuntimeRay3D_SetTraceRoute(RuntimeRay3DTraceRoute route);
void RuntimeRay3D_SetTraceRouteForTests(RuntimeRay3DTraceRoute route);
void RuntimeRay3D_ResetTraceRouteForTests(void);
/* A worker inherits the prepared traversal route and owns its diagnostics. */
void RuntimeRay3D_InitWorkerContext(RuntimeRay3DTraceContext *);
void RuntimeRay3D_BindWorkerContext(RuntimeRay3DTraceContext *);
void RuntimeRay3D_MergeWorkerContext(const RuntimeRay3DTraceContext *);
void RuntimeRay3D_ResetRouteStats(void);
void RuntimeRay3D_SnapshotRouteStats(RuntimeRay3DRouteStats* out_stats);

#endif
