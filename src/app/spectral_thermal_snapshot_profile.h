#ifndef SPECTRAL_THERMAL_SNAPSHOT_PROFILE_H
#define SPECTRAL_THERMAL_SNAPSHOT_PROFILE_H

static bool thermal_string_is(json_object *obj, const char *key, const char *expected) {
    json_object *value = json_object_object_get(obj, key);
    return json_object_is_type(value, json_type_string) &&
        (size_t)json_object_get_string_len(value) == strlen(expected) &&
        !strcmp(json_object_get_string(value), expected);
}

static bool accepted_thermal_source(json_object *obj, RuntimeSpectralAcceptedSource *source) {
    json_object *time = json_object_object_get(obj, "source_time_us");
    json_object *digest = json_object_object_get(obj, "checkpoint_sha256");
    if (!json_object_is_type(time, json_type_int) ||
        !json_object_is_type(digest, json_type_string) || json_object_get_string_len(digest) != 64)
        return false;
    const char *hex = json_object_get_string(digest);
    if (strspn(hex, "0123456789abcdef") != 64) return false;
    source->time_us = json_object_get_int64(time);
    if (source->time_us < 0 || source->time_us > INT64_C(9007199254740991)) return false;
    memcpy(source->checkpoint_sha256, hex, sizeof(source->checkpoint_sha256));
    return true;
}

static bool growth_grid_parse(json_object *obj, RuntimeSpectralSurfacePathConfig *p) {
    RuntimeSpectralGrowthSurface *grid = &p->growth;
    if (!ONLY(obj, "object_id", "emissivity", "origin_m", "cell_size_m", "width", "height",
              "source_time_us", "checkpoint_sha256", "temperature_provenance", "sampling", "nodes") ||
        !object_id(obj, "object_id", p->emission.object_id) ||
        !number(json_object_object_get(obj, "emissivity"), 0, 1, &p->emission.emissivity) ||
        !vector(json_object_object_get(obj, "origin_m"), &grid->origin_m) ||
        !number(json_object_object_get(obj, "cell_size_m"), .0001, 100, &grid->cell_size_m) ||
        !integer(obj, "width", 2, SPECTRAL_GROWTH_GRID_SIDE, &grid->width) ||
        !integer(obj, "height", 2, SPECTRAL_GROWTH_GRID_SIDE, &grid->height) ||
        !accepted_thermal_source(obj, &grid->source) ||
        !thermal_string_is(obj, "temperature_provenance", "authored_optical") ||
        !thermal_string_is(obj, "sampling", "node_centered_clipped_dual_area")) return false;

    json_object *nodes = json_object_object_get(obj, "nodes");
    size_t count = (size_t)grid->width * grid->height;
    if (!json_object_is_type(nodes, json_type_array) || json_object_array_length(nodes) != count)
        return false;
    for (size_t i = 0; i < count; ++i) {
        json_object *row = json_object_array_get_idx(nodes, i);
        RuntimeSpectralGrowthNode *node = &grid->nodes[i];
        if (!json_object_is_type(row, json_type_array) || json_object_array_length(row) != 5 ||
            !number(json_object_array_get_idx(row, 0), 0, 1, &node->fuel) ||
            !number(json_object_array_get_idx(row, 1), 0, 1, &node->burn) ||
            !number(json_object_array_get_idx(row, 2), 0, 1, &node->char_fraction) ||
            !number(json_object_array_get_idx(row, 3), 0, 1, &node->ash) ||
            !number(json_object_array_get_idx(row, 4), 250, 4000, &node->temperature_k)) return false;
    }
    return true;
}

static bool ember_sphere_parse(json_object *obj, RuntimeSpectralEmber *ember) {
    if (!ONLY(obj, "id", "center_m", "radius_m", "temperature_k", "emissivity", "lifecycle",
              "source_time_us", "checkpoint_sha256", "temperature_provenance") ||
        !object_id(obj, "id", ember->id) ||
        !vector(json_object_object_get(obj, "center_m"), &ember->center_m) ||
        !number(json_object_object_get(obj, "radius_m"), .000001, 1, &ember->radius_m) ||
        !number(json_object_object_get(obj, "temperature_k"), 250, 4000, &ember->temperature_k) ||
        !number(json_object_object_get(obj, "emissivity"), 0, 1, &ember->emissivity) ||
        !accepted_thermal_source(obj, &ember->source)) return false;
    ember->authored_temperature = thermal_string_is(obj, "temperature_provenance", "authored_optical");
    if (!ember->authored_temperature && !thermal_string_is(obj, "temperature_provenance", "particle_sim"))
        return false;
    ember->airborne = thermal_string_is(obj, "lifecycle", "airborne");
    ember->landed = thermal_string_is(obj, "lifecycle", "landed");
    return ember->airborne || ember->landed || thermal_string_is(obj, "lifecycle", "queued");
}

static bool surface_thermal_parse(json_object *q, RuntimeSpectralSurfacePathConfig *p, bool glass) {
    json_object *uniform = NULL, *grid = NULL, *ember = NULL;
    bool has_uniform = json_object_object_get_ex(q, "surface_emission_v1", &uniform);
    bool has_grid = json_object_object_get_ex(q, "growth_surface_v1", &grid);
    bool has_ember = json_object_object_get_ex(q, "ember_sphere_v1", &ember);
    if (!has_uniform && !has_grid && !has_ember) return true;
    if (!p->native_sources || p->medium || glass || (has_uniform && has_grid)) return false;
    if (has_uniform &&
        (!ONLY(uniform, "object_id", "temperature_k", "emissivity") ||
         !object_id(uniform, "object_id", p->emission.object_id) ||
         !number(json_object_object_get(uniform, "temperature_k"), 250, 4000,
                 &p->emission.temperature_k) ||
         !number(json_object_object_get(uniform, "emissivity"), 0, 1,
                 &p->emission.emissivity))) return false;
    return (!has_grid || growth_grid_parse(grid, p)) &&
           (!has_ember || ember_sphere_parse(ember, &p->ember));
}
#endif
