#include "render/runtime_disney_v2_photon_receiver_3d.h"
#include "render/runtime_reflection_footprint_probe_3d.h"
#include "render/runtime_physical_glass_3d.h"
#include "render/runtime_disney_v2_atmosphere_3d.h"
#include "render/runtime_disney_v2_internal_3d.h"
#include "render/runtime_direct_light_internal_3d.h"

static bool runtime_disney_v2_3d_shade_hit_with_payload(
    const RuntimeScene3D* scene,
    const HitInfo3D* hit,
    const RuntimeMaterialPayload3D* payload,
    const RuntimeNative3DSamplingContext* sampling,
    Vec3 view_dir,
    int trace_pixel_x,
    int trace_pixel_y,
    int trace_pixel_width,
    int trace_pixel_height,
    bool continue_transport,
    RuntimeDisneyV2_3DResult* out_result);

double runtime_disney_v2_3d_clamp(double value,
                                         double min_value,
                                         double max_value) {
    if (value < min_value) return min_value;
    if (value > max_value) return max_value;
    return value;
}

double runtime_disney_v2_3d_clamp01(double value) {
    return runtime_disney_v2_3d_clamp(value, 0.0, 1.0);
}

double runtime_disney_v2_3d_peak(double r, double g, double b) {
    double peak = r;
    if (g > peak) peak = g;
    if (b > peak) peak = b;
    return peak;
}

static bool runtime_disney_v2_3d_resolve_payload(
    const HitInfo3D* hit,
    const RuntimeMaterialPayload3D* payload,
    RuntimeMaterialPayload3D* out_payload) {
    if (!out_payload) return false;
    memset(out_payload, 0, sizeof(*out_payload));
    if (payload && payload->valid) {
        *out_payload = *payload;
        return true;
    }
    if (!hit) {
        return false;
    }
    return RuntimeMaterialPayload3D_ResolveFromHit(hit, out_payload) && out_payload->valid;
}

static void runtime_disney_v2_3d_apply_mirror_composition(
    const RuntimeMaterialPayload3D* payload,
    RuntimeDisneyV2_3DResult* io_result) {
    RuntimeMirrorComposition3DPolicy policy = RuntimeMirrorComposition3D_Evaluate(payload);
    double before_r = 0.0;
    double before_g = 0.0;
    double before_b = 0.0;

    if (!io_result) return;

    io_result->mirrorDirectRadianceBeforeAttenuationR = io_result->directRadianceR;
    io_result->mirrorDirectRadianceBeforeAttenuationG = io_result->directRadianceG;
    io_result->mirrorDirectRadianceBeforeAttenuationB = io_result->directRadianceB;
    io_result->mirrorLocalDiffuseRadianceBeforeAttenuationR = io_result->diffuseRadianceR;
    io_result->mirrorLocalDiffuseRadianceBeforeAttenuationG = io_result->diffuseRadianceG;
    io_result->mirrorLocalDiffuseRadianceBeforeAttenuationB = io_result->diffuseRadianceB;
    io_result->mirrorLocalSpecularRadianceBeforeAttenuationR = io_result->specularRadianceR;
    io_result->mirrorLocalSpecularRadianceBeforeAttenuationG = io_result->specularRadianceG;
    io_result->mirrorLocalSpecularRadianceBeforeAttenuationB = io_result->specularRadianceB;
    before_r = io_result->diffuseRadianceR + io_result->specularRadianceR;
    before_g = io_result->diffuseRadianceG + io_result->specularRadianceG;
    before_b = io_result->diffuseRadianceB + io_result->specularRadianceB;
    io_result->mirrorDominance = policy.dominance;
    io_result->mirrorBaseAttenuation = policy.baseAttenuation;
    io_result->mirrorBaseRadianceBeforeAttenuation =
        runtime_disney_v2_3d_peak(before_r, before_g, before_b);

    if (policy.active) {
        io_result->directOnlyRectangleRadiance = vec3_scale(io_result->directOnlyRectangleRadiance, policy.baseAttenuation);
        io_result->directRadianceR *= policy.baseAttenuation;
        io_result->directRadianceG *= policy.baseAttenuation;
        io_result->directRadianceB *= policy.baseAttenuation;
        io_result->diffuseRadianceR *= policy.baseAttenuation;
        io_result->diffuseRadianceG *= policy.baseAttenuation;
        io_result->diffuseRadianceB *= policy.baseAttenuation;
        io_result->specularRadianceR *= policy.baseAttenuation;
        io_result->specularRadianceG *= policy.baseAttenuation;
        io_result->specularRadianceB *= policy.baseAttenuation;
    }

    io_result->mirrorDirectRadianceAfterAttenuationR = io_result->directRadianceR;
    io_result->mirrorDirectRadianceAfterAttenuationG = io_result->directRadianceG;
    io_result->mirrorDirectRadianceAfterAttenuationB = io_result->directRadianceB;
    io_result->mirrorLocalDiffuseRadianceAfterAttenuationR = io_result->diffuseRadianceR;
    io_result->mirrorLocalDiffuseRadianceAfterAttenuationG = io_result->diffuseRadianceG;
    io_result->mirrorLocalDiffuseRadianceAfterAttenuationB = io_result->diffuseRadianceB;
    io_result->mirrorLocalSpecularRadianceAfterAttenuationR = io_result->specularRadianceR;
    io_result->mirrorLocalSpecularRadianceAfterAttenuationG = io_result->specularRadianceG;
    io_result->mirrorLocalSpecularRadianceAfterAttenuationB = io_result->specularRadianceB;

    io_result->mirrorBaseRadianceAfterAttenuation =
        runtime_disney_v2_3d_peak(io_result->diffuseRadianceR + io_result->specularRadianceR,
                                  io_result->diffuseRadianceG + io_result->specularRadianceG,
                                  io_result->diffuseRadianceB + io_result->specularRadianceB);
}

static void runtime_disney_v2_3d_apply_specular_reflection(
    const RuntimeScene3D* scene,
    const HitInfo3D* hit,
    const RuntimeNative3DSamplingContext* sampling,
    Vec3 view_dir,
    RuntimeDisneyV2_3DResult* io_result) {
    RuntimeSpecularReflection3DResult reflection = {0};
    RuntimeMaterialPayload3D reflected_payload = {0};
    RuntimeDisneyV2_3DResult reflected_vertex = {0};
    double reflected_r = 0.0;
    double reflected_g = 0.0;
    double reflected_b = 0.0;

    if (!scene || !hit || !io_result || !io_result->payloadResolved ||
        !RuntimePathDepthPolicy3D_AllowsDepth(&io_result->pathPolicy,
                                              RUNTIME_PATH_DEPTH_POLICY_3D_LOBE_SPECULAR,
                                              1)) {
        return;
    }
    if (!RuntimeSpecularReflection3D_Trace(scene,
                                           hit,
                                           &io_result->payload,
                                           view_dir,
                                           sampling,
                                           &reflection)) {
        return;
    }
    const RuntimeMirrorComposition3DPolicy mirror_policy = RuntimeMirrorComposition3D_Evaluate(&io_result->payload);
    if (mirror_policy.active && RuntimeMirrorComposition3D_EstimatorMode() == RUNTIME_MIRROR_PARTITIONED)
        reflection.weight *= mirror_policy.dominance;
    if (reflection.traced) {
        io_result->specularReflectionRayCount += 1;
    }
    if (reflection.emitterWins) {
        io_result->specularReflectionHitCount += 1;
        io_result->specularReflectionEmitterHitCount += 1;
        reflected_r = RuntimeLightEmitter3D_RadianceRGB(&reflection.emitterHitInfo).x;
        reflected_g = RuntimeLightEmitter3D_RadianceRGB(&reflection.emitterHitInfo).y;
        reflected_b = RuntimeLightEmitter3D_RadianceRGB(&reflection.emitterHitInfo).z;
    } else if (reflection.geometryHit && reflection.hitInfo.triangleIndex >= 0 &&
               reflection.hitInfo.triangleIndex != hit->triangleIndex) {
        io_result->specularReflectionHitCount += 1;
        io_result->specularReflectionGeometryHitCount += 1;
        io_result->specularReflectionProbeValid = true;
        io_result->specularReflectionProbePathDepth = 1;
        io_result->specularReflectionProbeHitInfo = reflection.hitInfo;
        if (reflection.hitInfo.triangleIndex < scene->triangleMesh.triangleCount) {
            io_result->specularReflectionProbeHasVertexNormals =
                scene->triangleMesh.triangles[reflection.hitInfo.triangleIndex].hasVertexNormals;
        }
        RuntimePhysicalGlass3DContext optical_context={reflection.opticalMedium,reflection.opticalDepth};
        const RuntimePhysicalGlass3DContext* saved_context=NULL;
        if(reflection.opticalSegmentResolved)saved_context=RuntimePhysicalGlass3D_SetContext(&optical_context);
        if(!RuntimeMaterialPayload3D_ResolveFromHit(&reflection.hitInfo,&reflected_payload) ||
           !reflected_payload.hasGlassTransportOverride)
        (void)RuntimeDisneyV2_3D_ApplySpecularReflectionRecursion(scene,
                                                                  hit,
                                                                  &reflection,
                                                                  sampling,
                                                                  io_result);
        RuntimeReflectionFootprintProbe3D_Record("arrive","dedicated_local",1,&reflection.hitInfo,NULL,&reflection.ray);
        if ((reflection.hasResolvedPayload ? (reflected_payload=reflection.resolvedPayload,true) : RuntimeMaterialPayload3D_ResolveFromHit(&reflection.hitInfo, &reflected_payload)) &&
            reflected_payload.valid) {
            io_result->specularReflectionProbePayload = reflected_payload;
            RuntimeReflectionFootprintProbe3D_Record("receiver","dedicated_local",1,&reflection.hitInfo,&reflected_payload,&reflection.ray);
            if (runtime_disney_v2_3d_shade_hit_with_payload(
                    scene,
                    &reflection.hitInfo,
                    &reflected_payload,
                    sampling,
                    vec3_scale(reflection.ray.direction, -1.0),
                    io_result->tracePixelContextResolved ? io_result->tracePixelX : -1,
                    io_result->tracePixelContextResolved ? io_result->tracePixelY : -1,
                    io_result->tracePixelContextResolved ? io_result->tracePixelWidth : 0,
                    io_result->tracePixelContextResolved ? io_result->tracePixelHeight : 0,
                    false,
                    &reflected_vertex)) {
                io_result->specularReflectionLocalPathVertexEvaluated = true;
                reflected_r = reflected_vertex.radianceR;
                reflected_g = reflected_vertex.radianceG;
                reflected_b = reflected_vertex.radianceB;
            }
        }
        if(reflection.opticalSegmentResolved)RuntimePhysicalGlass3D_SetContext(saved_context);
    } else if (reflection.traced) {
        io_result->specularReflectionNoHitCount += 1;
        RuntimeEnvironment3D_EvaluateBackgroundRGB(&scene->environment,
                                                   reflection.ray.direction,
                                                   &reflected_r,
                                                   &reflected_g,
                                                   &reflected_b);
    }

    RuntimeDisneyV2Atmosphere3D_Compose(scene,reflection.opticalSegmentResolved?&reflection.opticalInitialRay:&reflection.ray,
        reflection.opticalSegmentResolved?reflection.opticalInitialDistance:reflection.emitterWins ? reflection.emitterHitInfo.t : reflection.geometryHit ? reflection.hitInfo.t : HUGE_VAL,
        sampling,&reflected_r,&reflected_g,&reflected_b);
    reflected_r *= reflection.weight * reflection.tintR;
    reflected_g *= reflection.weight * reflection.tintG;
    reflected_b *= reflection.weight * reflection.tintB;
    reflected_r+=reflection.segmentRadiance.x;reflected_g+=reflection.segmentRadiance.y;reflected_b+=reflection.segmentRadiance.z;
    if (io_result->specularReflectionLocalPathVertexEvaluated) {
        io_result->specularReflectionLocalPathVertexRadianceR = reflected_r;
        io_result->specularReflectionLocalPathVertexRadianceG = reflected_g;
        io_result->specularReflectionLocalPathVertexRadianceB = reflected_b;
    }
    if (runtime_disney_v2_3d_peak(reflected_r, reflected_g, reflected_b) <= 1e-9) {
        return;
    }

    if (reflection.traced && !reflection.geometryHit && !reflection.emitterWins) {
        io_result->specularReflectionEnvironmentMissContributionCount += 1;
        io_result->specularReflectionEnvironmentRadianceR += reflected_r;
        io_result->specularReflectionEnvironmentRadianceG += reflected_g;
        io_result->specularReflectionEnvironmentRadianceB += reflected_b;
    }

    io_result->specularReflectionContributingHitCount += 1;
    io_result->specularReflectionRadianceR += reflected_r;
    io_result->specularReflectionRadianceG += reflected_g;
    io_result->specularReflectionRadianceB += reflected_b;
    io_result->specularRadianceR += reflected_r;
    io_result->specularRadianceG += reflected_g;
    io_result->specularRadianceB += reflected_b;
}

static bool runtime_disney_v2_3d_shade_hit_with_payload(
    const RuntimeScene3D* scene,
    const HitInfo3D* hit,
    const RuntimeMaterialPayload3D* payload,
    const RuntimeNative3DSamplingContext* sampling,
    Vec3 view_dir,
    int trace_pixel_x,
    int trace_pixel_y,
    int trace_pixel_width,
    int trace_pixel_height,
    bool continue_transport,
    RuntimeDisneyV2_3DResult* out_result) {
    RuntimeDisneyV2_3DResult result = {0};
    RuntimeDirectLight3DResult direct = {0};
    Vec3 light_dir = vec3(0.0, 0.0, 0.0);
    Vec3 light_response_normal = vec3(0.0, 0.0, 0.0);
    Vec3 half_vec = vec3(0.0, 0.0, 0.0);
    double light_distance = 0.0;
    double cos_theta_h = 0.0;
    double dot_i_h = 0.0;
    double diffuse_scale = 0.0;
    double specular_scale = 0.0;
    double transmission_scale = 0.0;
    bool hair_scattering_requested = false;

    if (!scene || !hit || !out_result) return false;
    result.hit = true;
    result.hitInfo = *hit;
    result.primaryRay.direction = vec3_scale(view_dir, -1.0);
    if (trace_pixel_x >= 0 && trace_pixel_y >= 0 &&
        trace_pixel_width > 0 && trace_pixel_height > 0) {
        result.tracePixelContextResolved = true;
        result.tracePixelX = trace_pixel_x;
        result.tracePixelY = trace_pixel_y;
        result.tracePixelWidth = trace_pixel_width;
        result.tracePixelHeight = trace_pixel_height;
    }
    result.payloadResolved = runtime_disney_v2_3d_resolve_payload(hit, payload, &result.payload);
    if (!result.payloadResolved) {
        *out_result = result;
        return false;
    }
    if(result.payload.hasGlassTransportOverride) {
        Ray3D incoming=RuntimeRay3D_Make(vec3_sub(hit->position,
            vec3_scale(vec3_scale(view_dir,-1),hit->t)),vec3_scale(view_dir,-1));
        return RuntimePhysicalGlass3D_Shade(scene,&incoming,hit,&result.payload,
            sampling,trace_pixel_x,trace_pixel_y,trace_pixel_width,trace_pixel_height,out_result);
    }
    hair_scattering_requested = RuntimeHairScattering3D_ShouldApply(
        hit->hasCurveTangent, &result.payload.hairOptics);

    result.principled = RuntimePrincipledBSDF3D_FromMaterialPayload(&result.payload);
    result.pathPolicy = RuntimePathDepthPolicy3D_Resolve();
    result.pathPolicyResolved = true;
    result.diffuseProbability =
        RuntimePrincipledBSDF3D_DiffuseProbability(&result.principled);
    result.specularProbability =
        RuntimePrincipledBSDF3D_SpecularProbability(&result.principled);
    result.transmissionProbability =
        runtime_disney_v2_3d_clamp01(result.principled.transmissionWeight);
    result.pathDepth = 1;

    view_dir = vec3_normalize(view_dir);
    result.ndotv = runtime_disney_v2_3d_clamp01(vec3_dot(hit->normal, view_dir));
    light_dir = vec3_sub(scene->light.position, hit->position);
    light_distance = vec3_length(light_dir);
    if (light_distance > 1e-9) {
        light_dir = vec3_scale(light_dir, 1.0 / light_distance);
    } else {
        light_dir = vec3_normalize(hit->normal);
    }
    light_response_normal = HitInfo3D_ShadingNormalForDirection(hit, light_dir);
    result.ndotl = runtime_disney_v2_3d_clamp01(vec3_dot(light_response_normal, light_dir));
    half_vec = vec3_normalize(vec3_add(light_dir, view_dir));
    cos_theta_h = runtime_disney_v2_3d_clamp01(vec3_dot(light_response_normal, half_vec));
    dot_i_h = runtime_disney_v2_3d_clamp01(vec3_dot(light_dir, half_vec));
    result.fresnelWeight =
        RuntimePrincipledBSDF3D_FresnelSchlick(dot_i_h, result.principled.dielectricF0);
    result.diffuseBsdfCos =
        RuntimePrincipledBSDF3D_EvaluateDiffuseCos(&result.principled, result.ndotl);
    result.specularBsdfCos =
        RuntimePrincipledBSDF3D_EvaluateGGXSpecularCos(&result.principled,
                                                       result.ndotl,
                                                       result.ndotv,
                                                       cos_theta_h);
    result.specularHalfPdf =
        RuntimePrincipledBSDF3D_GGXHalfVectorPdf(&result.principled, cos_theta_h, dot_i_h);

    RuntimeCoatingLighting3D coating = {0};
    if (scene->hasLight && runtime_direct_light_3d_shade_resolved(scene, hit, &result.payload,
            sampling, &result.principled, view_dir, &coating, &direct)) {
        result.directSampleCount = scene->hasLight ? 1 : 0;
        result.directVisibilityOutcomeNoTraceCount = direct.visibilityOutcomeNoTraceCount;
        result.directVisibilityOutcomeClearVisibleCount =
            direct.visibilityOutcomeClearVisibleCount;
        result.directVisibilityOutcomeClearBlockedCount =
            direct.visibilityOutcomeClearBlockedCount;
        result.directVisibilityOutcomeStablePartialCount =
            direct.visibilityOutcomeStablePartialCount;
        result.directVisibilityOutcomeMixedPartialCount =
            direct.visibilityOutcomeMixedPartialCount;
        result.directOnlyRectangleRadiance = direct.directOnlyRectangleRadiance;
        result.directRadianceR = direct.radianceR;
        result.directRadianceG = direct.radianceG;
        result.directRadianceB = direct.radianceB;
        result.visible = direct.visible;
    }

    if (hair_scattering_requested &&
        RuntimeHairScattering3D_EvaluateSingleFiber(
            &result.payload.hairOptics,
            hit->curveTangent,
            hit->geometricNormal,
            light_dir,
            view_dir,
            &result.hairScattering)) {
        const double incident_r =
            result.directRadianceR / fmax(result.payload.baseColorR, 1.0e-3);
        const double incident_g =
            result.directRadianceG / fmax(result.payload.baseColorG, 1.0e-3);
        const double incident_b =
            result.directRadianceB / fmax(result.payload.baseColorB, 1.0e-3);
        result.hairScatteringApplied = true;
        result.diffuseRadianceR = 0.0;
        result.diffuseRadianceG = 0.0;
        result.diffuseRadianceB = 0.0;
        result.specularRadianceR = incident_r * result.hairScattering.r;
        result.specularRadianceG = incident_g * result.hairScattering.g;
        result.specularRadianceB = incident_b * result.hairScattering.b;
        result.transmissionRadianceR = 0.0;
        result.transmissionRadianceG = 0.0;
        result.transmissionRadianceB = 0.0;
    }

    diffuse_scale = runtime_disney_v2_3d_clamp(result.diffuseProbability *
                                                  (0.25 + result.diffuseBsdfCos),
                                              0.0,
                                              1.25);
    specular_scale = runtime_disney_v2_3d_clamp(result.specularProbability *
                                                   (result.fresnelWeight + result.specularBsdfCos),
                                               0.0,
                                               1.75);
    transmission_scale = runtime_disney_v2_3d_clamp(result.transmissionProbability *
                                                       (1.0 - result.diffuseProbability),
                                                   0.0,
                                                   1.0);

    if (result.principled.coatedDielectric && !result.hairScatteringApplied) {
        result.diffuseRadianceR = coating.diffuse.x;
        result.diffuseRadianceG = coating.diffuse.y;
        result.diffuseRadianceB = coating.diffuse.z;
        result.specularRadianceR = coating.specular.x;
        result.specularRadianceG = coating.specular.y;
        result.specularRadianceB = coating.specular.z;
    } else if (!result.hairScatteringApplied) {
        result.diffuseRadianceR = result.directRadianceR * diffuse_scale;
        result.diffuseRadianceG = result.directRadianceG * diffuse_scale;
        result.diffuseRadianceB = result.directRadianceB * diffuse_scale;
        result.specularRadianceR = result.directRadianceR * specular_scale;
        result.specularRadianceG = result.directRadianceG * specular_scale;
        result.specularRadianceB = result.directRadianceB * specular_scale;
        result.transmissionRadianceR = result.directRadianceR * transmission_scale;
        result.transmissionRadianceG = result.directRadianceG * transmission_scale;
        result.transmissionRadianceB = result.directRadianceB * transmission_scale;
    }
    result.emissionRadianceR = result.principled.emissiveR * result.principled.emissiveStrength;
    result.emissionRadianceG = result.principled.emissiveG * result.principled.emissiveStrength;
    result.emissionRadianceB = result.principled.emissiveB * result.principled.emissiveStrength;

    if (!result.hairScatteringApplied) {
        runtime_disney_v2_3d_apply_mirror_composition(&result.payload, &result);
        /* Receiver BSDF already contains its diffuse mixture weight. Add this
         * local light once, without the renderer's heuristic direct scaling. */
        (void)RuntimeDisneyV2PhotonReceiver3D_Apply(hit, &result.payload, &result);
        if (continue_transport) {
            if (!RuntimeMirrorComposition3D_Evaluate(&result.payload).active ||
                RuntimeMirrorComposition3D_EstimatorMode() != RUNTIME_MIRROR_SAMPLED) {
                runtime_disney_v2_3d_apply_specular_reflection(
                    scene, hit, sampling, view_dir, &result);
            }
            runtime_disney_v2_3d_apply_stochastic_transport(
                scene, hit, sampling, view_dir, &result);
        }
    }
    runtime_disney_v2_3d_refresh_peaks(&result);
    *out_result = result;
    return true;
}

bool RuntimeDisneyV2_3D_ShadeHit(const RuntimeScene3D* scene,
                                 const HitInfo3D* hit,
                                 const RuntimeNative3DSamplingContext* sampling,
                                 RuntimeDisneyV2_3DResult* out_result) {
    return RuntimeDisneyV2_3D_ShadeHitWithTraceContext(scene,
                                                       hit,
                                                       sampling,
                                                       -1,
                                                       -1,
                                                       0,
                                                       0,
                                                       out_result);
}

bool RuntimeDisneyV2_3D_ShadeHitWithTraceContext(const RuntimeScene3D* scene,
                                                 const HitInfo3D* hit,
                                                 const RuntimeNative3DSamplingContext* sampling,
                                                 int pixel_x,
                                                 int pixel_y,
                                                 int width,
                                                 int height,
                                                 RuntimeDisneyV2_3DResult* out_result) {
    return runtime_disney_v2_3d_shade_hit_with_payload(scene,
                                                       hit,
                                                       NULL,
                                                       sampling,
                                                       runtime_disney_v2_3d_default_view_dir(hit),
                                                       pixel_x,
                                                       pixel_y,
                                                       width,
                                                       height,
                                                       true,
                                                       out_result);
}

bool RuntimeDisneyV2_3D_ShadePrimaryHit(const RuntimeScene3D* scene,
                                        const RuntimePrimaryHit3DResult* primary_hit,
                                        const RuntimeNative3DSamplingContext* sampling,
                                        RuntimeDisneyV2_3DResult* out_result) {
    return RuntimeDisneyV2_3D_ShadePrimaryHitWithPayload(scene,
                                                         primary_hit,
                                                         NULL,
                                                         sampling,
                                                         out_result);
}

bool RuntimeDisneyV2_3D_ShadePrimaryHitWithPayload(
    const RuntimeScene3D* scene,
    const RuntimePrimaryHit3DResult* primary_hit,
    const RuntimeMaterialPayload3D* payload,
    const RuntimeNative3DSamplingContext* sampling,
    RuntimeDisneyV2_3DResult* out_result) {
    return RuntimeDisneyV2_3D_ShadePrimaryHitWithPayloadAndTraceContext(scene,
                                                                        primary_hit,
                                                                        payload,
                                                                        sampling,
                                                                        -1,
                                                                        -1,
                                                                        0,
                                                                        0,
                                                                        out_result);
}

bool RuntimeDisneyV2_3D_ShadePrimaryHitWithPayloadAndTraceContext(
    const RuntimeScene3D* scene,
    const RuntimePrimaryHit3DResult* primary_hit,
    const RuntimeMaterialPayload3D* payload,
    const RuntimeNative3DSamplingContext* sampling,
    int pixel_x,
    int pixel_y,
    int width,
    int height,
    RuntimeDisneyV2_3DResult* out_result) {
    RuntimeDisneyV2_3DResult result = {0};
    Vec3 view_dir = vec3(0.0, 0.0, 1.0);

    if (!scene || !primary_hit || !out_result) return false;
    if (!primary_hit->hit) {
        result.primaryRay = primary_hit->primaryRay;
        *out_result = result;
        return false;
    }

    RuntimeMaterialPayload3D physical={0};
    if(payload)physical=*payload;
    else RuntimeMaterialPayload3D_ResolveFromHit(&primary_hit->hitInfo,&physical);
    if(physical.hasGlassTransportOverride)
        return RuntimePhysicalGlass3D_Shade(scene,&primary_hit->primaryRay,&primary_hit->hitInfo,
            &physical,sampling,pixel_x,pixel_y,width,height,out_result);
    view_dir = vec3_scale(primary_hit->primaryRay.direction, -1.0);
    if (!runtime_disney_v2_3d_shade_hit_with_payload(scene,
                                                     &primary_hit->hitInfo,
                                                     payload,
                                                     sampling,
                                                     view_dir,
                                                     pixel_x,
                                                     pixel_y,
                                                     width,
                                                     height,
                                                     true,
                                                     &result)) {
        result.primaryRay = primary_hit->primaryRay;
        *out_result = result;
        return false;
    }
    result.primaryRay = primary_hit->primaryRay;
    if (pixel_x >= 0 && pixel_y >= 0 && width > 0 && height > 0) {
        result.tracePixelContextResolved = true;
        result.tracePixelX = pixel_x;
        result.tracePixelY = pixel_y;
        result.tracePixelWidth = width;
        result.tracePixelHeight = height;
    }
    if(!RuntimeDisneyV2Atmosphere3D_Active(scene))
        runtime_disney_v2_3d_apply_transmittance(&primary_hit->primaryTransmittance, &result);
    (void)RuntimeDisneyV2_3D_ApplyPrimaryTransmissionContinuation(scene,
                                                                  primary_hit,
                                                                  sampling,
                                                                  &result);
    if(RuntimeDisneyV2Atmosphere3D_Active(scene))
        runtime_disney_v2_3d_apply_transmittance(&primary_hit->primaryTransmittance, &result);
    runtime_disney_v2_3d_refresh_peaks(&result);
    *out_result = result;
    return true;
}

bool RuntimeDisneyV2_3D_ShadePixel(const RuntimeScene3D* scene,
                                   const RuntimeCameraProjector3D* projector,
                                   double pixel_x,
                                   double pixel_y,
                                   const RuntimeNative3DSamplingContext* sampling,
                                   RuntimeDisneyV2_3DResult* out_result) {
    RuntimeDisneyV2_3DResult result = {0};
    RuntimePrimaryHit3DResult primary_hit = {0};

    if (!scene || !projector || !out_result) return false;
    if (!RuntimeDirectLight3D_TracePrimaryHit(scene,
                                              projector,
                                              pixel_x,
                                              pixel_y,
                                              &primary_hit)) {
        result.primaryRay = primary_hit.primaryRay;
        *out_result = result;
        return false;
    }

    return RuntimeDisneyV2_3D_ShadePrimaryHit(scene, &primary_hit, sampling, out_result);
}
