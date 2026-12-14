#ifndef RENDER_RUNTIME_DIRECT_LIGHT_INTERNAL_3D_H
#define RENDER_RUNTIME_DIRECT_LIGHT_INTERNAL_3D_H

#include "render/runtime_direct_light_3d.h"
#include "render/runtime_render_trace_cost_ledger_3d.h"

#include "render/runtime_principled_bsdf_3d.h"

typedef struct {
    const RuntimePrincipledBSDF3D *bsdf;
    Vec3 view;
    Vec3 diffuse;
    Vec3 specular;
} RuntimeCoatingLighting3D;

bool runtime_direct_light_3d_shade_resolved(const RuntimeScene3D *scene, const HitInfo3D *hit,
    const RuntimeMaterialPayload3D *payload, const RuntimeNative3DSamplingContext *sampling,
    const RuntimePrincipledBSDF3D *bsdf, Vec3 view,
    RuntimeCoatingLighting3D *split, RuntimeDirectLight3DResult *result);

double runtime_direct_light_3d_peak(double r, double g, double b);

void runtime_direct_light_3d_accumulate_source(
    const RuntimeScene3D* scene,
    const HitInfo3D* hit,
    const RuntimeLightSource3D* source,
    bool receiver_is_transparent,
    RuntimeRenderTraceCostDirectLightCaller3D caller,
    const RuntimeNative3DSamplingContext* sampling,
    RuntimeDirectLight3DResult* io_result,
    RuntimeCoatingLighting3D *coating,
    double* io_light_r,
    double* io_light_g,
    double* io_light_b,
    bool* io_any_light_sample_visible);

#endif
