#ifndef RENDER_RUNTIME_NATIVE_3D_RENDER_H
#define RENDER_RUNTIME_NATIVE_3D_RENDER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "animation/evaluated_scene_snapshot.h"
#include "render/runtime_camera_3d_rays.h"
#include "render/runtime_caustic_bootstrap_3d.h"
#include "render/runtime_caustic_photon_integration_3d.h"
#include "render/runtime_caustic_surface_cache_3d.h"
#include "render/runtime_caustic_transport_3d.h"
#include "render/runtime_caustic_volume_cache_3d.h"
#include "render/runtime_disney_v2_caustic_sidecar_3d.h"
#include "render/runtime_native_3d_prepare_cache.h"
#include "render/runtime_native_3d_sampling.h"
#include "render/runtime_native_3d_temporal_accum.h"
#include "render/runtime_native_3d_tile_occupancy.h"
#include "render/runtime_scene_3d.h"
#include "render/ray_tracing_integrator_catalog.h"

#define RUNTIME_NATIVE_3D_RADIANCE_COLOR_CHANNELS 3
#define RUNTIME_NATIVE_3D_RADIANCE_BACKGROUND_FLOOR_CHANNEL 3
#define RUNTIME_NATIVE_3D_RADIANCE_CHANNELS 4
#define RUNTIME_NATIVE_3D_PIXEL_STRIDE_BYTES 4
#define RUNTIME_NATIVE_3D_ADAPTIVE_REGION_COUNT 4
#define RUNTIME_NATIVE_3D_TEMPORAL_BUDGET_BUCKET_COUNT 4
#define RUNTIME_NATIVE_3D_MIRROR_FIDELITY_DEPTH_CAPACITY 9

typedef struct RuntimeNative3DFeatureBuffer RuntimeNative3DFeatureBuffer;
typedef bool (*RuntimeNative3DSceneMutationFn)(RuntimeScene3D* scene,
                                               void* user_data,
                                               char* diagnostics,
                                               size_t diagnostics_size);

typedef struct {
    int hitPixelCount;
    int visiblePixelCount;
    int hairScatteringPixelCount;
    int bouncePixelCount;
    int secondaryRayCount;
    int secondaryHitCount;
    int secondaryContributingHitCount;
    int emissiveAreaCandidateCount;
    int emissiveAreaSelectedCandidateCount;
    int emissiveAreaVisibilityRayCount;
    int emissiveAreaPrimarySampleCount;
    int emissiveAreaRecursiveSampleCount;
    int emissiveAreaRecursivePolicySkipCount;
    int emissiveAreaRecursiveCandidateCapSkipCount;
    int emissiveAreaRecursiveTriangleCapSkipCount;
    int emissiveAreaRecursiveCandidateCap;
    int emissiveAreaRecursiveTriangleCap;
    int emissiveAreaFullScanFallbackCount;
    int causticSidecarEnabled;
    int causticSidecarSampleCount;
    int causticSidecarContributingSampleCount;
    int causticBootstrapTemporaryBridgeActive;
    int causticTransportPathEmissionActive;
    int causticVolumeCacheSuppressedNoSampleableVolume;
    int causticTransportLightCount;
    int causticTransportEvaluatedPathCount;
    int causticTransportEmittedPathCount;
    int causticTransportAnalyticSphereLensResolvedCount;
    int causticTransportAnalyticSphereLensRejectedCount;
    int causticTransportAnalyticSphereLensEvaluatedPathCount;
    int causticTransportAnalyticSphereLensEmittedPathCount;
    double causticTransportAnalyticSphereLensSampleWeight;
    double causticTransportAnalyticSphereLensTotalSampleWeight;
    int causticTransportAnalyticCylinderLensResolvedCount;
    int causticTransportAnalyticCylinderLensRejectedCount;
    int causticTransportAnalyticCylinderLensEvaluatedPathCount;
    int causticTransportAnalyticCylinderLensEmittedPathCount;
    double causticTransportAnalyticCylinderLensSampleWeight;
    double causticTransportAnalyticCylinderLensTotalSampleWeight;
    int causticTransportAnalyticPrismLensResolvedCount;
    int causticTransportAnalyticPrismLensRejectedCount;
    int causticTransportAnalyticPrismLensEvaluatedPathCount;
    int causticTransportAnalyticPrismLensEmittedPathCount;
    double causticTransportAnalyticPrismLensSampleWeight;
    double causticTransportAnalyticPrismLensTotalSampleWeight;
    int causticTransportAnalyticBowlLensResolvedCount;
    int causticTransportAnalyticBowlLensRejectedCount;
    int causticTransportAnalyticBowlLensEvaluatedPathCount;
    int causticTransportAnalyticBowlLensEmittedPathCount;
    double causticTransportAnalyticBowlLensSampleWeight;
    double causticTransportAnalyticBowlLensTotalSampleWeight;
    int causticTransportMeshDielectricLensResolvedCount;
    int causticTransportMeshDielectricLensRejectedCount;
    int causticTransportMeshDielectricLensEvaluatedPathCount;
    int causticTransportMeshDielectricLensEmittedPathCount;
    double causticTransportMeshDielectricLensSampleWeight;
    double causticTransportMeshDielectricLensTotalSampleWeight;
    int causticTransportTransparentHitCount;
    int causticTransportSpecularEventCount;
    int causticTransportVolumeSegmentCount;
    int causticTransportSurfaceReceiverTraceMissCount;
    int causticTransportSurfaceReceiverDepthRejectCount;
    int causticTransportSurfaceReceiverHitCount;
    int causticTransportSurfaceReceiverFallbackCount;
    int causticVolumeCacheBound;
    int causticVolumeCacheAllocated;
    int causticVolumeCacheCellCount;
    int causticVolumeCacheNonZeroCellCount;
    int causticVolumeCacheDepositAttemptCount;
    int causticVolumeCacheDepositAcceptedCount;
    int causticVolumeCacheDepositRejectedCount;
    int causticVolumeCacheFootprintDepositCount;
    int causticVolumeCacheFootprintCellContributionCount;
    int causticVolumeCacheSampleLookupCount;
    int causticVolumeCacheSampleContributingCount;
    int causticSurfaceCacheBound;
    int causticSurfaceCacheAllocated;
    int causticSurfaceCacheRecordCapacity;
    int causticSurfaceCacheRecordCount;
    int causticSurfaceCacheDepositAttemptCount;
    int causticSurfaceCacheDepositAcceptedCount;
    int causticSurfaceCacheDepositRejectedCount;
    int causticSurfaceCacheSampleLookupCount;
    int causticSurfaceCacheSampleContributingCount;
    uint64_t volumeScatterDirectSampleCount;
    uint64_t volumeRegistrySourceEvaluations;
    uint64_t volumeRegistryContributingSamples;
    uint64_t volumeRegistryVisibilityRays;
    uint64_t volumeRegistryUnsupportedSources;
    uint64_t volumeCompatibilityFallbackSamples;
    int causticVolumeScatterSampleCount;
    int causticVolumeScatterContributingSampleCount;
    int causticVolumeScatterContributingPixelCount;
    int causticVolumeScatterPixelMinX;
    int causticVolumeScatterPixelMinY;
    int causticVolumeScatterPixelMaxX;
    int causticVolumeScatterPixelMaxY;
    int mirrorDominantPixelCount;
    int mirrorBaseAttenuatedPixelCount;
    int mirrorReflectionHitPixelCount;
    int mirrorEmitterReflectionPixelCount;
    int mirrorGeometryReflectionPixelCount;
    int mirrorFidelityRequestedSpecularDepth;
    int mirrorFidelityEffectiveSpecularDepth;
    int mirrorFidelityRequestedRoughSampleCount;
    int mirrorFidelityEffectiveRoughSampleCount;
    int mirrorFidelityRoughSampleReductionReason;
    int mirrorFidelityVertexInterpolatedHitCount;
    int mirrorFidelityFlatFallbackHitCount;
    int mirrorFidelityLocalPathVertexEvaluatedCount;
    double mirrorFidelityLocalPathVertexRadianceR;
    double mirrorFidelityLocalPathVertexRadianceG;
    double mirrorFidelityLocalPathVertexRadianceB;
    double mirrorFidelityRecursiveRadianceR;
    double mirrorFidelityRecursiveRadianceG;
    double mirrorFidelityRecursiveRadianceB;
    int mirrorFidelityEnvironmentMissContributionCount;
    double mirrorFidelityEnvironmentMissRadianceR;
    double mirrorFidelityEnvironmentMissRadianceG;
    double mirrorFidelityEnvironmentMissRadianceB;
    int mirrorFidelityRecursiveEnvironmentMissContributionCount;
    double mirrorFidelityRecursiveEnvironmentMissRadianceR;
    double mirrorFidelityRecursiveEnvironmentMissRadianceG;
    double mirrorFidelityRecursiveEnvironmentMissRadianceB;
    bool mirrorFidelityProbeValid;
    bool mirrorFidelityProbeHasVertexNormals;
    int mirrorFidelityProbeTriangleId;
    int mirrorFidelityProbeMaterialId;
    int mirrorFidelityProbePathDepth;
    double mirrorFidelityProbeLocalRadianceR;
    double mirrorFidelityProbeLocalRadianceG;
    double mirrorFidelityProbeLocalRadianceB;
    double mirrorFidelityProbeRecursiveRadianceR;
    double mirrorFidelityProbeRecursiveRadianceG;
    double mirrorFidelityProbeRecursiveRadianceB;
    char mirrorFidelityProbeObjectId[RUNTIME_SCENE_3D_MAX_OBJECT_ID];
    bool mirrorFidelityRadianceProbeValid;
    bool mirrorFidelityRadianceProbeHasVertexNormals;
    int mirrorFidelityRadianceProbePixelX;
    int mirrorFidelityRadianceProbePixelY;
    int mirrorFidelityRadianceProbeTriangleId;
    int mirrorFidelityRadianceProbeMaterialId;
    int mirrorFidelityRadianceProbePathDepth;
    double mirrorFidelityRadianceProbeSelectionChroma;
    double mirrorFidelityRadianceProbeDominance;
    double mirrorFidelityRadianceProbeBaseAttenuation;
    double mirrorFidelityRadianceProbeDirectBeforeR;
    double mirrorFidelityRadianceProbeDirectBeforeG;
    double mirrorFidelityRadianceProbeDirectBeforeB;
    double mirrorFidelityRadianceProbeDirectAfterR;
    double mirrorFidelityRadianceProbeDirectAfterG;
    double mirrorFidelityRadianceProbeDirectAfterB;
    double mirrorFidelityRadianceProbeLocalDiffuseBeforeR;
    double mirrorFidelityRadianceProbeLocalDiffuseBeforeG;
    double mirrorFidelityRadianceProbeLocalDiffuseBeforeB;
    double mirrorFidelityRadianceProbeLocalDiffuseAfterR;
    double mirrorFidelityRadianceProbeLocalDiffuseAfterG;
    double mirrorFidelityRadianceProbeLocalDiffuseAfterB;
    double mirrorFidelityRadianceProbeLocalSpecularBeforeR;
    double mirrorFidelityRadianceProbeLocalSpecularBeforeG;
    double mirrorFidelityRadianceProbeLocalSpecularBeforeB;
    double mirrorFidelityRadianceProbeLocalSpecularAfterR;
    double mirrorFidelityRadianceProbeLocalSpecularAfterG;
    double mirrorFidelityRadianceProbeLocalSpecularAfterB;
    double mirrorFidelityRadianceProbeAmbientBeforeR;
    double mirrorFidelityRadianceProbeAmbientBeforeG;
    double mirrorFidelityRadianceProbeAmbientBeforeB;
    double mirrorFidelityRadianceProbeAmbientAfterR;
    double mirrorFidelityRadianceProbeAmbientAfterG;
    double mirrorFidelityRadianceProbeAmbientAfterB;
    double mirrorFidelityRadianceProbeEmissionR;
    double mirrorFidelityRadianceProbeEmissionG;
    double mirrorFidelityRadianceProbeEmissionB;
    double mirrorFidelityRadianceProbeTransmissionR;
    double mirrorFidelityRadianceProbeTransmissionG;
    double mirrorFidelityRadianceProbeTransmissionB;
    double mirrorFidelityRadianceProbeStochasticDirectR;
    double mirrorFidelityRadianceProbeStochasticDirectG;
    double mirrorFidelityRadianceProbeStochasticDirectB;
    double mirrorFidelityRadianceProbeStochasticBsdfR;
    double mirrorFidelityRadianceProbeStochasticBsdfG;
    double mirrorFidelityRadianceProbeStochasticBsdfB;
    double mirrorFidelityRadianceProbeRecursiveDirectR;
    double mirrorFidelityRadianceProbeRecursiveDirectG;
    double mirrorFidelityRadianceProbeRecursiveDirectB;
    double mirrorFidelityRadianceProbeRecursiveBsdfR;
    double mirrorFidelityRadianceProbeRecursiveBsdfG;
    double mirrorFidelityRadianceProbeRecursiveBsdfB;
    double mirrorFidelityRadianceProbeUnclassifiedR;
    double mirrorFidelityRadianceProbeUnclassifiedG;
    double mirrorFidelityRadianceProbeUnclassifiedB;
    double mirrorFidelityRadianceProbeLocalRadianceR;
    double mirrorFidelityRadianceProbeLocalRadianceG;
    double mirrorFidelityRadianceProbeLocalRadianceB;
    double mirrorFidelityRadianceProbeRecursiveRadianceR;
    double mirrorFidelityRadianceProbeRecursiveRadianceG;
    double mirrorFidelityRadianceProbeRecursiveRadianceB;
    double mirrorFidelityRadianceProbeReflectionRadianceR;
    double mirrorFidelityRadianceProbeReflectionRadianceG;
    double mirrorFidelityRadianceProbeReflectionRadianceB;
    double mirrorFidelityRadianceProbeComposedRadianceR;
    double mirrorFidelityRadianceProbeComposedRadianceG;
    double mirrorFidelityRadianceProbeComposedRadianceB;
    char mirrorFidelityRadianceProbeObjectId[RUNTIME_SCENE_3D_MAX_OBJECT_ID];
    bool mirrorFidelityNeutralProbeValid;
    int mirrorFidelityNeutralProbePixelX;
    int mirrorFidelityNeutralProbePixelY;
    int mirrorFidelityNeutralProbeTriangleId;
    int mirrorFidelityNeutralProbeMaterialId;
    double mirrorFidelityNeutralProbeSelectionLuma;
    double mirrorFidelityNeutralProbeDominance;
    double mirrorFidelityNeutralProbeBaseAttenuation;
    double mirrorFidelityNeutralProbeDirectBeforeR;
    double mirrorFidelityNeutralProbeDirectBeforeG;
    double mirrorFidelityNeutralProbeDirectBeforeB;
    double mirrorFidelityNeutralProbeDirectAfterR;
    double mirrorFidelityNeutralProbeDirectAfterG;
    double mirrorFidelityNeutralProbeDirectAfterB;
    double mirrorFidelityNeutralProbeLocalDiffuseBeforeR;
    double mirrorFidelityNeutralProbeLocalDiffuseBeforeG;
    double mirrorFidelityNeutralProbeLocalDiffuseBeforeB;
    double mirrorFidelityNeutralProbeLocalDiffuseAfterR;
    double mirrorFidelityNeutralProbeLocalDiffuseAfterG;
    double mirrorFidelityNeutralProbeLocalDiffuseAfterB;
    double mirrorFidelityNeutralProbeLocalSpecularBeforeR;
    double mirrorFidelityNeutralProbeLocalSpecularBeforeG;
    double mirrorFidelityNeutralProbeLocalSpecularBeforeB;
    double mirrorFidelityNeutralProbeLocalSpecularAfterR;
    double mirrorFidelityNeutralProbeLocalSpecularAfterG;
    double mirrorFidelityNeutralProbeLocalSpecularAfterB;
    double mirrorFidelityNeutralProbeAmbientBeforeR;
    double mirrorFidelityNeutralProbeAmbientBeforeG;
    double mirrorFidelityNeutralProbeAmbientBeforeB;
    double mirrorFidelityNeutralProbeAmbientAfterR;
    double mirrorFidelityNeutralProbeAmbientAfterG;
    double mirrorFidelityNeutralProbeAmbientAfterB;
    double mirrorFidelityNeutralProbeStochasticDirectR;
    double mirrorFidelityNeutralProbeStochasticDirectG;
    double mirrorFidelityNeutralProbeStochasticDirectB;
    double mirrorFidelityNeutralProbeStochasticBsdfR;
    double mirrorFidelityNeutralProbeStochasticBsdfG;
    double mirrorFidelityNeutralProbeStochasticBsdfB;
    double mirrorFidelityNeutralProbeRecursiveDirectR;
    double mirrorFidelityNeutralProbeRecursiveDirectG;
    double mirrorFidelityNeutralProbeRecursiveDirectB;
    double mirrorFidelityNeutralProbeRecursiveBsdfR;
    double mirrorFidelityNeutralProbeRecursiveBsdfG;
    double mirrorFidelityNeutralProbeRecursiveBsdfB;
    double mirrorFidelityNeutralProbeLocalRadianceR;
    double mirrorFidelityNeutralProbeLocalRadianceG;
    double mirrorFidelityNeutralProbeLocalRadianceB;
    double mirrorFidelityNeutralProbeReflectionRadianceR;
    double mirrorFidelityNeutralProbeReflectionRadianceG;
    double mirrorFidelityNeutralProbeReflectionRadianceB;
    double mirrorFidelityNeutralProbeComposedRadianceR;
    double mirrorFidelityNeutralProbeComposedRadianceG;
    double mirrorFidelityNeutralProbeComposedRadianceB;
    char mirrorFidelityNeutralProbeObjectId[RUNTIME_SCENE_3D_MAX_OBJECT_ID];
    int mirrorFidelityDepthRayCount[RUNTIME_NATIVE_3D_MIRROR_FIDELITY_DEPTH_CAPACITY];
    int mirrorFidelityDepthGeometryHitCount[
        RUNTIME_NATIVE_3D_MIRROR_FIDELITY_DEPTH_CAPACITY];
    int mirrorFidelityDepthEmitterHitCount[
        RUNTIME_NATIVE_3D_MIRROR_FIDELITY_DEPTH_CAPACITY];
    int mirrorFidelityDepthContributingHitCount[
        RUNTIME_NATIVE_3D_MIRROR_FIDELITY_DEPTH_CAPACITY];
    int mirrorFidelityDepthPolicyTerminationCount[
        RUNTIME_NATIVE_3D_MIRROR_FIDELITY_DEPTH_CAPACITY];
    int mirrorFidelityDepthRouletteTerminationCount[
        RUNTIME_NATIVE_3D_MIRROR_FIDELITY_DEPTH_CAPACITY];
    int mirrorFidelityDepthNoHitTerminationCount[
        RUNTIME_NATIVE_3D_MIRROR_FIDELITY_DEPTH_CAPACITY];
    int temporalCommittedSubpasses;
    int temporalPixelsRendered;
    int temporalPixelsSkipped;
    int temporalActivePixelCount;
    int temporalActiveTileCount;
    int temporalInactiveTileCount;
    int temporalPlannedParentTileCount;
    int temporalEmittedTileJobCount;
    int temporalOccupancySkippedTileCount;
    int temporalDispatchedTileJobCount;
    int temporalCompletedTileJobCount;
    int temporalProgressDirtyBatchCount;
    int temporalProgressDirtyTileCount;
    int temporalDirtyPreviewPresentCount;
    int temporalConservativeFirstFrameTileRender;
    int temporalFinalFullResolveCount;
    int temporalHostFullResolveCount;
    int temporalFinalPreviewPresentCount;
    int temporalHistoryPromoteCount;
    uint64_t temporalDirtyPreviewHostPixels;
    uint64_t temporalDirtyPreviewHostBytes;
    uint64_t temporalFinalResolveHostPixels;
    uint64_t temporalFinalResolveHostBytes;
    uint64_t temporalHistorySeedHostBytes;
    uint64_t temporalHistoryPromoteHostBytes;
    uint64_t temporalFinalPreviewPresentHostBytes;
    int temporalAdaptiveStateMeasuredPixels;
    int temporalAdaptiveStateStablePixels;
    int temporalAdaptiveStateActivePixels;
    int temporalAdaptiveStateProbePixels;
    int temporalAdaptiveStateHighRiskPixels;
    int temporalAdaptiveStateStableTiles;
    int temporalAdaptiveStateActiveTiles;
    int temporalAdaptiveStateProbeTiles;
    int temporalAdaptiveStateHighRiskTiles;
    int temporalAdaptiveStateMinSampleFloor;
    int temporalAdaptiveStateActivityRiskPixels;
    int temporalAdaptiveStateMaterialRiskPixels;
    int temporalAdaptiveStateTransparentRiskPixels;
    int temporalAdaptiveStateGlossyRiskPixels;
    int temporalAdaptiveStateGeometryEdgeRiskPixels;
    int temporalAdaptiveStateDirectLightNoTracePixels;
    int temporalAdaptiveStateDirectLightClearVisiblePixels;
    int temporalAdaptiveStateDirectLightClearBlockedPixels;
    int temporalAdaptiveStateDirectLightStablePartialPixels;
    int temporalAdaptiveStateDirectLightMixedPartialPixels;
    int temporalAdaptiveStateDirectLightBoundaryRiskPixels;
    int temporalAdaptiveEarlyStopEligiblePixels;
    int temporalAdaptiveEarlyStopHeldPixels;
    int temporalAdaptiveEarlyStopHoldProbePixels;
    int temporalAdaptiveEarlyStopHoldHighRiskPixels;
    int temporalAdaptiveEarlyStopHoldActivityRiskPixels;
    int temporalAdaptiveEarlyStopHoldMaterialRiskPixels;
    int temporalAdaptiveEarlyStopHoldTransparentRiskPixels;
    int temporalAdaptiveEarlyStopHoldGeometryEdgeRiskPixels;
    int temporalAdaptiveEarlyStopHoldDirectLightRiskPixels;
    int temporalAdaptiveEarlyStopBaseActivePixels;
    int temporalAdaptiveEarlyStopPaddingHoldPixels;
    int temporalAdaptiveEarlyStopPaddingHoldHighSeedPixels;
    int temporalAdaptiveEarlyStopPaddingHoldMediumSeedPixels;
    int temporalAdaptiveEarlyStopActiveAfterPaddingPixels;
    int temporalAdaptiveEarlyStopEligibleRegionCounts[RUNTIME_NATIVE_3D_ADAPTIVE_REGION_COUNT];
    int temporalAdaptiveEarlyStopHeldRegionCounts[RUNTIME_NATIVE_3D_ADAPTIVE_REGION_COUNT];
    int temporalAdaptiveEarlyStopPaddingHoldRegionCounts[RUNTIME_NATIVE_3D_ADAPTIVE_REGION_COUNT];
    int temporalAdaptiveBudgetBucketPixels[RUNTIME_NATIVE_3D_TEMPORAL_BUDGET_BUCKET_COUNT];
    int temporalAdaptiveBudgetActiveBucketPixels[RUNTIME_NATIVE_3D_TEMPORAL_BUDGET_BUCKET_COUNT];
    int temporalAdaptiveBudgetEligibleBucketPixels[RUNTIME_NATIVE_3D_TEMPORAL_BUDGET_BUCKET_COUNT];
    int temporalAdaptiveBudgetHeldBucketPixels[RUNTIME_NATIVE_3D_TEMPORAL_BUDGET_BUCKET_COUNT];
    int temporalAdaptiveBudgetClearVisibleEligiblePixels;
    int temporalAdaptiveBudgetClearVisibleHeldPixels;
    int temporalAdaptiveBudgetPartialHeldPixels;
    int temporalAdaptiveBudgetTransparentHeldPixels;
    int temporalAdaptiveBudgetGeometryHeldPixels;
    int temporalAdaptiveBudgetActivityHeldPixels;
    int temporalAdaptiveBudgetHeatmapEnabled;
    int temporalAdaptiveStateMixedRiskTiles;
    double temporalAdaptiveStateRiskSum;
    double temporalAdaptiveStateRiskMax;
    int temporalMeasuredTileJobs;
    int temporalAdaptiveSplitParentCount;
    int temporalAdaptiveChildTileCount;
    int temporalTileSchedulerJobArrayOwnerCount;
    int temporalTileSchedulerParentMetricArrayOwnerCount;
    int temporalTileSchedulerProgressTileArrayOwnerCount;
    int temporalTileSchedulerCompletionQueueOwnerCount;
    int temporalTileSchedulerWorkerPoolOwnerCount;
    /* Peak pool/request/CPU counts; elapsed milliseconds summed across frames.
     * Tile work milliseconds already count overlapping worker intervals. */
    int temporalTileSchedulerRequestedWorkers;
    int temporalTileSchedulerActualWorkers;
    int temporalTileSchedulerHostCpuCount;
    double temporalTileSchedulerWallMs;
    int temporalTileSchedulerCancelTokenBound;
    int temporalTileSchedulerCancelCheckCount;
    int temporalTileSchedulerCancelRequestedCount;
    int temporalTileSchedulerCancelBeforeDispatchCount;
    int temporalTileSchedulerCancelDuringWaitCount;
    int temporalTileSchedulerCancelBeforeFinalResolveCount;
    int temporalTileSchedulerFinalResolveBlockedByCancelCount;
    int temporalTileSchedulerWorkerDrainShutdownCount;
    int temporalTileSchedulerWorkerCancelShutdownCount;
    uint64_t temporalTileSchedulerCancelGeneration;
    uint64_t renderUnitScratchOwnerCount;
    uint64_t renderUnitScratchSetupCalls;
    uint64_t renderUnitScratchCacheAcquireHits;
    uint64_t renderUnitScratchCacheAcquireMisses;
    uint64_t renderUnitRadianceScratchResizeCalls;
    uint64_t renderUnitRadianceScratchReuseCalls;
    uint64_t renderUnitRadianceScratchClearBytes;
    uint64_t renderUnitRadianceScratchRequestedBytesMax;
    uint64_t renderUnitRadianceScratchCapacityBytesMax;
    uint64_t renderUnitTemporalScratchCapacityBytesMax;
    uint64_t renderUnitAdaptiveMaskScratchCapacityBytesMax;
    uint64_t renderUnitAdaptiveStateScratchCapacityBytesMax;
    uint64_t renderUnitFeatureScratchCapacityBytesMax;
    uint64_t renderUnitScratchOwnedBytes;
    uint64_t renderUnitScratchMaxOwnerBytes;
    uint64_t renderUnitScratchMaxFrameOwnedBytes;
    int temporalSlowTileOriginX;
    int temporalSlowTileOriginY;
    int temporalSlowTileWidth;
    int temporalSlowTileHeight;
    int denoiseTemporalFrameCount;
    int denoiseRawPixelCount;
    int denoiseReconstructedPixelCount;
    int denoiseStableInteriorSampleCount;
    int denoiseRejectedEdgeSampleCount;
    int denoisePreservedTransparentPixelCount;
    int denoisePreservedMirrorGlossyPixelCount;
    int denoiseSkippedUnstableTemporalPixelCount;
    int denoiseSkippedInvalidSurfacePixelCount;
    double maxRadiance;
    double maxBounceRadiance;
    double maxMirrorDominance;
    double maxMirrorSpecularReflectionRadiance;
    double maxMirrorBaseRadianceBeforeAttenuation;
    double maxMirrorBaseRadianceAfterAttenuation;
    double totalBounceRadiance;
    double maxCausticSidecarRadiance;
    double totalCausticSidecarRadiance;
    double maxCausticVolumeCacheRadiance;
    double causticVolumeCacheNonZeroCellRatio;
    double causticVolumeCacheSampleHitRatio;
    double causticVolumeScatterToCacheRadianceRatio;
    double causticVolumeCacheAverageFootprintRadiusVoxels;
    double causticVolumeCacheRadianceCentroidX;
    double causticVolumeCacheRadianceCentroidY;
    double causticVolumeCacheRadianceCentroidZ;
    double causticVolumeCacheNonZeroBoundsMinX;
    double causticVolumeCacheNonZeroBoundsMinY;
    double causticVolumeCacheNonZeroBoundsMinZ;
    double causticVolumeCacheNonZeroBoundsMaxX;
    double causticVolumeCacheNonZeroBoundsMaxY;
    double causticVolumeCacheNonZeroBoundsMaxZ;
    double totalCausticVolumeCacheRadianceR;
    double totalCausticVolumeCacheRadianceG;
    double totalCausticVolumeCacheRadianceB;
    double totalCausticVolumeCacheFootprintInputRadianceR;
    double totalCausticVolumeCacheFootprintInputRadianceG;
    double totalCausticVolumeCacheFootprintInputRadianceB;
    double totalCausticVolumeCacheFootprintDepositedRadianceR;
    double totalCausticVolumeCacheFootprintDepositedRadianceG;
    double totalCausticVolumeCacheFootprintDepositedRadianceB;
    double maxCausticSurfaceCacheRadiance;
    double causticSurfaceCacheNearestSampleDistance;
    double causticSurfaceCacheNearestSampleRadius;
    double causticSurfaceCacheNearestSampleNormalDot;
    double causticSurfaceCacheNearestSampleCandidateCount;
    double totalCausticSurfaceCacheRadianceR;
    double totalCausticSurfaceCacheRadianceG;
    double totalCausticSurfaceCacheRadianceB;
    double totalCausticSurfaceRadianceR;
    double totalCausticSurfaceRadianceG;
    double totalCausticSurfaceRadianceB;
    double totalDirectVolumeScatterRadianceR;
    double totalDirectVolumeScatterRadianceG;
    double totalDirectVolumeScatterRadianceB;
    double totalCausticVolumeScatterRadianceR;
    double totalCausticVolumeScatterRadianceG;
    double totalCausticVolumeScatterRadianceB;
    double totalCausticVolumeScatterSampledCacheRadiance;
    double maxCausticVolumeScatterSampledCacheRadiance;
    double totalCausticVolumeScatterSampledRawDensity;
    double maxCausticVolumeScatterSampledRawDensity;
    double totalCausticVolumeScatterSampledDensity;
    double maxCausticVolumeScatterSampledDensity;
    double totalCausticVolumeScatterProbability;
    double maxCausticVolumeScatterProbability;
    double totalCausticVolumeScatterCameraTransmittance;
    double minCausticVolumeScatterCameraTransmittance;
    double maxCausticVolumeScatterCameraTransmittance;
    double totalCausticVolumeScatterVisibilityTerm;
    double maxCausticVolumeScatterVisibilityTerm;
    double totalCausticVolumeScatterPixelX;
    double totalCausticVolumeScatterPixelY;
    double totalMirrorSpecularReflectionRadiance;
    double totalMirrorBaseRadianceBeforeAttenuation;
    double totalMirrorBaseRadianceAfterAttenuation;
    double temporalTotalTileMs;
    double temporalMaxTileMs;
    double temporalAverageTileMs;
    double temporalMaxTileSubpassMs;
    double denoiseRawRadianceLumaTotal;
    double denoiseReconstructedRadianceLumaTotal;
} RuntimeNative3DRenderStats;

typedef struct {
    RuntimeScene3D scene;
    /* Stable scene backing for shallow per-subpass frame copies. */
    const RuntimeScene3D* traceScene;
    RuntimeCameraProjector3D projector;
    RuntimeNative3DTileOccupancy tileOccupancy;
    RuntimeNative3DSamplingContext sampling;
    RuntimeCausticVolumeCache3D causticVolumeCache;
    RuntimeCausticSurfaceCache3D causticSurfaceCache;
    RuntimeDisneyV2CausticSidecarProbe3D causticSidecarProbe;
    RuntimeCausticBootstrap3DDiagnostics causticBootstrapDiagnostics;
    RuntimeCausticTransport3DDiagnostics causticTransportDiagnostics;
    RuntimeCausticPhotonRenderCallsiteReadback3D causticPhotonRenderPrepReadback;
    double causticCachePrepMs;
    int width;
    int height;
    struct RuntimeSpectralFrame *spectralFrame; /* Owned by the prepared frame, borrowed by tiles. */
    bool tileOccupancyConservativeAllTiles;
    RuntimeNative3DFeatureBuffer* featureAttributionBuffer;
    int featureAttributionStartX;
    int featureAttributionStartY;
    bool directLightVisibilityAttributionEnabled;
    bool causticSidecarProbeValid;
    bool causticPhotonRenderPrepReadbackBuilt;
    bool physicalAtmosphere; /* Direct Light only until transport/frame qualification. */
    bool evaluatedSceneBound;
    RayEvaluatedSceneSnapshot evaluatedScene;
    bool valid;
} RuntimeNative3DPreparedFrame;

typedef struct {
    int cpuPercent;
    int maxWorkerThreads;
    int reserveCpuCount;
} RuntimeNative3DResourceBudget;

struct RuntimeNative3DTileSchedulerControl;

typedef void (*RuntimeNative3DTemporalProgressCallback)(int started_subpasses,
                                                        int completed_subpasses,
                                                        int total_subpasses,
                                                        void* user_data);
typedef void (*RuntimeNative3DTemporalTileProgressCallback)(
    int started_subpasses,
    int completed_subpasses,
    int total_subpasses,
    size_t completed_tiles_in_subpass,
    size_t total_tiles_in_subpass,
    void* user_data);

void RuntimeNative3DRenderStats_Accumulate(RuntimeNative3DRenderStats* dst,
                                           const RuntimeNative3DRenderStats* src);
void RuntimeNative3DRender_ResetInspectionCameraOverrides(void);
void RuntimeNative3DRender_SetInspectionCameraPosition(Vec3 position);
void RuntimeNative3DRender_SetInspectionCameraLookAt(Vec3 target);
void RuntimeNative3DRender_SetCausticPhotonRenderPrepPopulation(
    bool enabled,
    const RuntimeCausticPhotonIntegrationSettings3D* settings);
void RuntimeNative3DRender_ResetCausticPhotonMapStore(void);
const char* RuntimeNative3DPrepareFrameLastDiagnostics(void);
bool RuntimeNative3DPrepareFrame(RuntimeNative3DPreparedFrame* out_frame,
                                 int width,
                                 int height,
                                 double normalized_t,
                                 double live_light_x,
                                 double live_light_y);
bool RuntimeNative3DPrepareFrameAtFrameIndex(RuntimeNative3DPreparedFrame* out_frame,
                                             int width,
                                             int height,
                                             double normalized_t,
                                             int frame_index,
                                             double live_light_x,
                                             double live_light_y);
bool RuntimeNative3DPrepareFrameWithSampling(RuntimeNative3DPreparedFrame* out_frame,
                                             int width,
                                             int height,
                                             double normalized_t,
                                             double live_light_x,
                                             double live_light_y,
                                             const RuntimeNative3DSamplingContext* sampling);
bool RuntimeNative3DPrepareFrameWithSamplingAtFrameIndex(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    double normalized_t,
    int frame_index,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling);
bool RuntimeNative3DPrepareFrameWithSamplingForEvaluatedScene(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    const RuntimeNative3DSamplingContext* sampling);
/* CLI audit only. Read-only geometry until RuntimeNative3DPreparedFrame_Free. */
bool RuntimeNative3DPrepareReadOnlyAudit(
    RuntimeNative3DPreparedFrame* out_frame, int width, int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene);
bool RuntimeNative3DPrepareFrameWithSamplingForEvaluatedSceneAndMutation(
    RuntimeNative3DPreparedFrame* out_frame,
    int width,
    int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    const RuntimeNative3DSamplingContext* sampling,
    RuntimeNative3DSceneMutationFn mutation,
    void* mutation_user_data);
void RuntimeNative3DPreparedFrame_Free(RuntimeNative3DPreparedFrame* frame);
bool RuntimeNative3DRenderPreparedRegion(uint8_t* pixel_buffer,
                                         RayTracing3DIntegratorId integrator_id,
                                         const RuntimeNative3DPreparedFrame* frame,
                                         int start_x,
                                         int start_y,
                                         int end_x,
                                         int end_y,
                                         RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderPreparedRegionRadianceRGB(float* radiance_buffer,
                                                    int radiance_stride,
                                                    RayTracing3DIntegratorId integrator_id,
                                                    const RuntimeNative3DPreparedFrame* frame,
                                                    int start_x,
                                                    int start_y,
                                                    int end_x,
                                                    int end_y,
                                                    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderPreparedRegionLuminance(float* luminance_buffer,
                                                  int luminance_stride,
                                                  RayTracing3DIntegratorId integrator_id,
                                                  const RuntimeNative3DPreparedFrame* frame,
                                                  int start_x,
                                                  int start_y,
                                                  int end_x,
                                                  int end_y,
                                                  RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DPrepareFrameTileOccupancy(RuntimeNative3DPreparedFrame* frame, int tile_size);
bool RuntimeNative3DPreparedRegionMayContainGeometry(const RuntimeNative3DPreparedFrame* frame,
                                                     int start_x,
                                                     int start_y,
                                                     int end_x,
                                                     int end_y);
void RuntimeNative3DResolveRadianceRegionToPixels(uint8_t* pixel_buffer,
                                                  int pixel_width,
                                                  const float* radiance_buffer,
                                                  int radiance_stride,
                                                  int start_x,
                                                  int start_y,
                                                  int end_x,
                                                  int end_y);
bool RuntimeNative3DRenderToPixelBuffer(uint8_t* pixel_buffer,
                                        RayTracing3DIntegratorId integrator_id,
                                        int width,
                                        int height,
                                        double normalized_t,
                                        double live_light_x,
                                        double live_light_y,
                                        RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSampling(uint8_t* pixel_buffer,
                                                    RayTracing3DIntegratorId integrator_id,
                                                    int width,
                                                    int height,
                                                    double normalized_t,
                                                    double live_light_x,
                                                    double live_light_y,
                                                    const RuntimeNative3DSamplingContext* sampling,
                                                    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSamplingTemporal(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    int width,
    int height,
    double normalized_t,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling,
    int temporal_frames,
    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSamplingTemporalProgress(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    int width,
    int height,
    double normalized_t,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSamplingTemporalProgressForEvaluatedScene(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    int width,
    int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    const RuntimeNative3DSamplingContext* sampling,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSamplingTemporalProgressAtFrameIndex(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    int width,
    int height,
    double normalized_t,
    int frame_index,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSamplingTemporalDetailedProgressAtFrameIndex(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    int width,
    int height,
    double normalized_t,
    int frame_index,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DTemporalTileProgressCallback tile_progress_callback,
    void* tile_progress_user_data,
    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSamplingTemporalDetailedProgressBudgetedAtFrameIndex(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    int width,
    int height,
    double normalized_t,
    int frame_index,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DTemporalTileProgressCallback tile_progress_callback,
    void* tile_progress_user_data,
    const RuntimeNative3DResourceBudget* resource_budget,
    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSamplingTemporalDetailedProgressBudgetedControlledAtFrameIndex(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    int width,
    int height,
    double normalized_t,
    int frame_index,
    double live_light_x,
    double live_light_y,
    const RuntimeNative3DSamplingContext* sampling,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DTemporalTileProgressCallback tile_progress_callback,
    void* tile_progress_user_data,
    const RuntimeNative3DResourceBudget* resource_budget,
    const struct RuntimeNative3DTileSchedulerControl* scheduler_control,
    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSamplingTemporalDetailedProgressBudgetedControlledForEvaluatedScene(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    int width,
    int height,
    const RayEvaluatedSceneSnapshot* evaluated_scene,
    const RuntimeNative3DSamplingContext* sampling,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DTemporalTileProgressCallback tile_progress_callback,
    void* tile_progress_user_data,
    const RuntimeNative3DResourceBudget* resource_budget,
    const struct RuntimeNative3DTileSchedulerControl* scheduler_control,
    RuntimeNative3DRenderStats* out_stats);
bool RuntimeNative3DRenderToPixelBufferWithSamplingTemporalDetailedProgressBudgetedControlledForEvaluatedSceneAndMutation(
    uint8_t* pixel_buffer, RayTracing3DIntegratorId integrator_id, int width,
    int height, const RayEvaluatedSceneSnapshot* evaluated_scene,
    const RuntimeNative3DSamplingContext* sampling, int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DTemporalTileProgressCallback tile_progress_callback,
    void* tile_progress_user_data,
    const RuntimeNative3DResourceBudget* resource_budget,
    const struct RuntimeNative3DTileSchedulerControl* scheduler_control,
    RuntimeNative3DSceneMutationFn mutation, void* mutation_user_data,
    RuntimeNative3DRenderStats* out_stats);
uint8_t RuntimeNative3DResolveEnvironmentByte(void);
void RuntimeNative3DFillPixelBufferEnvironment(uint8_t* pixel_buffer, size_t pixel_count);
void RuntimeNative3DFillPixelBufferBackground(uint8_t* pixel_buffer,
                                              int width,
                                              int height,
                                              const RuntimeScene3D* scene,
                                              const RuntimeCameraProjector3D* projector);

#endif
