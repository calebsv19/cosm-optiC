/* Private to spectral_scene_profile.c. */
static bool read_face(json_object *o, SolarFace *f) {
    if (!json_object_is_type(o, json_type_object) ||
        !number(json_object_object_get(o, "vertex_mm"), 0, 1000, &f->z) ||
        !number(json_object_object_get(o, "clear_radius_mm"), 0, 100, &f->r))
        return false;
    json_object *a = NULL;
    if (json_object_object_get_ex(o, "sag_mm", &a))
        return ONLY(o, "vertex_mm", "clear_radius_mm", "sag_mm") && json_object_is_type(a, json_type_array) &&
               json_object_array_length(a) == 3 &&
               number(json_object_array_get_idx(a, 0), -100, 100, &f->a) &&
               number(json_object_array_get_idx(a, 1), -100, 100, &f->b) &&
               number(json_object_array_get_idx(a, 2), -100, 100, &f->c);
    return ONLY(o, "vertex_mm", "clear_radius_mm", "sphere_radius_mm") &&
           number(json_object_object_get(o, "sphere_radius_mm"), -1e6, 1e6, &f->sphere) && f->sphere != 0;
}
static bool read_prescription(json_object *o, SpectralPrescription *p) {
    if (!ONLY(o, "version", "stop_z_mm", "elements", "sensor_mm", "focus_nm") ||
        !json_object_is_type(json_object_object_get(o, "version"), json_type_int) ||
        json_object_get_int64(json_object_object_get(o, "version")) != 1 ||
        !number(json_object_object_get(o, "stop_z_mm"), -500, 0, &p->stop_z_mm))
        return false;
    json_object *nm;
    p->focus_nm = 0;
    if (json_object_object_get_ex(o, "focus_nm", &nm) && !number(nm, 450, 650, &p->focus_nm))
        return false;
    json_object *sensor;
    p->sensor_width_mm = p->sensor_height_mm = 0;
    if (json_object_object_get_ex(o, "sensor_mm", &sensor) &&
        (!json_object_is_type(sensor, json_type_array) || json_object_array_length(sensor) != 2 ||
         !number(json_object_array_get_idx(sensor, 0), 1, 200, &p->sensor_width_mm) ||
         !number(json_object_array_get_idx(sensor, 1), 1, 200, &p->sensor_height_mm)))
        return false;
    json_object *a = json_object_object_get(o, "elements");
    if (!json_object_is_type(a, json_type_array) || json_object_array_length(a) > SPECTRAL_LENS_ELEMENTS)
        return false;
    p->count = (int)json_object_array_length(a);
    for (int i = 0; i < p->count; i++) {
        json_object *row = json_object_array_get_idx(a, i);
        if (!ONLY(row, "ior_546", "dispersion_scale", "front", "back") ||
            !number(json_object_object_get(row, "ior_546"), 1.05, 3, &p->ior_546[i]) ||
            !number(json_object_object_get(row, "dispersion_scale"), 0, 5, &p->dispersion_scale[i]) ||
            !read_face(json_object_object_get(row, "front"), &p->faces[2 * i]) ||
            !read_face(json_object_object_get(row, "back"), &p->faces[2 * i + 1]))
            return false;
    }
    return true;
}

static bool lens_add(json_object *o, const char *key, json_object *v) {
    if (!v)
        return false;
    if ((key ? json_object_object_add(o, key, v) : json_object_array_add(o, v)) == 0)
        return true;
    json_object_put(v);
    return false;
}
static json_object *face_json(const SolarFace *f) {
    json_object *o = json_object_new_object();
    if (!o || !lens_add(o, "vertex_mm", json_object_new_double(f->z)) ||
        !lens_add(o, "clear_radius_mm", json_object_new_double(f->r)))
        goto fail;
    if (f->sphere) {
        if (!lens_add(o, "sphere_radius_mm", json_object_new_double(f->sphere)))
            goto fail;
    } else {
        json_object *a = json_object_new_array();
        if (!lens_add(o, "sag_mm", a) || !lens_add(a, NULL, json_object_new_double(f->a)) ||
            !lens_add(a, NULL, json_object_new_double(f->b)) ||
            !lens_add(a, NULL, json_object_new_double(f->c)))
            goto fail;
    }
    return o;
fail:
    json_object_put(o);
    return NULL;
}
static json_object *prescription_json(const SpectralPrescription *p) {
    json_object *o = json_object_new_object();
    if (!o || !lens_add(o, "version", json_object_new_int(1)) ||
        !lens_add(o, "stop_z_mm", json_object_new_double(p->stop_z_mm)))
        goto fail;
    json_object *a = json_object_new_array();
    if (!lens_add(o, "elements", a))
        goto fail;
    if (p->focus_nm && !lens_add(o, "focus_nm", json_object_new_double(p->focus_nm)))
        goto fail;
    if (p->sensor_width_mm) {
        json_object *sensor = json_object_new_array();
        if (!lens_add(o, "sensor_mm", sensor) ||
            !lens_add(sensor, NULL, json_object_new_double(p->sensor_width_mm)) ||
            !lens_add(sensor, NULL, json_object_new_double(p->sensor_height_mm)))
            goto fail;
    }
    for (int i = 0; i < p->count; i++) {
        json_object *row = json_object_new_object();
        if (!lens_add(a, NULL, row) || !lens_add(row, "ior_546", json_object_new_double(p->ior_546[i])) ||
            !lens_add(row, "dispersion_scale", json_object_new_double(p->dispersion_scale[i])) ||
            !lens_add(row, "front", face_json(&p->faces[2 * i])) ||
            !lens_add(row, "back", face_json(&p->faces[2 * i + 1])))
            goto fail;
    }
    return o;
fail:
    json_object_put(o);
    return NULL;
}
