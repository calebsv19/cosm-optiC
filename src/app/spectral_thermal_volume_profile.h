#ifndef SPECTRAL_THERMAL_VOLUME_PROFILE_H
#define SPECTRAL_THERMAL_VOLUME_PROFILE_H

static bool thermal_volume_parse(json_object *path, RuntimeSpectralSurfacePathConfig *p, bool glass) {
    json_object *grid = NULL;
    if (!json_object_object_get_ex(path, "thermal_volume_v1", &grid)) return true;
    RuntimeSpectralThermalVolume *volume = &p->thermal_volume;
    if (p->medium || glass || !p->native_sources || p->medium_split_first ||
        p->volume_light_mis || p->volume_light_only || p->volume_rectangle_mis ||
        !ONLY(grid,"id","bounds_min_m","bounds_max_m","dimensions","sampling","temperature_provenance",
              "g","cells") ||
        !object_id(grid,"id",volume->id) || !strcmp(volume->id,p->ember.id) ||
        !thermal_string_is(grid,"sampling","cell_centered_constant") ||
        !thermal_string_is(grid,"temperature_provenance","authored_optical") ||
        !vector(json_object_object_get(grid,"bounds_min_m"),&volume->lower) ||
        !vector(json_object_object_get(grid,"bounds_max_m"),&volume->upper) ||
        !number(json_object_object_get(grid,"g"),-.95,.95,&volume->g)) return false;

    json_object *dimensions = json_object_object_get(grid,"dimensions");
    if (!json_object_is_type(dimensions,json_type_array) ||
        json_object_array_length(dimensions)!=3) return false;
    Vec3 extent = vec3_sub(volume->upper,volume->lower);
    double sides[] = {extent.x,extent.y,extent.z};
    size_t count=1;
    for (int axis=0;axis<3;++axis) {
        json_object *dim = json_object_array_get_idx(dimensions,axis);
        if (!json_object_is_type(dim,json_type_int)) return false;
        int64_t n = json_object_get_int64(dim);
        if (n<1 || n>SPECTRAL_THERMAL_VOLUME_SIDE ||
            sides[axis]<.0001*(double)n || sides[axis]>100) return false;
        volume->dimensions[axis]=(int)n;
        count*=(size_t)n;
    }

    json_object *cells = json_object_object_get(grid,"cells");
    if (!json_object_is_type(cells,json_type_array) || json_object_array_length(cells)!=count)
        return false;
    for (size_t i=0;i<count;++i) {
        json_object *row = json_object_array_get_idx(cells,i);
        double absorption, scattering, emission, kelvin;
        if (!json_object_is_type(row,json_type_array) || json_object_array_length(row)!=5 ||
            !number(json_object_array_get_idx(row,0),0,10000,&absorption) ||
            !number(json_object_array_get_idx(row,1),0,10000,&scattering) ||
            !number(json_object_array_get_idx(row,2),0,10000,&emission) ||
            !number(json_object_array_get_idx(row,3),250,4000,&kelvin)) return false;
        json_object *solid = json_object_array_get_idx(row,4);
        if (!json_object_is_type(solid,json_type_boolean)) return false;
        if (json_object_get_boolean(solid)) {
            if (absorption || scattering || emission) return false;
            ++volume->masked_cells;
            continue;
        }
        RuntimeSpectralThermalCell *cell=&volume->cells[i];
        *cell=(RuntimeSpectralThermalCell){(float)absorption,(float)scattering,(float)emission,(float)kelvin};
        if ((absorption>0 && !cell->absorption_per_m) ||
            (scattering>0 && !cell->scattering_per_m) ||
            (emission>0 && !cell->emission_per_m)) return false;
        volume->scatters |= cell->scattering_per_m>0;
        volume->emitting_cells += cell->emission_per_m>0;
    }
    return true;
}
#endif
