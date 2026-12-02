#ifndef OPTIC_TEST_SEMANTIC_EQUALITY_H
#define OPTIC_TEST_SEMANTIC_EQUALITY_H

#include <string.h>
#include "animation/timeline_track.h"
#include "render/runtime_specular_bsdf_3d.h"

/* Exact scalar representations retain the original signed-zero/bit checks,
 * without reading padding between members or inactive union storage. */
static inline bool test_double_exact(double a, double b) {
    return memcmp(&a, &b, sizeof(a)) == 0;
}

static inline bool test_specular_sample_equal(
    const RuntimeSpecularBSDF3DSample* a,
    const RuntimeSpecularBSDF3DSample* b) {
    return a->valid == b->valid &&
        test_double_exact(a->direction.x, b->direction.x) &&
        test_double_exact(a->direction.y, b->direction.y) &&
        test_double_exact(a->direction.z, b->direction.z) &&
        test_double_exact(a->pdf, b->pdf) &&
        test_double_exact(a->cosTheta, b->cosTheta) &&
        test_double_exact(a->throughputR, b->throughputR) &&
        test_double_exact(a->throughputG, b->throughputG) &&
        test_double_exact(a->throughputB, b->throughputB);
}

static inline bool test_timeline_value_equal(
    const TimelineValue* a, const TimelineValue* b) {
    if (a->type != b->type) return false;
    switch (a->type) {
        case TIMELINE_VALUE_NONE: return true;
        case TIMELINE_VALUE_SCALAR:
            return test_double_exact(a->as.scalar, b->as.scalar);
        case TIMELINE_VALUE_VEC3:
            return test_double_exact(a->as.vec3.x, b->as.vec3.x) &&
                test_double_exact(a->as.vec3.y, b->as.vec3.y) &&
                test_double_exact(a->as.vec3.z, b->as.vec3.z);
        default: return false; /* Reserved/invalid values are not equal fixtures. */
    }
}

static inline bool test_timeline_track_equal(
    const TimelineTrack* a, const TimelineTrack* b) {
    if (memcmp(a->track_id, b->track_id, sizeof(a->track_id)) ||
        memcmp(a->target_id, b->target_id, sizeof(a->target_id)) ||
        memcmp(a->property_id, b->property_id, sizeof(a->property_id)) ||
        a->value_type != b->value_type || a->unit != b->unit ||
        a->source != b->source || a->enabled != b->enabled ||
        a->key_count != b->key_count ||
        a->key_count > TIMELINE_TRACK_KEY_CAPACITY) return false;
    for (size_t i = 0; i < a->key_count; ++i) {
        const TimelineKeyframe* x = &a->keys[i];
        const TimelineKeyframe* y = &b->keys[i];
        if (x->frame != y->frame ||
            !test_timeline_value_equal(&x->value, &y->value) ||
            x->interpolation_to_next != y->interpolation_to_next ||
            x->tangent_mode != y->tangent_mode ||
            !test_double_exact(x->incoming_frame_offset, y->incoming_frame_offset) ||
            !test_double_exact(x->incoming_value_offset, y->incoming_value_offset) ||
            !test_double_exact(x->outgoing_frame_offset, y->outgoing_frame_offset) ||
            !test_double_exact(x->outgoing_value_offset, y->outgoing_value_offset))
            return false;
    }
    return true;
}
#endif
