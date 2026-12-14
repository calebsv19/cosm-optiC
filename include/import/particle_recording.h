#ifndef OPTIC_PARTICLE_RECORDING_H
#define OPTIC_PARTICLE_RECORDING_H

#include "animation/sequence_clock.h"
#include "render/runtime_thin_layer.h"
#include "render/runtime_powder_spectrum.h"
#include <json-c/json.h>

json_object *ParticleRecordingBinding(json_object *scene);
bool ParticleRecordingValidate(json_object *scene, const char *path,
                               char *message, size_t size);
void ParticleRecordingSet(json_object *binding);
json_object *ParticleRecordingActive(void);
int ParticleRecordingIndex(json_object *binding, SequenceTime time);
json_object *ParticleRecordingSample(json_object *binding, SequenceTime time);
bool ParticleRecordingApplyWithPowder(const SequenceEvaluation *at, const char *scene_path,
                                      RuntimeSpectralPencil *profile, RuntimeSpectralCoating **owned_coating,
                                      RuntimePowderSpectrum *spectrum, bool *fluid_support, RuntimeThinLayer **layer,
                                      char *message, size_t size);
bool ParticleRecordingApply(const SequenceEvaluation *at,
                            const char *scene_path,
                            RuntimeSpectralPencil *profile, RuntimeSpectralCoating **owned_coating,
                            char *message,
                            size_t size);
#endif
