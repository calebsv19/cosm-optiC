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

static bool residue_rgb(json_object *obj, const char *key, Vec3 *value) {
    return vector(json_object_object_get(obj, key), value) &&
           value->x >= 0 && value->x <= 1 && value->y >= 0 && value->y <= 1 &&
           value->z >= 0 && value->z <= 1;
}

static bool residue_palette_parse(json_object *obj, RuntimeSpectralGrowthMaterialResponse *r) {
    if (!ONLY(obj, "warm_rgb", "char_rgb", "ash_rgb", "heating_start_k", "heating_full_k") ||
        !residue_rgb(obj, "warm_rgb", &r->warm_rgb) ||
        !residue_rgb(obj, "char_rgb", &r->char_rgb) ||
        !residue_rgb(obj, "ash_rgb", &r->ash_rgb) ||
        !number(json_object_object_get(obj, "heating_start_k"), 250, 4000, &r->heating_start_k) ||
        !number(json_object_object_get(obj, "heating_full_k"), 250, 4000, &r->heating_full_k) ||
        r->heating_full_k <= r->heating_start_k) return false;
    r->residue_palette = true;
    return true;
}

static bool growth_grid_parse(json_object *obj, RuntimeSpectralSurfaceEmission *emission,
                              RuntimeSpectralGrowthSurface *grid) {
    grid->bilinear = thermal_string_is(obj, "sampling", "node_centered_bilinear");
    grid->solid_model_temperature = thermal_string_is(obj, "temperature_provenance", "thermal_solid_model");
    if (!ONLY(obj, "object_id", "emissivity", "origin_m", "cell_size_m", "width", "height",
              "source_time_us", "checkpoint_sha256", "temperature_provenance", "sampling", "nodes",
              "material_response_v1") ||
        !object_id(obj, "object_id", emission->object_id) ||
        !number(json_object_object_get(obj, "emissivity"), 0, 1, &emission->emissivity) ||
        !vector(json_object_object_get(obj, "origin_m"), &grid->origin_m) ||
        !number(json_object_object_get(obj, "cell_size_m"), .0001, 100, &grid->cell_size_m) ||
        !integer(obj, "width", 2, SPECTRAL_GROWTH_GRID_SIDE, &grid->width) ||
        !integer(obj, "height", 2, SPECTRAL_GROWTH_GRID_SIDE, &grid->height) ||
        !accepted_thermal_source(obj, &grid->source) ||
        (!grid->solid_model_temperature &&
         !thermal_string_is(obj, "temperature_provenance", "authored_optical")) ||
        (!grid->bilinear && !thermal_string_is(obj, "sampling", "node_centered_clipped_dual_area"))) return false;

    json_object *material = NULL;
    if (json_object_object_get_ex(obj, "material_response_v1", &material)) {
        RuntimeSpectralGrowthMaterialResponse *response = &grid->material_response;
        if (!ONLY(material, "fuel_reflectance_scale", "char_reflectance_scale",
                  "ash_reflectance_scale", "ash_emission_scale", "residue_palette_v1") ||
            !number(json_object_object_get(material, "fuel_reflectance_scale"), 0, 1,
                    &response->fuel_reflectance_scale) ||
            !number(json_object_object_get(material, "char_reflectance_scale"), 0, 1,
                    &response->char_reflectance_scale) ||
            !number(json_object_object_get(material, "ash_reflectance_scale"), 0, 1,
                    &response->ash_reflectance_scale) ||
            !number(json_object_object_get(material, "ash_emission_scale"), 0, 1,
                    &response->ash_emission_scale)) return false;
        json_object *palette = NULL;
        if (json_object_object_get_ex(material, "residue_palette_v1", &palette) &&
            !residue_palette_parse(palette, response)) return false;
        response->enabled = true;
    }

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
    json_object *uniform = NULL, *grid = NULL, *grids = NULL, *ember = NULL;
    bool has_uniform = json_object_object_get_ex(q, "surface_emission_v1", &uniform);
    bool has_grid = json_object_object_get_ex(q, "growth_surface_v1", &grid);
    bool has_ember = json_object_object_get_ex(q, "ember_sphere_v1", &ember);
    bool has_grids = json_object_object_get_ex(q, "growth_surfaces_v1", &grids);
    int forms = has_uniform + has_grid + has_grids;
    if (!forms && !has_ember) return true;
    if (p->medium || forms > 1) return false;
    if ((glass || !p->native_sources) && (!has_uniform || has_ember || p->sky)) return false;
    RuntimeSpectralSurfaceEmission *emission = &p->emission[0];
    if (has_uniform &&
        (!ONLY(uniform, "object_id", "temperature_k", "emissivity", "two_sided") ||
         !object_id(uniform, "object_id", emission->object_id) ||
         !number(json_object_object_get(uniform, "temperature_k"), 250, 4000,
                 &emission->temperature_k) ||
         !number(json_object_object_get(uniform, "emissivity"), 0, 1,
                 &emission->emissivity))) return false;
    json_object *sides=NULL;
    if (has_uniform && json_object_object_get_ex(uniform,"two_sided",&sides)) {
        if (!json_object_is_type(sides,json_type_boolean)) return false;
        emission->two_sided=json_object_get_boolean(sides);
    }
    if (has_grid && !growth_grid_parse(grid, emission, &p->growth[0])) return false;
    p->thermal_plane_count = has_uniform || has_grid;
    if (has_grids) {
        if (!json_object_is_type(grids, json_type_array)) return false;
        size_t count = json_object_array_length(grids);
        if (!count || count > SPECTRAL_THERMAL_PLANES) return false;
        for (size_t i = 0; i < count; ++i) {
            if (!growth_grid_parse(json_object_array_get_idx(grids, i), &p->emission[i],
                                   &p->growth[i])) return false;
            for (size_t j = 0; j < i; ++j)
                if (!strcmp(p->emission[i].object_id, p->emission[j].object_id)) return false;
        }
        p->thermal_plane_count = (int)count;
    }
    return !has_ember || ember_sphere_parse(ember, &p->ember);
}
#endif
