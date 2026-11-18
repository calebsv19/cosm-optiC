#include "animation/shutter_exposure.h"

#include <limits.h>

static SequenceStatus address(SequenceTime seconds, TimelineRate rate,
                              TimelineRange range, int64_t last, TimelineSample *out) {
    SequenceTime frame;
    SequenceStatus status = SequenceTimeMultiply(seconds, (SequenceTime){
        rate.frames_per_second_numerator, rate.frames_per_second_denominator
    }, &frame);
    if (status != SEQUENCE_OK) return status;
    if (SequenceTimeCompare(frame, (SequenceTime){(uint64_t)range.start_frame, 1}) < 0 ||
        SequenceTimeCompare(frame, (SequenceTime){(uint64_t)last, 1}) > 0) {
        return SEQUENCE_SAMPLE_OUT_OF_RANGE;
    }
    if (frame.denominator > UINT32_MAX) return SEQUENCE_NUMERIC_RANGE;
    *out = (TimelineSample){
        .absolute_frame = (int64_t)(frame.numerator / frame.denominator),
        .subframe_numerator = (uint32_t)(frame.numerator % frame.denominator),
        .subframe_denominator = (uint32_t)frame.denominator
    };
    return SEQUENCE_OK;
}

SequenceStatus ShutterExposure_Resolve(const ShutterExposureSettings *settings,
                                       TimelineRate rate, TimelineRange range,
                                       ShutterExposurePlan *out) {
    if (!settings || !out || !settings->duration.numerator ||
        !settings->strata || settings->strata > SHUTTER_MAX_STRATA ||
        !settings->replicates || settings->replicates > SHUTTER_MAX_REPLICATES ||
        !settings->spp || settings->spp > 8192 || settings->seed > INT_MAX) {
        return SEQUENCE_INVALID_ARGUMENT;
    }
    int64_t last;
    if (!TimelineRateIsValid(rate) || range.start_frame < 0 ||
        TimelineRangeEndFrame(range, &last) != TIMELINE_STATUS_OK || last > INT_MAX) {
        return SEQUENCE_INVALID_RANGE;
    }
    ShutterExposurePlan plan = {0};
    SequenceStatus status = SequenceTimeReduce(settings->timestamp, &plan.open);
    if (status != SEQUENCE_OK) return status;
    if (settings->centered) {
        SequenceTime half;
        status = SequenceTimeMultiply(settings->duration, (SequenceTime){1, 2}, &half);
        if (status != SEQUENCE_OK) return status;
        status = SequenceTimeSubtract(plan.open, half, &plan.open);
        if (status == SEQUENCE_INVALID_TIME) return SEQUENCE_SAMPLE_OUT_OF_RANGE;
        if (status != SEQUENCE_OK) return status;
    }
    status = SequenceTimeAdd(plan.open, settings->duration, &plan.close);
    if (status != SEQUENCE_OK) return status;
    status = address(plan.open, rate, range, last, &plan.open_sample);
    if (status != SEQUENCE_OK) return status;
    status = address(plan.close, rate, range, last, &plan.close_sample);
    if (status != SEQUENCE_OK) return status;
    if (settings->held_world) {
        status = address(settings->held_simulation_time, rate, range, last, &plan.held_sample);
        if (status != SEQUENCE_OK) return status;
    }
    for (unsigned i = 0; i < settings->strata; ++i) {
        SequenceTime offset;
        status = SequenceTimeMultiply(settings->duration,
            (SequenceTime){2 * i + 1, 2 * settings->strata}, &offset);
        if (status != SEQUENCE_OK) return status;
        status = SequenceTimeAdd(plan.open, offset, &plan.times[i]);
        if (status != SEQUENCE_OK) return status;
        status = address(plan.times[i], rate, range, last, &plan.samples[i]);
        if (status != SEQUENCE_OK) return status;
    }
    *out = plan;
    return SEQUENCE_OK;
}

unsigned ShutterExposure_CameraSeed(const ShutterExposureSettings *settings,
                                   unsigned replicate, unsigned stratum) {
    /* The odd stride permutes the 31-bit seed space. Fixed replicate spacing
       keeps existing strata's camera streams stable during time refinement. */
    uint32_t stream = replicate * SHUTTER_MAX_STRATA + stratum;
    return (settings->seed + UINT32_C(0x1e3779b9) * stream) & UINT32_C(0x7fffffff);
}

unsigned ShutterExposure_MapSeed(const ShutterExposureSettings *settings, unsigned base,
                                unsigned replicate, unsigned stratum) {
    uint32_t stream = replicate * SHUTTER_MAX_STRATA + stratum;
    return ((settings->seed ^ base ^ UINT32_C(0x47f4ab1d)) +
            UINT32_C(0x3b4c91a7) * stream) & UINT32_C(0x7fffffff);
}
