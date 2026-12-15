#ifndef RUNTIME_STUDIO_ENVIRONMENT_H
#define RUNTIME_STUDIO_ENVIRONMENT_H
#include "math/vec3.h"
#include <stdbool.h>

#define RUNTIME_STUDIO_CARD_LIMIT 8

typedef enum {
    STUDIO_SHADOW_DEFAULT,
    STUDIO_SHADOW_STABLE_DISK,
    STUDIO_SHADOW_STABLE_CHORD
} RuntimeStudioShadowMode;

typedef struct {
    Vec3 axis, horizontal, vertical, radiance;
    double feather;
    bool ellipse;
} RuntimeStudioCard;

typedef struct {
    bool enabled;
    Vec3 lower, upper, receiver;
    double reflection, transmission;
    int count;
    RuntimeStudioCard cards[RUNTIME_STUDIO_CARD_LIMIT];
} RuntimeStudioEnvironment;
#endif
