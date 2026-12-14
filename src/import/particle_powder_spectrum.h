#ifndef IMPORT_PARTICLE_POWDER_SPECTRUM_H
#define IMPORT_PARTICLE_POWDER_SPECTRUM_H

#include "render/runtime_powder_spectrum.h"
#include <json-c/json.h>
#include <math.h>

static inline bool PowderCurveDecode(json_object *pairs, RuntimeSpectralCurve *curve) {
    if (!json_object_is_type(pairs, json_type_array)) return false;
    size_t count = json_object_array_length(pairs);
    if (count < 2 || count > SPECTRAL_MAP_KNOTS) return false;
    for (size_t i = 0; i < count; ++i) {
        json_object *pair = json_object_array_get_idx(pairs, i);
        if (!json_object_is_type(pair, json_type_array) || json_object_array_length(pair) != 2)
            return false;
        for (size_t j = 0; j < 2; ++j) {
            json_object *value = json_object_array_get_idx(pair, j);
            if (!json_object_is_type(value, json_type_int) && !json_object_is_type(value, json_type_double))
                return false;
            double x = json_object_get_double(value);
            if (!isfinite(x) || x < 0 || x > 1e12) return false;
            curve->points[i][j] = x;
        }
        if (i && curve->points[i][0] <= curve->points[i-1][0]) return false;
    }
    curve->count = (int)count;
    return curve->points[0][0] == 380 && curve->points[count-1][0] == 780;
}

static inline bool PowderSpectrumDecode(json_object *map, RuntimePowderSpectrum *out) {
    json_object *spectrum = NULL;
    RuntimePowderSpectrum decoded = {0};
    if (json_object_object_get_ex(map, "spectrum_v1", &spectrum)) {
        if (!out || !json_object_is_type(spectrum, json_type_object) ||
            json_object_object_length(spectrum) != 2 ||
            !PowderCurveDecode(json_object_object_get(spectrum, "sigma_a_per_m"), &decoded.absorption) ||
            !PowderCurveDecode(json_object_object_get(spectrum, "sigma_s_per_m"), &decoded.scattering))
            return false;
        decoded.independent = true;
    }
    if (out) *out = decoded;
    return true;
}

#endif
