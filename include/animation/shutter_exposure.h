#ifndef RAY_TRACING_SHUTTER_EXPOSURE_H
#define RAY_TRACING_SHUTTER_EXPOSURE_H

#include "animation/sequence_time.h"

#define SHUTTER_MAX_STRATA 128
#define SHUTTER_MAX_REPLICATES 4

typedef struct ShutterExposureSettings {
    SequenceTime timestamp, duration, held_simulation_time;
    bool centered, held_world;
    unsigned strata, replicates, spp, seed;
} ShutterExposureSettings;

typedef struct ShutterExposurePlan {
    SequenceTime open, close;
    TimelineSample open_sample, close_sample, held_sample;
    SequenceTime times[SHUTTER_MAX_STRATA];
    TimelineSample samples[SHUTTER_MAX_STRATA];
} ShutterExposurePlan;

/* Seconds use the absolute authored frame address divided by the timeline rate. */
SequenceStatus ShutterExposure_Resolve(const ShutterExposureSettings *settings,
                                       TimelineRate rate, TimelineRange range,
                                       ShutterExposurePlan *plan);
unsigned ShutterExposure_CameraSeed(const ShutterExposureSettings *settings,
                                   unsigned replicate, unsigned stratum);
unsigned ShutterExposure_MapSeed(const ShutterExposureSettings *settings, unsigned base,
                                unsigned replicate, unsigned stratum);

#endif
