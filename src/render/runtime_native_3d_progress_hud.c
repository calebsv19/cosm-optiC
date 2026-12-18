#include "render/runtime_native_3d_progress_hud_paint.h"
#include "render/runtime_native_3d_progress_hud.h"

#include "engine/Render/render_font.h"
#include "engine/Render/render_pipeline.h"
#include "render/text_draw.h"

#include <SDL2/SDL_ttf.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct RuntimeNative3DProgressHUDEtaModel {
    bool contextValid;
    RayTracing3DIntegratorId integratorId;
    int pathFrameCount;
    int lastFrameIndex;
    bool hasFrameEstimate;
    double smoothedFrameSeconds;
    bool hasSubpassEstimate;
    double smoothedSubpassSeconds;
    uint64_t lastSubpassTimingCounter;
    int lastTimedCompletedSubpasses;
    bool displayReady;
    double displayRemainingSeconds;
    double displayFrameRemainingSeconds;
    double displayBatchRemainingSeconds;
    uint64_t displayUpdatedCounter;
} RuntimeNative3DProgressHUDEtaModel;

typedef struct RuntimeNative3DProgressHUDState {
    bool active;
    RayTracing3DIntegratorId integratorId;
    uint64_t frameStartCounter;
    uint64_t frameCompleteCounter;
    int spectralSamples;
    int startedSubpasses;
    int completedSubpasses;
    int totalSubpasses;
    int frameIndex;
    int pathFrameCount;
    size_t completedTilesInSubpass;
    size_t totalTilesInSubpass;
    RuntimeNative3DProgressHUDEtaModel eta;
} RuntimeNative3DProgressHUDState;

static RuntimeNative3DProgressHUDState g_runtime_native_3d_progress_hud = {0};

static const double RUNTIME_NATIVE_3D_PROGRESS_HUD_ETA_EMA_ALPHA = 0.35;
static const double RUNTIME_NATIVE_3D_PROGRESS_HUD_ETA_REFRESH_SECONDS = 0.75;

static int runtime_native_3d_progress_hud_clamp_int(int value, int min_value, int max_value) {
    if (value < min_value) return min_value;
    if (value > max_value) return max_value;
    return value;
}

static size_t runtime_native_3d_progress_hud_clamp_size(size_t value, size_t max_value) {
    if (value > max_value) return max_value;
    return value;
}

static double runtime_native_3d_progress_hud_counter_delta_seconds(uint64_t start_counter,
                                                                   uint64_t end_counter) {
    uint64_t frequency = 0u;

    if (start_counter == 0u || end_counter <= start_counter) {
        return 0.0;
    }
    frequency = (uint64_t)SDL_GetPerformanceFrequency();
    if (frequency == 0u) {
        return 0.0;
    }
    return (double)(end_counter - start_counter) / (double)frequency;
}

static double runtime_native_3d_progress_hud_progress01(void) {
    const RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;
    double completed = 0.0;
    double subpass_fraction = 0.0;

    if (!state->active || state->totalSubpasses <= 0) {
        return 0.0;
    }
    completed = (double)runtime_native_3d_progress_hud_clamp_int(state->completedSubpasses,
                                                                  0,
                                                                  state->totalSubpasses);
    if (state->totalTilesInSubpass > 0u && completed < (double)state->totalSubpasses) {
        subpass_fraction =
            (double)runtime_native_3d_progress_hud_clamp_size(state->completedTilesInSubpass,
                                                               state->totalTilesInSubpass) /
            (double)state->totalTilesInSubpass;
    }
    completed += subpass_fraction;
    if (completed < 0.0) completed = 0.0;
    if (completed > (double)state->totalSubpasses) completed = (double)state->totalSubpasses;
    return completed / (double)state->totalSubpasses;
}

static const char* runtime_native_3d_progress_hud_integrator_label(
    RayTracing3DIntegratorId integrator_id) {
    switch (integrator_id) {
        case RAY_TRACING_3D_INTEGRATOR_DIRECT_LIGHT:
            return "Direct";
        case RAY_TRACING_3D_INTEGRATOR_DIFFUSE_BOUNCE:
            return "Diffuse";
        case RAY_TRACING_3D_INTEGRATOR_MATERIAL:
            return "Material";
        case RAY_TRACING_3D_INTEGRATOR_EMISSION_TRANSPARENCY:
            return "Emission";
        case RAY_TRACING_3D_INTEGRATOR_DISNEY:
            return "Disney";
        case RAY_TRACING_3D_INTEGRATOR_DISNEY_V2:
            return "Disney V2";
        case RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL:
            return "Disney V3";
        default:
            return "Native 3D";
    }
}

static double runtime_native_3d_progress_hud_elapsed_seconds(void) {
    const RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;
    uint64_t end_counter = 0u;

    if (!state->active || state->frameStartCounter == 0u) {
        return 0.0;
    }
    end_counter = (state->frameCompleteCounter != 0u)
                      ? state->frameCompleteCounter
                      : (uint64_t)SDL_GetPerformanceCounter();
    return runtime_native_3d_progress_hud_counter_delta_seconds(state->frameStartCounter,
                                                               end_counter);
}

static void runtime_native_3d_progress_hud_format_duration(double seconds,
                                                           char* buffer,
                                                           size_t buffer_size) {
    int total_seconds = 0;
    int minutes = 0;
    int hours = 0;

    if (!buffer || buffer_size == 0u) {
        return;
    }
    if (seconds < 0.0) {
        seconds = 0.0;
    }
    if (seconds < 100.0) {
        (void)snprintf(buffer, buffer_size, "%.1fs", seconds);
        return;
    }

    total_seconds = (int)(seconds + 0.5);
    minutes = total_seconds / 60;
    if (minutes < 60) {
        (void)snprintf(buffer, buffer_size, "%dm %02ds", minutes, total_seconds % 60);
        return;
    }

    hours = minutes / 60;
    (void)snprintf(buffer, buffer_size, "%dh %02dm", hours, minutes % 60);
}

static double runtime_native_3d_progress_hud_estimate_remaining_seconds(double elapsed_seconds,
                                                                        double progress01) {
    double estimated_total = 0.0;

    if (progress01 >= 1.0) {
        return 0.0;
    }
    if (progress01 <= 0.001 || elapsed_seconds <= 0.0) {
        return -1.0;
    }
    estimated_total = elapsed_seconds / progress01;
    if (estimated_total <= elapsed_seconds) {
        return 0.0;
    }
    return estimated_total - elapsed_seconds;
}

static double runtime_native_3d_progress_hud_ema(double previous,
                                                 double sample,
                                                 bool has_previous) {
    if (!has_previous) {
        return sample;
    }
    return previous +
           ((sample - previous) * RUNTIME_NATIVE_3D_PROGRESS_HUD_ETA_EMA_ALPHA);
}

static double runtime_native_3d_progress_hud_subpass_fraction(void) {
    const RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;

    if (!state->active || state->totalTilesInSubpass == 0u ||
        state->completedSubpasses >= state->totalSubpasses) {
        return 0.0;
    }
    return (double)runtime_native_3d_progress_hud_clamp_size(state->completedTilesInSubpass,
                                                             state->totalTilesInSubpass) /
           (double)state->totalTilesInSubpass;
}

static double runtime_native_3d_progress_hud_estimated_full_frame_seconds(
    const RuntimeNative3DProgressHUDState* state) {
    if (!state) {
        return -1.0;
    }
    if (state->eta.hasFrameEstimate && state->eta.smoothedFrameSeconds > 0.0) {
        return state->eta.smoothedFrameSeconds;
    }
    if (state->eta.hasSubpassEstimate && state->eta.smoothedSubpassSeconds > 0.0 &&
        state->totalSubpasses > 0) {
        return state->eta.smoothedSubpassSeconds * (double)state->totalSubpasses;
    }
    return -1.0;
}

static int runtime_native_3d_progress_hud_remaining_full_frames(
    const RuntimeNative3DProgressHUDState* state) {
    if (!state || state->pathFrameCount <= 0 || state->frameIndex < 0 ||
        state->frameIndex >= state->pathFrameCount) {
        return 0;
    }
    return state->pathFrameCount - state->frameIndex - 1;
}

static double runtime_native_3d_progress_hud_estimated_current_frame_remaining(
    const RuntimeNative3DProgressHUDState* state,
    double elapsed_seconds,
    double progress01) {
    double subpass_fraction = 0.0;
    double remaining_subpasses = 0.0;
    double full_frame_seconds = 0.0;

    if (!state || progress01 >= 1.0) {
        return 0.0;
    }

    if (state->eta.hasSubpassEstimate && state->eta.smoothedSubpassSeconds > 0.0 &&
        state->totalSubpasses > 0) {
        subpass_fraction = runtime_native_3d_progress_hud_subpass_fraction();
        remaining_subpasses =
            (double)state->totalSubpasses - (double)state->completedSubpasses - subpass_fraction;
        if (remaining_subpasses < 0.0) {
            remaining_subpasses = 0.0;
        }
        return remaining_subpasses * state->eta.smoothedSubpassSeconds;
    }

    full_frame_seconds = runtime_native_3d_progress_hud_estimated_full_frame_seconds(state);
    if (full_frame_seconds > 0.0) {
        return full_frame_seconds * (1.0 - progress01);
    }

    return runtime_native_3d_progress_hud_estimate_remaining_seconds(elapsed_seconds, progress01);
}

static bool runtime_native_3d_progress_hud_calculate_remaining_pair(
    const RuntimeNative3DProgressHUDState* state,
    double progress01,
    double* out_frame_remaining_seconds,
    double* out_batch_remaining_seconds) {
    double elapsed_seconds = 0.0;
    double current_frame_remaining = 0.0;
    double full_frame_seconds = 0.0;
    double batch_remaining = 0.0;
    int remaining_frames = 0;

    if (!out_frame_remaining_seconds || !out_batch_remaining_seconds) {
        return false;
    }
    *out_frame_remaining_seconds = -1.0;
    *out_batch_remaining_seconds = -1.0;
    if (!state || !state->active) {
        return false;
    }
    if (progress01 >= 1.0) {
        *out_frame_remaining_seconds = 0.0;
        *out_batch_remaining_seconds = 0.0;
        return true;
    }

    elapsed_seconds = runtime_native_3d_progress_hud_elapsed_seconds();
    current_frame_remaining =
        runtime_native_3d_progress_hud_estimated_current_frame_remaining(state,
                                                                         elapsed_seconds,
                                                                         progress01);
    if (current_frame_remaining < 0.0) {
        return false;
    }

    batch_remaining = current_frame_remaining;
    remaining_frames = runtime_native_3d_progress_hud_remaining_full_frames(state);
    if (remaining_frames > 0) {
        full_frame_seconds = runtime_native_3d_progress_hud_estimated_full_frame_seconds(state);
        if (full_frame_seconds > 0.0) {
            batch_remaining += (double)remaining_frames * full_frame_seconds;
        }
    }

    *out_frame_remaining_seconds = current_frame_remaining;
    *out_batch_remaining_seconds = batch_remaining;
    return true;
}

static bool runtime_native_3d_progress_hud_refresh_eta_if_needed(
    RuntimeNative3DProgressHUDState* state,
    double progress01,
    double* out_frame_remaining_seconds,
    double* out_batch_remaining_seconds) {
    uint64_t now_counter = 0u;
    double age_seconds = 0.0;
    double frame_remaining_seconds = 0.0;
    double batch_remaining_seconds = 0.0;
    bool refresh = false;

    if (!state || !out_frame_remaining_seconds || !out_batch_remaining_seconds) {
        return false;
    }
    now_counter = (uint64_t)SDL_GetPerformanceCounter();
    if (!state->eta.displayReady) {
        refresh = true;
    } else {
        age_seconds = runtime_native_3d_progress_hud_counter_delta_seconds(
            state->eta.displayUpdatedCounter,
            now_counter);
        if (age_seconds >= RUNTIME_NATIVE_3D_PROGRESS_HUD_ETA_REFRESH_SECONDS ||
            progress01 >= 1.0) {
            refresh = true;
        }
    }

    if (refresh) {
        if (!runtime_native_3d_progress_hud_calculate_remaining_pair(state,
                                                                     progress01,
                                                                     &frame_remaining_seconds,
                                                                     &batch_remaining_seconds)) {
            state->eta.displayReady = false;
            *out_frame_remaining_seconds = -1.0;
            *out_batch_remaining_seconds = -1.0;
            return false;
        }
        state->eta.displayReady = true;
        state->eta.displayFrameRemainingSeconds = frame_remaining_seconds;
        state->eta.displayBatchRemainingSeconds = batch_remaining_seconds;
        state->eta.displayRemainingSeconds = batch_remaining_seconds;
        state->eta.displayUpdatedCounter = now_counter;
        *out_frame_remaining_seconds = frame_remaining_seconds;
        *out_batch_remaining_seconds = batch_remaining_seconds;
        return true;
    }

    frame_remaining_seconds = state->eta.displayFrameRemainingSeconds - age_seconds;
    batch_remaining_seconds = state->eta.displayBatchRemainingSeconds - age_seconds;
    if (frame_remaining_seconds < 0.0) {
        frame_remaining_seconds = 0.0;
    }
    if (batch_remaining_seconds < 0.0) {
        batch_remaining_seconds = 0.0;
    }
    *out_frame_remaining_seconds = frame_remaining_seconds;
    *out_batch_remaining_seconds = batch_remaining_seconds;
    return true;
}

static void runtime_native_3d_progress_hud_note_subpass_progress(
    RuntimeNative3DProgressHUDState* state,
    int previous_completed_subpasses) {
    int completed_delta = 0;
    uint64_t now_counter = 0u;
    double sample_seconds = 0.0;

    if (!state || !state->active || state->completedSubpasses <= previous_completed_subpasses ||
        state->completedSubpasses <= state->eta.lastTimedCompletedSubpasses) {
        return;
    }

    completed_delta = state->completedSubpasses - state->eta.lastTimedCompletedSubpasses;
    now_counter = (uint64_t)SDL_GetPerformanceCounter();
    if (state->eta.lastSubpassTimingCounter != 0u && completed_delta > 0) {
        sample_seconds = runtime_native_3d_progress_hud_counter_delta_seconds(
                             state->eta.lastSubpassTimingCounter,
                             now_counter) /
                         (double)completed_delta;
    }
    if (sample_seconds <= 0.0 && state->completedSubpasses > 0) {
        sample_seconds =
            runtime_native_3d_progress_hud_counter_delta_seconds(state->frameStartCounter,
                                                                 now_counter) /
            (double)state->completedSubpasses;
    }
    if (sample_seconds > 0.0) {
        state->eta.smoothedSubpassSeconds =
            runtime_native_3d_progress_hud_ema(state->eta.smoothedSubpassSeconds,
                                               sample_seconds,
                                               state->eta.hasSubpassEstimate);
        state->eta.hasSubpassEstimate = true;
        state->eta.displayReady = false;
    }
    state->eta.lastSubpassTimingCounter = now_counter;
    state->eta.lastTimedCompletedSubpasses = state->completedSubpasses;
}


void RuntimeNative3DProgressHUD_Reset(void) {
    memset(&g_runtime_native_3d_progress_hud, 0, sizeof(g_runtime_native_3d_progress_hud));
}

void RuntimeNative3DProgressHUD_BeginFrame(RayTracing3DIntegratorId integrator_id,
                                           int total_subpasses,
                                           int frame_index,
                                           int path_frame_count) {
    RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;
    RuntimeNative3DProgressHUDEtaModel eta = state->eta;
    bool reset_eta = false;
    const int resolved_frame_index = (frame_index < 0) ? 0 : frame_index;
    const int resolved_path_frame_count = (path_frame_count < 0) ? 0 : path_frame_count;

    if (eta.contextValid) {
        reset_eta = eta.integratorId != integrator_id ||
                    eta.pathFrameCount != resolved_path_frame_count ||
                    (resolved_path_frame_count > 0 &&
                     resolved_frame_index < eta.lastFrameIndex);
    }
    if (reset_eta) {
        memset(&eta, 0, sizeof(eta));
    }

    memset(state, 0, sizeof(*state));
    state->eta = eta;
    state->active = true;
    state->integratorId = integrator_id;
    state->frameStartCounter = (uint64_t)SDL_GetPerformanceCounter();
    state->totalSubpasses = (total_subpasses <= 0) ? 1 : total_subpasses;
    state->frameIndex = resolved_frame_index;
    state->pathFrameCount = resolved_path_frame_count;
    state->eta.contextValid = true;
    state->eta.integratorId = integrator_id;
    state->eta.pathFrameCount = state->pathFrameCount;
    state->eta.lastFrameIndex = state->frameIndex;
    state->eta.lastSubpassTimingCounter = state->frameStartCounter;
    state->eta.lastTimedCompletedSubpasses = 0;
    state->eta.displayReady = false;
    state->eta.displayUpdatedCounter = 0u;
    state->eta.displayRemainingSeconds = 0.0;
}

void RuntimeNative3DProgressHUD_SetSpectralSamples(int samples) {
    RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;
    if (state->active && state->integratorId == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL)
        state->spectralSamples = samples > 0 ? samples : 0;
}

void RuntimeNative3DProgressHUD_UpdateTemporal(int started_subpasses,
                                               int completed_subpasses,
                                               int total_subpasses) {
    RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;
    int previous_completed_subpasses = 0;
    if (!state->active) {
        return;
    }
    previous_completed_subpasses = state->completedSubpasses;
    if (total_subpasses > 0) {
        state->totalSubpasses = total_subpasses;
    }
    state->startedSubpasses =
        runtime_native_3d_progress_hud_clamp_int(started_subpasses, 0, state->totalSubpasses);
    state->completedSubpasses =
        runtime_native_3d_progress_hud_clamp_int(completed_subpasses, 0, state->totalSubpasses);
    if (state->completedSubpasses >= state->startedSubpasses) {
        state->completedTilesInSubpass = 0u;
        state->totalTilesInSubpass = 0u;
    }
    runtime_native_3d_progress_hud_note_subpass_progress(state, previous_completed_subpasses);
}

void RuntimeNative3DProgressHUD_UpdateTileProgress(
    const RuntimeNative3DTileSchedulerProgress* progress) {
    RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;
    int previous_completed_subpasses = 0;
    if (!state->active || !progress) {
        return;
    }
    previous_completed_subpasses = state->completedSubpasses;
    if (progress->totalSubpasses > 0) {
        state->totalSubpasses = progress->totalSubpasses;
    }
    state->startedSubpasses =
        runtime_native_3d_progress_hud_clamp_int(progress->startedSubpasses,
                                                 0,
                                                 state->totalSubpasses);
    state->completedSubpasses =
        runtime_native_3d_progress_hud_clamp_int(progress->completedSubpasses,
                                                 0,
                                                 state->totalSubpasses);
    state->totalTilesInSubpass = progress->totalTilesInSubpass;
    state->completedTilesInSubpass =
        runtime_native_3d_progress_hud_clamp_size(progress->completedTilesInSubpass,
                                                  state->totalTilesInSubpass);
    runtime_native_3d_progress_hud_note_subpass_progress(state, previous_completed_subpasses);
}

void RuntimeNative3DProgressHUD_CompleteFrame(void) {
    RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;
    double frame_seconds = 0.0;
    if (!state->active) {
        return;
    }
    state->startedSubpasses = state->totalSubpasses;
    state->completedSubpasses = state->totalSubpasses;
    state->completedTilesInSubpass = 0u;
    state->totalTilesInSubpass = 0u;
    if (state->frameCompleteCounter == 0u) {
        state->frameCompleteCounter = (uint64_t)SDL_GetPerformanceCounter();
    }
    frame_seconds = runtime_native_3d_progress_hud_elapsed_seconds();
    if (frame_seconds > 0.0) {
        state->eta.smoothedFrameSeconds =
            runtime_native_3d_progress_hud_ema(state->eta.smoothedFrameSeconds,
                                               frame_seconds,
                                               state->eta.hasFrameEstimate);
        state->eta.hasFrameEstimate = true;
        if (state->totalSubpasses > 0) {
            state->eta.smoothedSubpassSeconds =
                runtime_native_3d_progress_hud_ema(state->eta.smoothedSubpassSeconds,
                                                   frame_seconds /
                                                       (double)state->totalSubpasses,
                                                   state->eta.hasSubpassEstimate);
            state->eta.hasSubpassEstimate = true;
        }
        state->eta.lastSubpassTimingCounter = state->frameCompleteCounter;
        state->eta.lastTimedCompletedSubpasses = state->totalSubpasses;
        state->eta.displayReady = false;
    }
}

void RuntimeNative3DProgressHUD_Snapshot(RuntimeNative3DProgressHUDSnapshot* out_snapshot) {
    RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;
    double estimated_frame_remaining_seconds = -1.0;
    double estimated_batch_remaining_seconds = -1.0;
    if (!out_snapshot) {
        return;
    }
    memset(out_snapshot, 0, sizeof(*out_snapshot));
    out_snapshot->active = state->active;
    out_snapshot->integratorId = state->integratorId;
    out_snapshot->spectralSamples = state->spectralSamples;
    out_snapshot->startedSubpasses = state->startedSubpasses;
    out_snapshot->completedSubpasses = state->completedSubpasses;
    out_snapshot->totalSubpasses = state->totalSubpasses;
    out_snapshot->frameIndex = state->frameIndex;
    out_snapshot->pathFrameCount = state->pathFrameCount;
    out_snapshot->completedTilesInSubpass = state->completedTilesInSubpass;
    out_snapshot->totalTilesInSubpass = state->totalTilesInSubpass;
    out_snapshot->progress01 = runtime_native_3d_progress_hud_progress01();
    out_snapshot->estimateReady =
        runtime_native_3d_progress_hud_refresh_eta_if_needed(state,
                                                             out_snapshot->progress01,
                                                             &estimated_frame_remaining_seconds,
                                                             &estimated_batch_remaining_seconds);
    out_snapshot->estimatedFrameRemainingSeconds = estimated_frame_remaining_seconds;
    out_snapshot->estimatedBatchRemainingSeconds = estimated_batch_remaining_seconds;
    out_snapshot->estimatedRemainingSeconds = estimated_frame_remaining_seconds;
}

void RuntimeNative3DProgressHUD_Draw(SDL_Renderer* renderer) {
    RuntimeNative3DProgressHUDState* state = &g_runtime_native_3d_progress_hud;
    RenderContext* ctx = getRenderContext();
    TTF_Font* font = getActiveFont();
    char title[64] = {0};
    char frame_line[64] = {0};
    char subpass_line[64] = {0};
    char tile_line[64] = {0};
    char elapsed_value[32] = {0};
    char frame_estimate_value[32] = {0};
    char batch_estimate_value[32] = {0};
    char elapsed_line[64] = {0};
    char estimate_line[64] = {0};
    int screen_w = 0;
    int screen_h = 0;
    double progress01 = 0.0;
    double elapsed_seconds = 0.0;
    double estimated_frame_remaining_seconds = -1.0;
    double estimated_batch_remaining_seconds = -1.0;
    int progress_pct = 0;
    int display_frame_index = 0;

    if (!state->active || !renderer || !ctx || ctx->renderer != renderer ||
        !fontSystemReady() || !font) {
        return;
    }

    screen_w = (ctx->logical_width > 0) ? ctx->logical_width : ctx->width;
    screen_h = (ctx->logical_height > 0) ? ctx->logical_height : ctx->height;
    if (screen_w <= 0 || screen_h <= 0) {
        return;
    }

    progress01 = runtime_native_3d_progress_hud_progress01();
    progress_pct = (int)(progress01 * 100.0 + 0.5);
    if (progress_pct < 0) progress_pct = 0;
    if (progress_pct > 100) progress_pct = 100;
    elapsed_seconds = runtime_native_3d_progress_hud_elapsed_seconds();
    (void)runtime_native_3d_progress_hud_refresh_eta_if_needed(state,
                                                               progress01,
                                                               &estimated_frame_remaining_seconds,
                                                               &estimated_batch_remaining_seconds);
    runtime_native_3d_progress_hud_format_duration(elapsed_seconds,
                                                   elapsed_value,
                                                   sizeof(elapsed_value));
    if (estimated_frame_remaining_seconds < 0.0) {
        (void)snprintf(frame_estimate_value, sizeof(frame_estimate_value), "--");
    } else {
        runtime_native_3d_progress_hud_format_duration(estimated_frame_remaining_seconds,
                                                       frame_estimate_value,
                                                       sizeof(frame_estimate_value));
    }
    // Before a whole frame or pass has finished, only the frame ETA is known.
    if (estimated_batch_remaining_seconds < 0.0 ||
        (runtime_native_3d_progress_hud_remaining_full_frames(state) > 0 &&
         (estimated_batch_remaining_seconds <= 0.0 ||
          runtime_native_3d_progress_hud_estimated_full_frame_seconds(state) <= 0.0))) {
        (void)snprintf(batch_estimate_value, sizeof(batch_estimate_value), "--");
    } else {
        runtime_native_3d_progress_hud_format_duration(estimated_batch_remaining_seconds,
                                                       batch_estimate_value,
                                                       sizeof(batch_estimate_value));
    }

    (void)snprintf(title,
                   sizeof(title),
                   "%s %d%%",
                   runtime_native_3d_progress_hud_integrator_label(state->integratorId),
                   progress_pct);
    if (state->pathFrameCount > 0) {
        display_frame_index = state->frameIndex + 1;
        if (display_frame_index < 1) display_frame_index = 1;
        if (display_frame_index > state->pathFrameCount) display_frame_index = state->pathFrameCount;
        (void)snprintf(frame_line,
                       sizeof(frame_line),
                       "frame %d/%d",
                       display_frame_index,
                       state->pathFrameCount);
    }
    if (state->integratorId == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL) {
        if (state->spectralSamples > 0)
            snprintf(subpass_line, sizeof(subpass_line), "%d SPP", state->spectralSamples);
        else
            snprintf(subpass_line, sizeof(subpass_line), "Spectral");
    } else (void)snprintf(subpass_line,
                   sizeof(subpass_line),
                   "pass %d/%d",
                   state->startedSubpasses > 0 ? state->startedSubpasses : 1,
                   state->totalSubpasses > 0 ? state->totalSubpasses : 1);
    if (state->totalTilesInSubpass > 0u && state->startedSubpasses > state->completedSubpasses) {
        (void)snprintf(tile_line,
                       sizeof(tile_line),
                       "tiles %zu/%zu",
                       state->completedTilesInSubpass,
                       state->totalTilesInSubpass);
    } else if (state->completedSubpasses >= state->totalSubpasses) {
        (void)snprintf(tile_line, sizeof(tile_line), "frame complete");
    } else {
        (void)snprintf(tile_line, sizeof(tile_line), "starting");
    }
    (void)snprintf(elapsed_line,
                   sizeof(elapsed_line),
                   "T=%s L=%s",
                   elapsed_value,
                   frame_estimate_value);
    (void)snprintf(estimate_line,
                   sizeof(estimate_line),
                   "run=%s",
                   batch_estimate_value);

    RuntimeNative3DProgressHUDPaint(renderer,font,screen_w,screen_h,title,frame_line,subpass_line,tile_line,elapsed_line,estimate_line,progress01);
}
