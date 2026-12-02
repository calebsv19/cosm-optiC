#ifndef SPECTRAL_THERMAL_VOLUME_PROFILE_H
#define SPECTRAL_THERMAL_VOLUME_PROFILE_H

static bool visible_gas_emission_parse(json_object *obj, RuntimeSpectralReactingOptics *r) {
    RuntimeSpectralCurve *spectrum = &r->visible_gas_spectrum;
    if (!ONLY(obj, "visible_fraction", "spectrum_id", "relative_spectrum") ||
        !number(json_object_object_get(obj, "visible_fraction"), 0, 1, &r->visible_gas_fraction) ||
        !object_id(obj, "spectrum_id", r->visible_gas_spectrum_id) ||
        !bounded_curve(json_object_object_get(obj, "relative_spectrum"), spectrum) ||
        (r->visible_gas_fraction > 0 && r->reaction_emission_m2_per_w > 0))
        return false;

    double integral = 0;
    for (int i = 1; i < spectrum->count; ++i)
        integral += .5 * (spectrum->points[i][1] + spectrum->points[i - 1][1]) *
            (spectrum->points[i][0] - spectrum->points[i - 1][0]);
    if (!(integral > 0) || !isfinite(1 / integral)) return false;
    for (int i = 0; i < spectrum->count; ++i)
        spectrum->points[i][1] /= integral;
    return true;
}

static bool reacting_optics_parse(json_object *obj, RuntimeSpectralReactingOptics *r) {
    if (!ONLY(obj, "reaction_emission_m2_per_w", "soot_mass_absorption_m2_per_kg",
              "smoke_mass_extinction_m2_per_kg", "smoke_single_scatter_albedo", "visible_gas_emission_v1") ||
        !number(json_object_object_get(obj,"reaction_emission_m2_per_w"),0,1,
                &r->reaction_emission_m2_per_w) ||
        !number(json_object_object_get(obj,"soot_mass_absorption_m2_per_kg"),0,1e6,
                &r->soot_mass_absorption_m2_per_kg) ||
        !number(json_object_object_get(obj,"smoke_mass_extinction_m2_per_kg"),0,1e6,
                &r->smoke_mass_extinction_m2_per_kg) ||
        !number(json_object_object_get(obj,"smoke_single_scatter_albedo"),0,1,
                &r->smoke_single_scatter_albedo)) return false;
    r->enabled=true;
    json_object *gas = NULL;
    return !json_object_object_get_ex(obj, "visible_gas_emission_v1", &gas) ||
        visible_gas_emission_parse(gas, r);
}

static bool thermal_volume_cell_parse(json_object *row, RuntimeSpectralThermalVolume *volume,
                                      RuntimeSpectralThermalCell *cell) {
    if (!json_object_is_type(row,json_type_array) || json_object_array_length(row)!=5)
        return false;
    json_object *solid=json_object_array_get_idx(row,4);
    if (!json_object_is_type(solid,json_type_boolean)) return false;

    double a,b,c,kelvin;
    RuntimeSpectralReactingOptics *r=&volume->reacting_optics;
    if (!number(json_object_array_get_idx(row,0),0,r->enabled?1e9:10000,&a) ||
        !number(json_object_array_get_idx(row,1),0,r->enabled?10:10000,&b) ||
        !number(json_object_array_get_idx(row,2),0,r->enabled?10:10000,&c) ||
        !number(json_object_array_get_idx(row,3),250,4000,&kelvin)) return false;
    const double fields[] = {a, b, c, kelvin};
    if (!RuntimeSpectralThermalVolume_ProjectCell(r, fields, json_object_get_boolean(solid), cell))
        return false;
    RuntimeSpectralThermalVolume_CountCell(volume, fields, cell);
    return true;
}

static bool thermal_volume_asset_parse(json_object *asset, const char *dir,
                                       RuntimeSpectralThermalVolume *volume) {
    const char *path = NULL, *sha = NULL;
    char root[PATH_MAX];
    if (!ONLY(asset, "path", "sha256", "encoding") ||
        !thermal_string_is(asset, "encoding", "f32le_fields_u32le_mask_v1") ||
        !RayTracingJsonGetString(asset, "path", &path) ||
        !path[0] || path[0] == '/' || strchr(path, '\\') || strchr(path, ':') ||
        strlen(path) != (size_t)json_object_get_string_len(json_object_object_get(asset, "path")) ||
        !RayTracingJsonGetString(asset, "sha256", &sha) ||
        json_object_get_string_len(json_object_object_get(asset, "sha256")) != 64 ||
        !ray_tracing_sha256_is_valid_hex(sha) || strspn(sha, "0123456789abcdef") != 64 ||
        !realpath(dir, root) ||
        !RayTracingResolveExistingRequestPath(dir, path, volume->asset_path, sizeof(volume->asset_path)))
        return false;

    size_t length = strlen(root);
    if (strncmp(root, volume->asset_path, length) ||
        (length > 1 && volume->asset_path[length] != '/'))
        return false;
    memcpy(volume->asset_sha256, sha, sizeof(volume->asset_sha256));
    return RuntimeSpectralThermalVolume_ReadAsset(volume, volume, NULL);
}

static bool thermal_volume_parse(json_object *path, const char *dir,
                                 RuntimeSpectralSurfacePathConfig *p, bool glass) {
    json_object *grid = NULL;
    if (!json_object_object_get_ex(path, "thermal_volume_v1", &grid)) return true;
    RuntimeSpectralThermalVolume *volume = &p->thermal_volume;
    json_object *asset = NULL;
    const bool external = json_object_object_get_ex(grid, "cells_asset_v1", &asset);
    if (p->medium || glass || !p->native_sources || p->medium_split_first ||
        p->volume_light_mis || p->volume_light_only || p->volume_rectangle_mis ||
        !ONLY(grid,"id","bounds_min_m","bounds_max_m","dimensions","sampling","temperature_provenance",
              "g","cells","cells_asset_v1","source_time_us","checkpoint_sha256","reacting_optics_v1") ||
        !object_id(grid,"id",volume->id) || !strcmp(volume->id,p->ember.id) ||
        !vector(json_object_object_get(grid,"bounds_min_m"),&volume->lower) ||
        !vector(json_object_object_get(grid,"bounds_max_m"),&volume->upper) ||
        !number(json_object_object_get(grid,"g"),-.95,.95,&volume->g)) return false;

    volume->interpolate_cells = thermal_string_is(grid,"sampling","cell_centered_trilinear");
    if (!volume->interpolate_cells && !thermal_string_is(grid,"sampling","cell_centered_constant"))
        return false;

    if (thermal_string_is(grid,"temperature_provenance","physics_sim")) {
        if (!accepted_thermal_source(grid,&volume->source)) return false;
    } else if (!thermal_string_is(grid,"temperature_provenance","authored_optical") ||
               json_object_object_get_ex(grid,"source_time_us",NULL) ||
               json_object_object_get_ex(grid,"checkpoint_sha256",NULL)) {
        return false;
    }

    json_object *optics=NULL;
    if (json_object_object_get_ex(grid,"reacting_optics_v1",&optics) &&
        !reacting_optics_parse(optics,&volume->reacting_optics)) return false;

    json_object *dimensions = json_object_object_get(grid,"dimensions");
    if (!json_object_is_type(dimensions,json_type_array) ||
        json_object_array_length(dimensions)!=3) return false;
    Vec3 extent = vec3_sub(volume->upper,volume->lower);
    double sides[] = {extent.x,extent.y,extent.z};
    const int limit = external ? SPECTRAL_THERMAL_VOLUME_ASSET_SIDE : SPECTRAL_THERMAL_VOLUME_SIDE;
    size_t count=1;
    for (int axis=0;axis<3;++axis) {
        json_object *dim = json_object_array_get_idx(dimensions,axis);
        if (!json_object_is_type(dim,json_type_int)) return false;
        int64_t n = json_object_get_int64(dim);
        if (n<1 || n>limit ||
            sides[axis]<.0001*(double)n || sides[axis]>100) return false;
        volume->dimensions[axis]=(int)n;
        count*=(size_t)n;
    }

    if (external)
        return !json_object_object_get_ex(grid, "cells", NULL) && thermal_volume_asset_parse(asset, dir, volume);

    json_object *cells = json_object_object_get(grid,"cells");
    if (!json_object_is_type(cells,json_type_array) || json_object_array_length(cells)!=count)
        return false;
    for (size_t i=0;i<count;++i)
        if (!thermal_volume_cell_parse(json_object_array_get_idx(cells,i),volume,&volume->cells[i]))
            return false;
    return true;
}
#endif
