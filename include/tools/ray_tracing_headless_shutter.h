#ifndef RAY_TRACING_HEADLESS_SHUTTER_H
#define RAY_TRACING_HEADLESS_SHUTTER_H

#include <stdbool.h>

int RayTracingHeadlessShutter_Run(const char *request_path, const char *executable,
                                 bool render);

#endif
