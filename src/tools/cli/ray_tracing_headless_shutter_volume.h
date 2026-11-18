#ifndef RAY_TRACING_HEADLESS_SHUTTER_VOLUME_H
#define RAY_TRACING_HEADLESS_SHUTTER_VOLUME_H

#include "animation/shutter_exposure.h"
#include "render/runtime_spectral_shutter_film.h"
#include "render/runtime_spectral_film.h"
#include <json-c/json.h>

typedef struct ShutterStillRequest ShutterStillRequest;
typedef struct ShutterRecordedVolume ShutterRecordedVolume;

bool ShutterRecordedVolume_Read(ShutterStillRequest *,json_object *,char *,size_t);
bool ShutterRecordedVolume_CheckInputs(const ShutterRecordedVolume *);
bool ShutterRecordedVolume_Plan(ShutterStillRequest *,const ShutterExposurePlan *,char *,size_t);
void ShutterRecordedVolume_Select(const ShutterStillRequest *,unsigned,RuntimeSpectralPencil *);
bool ShutterRecordedVolume_Evaluate(const ShutterStillRequest *,const ShutterExposurePlan *,
    unsigned,unsigned,RuntimeNative3DPreparedFrame *,RuntimeSpectralShutterFilm *,
    char[65],json_object **,char *,size_t);

#endif
