#ifndef RENDER_RUNTIME_MATERIAL_PAYLOAD_3D_H
#define RENDER_RUNTIME_MATERIAL_PAYLOAD_3D_H

#include <stdbool.h>

#include "render/material_bsdf.h"
#include "render/runtime_hair_scattering_3d.h"
#include "render/runtime_ray_3d.h"
#include "render/runtime_material_texture_stack_3d.h"

/* Base, two inline overlays and four independent library instances. */
#define OPTIC_MAX_FINISHES 7
/* Resolved opaque response before RGB or spectral light evaluation.
 * Legacy RGB F0 already contains the specular weight. Coated dielectrics
 * retain a scalar F0 so RGB-to-spectrum conversion cannot color the interface. */
typedef struct {
    Vec3 baseColor, weightedSpecularF0;
    double roughness, diffuseWeight, specularWeight;
    bool coatedDielectric;
    double dielectricF0;
} RuntimeOpaqueResponse3D;

typedef struct {
    bool valid;
    int sceneObjectIndex;
    int materialId;
    MaterialBSDF bsdf;
    double baseColorR;
    double baseColorG;
    double baseColorB;
    double emissive;
    double transparency;
    double opticalIor;
    bool hasAuthoredDielectricF0;
    double authoredDielectricF0;
    double absorptionDistance;
    double glassInterfaceTintR;
    double glassInterfaceTintG;
    double glassInterfaceTintB;
    double glassAbsorptionColorR;
    double glassAbsorptionColorG;
    double glassAbsorptionColorB;
    bool hasGlassInterfaceTintOverride;
    bool hasGlassAbsorptionColorOverride;
    bool thinWalled;
    bool hasGlassTransportOverride;
    /* Explicit water/container overlap; zero means no contact partner. */
    int wetContactContainerIndexPlusOne;
    double textureMask;
    double textureU;
    double textureV;
    bool hasMicrodetailNormal;
    double microdetailHeight;
    double detailCoverage;
    double layerCoverage;
    int finishCount;
    bool machined;
    Vec3 machiningDirection;
    double steelArea, steelRoughness, steelF0, brushStrength;
    double finishArea[OPTIC_MAX_FINISHES];
    unsigned char finishSlot[OPTIC_MAX_FINISHES];
    Vec3 finishNormal[OPTIC_MAX_FINISHES];
    RuntimeOpaqueResponse3D finishes[OPTIC_MAX_FINISHES];
    bool graphDetail, detailLimited;
    double microdetailSlopeU;
    double microdetailSlopeV;
    Vec3 microdetailShadingNormal;
    RuntimeHairOptics3D hairOptics;
} RuntimeMaterialPayload3D;

void RuntimeMaterialPayload3D_ToPreviewSample(const RuntimeMaterialPayload3D *payload, bool linear_color,
                                              RuntimeMaterialSurfaceEval *out);

void RuntimeMaterialPayload3D_Reset(RuntimeMaterialPayload3D* payload);
/* Object-local stylized visual geometry role, independent of camera opacity. */
bool RuntimeMaterialPayload3D_IsVisualEmissionProxy(int scene_object_index);

bool RuntimeMaterialPayload3D_ApplySurfaceEval(
    const RuntimeMaterialSurfaceEval* surface_eval,
    RuntimeMaterialPayload3D* payload);

bool RuntimeMaterialPayload3D_ResolveFromSceneObjectIndex(int scene_object_index,
                                                          RuntimeMaterialPayload3D* out_payload);

bool RuntimeMaterialPayload3D_ResolveFromHit(const HitInfo3D* hit,
                                             RuntimeMaterialPayload3D* out_payload);

Vec3 RuntimeMaterialPayload3D_DetailTangent(Vec3 normal);
bool RuntimeMaterialPayload3D_ResolveShadingNormal(
    const HitInfo3D* hit,
    RuntimeMaterialPayload3D* io_payload);

bool RuntimeMaterialPayload3D_ApplyShadingNormal(
    const RuntimeMaterialPayload3D* payload,
    HitInfo3D* io_hit);

/* Reuse the legacy authored base/overlay response policy in mapped sampling. */
void RuntimeMaterialSurfaceApplyAuthoredIntent(RuntimeMaterialSurfaceEval* eval,
    RuntimeMaterialTextureLayerKind kind,double alpha,bool overlay);

#endif
