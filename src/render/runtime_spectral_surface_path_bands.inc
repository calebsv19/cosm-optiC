/* Band jobs borrow one prepared scene. Only the coordinator publishes progress,
 * reduces diagnostics and writes ordered component/consumer streams. */
#include "core_workers.h"
#include <SDL2/SDL_cpuinfo.h>

void RuntimeSpectralSurfacePath_SetWorkerBudget(RuntimeSpectralSurfacePath *state, int height,
                                               const RuntimeNative3DResourceBudget *budget) {
    state->band_workers = budget && budget->maxWorkerThreads > 0
        ? (int)RuntimeNative3DTileSchedulerResolveWorkerCountForCpuBudgeted(
              (height+7)/8, SDL_GetCPUCount(), false, budget) : 1;
}

typedef struct {
    RuntimeSpectralSurfacePath state;
    RuntimeSpectralReadout out;
    RuntimeSceneAcceleration3DTraceStats counters;
    RuntimeRay3DTraceContext traversal;
    const RuntimeNative3DPreparedFrame *frame;
    const RuntimeNative3DTileSchedulerCancelToken *cancel;
    RuntimeSpectralPathProbe *film;
    uint8_t *pixels;
    size_t count;
    int y, end;
    bool ok;
    char diagnostic[256];
} SpectralBand;

static bool collect_band_pixel(const RuntimeSpectralPathProbe *value, void *context) {
    SpectralBand *band = context;
    band->film[band->count++] = *value;
    return true;
}

static void *render_one_band(void *context) {
    SpectralBand *band = context;
    RuntimeRay3D_BindWorkerContext(&band->traversal);
    RuntimeSceneAcceleration3D_BindThreadStats(&band->counters);
    band->ok = RuntimeSpectralSurfacePath_Region(&band->state,band->frame,0,band->y,
        band->frame->width,band->end,band->pixels,NULL,0,&band->out,band->cancel,
        band->diagnostic,sizeof(band->diagnostic));
    RuntimeSceneAcceleration3D_BindThreadStats(NULL);
    RuntimeRay3D_BindWorkerContext(NULL);
    return band;
}

static void merge_band(RuntimeSpectralReadout *out, const SpectralBand *band) {
    RuntimeSpectralSurfacePathReadout *total = &out->surface_path;
    const RuntimeSpectralSurfacePathReadout *part = &band->out.surface_path;
    total->surface_nee_after_multiple_scattering += part->surface_nee_after_multiple_scattering;
    total->surface_nee_pdf_mismatches += part->surface_nee_pdf_mismatches;
    total->paths += part->paths;
    total->surface_events += part->surface_events;
    total->volume_events += part->volume_events;
    total->absorbed += part->absorbed;
    total->escaped += part->escaped;
    total->limited += part->limited;
    total->surface_absorbed += part->surface_absorbed;
    total->medium_absorbed += part->medium_absorbed;
    total->backface += part->backface;
    total->bsdf_rejected += part->bsdf_rejected;
    total->roulette += part->roulette;
    total->event_limited += part->event_limited;
    total->depth_limited += part->depth_limited;
    total->source_hit += part->source_hit;
    total->dark_escape += part->dark_escape;
    total->medium_splits += part->medium_splits;
    total->internal_interface_splits += part->internal_interface_splits;
    total->specular_roulette_skipped += part->specular_roulette_skipped;
    total->fog_roulette_events += part->fog_roulette_events;
    total->fog_roulette_survived += part->fog_roulette_survived;
    total->glass_reflections += part->glass_reflections;
    total->glass_transmissions += part->glass_transmissions;
    total->glass_tir += part->glass_tir;
    total->replaced_source_hits += part->replaced_source_hits;
    total->replaced_volume_source_hits += part->replaced_volume_source_hits;
    total->first_interface_splits += part->first_interface_splits;
    total->native_emission_hits += part->native_emission_hits;
    total->native_emitter_connections += part->native_emitter_connections;
    total->thermal_surface_hits += part->thermal_surface_hits;
    total->thermal_volume_segments += part->thermal_volume_segments;
    total->thermal_volume_scattering += part->thermal_volume_scattering;
    total->thermal_volume_light_samples += part->thermal_volume_light_samples;
    total->thermal_volume_light_contributions += part->thermal_volume_light_contributions;
    total->pixels += part->pixels;
    total->film_direct = vec3_add(total->film_direct, part->film_direct);
    total->film_indirect = vec3_add(total->film_indirect, part->film_indirect);
    total->film_volume = vec3_add(total->film_volume, part->film_volume);
    total->film_caustic = vec3_add(total->film_caustic, part->film_caustic);
    total->film_caustic_bounce = vec3_add(total->film_caustic_bounce, part->film_caustic_bounce);
    total->film_replaced_source = vec3_add(total->film_replaced_source, part->film_replaced_source);
    total->film_volume_caustic = vec3_add(total->film_volume_caustic, part->film_volume_caustic);
    for (int i=0; i<16; ++i) {
        RuntimeSpectralVolumeLightBucket *a = &total->volume_light[i];
        const RuntimeSpectralVolumeLightBucket *b = &part->volume_light[i];
        a->attempts += b->attempts;
        a->angular += b->angular;
        a->angular_missed += b->angular_missed;
        a->rectangle += b->rectangle;
        a->missed += b->missed;
        a->occluded += b->occluded;
        a->visible += b->visible;
        a->source_hits += b->source_hits;
        a->nee_sum += b->nee_sum;
        a->nee_sum2 += b->nee_sum2;
        a->hit_sum += b->hit_sum;
        a->hit_sum2 += b->hit_sum2;
        a->nee_max = fmax(a->nee_max,b->nee_max);
        a->hit_max = fmax(a->hit_max,b->hit_max);
    }
    total->surface_nee_pdf_relative_error_max = fmax(total->surface_nee_pdf_relative_error_max,
                                                       part->surface_nee_pdf_relative_error_max);
    for (int i=0; i<4; ++i) {
        total->film_volume_order[i] = vec3_add(total->film_volume_order[i],part->film_volume_order[i]);
        total->volume_order_contributions[i] += part->volume_order_contributions[i];
    }
    for (int i=0; i<5; ++i)
        total->film_nonscattered_indirect[i] = vec3_add(total->film_nonscattered_indirect[i],part->film_nonscattered_indirect[i]);
    if (part->sample_audit_observed) {
        total->sample_audit_observed = part->sample_audit_observed;
        total->sample_audit_count = part->sample_audit_count;
        total->sample_audit_sum = part->sample_audit_sum;
        memcpy(total->sample_audit,part->sample_audit,sizeof(total->sample_audit));
    }
    if (part->trace_count) {
        total->trace_count = part->trace_count;
        total->trace_truncated = part->trace_truncated;
        memcpy(total->trace,part->trace,sizeof(total->trace));
    }
    const RuntimeSpectralSurfacePathConfig *config = &band->state.profile->surface_path;
    for (int i=0; i<config->probe_count; ++i)
        if (config->probes[i].y >= band->y && config->probes[i].y < band->end)
            total->probes[i] = part->probes[i];
    int center_y = band->frame->height/2;
    if (center_y >= band->y && center_y < band->end) out->center_pixel_xyz = band->out.center_pixel_xyz;
}

static bool render_parallel_bands(RuntimeSpectralSurfacePath *state, const RuntimeNative3DPreparedFrame *frame,
    uint8_t *pixels, RuntimeSpectralReadout *out, const RuntimeNative3DTileSchedulerCancelToken *cancel,
    RuntimeNative3DTileSchedulerProgressCallback callback, void *user, char *diag, size_t size) {
    int count=state->band_workers, bands=(frame->height+7)/8;
    pthread_t threads[count];
    CoreWorkerTask tasks[count];
    void *completed[count];
    CoreQueueMutex queue;
    CoreWorkers pool;
    SpectralBand *jobs=calloc(count,sizeof(*jobs));
    bool ok=false;
    if (!jobs || !core_queue_mutex_init(&queue,completed,count)) {
        snprintf(diag,size,"surface_path_v1: band allocation failed");free(jobs);return false;
    }
    if (!core_workers_init(&pool,threads,count,tasks,count,&queue)) {
        snprintf(diag,size,"surface_path_v1: cannot start band workers");goto cleanup;
    }
    for (int i=0; i<count; ++i) {
        SpectralBand *job=&jobs[i];
        RuntimeRay3D_InitWorkerContext(&job->traversal);
        job->state=*state;
        job->state.component_writer=NULL;
        if (state->component_writer || state->pixel_consumer) {
            job->film=calloc((size_t)frame->width*8,sizeof(*job->film));
            if (!job->film) {snprintf(diag,size,"surface_path_v1: band film allocation failed");goto shutdown;}
            job->state.pixel_consumer=collect_band_pixel;
            job->state.pixel_consumer_context=job;
        }
        job->frame=frame;job->cancel=cancel;job->pixels=pixels;
    }
    for (int first=0; first<bands; first+=count) {
        int active=bands-first<count ? bands-first : count;
        for (int i=0; i<active; ++i) {
            SpectralBand *job=&jobs[i];
            job->y=(first+i)*8;
            job->end=job->y+8<frame->height ? job->y+8 : frame->height;
            job->count=0;
            RuntimeRay3DTraceContext_ResetRouteStats(&job->traversal);
            memset(&job->out,0,sizeof(job->out));
            memset(&job->counters,0,sizeof(job->counters));
            if (!core_workers_submit(&pool,render_one_band,job)) {
                snprintf(diag,size,"surface_path_v1: band dispatch failed");goto shutdown;
            }
        }
        for (int i=0; i<active; ++i) {
            void *done;
            while (!core_queue_mutex_timed_pop(&queue,&done,100)) {}
        }
        for (int i=0; i<active; ++i) {
            SpectralBand *job=&jobs[i];
            RuntimeSceneAcceleration3D_MergeThreadStats(&job->counters);
            RuntimeRay3D_MergeWorkerContext(&job->traversal);
            if (!job->ok) {snprintf(diag,size,"%s",job->diagnostic);goto shutdown;}
            if (RuntimeNative3DTileSchedulerCancelToken_IsRequested(cancel)) {
                snprintf(diag,size,"surface_path_v1: canceled before band commitment");goto shutdown;
            }
            for (size_t j=0; j<job->count; ++j) {
                if ((state->component_writer && !spectral_components_pixel(state->component_writer,&job->film[j])) ||
                    (state->pixel_consumer && !state->pixel_consumer(&job->film[j],state->pixel_consumer_context))) {
                    snprintf(diag,size,"surface_path_v1: band film consumer refused pixel");goto shutdown;
                }
            }
            merge_band(out,job);
            IntegratorTile tile={.originY=job->y,.width=frame->width,.height=job->end-job->y};
            RuntimeNative3DTileSchedulerProgress progress={.dirtyTiles=&tile,.dirtyTileCount=1,.startedSubpasses=1,
                .completedSubpasses=first+i+1==bands,.totalSubpasses=1,.completedTilesInSubpass=first+i+1,.totalTilesInSubpass=bands};
            if (callback && !callback(&progress,user)) {
                snprintf(diag,size,"surface_path_v1: progress consumer refused update");goto shutdown;
            }
        }
    }
    ok=true;
shutdown:
    core_workers_shutdown(&pool);
cleanup:
    for (int i=0; i<count; ++i) free(jobs[i].film);
    core_queue_mutex_destroy(&queue);
    free(jobs);
    return ok;
}
