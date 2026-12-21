#ifndef RENDER_RUNTIME_SCENE_3D_H
#define RENDER_RUNTIME_SCENE_3D_H

#include <stdbool.h>
#include "render/runtime_studio_environment.h"
#include "core_mesh_asset.h"

#include "config/config_manager.h"
#include "math/vec3.h"
#include "procedural/procedural_solid_authored_material.h"
#include "render/runtime_emissive_light_set_3d.h"
#include "render/runtime_volume_3d.h"

#define RUNTIME_SCENE_3D_MAX_OBJECT_ID 64

typedef struct RuntimeTriangleBVH3D RuntimeTriangleBVH3D;
typedef struct RuntimeCurveSceneInstance3D RuntimeCurveSceneInstance3D;
typedef struct ProceduralSolidMaterialRuntimeProgramV1
    ProceduralSolidMaterialRuntimeProgramV1;

typedef enum {
    RUNTIME_PRIMITIVE_3D_KIND_INVALID = 0,
    RUNTIME_PRIMITIVE_3D_KIND_PLANE = 1,
    RUNTIME_PRIMITIVE_3D_KIND_RECT_PRISM = 2,
    RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH = 3,
    RUNTIME_PRIMITIVE_3D_KIND_CURVE = 4
} RuntimePrimitive3DKind;

typedef struct {
    bool planeEnabled;
    bool rectPrismEnabled;
    bool triangleMeshEnabled;
    bool curveEnabled;
} RuntimeScene3DPrimitiveScope;

typedef struct {
    bool rendererOwnsGeometryTruth;
    bool rendererOwnsVolumeAttachmentTruth;
    bool sceneObjectsRemainCompatOnly;
    bool previewDigestIsNonAuthoritative;
    bool volumeAttachmentIsOptional;
    bool geometryAndVolumeSourcesRemainSeparate;
    bool legacyPlanarFluidOverlayRemainsSeparate;
} RuntimeScene3DOwnershipContract;

typedef struct {
    char objectId[RUNTIME_SCENE_3D_MAX_OBJECT_ID];
    int sceneObjectIndex;
    RuntimePrimitive3DKind kind;
    int materialInstancePlusOne;
    /* Optional legacy direct-light sampling group. Zero uses primitiveIndex. */
    int directLightSampleGroupPlusOne;
} RuntimePrimitive3DSourceRef;

typedef struct {
    Vec3 origin;
    Vec3 axisU;
    Vec3 axisV;
    Vec3 normal;
    double width;
    double height;
} RuntimePlane3D;

typedef struct {
    Vec3 origin;
    Vec3 axisU;
    Vec3 axisV;
    Vec3 normal;
    double width;
    double height;
    double depth;
} RuntimeRectPrism3D;

typedef struct {
    RuntimePrimitive3DSourceRef source;
    RuntimePrimitive3DKind kind;
    union {
        RuntimePlane3D plane;
        RuntimeRectPrism3D rectPrism;
        /* Retained per-frame mesh transform for local-space BLAS traversal. */
        struct {
            Vec3 position, rotation, scale, pivotScaled;
            double studioRadius; /* Explicit local preview radius, zero retains mesh. */
            bool valid;
        } meshTransform;
    } shape;
} RuntimePrimitive3D;

typedef struct {
    double colorR;
    double colorG;
    double colorB;
    double roughness;
    double snowLikelihood;
} RuntimeSurfaceMaterialVertex3D;

typedef struct {
    Vec3 p0;
    Vec3 p1;
    Vec3 p2;
    Vec3 normal;
    bool hasVertexNormals;
    Vec3 vertexNormal0;
    Vec3 vertexNormal1;
    Vec3 vertexNormal2;
    bool twoSided;
    bool hasSurfaceUV;
    char uvSetId[64];
    /* Three corners owned by the mesh. A copied triangle alone borrows them. */
    CoreMeshAssetSurfaceCorner* surfaceCorners;
    bool hasObjectTextureCoords;
    Vec3 objectTexture0;
    Vec3 objectTexture1;
    Vec3 objectTexture2;
    bool hasProceduralSurfaceMaterial;
    RuntimeSurfaceMaterialVertex3D proceduralMaterial0;
    RuntimeSurfaceMaterialVertex3D proceduralMaterial1;
    RuntimeSurfaceMaterialVertex3D proceduralMaterial2;
    bool hasRegionMaterial;
    int regionMaterialId;
    bool hasRegionAuthoredMaterial;
    ProceduralSolidAuthoredMaterialSurfaceV1 regionAuthoredMaterial;
    const ProceduralSolidMaterialRuntimeProgramV1
        *proceduralSolidMaterialRuntimeProgram;
    int primitiveIndex;
    int sceneObjectIndex;
    int localTriangleIndex;
} RuntimeTriangle3D;

typedef struct {
    RuntimeTriangle3D* triangles;
    int triangleCount;
    int triangleCapacity;
    RuntimeTriangleBVH3D* bvh;
    bool bvhDirty;
    struct RuntimeTriangleCornerBlock3D* cornerBlocks;
    size_t cornerTriangleCount;
    /* Only the prepared cache and read-only audit may share plain triangles.
     * BVH and corner allocations are never aliased by this path. */
    struct RuntimeTriangleBacking3D* readOnlyBacking;
    struct RuntimeWorldView3D *world;
} RuntimeTriangleMesh3D;

/* Immutable instance view. Scratch belongs to the reader, including UVs.
 * Never persist a scratch pointer. Keep face indices across calls instead. */
typedef struct {
    RuntimeTriangle3D triangle;
    CoreMeshAssetSurfaceCorner corners[3];
} RuntimeFaceScratch3D;
typedef struct RuntimeWorldView3D {
    void (*read)(const struct RuntimeWorldView3D *, int, RuntimeFaceScratch3D *, bool);
    void (*release)(struct RuntimeWorldView3D *);
} RuntimeWorldView3D;

static inline const RuntimeTriangle3D *RuntimeTriangleMesh3D_Read(
    const RuntimeTriangleMesh3D *mesh, int index, RuntimeFaceScratch3D *scratch) {
    if (!mesh->world) return &mesh->triangles[index];
    mesh->world->read(mesh->world, index, scratch, true);
    return &scratch->triangle;
}

/* Bounds and identity scans need only positions and indices. */
static inline const RuntimeTriangle3D *RuntimeTriangleMesh3D_Geometry(
    const RuntimeTriangleMesh3D *mesh, int index, RuntimeFaceScratch3D *scratch) {
    if (!mesh->world) return &mesh->triangles[index];
    mesh->world->read(mesh->world, index, scratch, false);
    return &scratch->triangle;
}

#define RUNTIME_GEOMETRY_AT(mesh, index) \
    RuntimeTriangleMesh3D_Geometry((mesh), (index), &(RuntimeFaceScratch3D){0})

/* Valid through the enclosing block, like the compound literal itself. */
#define RUNTIME_FACE_AT(mesh, index) \
    RuntimeTriangleMesh3D_Read((mesh), (index), &(RuntimeFaceScratch3D){0})

typedef struct RuntimeLight3D {
    Vec3 position;
    double radius;
    double intensity;
    double falloffDistance;
    ForwardFalloffMode falloffMode;
} RuntimeLight3D;

#include "render/runtime_light_set_3d.h"

typedef struct {
    EnvironmentLightMode lightMode;
    EnvironmentPreset preset;
    double ambientIntensity;
    double backgroundIntensity;
    bool backgroundIntensityDerivedFromAmbient;
    double topFillIntensity;
    Vec3 ambientColor;
    Vec3 backgroundColor;
    Vec3 backgroundTopColor;
    Vec3 backgroundBottomColor;
    double topDownBias;
} RuntimeEnvironment3D;

typedef struct {
    Vec3 position;
    double rotation;
    double lookPitch;
    bool hasOrientationFrame;
    Vec3 orientationForward, orientationUp;
    double zoom;
    double nearPlane;
    double fovYDegrees; /* zero keeps the legacy 55-degree projector */
} RuntimeCamera3D;

typedef struct {
    bool valid;
    bool hasTransparentSurfaces;
    bool hasEmissiveSurfaces;
    bool hasUnresolvedSurfaces;
    bool hasVisualEmissionProxies;
} RuntimeScene3DMaterialFlags;

typedef struct {
    bool seen;
    bool resolved;
    bool valid;
    double transparency;
    double emissive;
    double specWeight;
    double reflectivity;
} RuntimeScene3DObjectMaterialSummary;

typedef struct {
    bool valid;
    bool hasTransparentSurfaces;
    bool hasEmissiveSurfaces;
    bool hasUnresolvedSurfaces;
    bool hasSpecularSurfaces;
    bool hasTransmissionSurfaces;
    bool hasLightingExtinctionVolume;
    bool hasLightingScatterVolume;
    bool hasVisualEmissionProxies;
    bool emissiveLightSetValid;
    bool canUseOpaqueNoVolumeVisibilityFastPath;
    bool canSkipEmissionSupport;
    bool canSkipTransparencySupport;
    bool canSkipVolumeScatter;
    int emissiveLightCandidateCount;
    double emissiveLightTotalWeight;
} RuntimeScene3DCapabilities;

typedef struct RuntimeScene3D {
    RuntimeScene3DPrimitiveScope scope;
    RuntimeScene3DOwnershipContract ownership;
    RuntimePrimitive3D* primitives;
    int primitiveCount;
    int primitiveCapacity;
    RuntimeTriangleMesh3D triangleMesh;
    RuntimeCurveSceneInstance3D* curveInstances;
    int curveInstanceCount;
    int curveInstanceCapacity;
    RuntimeEmissiveLightSet3D emissiveLightSet;
    RuntimeVolumeAttachment3D volume;
    RuntimeEnvironment3D environment;
    RuntimeLight3D light;
    RuntimeStudioEnvironment studioEnvironment;
    RuntimeStudioShadowMode studioShadowMode;
    double studioExposureEV, studioCardGain;
    bool studioGlassPreview; /* Request-local RGB inspection only. */
    bool hasLight;
    RuntimeLightSet3D lightSet;
    RuntimeCamera3D camera;
    bool hasCamera;
    RuntimeScene3DMaterialFlags materialFlags;
    RuntimeScene3DCapabilities capabilities;
    bool objectMaterialSummariesValid;
    RuntimeScene3DObjectMaterialSummary objectMaterialSummaries[MAX_OBJECTS];
} RuntimeScene3D;

const char* RuntimePrimitive3DKindLabel(RuntimePrimitive3DKind kind);
bool RuntimePrimitive3DKindSupportedByR0(RuntimePrimitive3DKind kind);
const char* RuntimeEnvironment3DPresetLabel(EnvironmentPreset preset);
EnvironmentPreset RuntimeEnvironment3DPresetFromLabel(const char* label);
void RuntimeEnvironment3D_Init(RuntimeEnvironment3D* environment);
void RuntimeEnvironment3D_ApplyPreset(RuntimeEnvironment3D* environment);
void RuntimeEnvironment3D_ResolveFromAnimationConfig(RuntimeEnvironment3D* environment,
                                                     const AnimationConfig* config);
double RuntimeEnvironment3D_AmbientStrength(const RuntimeEnvironment3D* environment);
double RuntimeEnvironment3D_BackgroundBrightness(const RuntimeEnvironment3D* environment);
void RuntimeEnvironment3D_EvaluateBackgroundRGB(const RuntimeEnvironment3D* environment,
                                                Vec3 direction,
                                                double* out_r,
                                                double* out_g,
                                                double* out_b);

/* The returned three-corner span stays stable until mesh teardown. */
CoreMeshAssetSurfaceCorner* RuntimeTriangleMesh3D_AllocateCorners(RuntimeTriangleMesh3D* mesh);
/* Copy an independent range, without the source BVH, into an empty mesh. */
bool RuntimeTriangleMesh3D_CopyRange(RuntimeTriangleMesh3D* dst,
                                     const RuntimeTriangleMesh3D* src, int first, int count);
void RuntimeTriangleMesh3D_Init(RuntimeTriangleMesh3D* mesh);
bool RuntimeTriangleMesh3D_MakeWritable(RuntimeTriangleMesh3D* mesh);
void RuntimeTriangleMesh3D_Free(RuntimeTriangleMesh3D* mesh);
bool RuntimeTriangleMesh3D_CopyFrom(RuntimeTriangleMesh3D* dst,
                                    const RuntimeTriangleMesh3D* src);

void RuntimeScene3D_Init(RuntimeScene3D* scene);
void RuntimeScene3D_Reset(RuntimeScene3D* scene);
void RuntimeScene3D_Free(RuntimeScene3D* scene);
/* Preflight-only. Release with RuntimeScene3D_Free. Keep triangles immutable. */
bool RuntimeScene3D_CopyForReadOnlyAudit(RuntimeScene3D* dst, RuntimeScene3D* cache);
bool RuntimeScene3D_CopyGeometryFrom(RuntimeScene3D* dst, const RuntimeScene3D* src);
void RuntimeScene3D_RefreshCapabilities(RuntimeScene3D* scene);
void RuntimeScene3D_RefreshMaterialFlags(RuntimeScene3D* scene);

#endif
