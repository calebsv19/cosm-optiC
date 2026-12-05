#pragma once
#include <stdbool.h>
#include <stddef.h>

/* Recorded collimated source strata share a physical origin in metres. */
bool SceneEditorRecordedLampPosition(double xyz[3]);
bool SceneEditorRecordedLampMove(int axis, double metres,
                                 unsigned long long revision, char *message,
                                 size_t size);
