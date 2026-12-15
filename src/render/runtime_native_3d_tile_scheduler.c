#include "render/runtime_spectral_transport.h"
#include "render/runtime_native_3d_tile_scheduler_internal.h"
#include "render/runtime_spectral_convergence.h"

#include <SDL2/SDL.h>

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/config_manager.h"
#include "core_queue.h"
#include "core_workers.h"
#include "render/integrators/integrator_common.h"
#include "render/timer_hud_adapter.h"
#include "render/runtime_native_3d_frame_denoise.h"
#include "render/runtime_native_3d_resolution.h"
#include "render/runtime_native_3d_render_unit.h"
#include "render/runtime_ray_3d.h"
#include "render/runtime_scene_accel_3d.h"
#include "render/runtime_volume_3d.h"

/* Studio visibility rays use the ordinary runtime traversal APIs. Bind
 * their worker-local counters while the tile is in flight and reduce on
 * the coordinator after completion, never on the tracing hot path. */
struct StudioTileTrace {
    RuntimeRay3DTraceContext route;
    RuntimeSceneAcceleration3DTraceStats counters;
};

static void runtime_native_3d_tile_scheduler_reset(RuntimeNative3DTileScheduler* scheduler) {
    if (!scheduler) return;
    memset(scheduler, 0, sizeof(*scheduler));
}

static void runtime_native_3d_tile_scheduler_free(RuntimeNative3DTileScheduler* scheduler) {
    if (!scheduler) return;
    if (scheduler->jobs) {
        for (size_t i = 0; i < scheduler->jobCount; ++i) {
            free(scheduler->jobs[i].studioTrace);
            RuntimeNative3DRenderUnit_ReturnReusable(&scheduler->jobs[i].renderUnit);
        }
    }
    free(scheduler->jobs);
    free(scheduler->parentMetrics);
    free(scheduler->progressTiles);
    runtime_native_3d_tile_scheduler_reset(scheduler);
}

bool RuntimeNative3DTileSchedulerCancelToken_IsRequested(
    const RuntimeNative3DTileSchedulerCancelToken* token) {
    return token && token->cancelRequested &&
           atomic_load_explicit(token->cancelRequested, memory_order_acquire);
}

static bool runtime_native_3d_tile_scheduler_cancel_requested(
    RuntimeNative3DTileScheduler* scheduler) {
    const RuntimeNative3DTileSchedulerCancelToken* token = NULL;
    bool requested = false;

    if (!scheduler) {
        return false;
    }
    scheduler->cancelCheckCount += 1;
    token = scheduler->control ? scheduler->control->cancelToken : NULL;
    requested = RuntimeNative3DTileSchedulerCancelToken_IsRequested(token);
    if (requested) {
        scheduler->cancelRequested = true;
        scheduler->cancelRequestedCount += 1;
    }
    return requested;
}

static void runtime_native_3d_tile_scheduler_record_lifetime_stats(
    const RuntimeNative3DTileScheduler* scheduler,
    RuntimeNative3DRenderStats* stats) {
    if (!scheduler || !stats) {
        return;
    }
    stats->temporalTileSchedulerJobArrayOwnerCount = scheduler->jobArrayOwnerCount;
    stats->temporalTileSchedulerParentMetricArrayOwnerCount =
        scheduler->parentMetricArrayOwnerCount;
    stats->temporalTileSchedulerProgressTileArrayOwnerCount =
        scheduler->progressTileArrayOwnerCount;
    stats->temporalTileSchedulerCompletionQueueOwnerCount =
        scheduler->completionQueueOwnerCount;
    stats->temporalTileSchedulerWorkerPoolOwnerCount = scheduler->workerPoolOwnerCount;
    stats->temporalTileSchedulerCancelTokenBound =
        scheduler->control && scheduler->control->cancelToken ? 1 : 0;
    stats->temporalTileSchedulerCancelCheckCount = scheduler->cancelCheckCount;
    stats->temporalTileSchedulerCancelRequestedCount = scheduler->cancelRequestedCount;
    stats->temporalTileSchedulerCancelBeforeDispatchCount =
        scheduler->cancelBeforeDispatchCount;
    stats->temporalTileSchedulerCancelDuringWaitCount = scheduler->cancelDuringWaitCount;
    stats->temporalTileSchedulerCancelBeforeFinalResolveCount =
        scheduler->cancelBeforeFinalResolveCount;
    stats->temporalTileSchedulerFinalResolveBlockedByCancelCount =
        scheduler->finalResolveBlockedByCancelCount;
    stats->temporalTileSchedulerWorkerDrainShutdownCount =
        scheduler->workerDrainShutdownCount;
    stats->temporalTileSchedulerWorkerCancelShutdownCount =
        scheduler->workerCancelShutdownCount;
    stats->temporalTileSchedulerCancelGeneration = scheduler->cancelGeneration;
}


static bool runtime_native_3d_tile_scheduler_emit_job(RuntimeNative3DTileScheduler* scheduler,
                                                      const RuntimeNative3DPreparedFrame* frame,
                                                      RayTracing3DIntegratorId integrator_id,
                                                      int temporal_frames,
                                                      int start_x,
                                                      int start_y,
                                                      int end_x,
                                                      int end_y,
                                                      const IntegratorTile* parent_tile,
                                                      size_t parent_metric_index) {
    RuntimeNative3DTileSchedulerJob* job = NULL;

    if (!scheduler || !frame || !parent_tile) {
        return false;
    }
    if (!RuntimeNative3DPreparedRegionMayContainGeometry(frame,
                                                         start_x,
                                                         start_y,
                                                         end_x,
                                                         end_y)) {
        return true;
    }

    job = &scheduler->jobs[scheduler->jobCount++];
    job->tile.originX = start_x;
    job->tile.originY = start_y;
    job->tile.width = end_x - start_x;
    job->tile.height = end_y - start_y;
    job->tile.energy = NULL;
    job->occupancyLikely =
        RuntimeVolume3D_HasActiveExtinction(&frame->scene.volume) ||
        RuntimeNative3DTileOccupancy_RegionMayContainGeometry(&frame->tileOccupancy,
                                                               start_x,
                                                               start_y,
                                                               end_x,
                                                               end_y);
    job->parentTile = *parent_tile;
    job->parentMetricIndex = parent_metric_index;
    RuntimeNative3DRenderUnit_TakeReusable(&job->renderUnit);
    if (!RuntimeNative3DRenderUnit_Setup(&job->renderUnit,
                                         integrator_id,
                                         frame,
                                         start_x,
                                         start_y,
                                         end_x,
                                         end_y,
                                         &frame->sampling,
                                         temporal_frames,
                                         animSettings.disneyDenoiseEnabled)) {
        RuntimeNative3DRenderUnit_Free(&job->renderUnit);
        return false;
    }

    if (frame->scene.studioGlassPreview) {
        job->studioTrace=calloc(1,sizeof(*job->studioTrace));
        if (!job->studioTrace) return false;
    }
    scheduler->parentMetrics[parent_metric_index].childTileCount += 1;
    return true;
}

static bool runtime_native_3d_tile_scheduler_build_jobs(RuntimeNative3DTileScheduler* scheduler,
                                                        const RuntimeNative3DPreparedFrame* frame,
                                                        RayTracing3DIntegratorId integrator_id,
                                                        int temporal_frames,
                                                        int tile_size) {
    const RuntimeNative3DAdaptiveTilePlan* adaptive_plan = NULL;
    const int tiles_x = (frame->width + tile_size - 1) / tile_size;
    const int tiles_y = (frame->height + tile_size - 1) / tile_size;
    const size_t max_parent_tiles = (size_t)tiles_x * (size_t)tiles_y;
    const size_t max_tiles = max_parent_tiles * 4u;

    scheduler->jobs = (RuntimeNative3DTileSchedulerJob*)calloc(max_tiles, sizeof(*scheduler->jobs));
    if (!scheduler->jobs) {
        return false;
    }
    scheduler->jobArrayOwnerCount = 1;
    scheduler->parentMetrics =
        (RuntimeNative3DTileSchedulerParentMetric*)calloc(max_parent_tiles,
                                                          sizeof(*scheduler->parentMetrics));
    if (!scheduler->parentMetrics) {
        return false;
    }
    scheduler->parentMetricArrayOwnerCount = 1;
    scheduler->progressTiles = (IntegratorTile*)calloc(max_tiles, sizeof(*scheduler->progressTiles));
    if (!scheduler->progressTiles) {
        return false;
    }
    scheduler->progressTileArrayOwnerCount = 1;
    adaptive_plan = runtime_native_3d_tile_scheduler_active_plan(frame,
                                                                   integrator_id,
                                                                   temporal_frames,
                                                                   tile_size);

    for (int tile_y = 0; tile_y < tiles_y; ++tile_y) {
        for (int tile_x = 0; tile_x < tiles_x; ++tile_x) {
            const int start_x = tile_x * tile_size;
            const int start_y = tile_y * tile_size;
            const int end_x = (start_x + tile_size < frame->width) ? (start_x + tile_size)
                                                                    : frame->width;
            const int end_y = (start_y + tile_size < frame->height) ? (start_y + tile_size)
                                                                     : frame->height;
            IntegratorTile parent_tile = {0};
            RuntimeNative3DTileSchedulerParentMetric* parent_metric = NULL;
            const bool split_parent = runtime_native_3d_tile_scheduler_parent_tile_should_split(
                adaptive_plan,
                &(IntegratorTile){
                    .originX = start_x,
                    .originY = start_y,
                    .width = end_x - start_x,
                    .height = end_y - start_y,
                    .energy = NULL});

            scheduler->plannedParentTileCount += 1;
            if (!RuntimeNative3DPreparedRegionMayContainGeometry(frame,
                                                                 start_x,
                                                                 start_y,
                                                                 end_x,
                                                                 end_y)) {
                scheduler->occupancySkippedTileCount += 1;
                continue;
            }

            parent_tile.originX = start_x;
            parent_tile.originY = start_y;
            parent_tile.width = end_x - start_x;
            parent_tile.height = end_y - start_y;
            parent_tile.energy = NULL;
            parent_metric = &scheduler->parentMetrics[scheduler->parentMetricCount];
            parent_metric->tile = parent_tile;
            parent_metric->splitApplied = split_parent;
            scheduler->parentMetricCount += 1u;

            if (split_parent) {
                const int mid_x = start_x + (parent_tile.width / 2);
                const int mid_y = start_y + (parent_tile.height / 2);
                const int child_start_x[4] = {start_x, mid_x, start_x, mid_x};
                const int child_end_x[4] = {mid_x, end_x, mid_x, end_x};
                const int child_start_y[4] = {start_y, start_y, mid_y, mid_y};
                const int child_end_y[4] = {mid_y, mid_y, end_y, end_y};

                for (size_t child = 0; child < 4u; ++child) {
                    if (child_start_x[child] >= child_end_x[child] ||
                        child_start_y[child] >= child_end_y[child]) {
                        continue;
                    }
                    if (!runtime_native_3d_tile_scheduler_emit_job(scheduler,
                                                                   frame,
                                                                   integrator_id,
                                                                   temporal_frames,
                                                                   child_start_x[child],
                                                                   child_start_y[child],
                                                                   child_end_x[child],
                                                                   child_end_y[child],
                                                                   &parent_tile,
                                                                   scheduler->parentMetricCount - 1u)) {
                        return false;
                    }
                }
            } else if (!runtime_native_3d_tile_scheduler_emit_job(scheduler,
                                                                  frame,
                                                                  integrator_id,
                                                                  temporal_frames,
                                                                  start_x,
                                                                  start_y,
                                                                  end_x,
                                                                  end_y,
                                                                  &parent_tile,
                                                                  scheduler->parentMetricCount - 1u)) {
                return false;
            }
        }
    }

    return true;
}

static void* runtime_native_3d_tile_scheduler_run_job(void* task_ctx) {
    RuntimeNative3DTileSchedulerJob* job = (RuntimeNative3DTileSchedulerJob*)task_ctx;
    const uint64_t start_ticks = (uint64_t)SDL_GetPerformanceCounter();
    uint64_t elapsed_ticks = 0u;

    if (!job) return NULL;
    memset(&job->subpassStats, 0, sizeof(job->subpassStats));
    if (job->studioTrace) {
        RuntimeRay3D_BindWorkerContext(&job->studioTrace->route);
        RuntimeSceneAcceleration3D_BindThreadStats(&job->studioTrace->counters);
    }
    job->ok = RuntimeNative3DRenderUnit_RenderSubpass(&job->renderUnit,
                                                      job->subpassIndex,
                                                      &job->subpassStats);
    if (job->studioTrace) {
        RuntimeSceneAcceleration3D_BindThreadStats(NULL);
        RuntimeRay3D_BindWorkerContext(NULL);
    }
    elapsed_ticks = (uint64_t)SDL_GetPerformanceCounter() - start_ticks;
    job->totalRunTicks += elapsed_ticks;
    if (elapsed_ticks > job->maxSubpassTicks) {
        job->maxSubpassTicks = elapsed_ticks;
    }
    return job;
}

static bool runtime_native_3d_tile_scheduler_flush_progress_tiles(
    RuntimeNative3DTileScheduler* scheduler,
    const IntegratorTile* dirty_tiles,
    size_t dirty_count,
    int subpass_index,
    int temporal_frames,
    size_t completed_tiles_in_subpass,
    size_t total_tiles_in_subpass,
    RuntimeNative3DTileSchedulerProgressCallback tile_progress_callback,
    void* tile_progress_user_data) {
    RuntimeNative3DTileSchedulerProgress progress = {0};

    if (!tile_progress_callback || !dirty_tiles || dirty_count == 0u) {
        return true;
    }
    if (scheduler) {
        scheduler->progressDirtyTileBatchCount += 1;
        scheduler->progressDirtyTileCount += (int)dirty_count;
    }
    progress.dirtyTiles = dirty_tiles;
    progress.dirtyTileCount = dirty_count;
    progress.startedSubpasses = subpass_index + 1;
    progress.completedSubpasses =
        scheduler ? scheduler->committedSubpasses : subpass_index;
    progress.totalSubpasses = temporal_frames;
    progress.completedTilesInSubpass = completed_tiles_in_subpass;
    progress.totalTilesInSubpass = total_tiles_in_subpass;
    return tile_progress_callback(&progress, tile_progress_user_data);
}

static bool runtime_native_3d_tile_scheduler_complete_minimum_progress_samples(
    RuntimeNative3DTileScheduler* scheduler,
    RuntimeNative3DTileSchedulerJob* job,
    uint8_t* pixel_buffer,
    int pixel_width,
    int temporal_frames) {
    if (!scheduler || !job || !pixel_buffer || pixel_width <= 0 || temporal_frames <= 0) {
        return false;
    }

    while (job->renderUnit.committedSubpasses < RUNTIME_NATIVE_3D_ADAPTIVE_MIN_SUBPASSES &&
           job->renderUnit.committedSubpasses < temporal_frames) {
        RuntimeNative3DRenderStats extra_stats = {0};
        const int next_subpass = job->renderUnit.committedSubpasses;
        if (!RuntimeNative3DRenderUnit_RenderSubpass(&job->renderUnit,
                                                     next_subpass,
                                                     &extra_stats)) {
            return false;
        }
        RuntimeNative3DRenderStats_Accumulate(&scheduler->stats, &extra_stats);
    }

    RuntimeNative3DRenderUnit_GetActivityCounts(&job->renderUnit,
                                                &job->activePixelCount,
                                                &job->activeTileCount,
                                                &job->inactiveTileCount);
    return RuntimeNative3DRenderUnit_ResolveCurrentRawToPixels(&job->renderUnit,
                                                               pixel_buffer,
                                                               pixel_width);
}

static bool runtime_native_3d_tile_scheduler_wait_for_subpass(
    RuntimeNative3DTileScheduler* scheduler,
    CoreQueueMutex* completion_queue,
    size_t expected_completions,
    size_t completed_before_batch,
    size_t total_completions,
    uint8_t* pixel_buffer,
    int pixel_width,
    int subpass_index,
    int temporal_frames,
    RuntimeNative3DTileSchedulerProgressCallback tile_progress_callback,
    void* tile_progress_user_data) {
    size_t completions = 0u;
    size_t dirty_count = 0u;

    if (expected_completions == 0u) {
        return true;
    }
    while (completions < expected_completions) {
        void* completion = NULL;
        if (runtime_native_3d_tile_scheduler_cancel_requested(scheduler)) {
            scheduler->cancelDuringWaitCount += 1;
            return false;
        }
        if (!core_queue_mutex_timed_pop(completion_queue, &completion, 100u)) {
            continue;
        }
        RuntimeNative3DTileSchedulerJob* job = (RuntimeNative3DTileSchedulerJob*)completion;
        if (!job || !job->ok) {
            return false;
        }
        if (job->studioTrace) {
            RuntimeRay3D_MergeWorkerContext(&job->studioTrace->route);
            RuntimeSceneAcceleration3D_MergeThreadStats(&job->studioTrace->counters);
        }
        /* A later cancel or progress failure must retain this completed prefix. */
        scheduler->completedTileJobCount += 1;
        RuntimeNative3DRenderUnit_GetActivityCounts(&job->renderUnit,
                                                    &job->activePixelCount,
                                                    &job->activeTileCount,
                                                    &job->inactiveTileCount);
        RuntimeNative3DRenderStats_Accumulate(&scheduler->stats, &job->subpassStats);
        if (tile_progress_callback && pixel_buffer && pixel_width > 0) {
            const size_t completed_tiles_in_subpass =
                completed_before_batch + completions + 1u;
            bool black_geometry_hit_tile = false;
            bool hold_underconverged_adaptive_progress = false;
            const bool may_hold_underconverged_adaptive_progress =
                job->renderUnit.useAdaptiveSampling &&
                subpass_index + 1 < RUNTIME_NATIVE_3D_ADAPTIVE_MIN_SUBPASSES;
            if (!RuntimeNative3DRenderUnit_ResolveCurrentRawToPixels(&job->renderUnit,
                                                                     pixel_buffer,
                                                                     pixel_width)) {
                return false;
            }
            black_geometry_hit_tile =
                runtime_native_3d_tile_scheduler_capture_black_hit_pixels(job,
                                                                          pixel_buffer,
                                                                          pixel_width,
                                                                          subpass_index,
                                                                          "progress_raw_resolve");
            hold_underconverged_adaptive_progress =
                may_hold_underconverged_adaptive_progress && black_geometry_hit_tile;
            if (hold_underconverged_adaptive_progress) {
                if (!runtime_native_3d_tile_scheduler_complete_minimum_progress_samples(
                        scheduler,
                        job,
                        pixel_buffer,
                        pixel_width,
                        temporal_frames)) {
                    return false;
                }
                runtime_native_3d_tile_scheduler_capture_black_hit_pixels(job,
                                                                          pixel_buffer,
                                                                          pixel_width,
                                                                          job->renderUnit
                                                                              .committedSubpasses,
                                                                          "progress_min_resolve");
            }
            scheduler->progressTiles[dirty_count++] = job->tile;
            if (dirty_count >= kRuntimeNative3DTileSchedulerPreviewBatchDirtyTiles) {
                if (!runtime_native_3d_tile_scheduler_flush_progress_tiles(
                        scheduler,
                        scheduler->progressTiles,
                        dirty_count,
                        subpass_index,
                        temporal_frames,
                        completed_tiles_in_subpass,
                        total_completions,
                        tile_progress_callback,
                        tile_progress_user_data)) {
                    return false;
                }
                dirty_count = 0u;
            }
        }
        completions += 1u;
    }
    if (dirty_count > 0u) {
        if (!runtime_native_3d_tile_scheduler_flush_progress_tiles(scheduler,
                                                                   scheduler->progressTiles,
                                                                   dirty_count,
                                                                   subpass_index,
                                                                   temporal_frames,
                                                                   completed_before_batch +
                                                                       expected_completions,
                                                                   total_completions,
                                                                   tile_progress_callback,
                                                                   tile_progress_user_data)) {
            return false;
        }
    }
    scheduler->completionCount += completions;
    return true;
}

static bool runtime_native_3d_tile_scheduler_dispatch_subpass(
    RuntimeNative3DTileScheduler* scheduler,
    CoreWorkers* workers,
    CoreQueueMutex* completion_queue,
    uint8_t* pixel_buffer,
    int pixel_width,
    int subpass_index,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DTileSchedulerProgressCallback tile_progress_callback,
    void* tile_progress_user_data) {
    size_t dispatched = 0u;
    size_t completed = 0u;
    size_t restored_completed = 0u;
    size_t total_tiles_in_subpass = 0u;
    size_t cursor = 0u;
    size_t batch_budget = 0u;
    size_t max_batch_budget = 0u;
    uint64_t max_interval_ticks = 0u;
    const RuntimeNative3DTileSchedulerCheckpointControl* checkpoint = NULL;

    if (scheduler->jobCount > 1u) {
        qsort(scheduler->jobs,
              scheduler->jobCount,
              sizeof(*scheduler->jobs),
              subpass_index == 0
                  ? runtime_native_3d_tile_scheduler_compare_first_subpass_priority
                  : runtime_native_3d_tile_scheduler_compare_dispatch_priority);
    }
    if (scheduler->checkpointTiles) {
        for (size_t i = 0u; i < scheduler->jobCount; ++i) {
            scheduler->checkpointTiles[i].tile = scheduler->jobs[i].tile;
            scheduler->checkpointTiles[i].renderUnit =
                &scheduler->jobs[i].renderUnit;
        }
    }

    for (size_t i = 0; i < scheduler->jobCount; ++i) {
        RuntimeNative3DTileSchedulerJob* job = &scheduler->jobs[i];
        job->dispatched = RuntimeNative3DRenderUnit_ShouldRenderSubpass(&job->renderUnit,
                                                                        subpass_index);
        if (!job->dispatched) {
            if (job->renderUnit.committedSubpasses > subpass_index) {
                restored_completed += 1u;
            }
            continue;
        }
        if (job->studioTrace) {
            RuntimeRay3D_InitWorkerContext(&job->studioTrace->route);
            memset(&job->studioTrace->counters,0,sizeof(job->studioTrace->counters));
        }
        job->subpassIndex = subpass_index;
        job->ok = false;
        dispatched += 1u;
    }
    completed = restored_completed;
    total_tiles_in_subpass = restored_completed + dispatched;
    scheduler->dispatchedTileJobCount += (int)dispatched;

    if (dispatched == 0u) {
        return true;
    }

    if (runtime_native_3d_tile_scheduler_cancel_requested(scheduler)) {
        scheduler->cancelBeforeDispatchCount += 1;
        return false;
    }

    if (progress_callback) {
        progress_callback(subpass_index + 1,
                          scheduler->committedSubpasses,
                          temporal_frames,
                          progress_user_data);
    }

    checkpoint = scheduler->control ? scheduler->control->checkpoint : NULL;
    batch_budget = checkpoint && checkpoint->tileBatchSize > 0u
                       ? checkpoint->tileBatchSize
                       : dispatched;
    max_batch_budget = checkpoint && checkpoint->maxTileBatchSize >= batch_budget
                           ? checkpoint->maxTileBatchSize
                           : batch_budget;
    if (checkpoint && checkpoint->maxIntervalMilliseconds > 0u) {
        max_interval_ticks =
            (uint64_t)((double)SDL_GetPerformanceFrequency() *
                       ((double)checkpoint->maxIntervalMilliseconds / 1000.0));
    }

    while (completed < total_tiles_in_subpass) {
        size_t batch_count = 0u;
        uint64_t render_started = (uint64_t)SDL_GetPerformanceCounter();
        uint64_t render_ticks = 0u;
        uint64_t checkpoint_started = 0u;
        uint64_t checkpoint_ticks = 0u;
        while (cursor < scheduler->jobCount && batch_count < batch_budget) {
            RuntimeNative3DTileSchedulerJob* job = &scheduler->jobs[cursor++];
            if (!job->dispatched) continue;
            if (!core_workers_submit(workers,
                                     runtime_native_3d_tile_scheduler_run_job,
                                     job)) {
                return false;
            }
            batch_count += 1u;
        }
        if (batch_count == 0u) return false;
        if (!runtime_native_3d_tile_scheduler_wait_for_subpass(
                scheduler,
                completion_queue,
                batch_count,
                completed,
                total_tiles_in_subpass,
                pixel_buffer,
                pixel_width,
                subpass_index,
                temporal_frames,
                tile_progress_callback,
                tile_progress_user_data)) {
            return false;
        }
        completed += batch_count;
        render_ticks =
            (uint64_t)SDL_GetPerformanceCounter() - render_started;
        timer_hud_record_duration_ms(
            "Tile Batch",
            runtime_native_3d_tile_scheduler_ticks_to_ms(render_ticks));
        for (size_t i = 0; i < cursor; ++i) {
            RuntimeNative3DTileSchedulerJob* job = &scheduler->jobs[i];
            if (job->dispatched && !job->ok) return false;
        }
        if (completed == total_tiles_in_subpass) {
            scheduler->committedSubpasses += 1;
        }
        if (checkpoint && checkpoint->commit) {
            checkpoint_started = (uint64_t)SDL_GetPerformanceCounter();
            if (!checkpoint->commit(scheduler->checkpointTiles,
                                    scheduler->jobCount,
                                    scheduler->committedSubpasses,
                                    subpass_index,
                                    completed,
                                    total_tiles_in_subpass,
                                    temporal_frames,
                                    checkpoint->userData)) {
                return false;
            }
            checkpoint_ticks =
                (uint64_t)SDL_GetPerformanceCounter() - checkpoint_started;
            if (max_interval_ticks > 0u &&
                render_ticks > max_interval_ticks && batch_budget > 1u) {
                batch_budget = (batch_budget + 1u) / 2u;
            } else if (checkpoint_ticks > render_ticks / 5u &&
                       batch_budget < max_batch_budget) {
                size_t doubled = batch_budget > SIZE_MAX / 2u
                                     ? max_batch_budget
                                     : batch_budget * 2u;
                batch_budget =
                    doubled > max_batch_budget ? max_batch_budget : doubled;
            }
        }
    }
    if (progress_callback) {
        progress_callback(subpass_index + 1,
                          scheduler->committedSubpasses,
                          temporal_frames,
                          progress_user_data);
    }
    if (tile_progress_callback) {
        RuntimeNative3DTileSchedulerProgress progress = {0};
        progress.startedSubpasses = subpass_index + 1;
        progress.completedSubpasses = scheduler->committedSubpasses;
        progress.totalSubpasses = temporal_frames;
        progress.completedTilesInSubpass = total_tiles_in_subpass;
        progress.totalTilesInSubpass = total_tiles_in_subpass;
        if (!tile_progress_callback(&progress, tile_progress_user_data)) {
            return false;
        }
    }
    return true;
}


bool RuntimeNative3DRenderPreparedFrameTemporalTiled(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    RuntimeNative3DPreparedFrame* frame,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DRenderStats* out_stats) {
    return RuntimeNative3DRenderPreparedFrameTemporalTiledWithProgress(pixel_buffer,
                                                                       integrator_id,
                                                                       frame,
                                                                       temporal_frames,
                                                                       progress_callback,
                                                                       progress_user_data,
                                                                       NULL,
                                                                       NULL,
                                                                       out_stats);
}

bool RuntimeNative3DRenderPreparedFrameTemporalTiledWithProgress(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    RuntimeNative3DPreparedFrame* frame,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DTileSchedulerProgressCallback tile_progress_callback,
    void* tile_progress_user_data,
    RuntimeNative3DRenderStats* out_stats) {
    return RuntimeNative3DRenderPreparedFrameTemporalTiledWithProgressAndBudget(
        pixel_buffer,
        integrator_id,
        frame,
        temporal_frames,
        progress_callback,
        progress_user_data,
        tile_progress_callback,
        tile_progress_user_data,
        NULL,
        out_stats);
}

bool RuntimeNative3DRenderPreparedFrameTemporalTiledWithProgressAndBudget(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    RuntimeNative3DPreparedFrame* frame,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DTileSchedulerProgressCallback tile_progress_callback,
    void* tile_progress_user_data,
    const RuntimeNative3DResourceBudget* resource_budget,
    RuntimeNative3DRenderStats* out_stats) {
    return RuntimeNative3DRenderPreparedFrameTemporalTiledWithProgressBudgetAndControl(
        pixel_buffer,
        integrator_id,
        frame,
        temporal_frames,
        progress_callback,
        progress_user_data,
        tile_progress_callback,
        tile_progress_user_data,
        resource_budget,
        NULL,
        out_stats);
}

bool RuntimeNative3DRenderPreparedFrameTemporalTiledWithProgressBudgetAndControl(
    uint8_t* pixel_buffer,
    RayTracing3DIntegratorId integrator_id,
    RuntimeNative3DPreparedFrame* frame,
    int temporal_frames,
    RuntimeNative3DTemporalProgressCallback progress_callback,
    void* progress_user_data,
    RuntimeNative3DTileSchedulerProgressCallback tile_progress_callback,
    void* tile_progress_user_data,
    const RuntimeNative3DResourceBudget* resource_budget,
    const RuntimeNative3DTileSchedulerControl* scheduler_control,
    RuntimeNative3DRenderStats* out_stats) {
    RuntimeNative3DTileScheduler scheduler = {0};
    const RuntimeScene3D* trace_scene = NULL;
    const uint64_t frame_start_ticks = (uint64_t)SDL_GetPerformanceCounter();
    const int effective_temporal_frames = (temporal_frames <= 1) ? 1 : temporal_frames;
    const int effective_tile_size =
        RuntimeNative3DTileSchedulerResolveEffectiveTileSize(
            animSettings.tileSize,
            animSettings.renderScale3D,
            scheduler_control ? scheduler_control->tileSizeOverride : 0);
    bool occupancy_ok = false;
    bool ok = false;
    pthread_t* thread_slots = NULL;
    CoreWorkerTask* task_slots = NULL;
    void** completion_slots = NULL;
    CoreQueueMutex completion_queue = {0};
    CoreWorkers workers = {0};
    size_t worker_count = 0u;
    const int host_cpu_count = SDL_GetCPUCount();
    RuntimeNative3DCheckpointTile* checkpoint_tiles = NULL;

    if (out_stats) {
        memset(out_stats, 0, sizeof(*out_stats));
    }
    if (!pixel_buffer || !frame || !frame->valid || frame->width <= 0 || frame->height <= 0) {
        return false;
    }

    trace_scene = frame->traceScene ? frame->traceScene : &frame->scene;
    if (frame->traceScene &&
        RuntimeRay3D_CurrentTraceRoute() !=
            RUNTIME_RAY_3D_TRACE_ROUTE_FLATTENED_BVH &&
        !RuntimeSceneAcceleration3D_BindPreparedSceneForTracing(trace_scene)) {
        return false;
    }

    if(integrator_id==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL && RuntimeSpectralTransport_IsSurfacePath(frame)) {
        if(effective_temporal_frames!=1) {
            snprintf(frame->spectralFrame->diagnostic,sizeof(frame->spectralFrame->diagnostic),"surface_path_v1 owns its camera samples; temporal_frames must be1");RuntimeSpectralTransport_Finish(frame,false,scheduler_control?scheduler_control->cancelToken:NULL);return false;
        }
        bool result=RuntimeSpectralTransport_Render(frame,pixel_buffer,scheduler_control,tile_progress_callback,tile_progress_user_data,out_stats);
        if(progress_callback)progress_callback(1,result?1:0,1,progress_user_data);
        return result;
    }
    if (integrator_id == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL && frame->spectralFrame &&
        frame->spectralFrame->profile.sampling.enabled) {
        /* Whole-frame convergence owns its independent map and camera samples.
         * The ordinary scheduler still owns cancellation and preview delivery. */
        if (scheduler_control && scheduler_control->checkpoint) return false;
        RuntimeSpectralReadout result={0};char diagnostic[256];
        bool converged_render=RuntimeSpectralConvergence_Render(&frame->spectralFrame->profile,
            frame,pixel_buffer,scheduler_control?scheduler_control->cancelToken:NULL,
            tile_progress_callback,tile_progress_user_data,&result,diagnostic,sizeof(diagnostic));
        frame->spectralFrame->sampling=result.sampling;
        frame->spectralFrame->readout=result;
        snprintf(frame->spectralFrame->diagnostic,sizeof(frame->spectralFrame->diagnostic),"%s",diagnostic);
        RuntimeSpectralTransport_Finish(frame,converged_render,scheduler_control?scheduler_control->cancelToken:NULL);
        if(out_stats) out_stats->temporalCommittedSubpasses=result.sampling.passes;
        if (progress_callback) progress_callback(result.sampling.passes,result.sampling.passes,
            result.sampling.passes,progress_user_data);
        return converged_render;
    }
    occupancy_ok = RuntimeNative3DPrepareFrameTileOccupancy(
        frame, effective_tile_size);
    (void)occupancy_ok;

    runtime_native_3d_tile_scheduler_reset(&scheduler);
    scheduler.control = scheduler_control;
    if (scheduler_control && scheduler_control->cancelToken) {
        scheduler.cancelGeneration = scheduler_control->cancelToken->generation;
    }
    scheduler.firstFrameConservativeTileRender = frame->tileOccupancyConservativeAllTiles;
    if (!runtime_native_3d_tile_scheduler_build_jobs(&scheduler,
                                                     frame,
                                                     integrator_id,
                                                     effective_temporal_frames,
                                                     effective_tile_size)) {
        goto finalize;
    }
    if (scheduler.jobCount == 0u) {
        ok = true;
        goto finalize;
    }

    if (scheduler_control && scheduler_control->checkpoint) {
        const RuntimeNative3DTileSchedulerCheckpointControl* checkpoint =
            scheduler_control->checkpoint;
        checkpoint_tiles = (RuntimeNative3DCheckpointTile*)calloc(
            scheduler.jobCount, sizeof(*checkpoint_tiles));
        if (!checkpoint_tiles) {
            goto finalize;
        }
        for (size_t i = 0; i < scheduler.jobCount; ++i) {
            checkpoint_tiles[i].tile = scheduler.jobs[i].tile;
            checkpoint_tiles[i].renderUnit = &scheduler.jobs[i].renderUnit;
        }
        scheduler.checkpointTiles = checkpoint_tiles;
        if (checkpoint->restore) {
            int restored_subpasses = 0;
            if (!checkpoint->restore(checkpoint_tiles,
                                     scheduler.jobCount,
                                     effective_temporal_frames,
                                     &restored_subpasses,
                                     checkpoint->userData) ||
                restored_subpasses < 0 ||
                restored_subpasses > effective_temporal_frames) {
                goto finalize;
            }
            scheduler.committedSubpasses = restored_subpasses;
        }
    }

    worker_count = RuntimeNative3DTileSchedulerResolveWorkerCountForCpuBudgeted(
        scheduler.jobCount,
        host_cpu_count,
        tile_progress_callback != NULL &&
            !(scheduler_control && scheduler_control->nonInteractive),
        resource_budget);

    thread_slots = (pthread_t*)calloc(worker_count, sizeof(*thread_slots));
    task_slots = (CoreWorkerTask*)calloc(scheduler.jobCount, sizeof(*task_slots));
    completion_slots = (void**)calloc(scheduler.jobCount, sizeof(*completion_slots));
    if (!thread_slots || !task_slots || !completion_slots) {
        goto finalize;
    }

    if (!core_queue_mutex_init(&completion_queue, completion_slots, scheduler.jobCount)) {
        goto finalize;
    }
    scheduler.completionQueueOwnerCount = 1;
    if (!core_workers_init(&workers,
                           thread_slots,
                           worker_count,
                           task_slots,
                           scheduler.jobCount,
                           &completion_queue)) {
        core_queue_mutex_destroy(&completion_queue);
        scheduler.completionQueueOwnerCount = 0;
        goto finalize;
    }
    scheduler.workerPoolOwnerCount = 1;
    scheduler.stats.temporalTileSchedulerRequestedWorkers =
        resource_budget ? resource_budget->maxWorkerThreads : 0;
    scheduler.stats.temporalTileSchedulerActualWorkers = (int)worker_count;
    scheduler.stats.temporalTileSchedulerHostCpuCount = host_cpu_count;

    ok = true;
    for (int subpass = scheduler.committedSubpasses;
         ok && subpass < effective_temporal_frames;
         ++subpass) {
        ok = runtime_native_3d_tile_scheduler_dispatch_subpass(&scheduler,
                                                               &workers,
                                                               &completion_queue,
                                                               pixel_buffer,
                                                               frame->width,
                                                               subpass,
                                                               effective_temporal_frames,
                                                               progress_callback,
                                                               progress_user_data,
                                                               tile_progress_callback,
                                                               tile_progress_user_data);
        if (ok && scheduler.committedSubpasses == subpass) {
            break;
        }
    }

    if (scheduler.cancelRequested) {
        core_workers_shutdown_with_mode(&workers, CORE_WORKERS_SHUTDOWN_CANCEL);
        scheduler.workerCancelShutdownCount += 1;
    } else {
        core_workers_shutdown(&workers);
        scheduler.workerDrainShutdownCount += 1;
    }
    core_queue_mutex_destroy(&completion_queue);

    if (!ok) {
        goto finalize;
    }

    if (runtime_native_3d_tile_scheduler_cancel_requested(&scheduler)) {
        scheduler.cancelBeforeFinalResolveCount += 1;
        scheduler.finalResolveBlockedByCancelCount += 1;
        ok = false;
        goto finalize;
    }

    {
        RuntimeNative3DFrameDenoise frame_denoise = {0};
        const bool heatmap_enabled =
            RuntimeNative3DAdaptiveSampling_TemporalBudgetHeatmapEnabled();
        const bool full_frame_denoise =
            !heatmap_enabled && scheduler.jobCount > 0u &&
            scheduler.jobs[0].renderUnit.useDenoise;
        RuntimeNative3DFrameDenoise_Init(&frame_denoise);
        if (full_frame_denoise &&
            !RuntimeNative3DFrameDenoise_PrepareWithGuides(&frame_denoise,
                                                 frame->width,
                                                 frame->height,
                                                 integrator_id,
                                                 scheduler.committedSubpasses,
                                                 scheduler.jobs[0].renderUnit.featureBuffer.albedoBuffer != NULL)) {
            ok = false;
        }
        /* Occupancy may omit tiles proven to contain no geometry. */
        frame_denoise.allowSparseGuides = true;
        for (size_t i = 0; ok && full_frame_denoise && i < scheduler.jobCount; ++i) {
            ok = RuntimeNative3DFrameDenoise_GatherUnit(
                &frame_denoise,
                &scheduler.jobs[i].renderUnit);

        }
        if (ok && full_frame_denoise) {
            RuntimeNative3DRenderStats resolve_stats = {0};
            ok = RuntimeNative3DFrameDenoise_Apply(&frame_denoise, &resolve_stats);
            RuntimeNative3DRenderStats_Accumulate(&scheduler.stats, &resolve_stats);
        }
        /* Apply consumes borrowed tile guides; drop views before releasing owners. */
        RuntimeNative3DFeatureBuffer_ReleaseGuides(&frame_denoise.featureBuffer);
        for (size_t i = 0; i < scheduler.jobCount; ++i)
            RuntimeNative3DFeatureBuffer_ReleaseGuides(&scheduler.jobs[i].renderUnit.featureBuffer);
        for (size_t i = 0; ok && i < scheduler.jobCount; ++i) {
            RuntimeNative3DRenderStats resolve_stats = {0};
            if (heatmap_enabled) {
                if (!RuntimeNative3DRenderUnit_ResolveTemporalBudgetHeatmapToPixels(
                        &scheduler.jobs[i].renderUnit,
                        pixel_buffer,
                        frame->width)) {
                    ok = false;
                    break;
                }
                resolve_stats.temporalAdaptiveBudgetHeatmapEnabled = 1;
            } else if (full_frame_denoise) {
                if (!RuntimeNative3DFrameDenoise_ResolveUnitToPixels(
                        &frame_denoise,
                        &scheduler.jobs[i].renderUnit,
                        pixel_buffer,
                        frame->width)) {
                    ok = false;
                    break;
                }
            } else if (!RuntimeNative3DRenderUnit_ResolveCurrentToPixelsWithStats(
                           &scheduler.jobs[i].renderUnit,
                           pixel_buffer,
                           frame->width,
                           &resolve_stats)) {
                ok = false;
                break;
            }
            if (!heatmap_enabled) {
                runtime_native_3d_tile_scheduler_capture_black_hit_pixels(
                    &scheduler.jobs[i],
                    pixel_buffer,
                    frame->width,
                    scheduler.jobs[i].renderUnit.committedSubpasses,
                    "final_resolve");
            }
            RuntimeNative3DRenderStats_Accumulate(&scheduler.stats, &resolve_stats);
            RuntimeNative3DRenderUnit_RecordScratchStats(&scheduler.jobs[i].renderUnit,
                                                         &scheduler.stats);
        }
        RuntimeNative3DFrameDenoise_Free(&frame_denoise);
    }
    if (!ok) {
        goto finalize;
    }
    scheduler.stats.temporalFinalFullResolveCount += 1;

    runtime_native_3d_tile_scheduler_collect_activity(&scheduler);
    runtime_native_3d_tile_scheduler_collect_adaptive_state(&scheduler);
    runtime_native_3d_tile_scheduler_collect_metrics(&scheduler);

finalize:
    scheduler.stats.temporalTileSchedulerWallMs =
        runtime_native_3d_tile_scheduler_ticks_to_ms(
            (uint64_t)SDL_GetPerformanceCounter() - frame_start_ticks);
    timer_hud_record_duration_ms(
        "Tile Full Frame",
        runtime_native_3d_tile_scheduler_ticks_to_ms((uint64_t)SDL_GetPerformanceCounter() -
                                                     frame_start_ticks));
    if (ok && out_stats) {
        *out_stats = scheduler.stats;
        runtime_native_3d_tile_scheduler_record_lifetime_stats(&scheduler, out_stats);
        out_stats->temporalCommittedSubpasses = scheduler.committedSubpasses;
        out_stats->temporalActivePixelCount = scheduler.activePixelCount;
        out_stats->temporalActiveTileCount = scheduler.activeTileCount;
        out_stats->temporalInactiveTileCount = scheduler.inactiveTileCount;
        out_stats->temporalPlannedParentTileCount = scheduler.plannedParentTileCount;
        out_stats->temporalEmittedTileJobCount = (int)scheduler.jobCount;
        out_stats->temporalOccupancySkippedTileCount = scheduler.occupancySkippedTileCount;
        out_stats->temporalDispatchedTileJobCount = scheduler.dispatchedTileJobCount;
        out_stats->temporalCompletedTileJobCount = scheduler.completedTileJobCount;
        out_stats->temporalProgressDirtyBatchCount = scheduler.progressDirtyTileBatchCount;
        out_stats->temporalProgressDirtyTileCount = scheduler.progressDirtyTileCount;
        out_stats->temporalConservativeFirstFrameTileRender =
            scheduler.firstFrameConservativeTileRender ? 1 : 0;
    } else if (!ok && out_stats) {
        *out_stats = scheduler.stats;
        runtime_native_3d_tile_scheduler_record_lifetime_stats(&scheduler, out_stats);
        out_stats->temporalCommittedSubpasses = scheduler.committedSubpasses;
        out_stats->temporalPlannedParentTileCount = scheduler.plannedParentTileCount;
        out_stats->temporalEmittedTileJobCount = (int)scheduler.jobCount;
        out_stats->temporalOccupancySkippedTileCount = scheduler.occupancySkippedTileCount;
        out_stats->temporalDispatchedTileJobCount = scheduler.dispatchedTileJobCount;
        out_stats->temporalCompletedTileJobCount = scheduler.completedTileJobCount;
        out_stats->temporalProgressDirtyBatchCount = scheduler.progressDirtyTileBatchCount;
        out_stats->temporalProgressDirtyTileCount = scheduler.progressDirtyTileCount;
        out_stats->temporalConservativeFirstFrameTileRender =
            scheduler.firstFrameConservativeTileRender ? 1 : 0;
    }
    if (ok) {
        runtime_native_3d_tile_scheduler_update_adaptive_plan(&scheduler,
                                                              frame,
                                                              integrator_id,
                                                              effective_temporal_frames,
                                                              effective_tile_size);
    }
    runtime_native_3d_tile_scheduler_free(&scheduler);
    free(thread_slots);
    free(task_slots);
    free(completion_slots);
    free(checkpoint_tiles);
    if(integrator_id==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL)RuntimeSpectralTransport_Finish(frame,ok,scheduler_control?scheduler_control->cancelToken:NULL);
    return ok;
}
