/* Included by the spectral parser to share its strict typed field helpers. */
#include "render/runtime_principled_bsdf_3d.h"
#include "render/runtime_surface_views.h"
#include "render/runtime_spectral_surface_path_budget.h"

static bool surface_opaque_dielectric_parse(json_object *row, RuntimeSpectralPathMaterial *mat) {
    json_object *ior = NULL, *f0 = NULL;
    bool has_ior = json_object_object_get_ex(row, "ior", &ior);
    bool has_f0 = json_object_object_get_ex(row, "f0", &f0);
    if (has_ior == has_f0 || !ONLY(row, "object_id", "model", "ior", "f0")) return false;
    if (has_ior) {
        double eta;
        if (!number(ior, 1, 4, &eta)) return false;
        mat->dielectric_f0 = RuntimePrincipledBSDF3D_DielectricF0FromIor(eta);
    } else if (!number(f0, 0, 1, &mat->dielectric_f0)) return false;
    mat->opaque_dielectric = true;
    return true;
}
static bool surface_glass_parse(json_object *m, RuntimeSpectralPencil *out) {
    const char *model = "schott_n_bk7";
    if (out->glass_count >= SPECTRAL_PATH_MATERIALS) return false;
    RuntimeSpectralGlass *g = &out->glasses[out->glass_count];
    json_object *curve = NULL;
    if (!ONLY(m, "object_id", "model", "glass", "ior", "ior_450_546_650", "reflection_reduction", "absorption_per_m", "absorption_450_550_650_per_m") ||
        !object_id(m, "object_id", g->id) ||
        (json_object_object_get_ex(m, "glass", NULL) && !RayTracingJsonGetString(m, "glass", &model)))
        return false;
    for (int i=0; i<out->glass_count; ++i)
        if (!strcmp(g->id, out->glasses[i].id)) return false;
    if (json_object_object_get_ex(m, "absorption_450_550_650_per_m", &curve)) {
        if (json_object_object_get_ex(m, "absorption_per_m", NULL) ||
            !json_object_is_type(curve,json_type_array) || json_object_array_length(curve)!=3) return false;
        for (int i=0;i<3;++i)
            if (!number(json_object_array_get_idx(curve,i),0,10000,&g->extinction[i])) return false;
        g->tinted=true;
    } else if (json_object_object_get_ex(m,"absorption_per_m",NULL) &&
               !number(json_object_object_get(m,"absorption_per_m"),0,10000,&g->absorption)) return false;
    g->bk7 = !strcmp(model, "schott_n_bk7");
    if (json_object_object_get_ex(m,"reflection_reduction",NULL) &&
        !number(json_object_object_get(m,"reflection_reduction"),0,1,&g->reflection_reduction)) return false;
    if (json_object_object_get_ex(m,"ior_450_546_650",&curve)) {
        if (strcmp(model,"sampled") || json_object_object_get_ex(m,"ior",NULL) ||
            !json_object_is_type(curve,json_type_array) || json_object_array_length(curve)!=3) return false;
        for (int i=0;i<3;i++)
            if (!number(json_object_array_get_idx(curve,i),1.0001,3,&g->ior_samples[i])) return false;
        g->sampled_ior=true;
        g->ior=g->ior_samples[1];
    } else if (g->bk7) {
        if (json_object_object_get_ex(m,"ior",NULL)) return false;
    } else if (strcmp(model,"constant") || !number(json_object_object_get(m,"ior"),1.0001,3,&g->ior))
        return false;
    if (out->glass_count == 0) {
        /* Preserve the single-object map and calibration interface. */
        strcpy(out->glass_id,g->id);
        out->use_n_bk7=g->bk7;
        out->constant_ior=g->ior;
        out->surface_path.caustic_absorption=g->absorption;
    }
    ++out->glass_count;
    return true;
}

static bool surface_sampling_choice(json_object *options,const char *key,
                                    const char *base,const char *enhanced,bool *enabled) {
    json_object *value=NULL;
    if (!json_object_object_get_ex(options,key,&value)) return true;
    if (!json_object_is_type(value,json_type_string)) return false;
    const char *s=json_object_get_string(value);
    if (strlen(s)!=(size_t)json_object_get_string_len(value)) return false;
    if (!strcmp(s,enhanced)) {*enabled=true;return true;}
    if (!strcmp(s,base)) {*enabled=false;return true;}
    return false;
}

static bool surface_wavelength_choice(json_object *options,RuntimeSpectralSurfacePathConfig *p) {
    json_object *value=NULL;
    const char paired[]="paired_observer_v1";
    p->paired_sampling=false;
    if (json_object_object_get_ex(options,"wavelength_sampler",&value) &&
        json_object_is_type(value,json_type_string) &&
        json_object_get_string_len(value)==(int)sizeof(paired)-1 &&
        !strcmp(json_object_get_string(value),paired)) {
        p->paired_sampling=p->observer_sampling=true;
        return true;
    }
    return surface_sampling_choice(options,"wavelength_sampler","shifted_source_cdf_v1",
                                   "observer_cdf_v1",&p->observer_sampling);
}

static bool surface_volume_direction_choice(json_object *options,RuntimeSpectralSurfacePathConfig *p) {
    json_object *v=NULL;
    p->volume_rectangle_mis=false;
    if(json_object_object_get_ex(options,"volume_direction_sampling",&v) &&
       json_object_is_type(v,json_type_string) && json_object_get_string_len(v)==13 &&
       !strcmp(json_object_get_string(v),"rectangle_mis")) {
        p->volume_rectangle_mis=true;p->volume_light_mis=false;p->volume_light_only=false;return true;
    }
    if(json_object_object_get_ex(options,"volume_direction_sampling",&v) &&
       json_object_is_type(v,json_type_string) && json_object_get_string_len(v)==10 &&
       !strcmp(json_object_get_string(v),"light_only")) {
        p->volume_light_only=true;p->volume_light_mis=false;return true;
    }
    p->volume_light_only=false;
    return surface_sampling_choice(options,"volume_direction_sampling","phase","light_mis",&p->volume_light_mis);
}

static bool surface_lens_parse(json_object *options, RuntimeSpectralSurfacePathConfig *path) {
    json_object *object = NULL;
    if (!json_object_object_get_ex(options, "camera_lens", &object)) return true;
    RuntimeSpectralCameraLens lens;
    if (!RuntimeSpectralCameraLens_Parse(object, &lens)) return false;
    path->lens_focus_distance_m = lens.focus_distance_m;
    path->lens_aperture_diameter_m = lens.aperture_diameter_m;
    path->lens_model = lens.model;
    path->lens_definition = lens.definition;
    return true;
}

static bool surface_fresnel_choice(json_object *options,RuntimeSpectralSurfacePathConfig *p) {
    json_object *v=NULL;
    if(!json_object_object_get_ex(options,"camera_fresnel",&v))return true;
    if(json_object_is_type(v,json_type_string) && json_object_get_string_len(v)==13 &&
       !strcmp(json_object_get_string(v),"split_bounded")) {
        p->glass_split_first=p->glass_split_bounded=true;return true;
    }
    if(json_object_is_type(v,json_type_string) && json_object_get_string_len(v)==17 &&
       !strcmp(json_object_get_string(v),"split_camera_exit")) {
        p->glass_split_first=p->glass_split_camera_exit=true;return true;
    }
    return surface_sampling_choice(options,"camera_fresnel","roulette","split_first",&p->glass_split_first);
}
static bool subject_panels(json_object *options, RuntimeSpectralSurfacePathConfig *p) {
    json_object *list=NULL;
    if (!json_object_object_get_ex(options,"subject_panels",&list)) return true;
    if (!(p->subject_half_slope>0) || !json_object_is_type(list,json_type_array) ||
        !json_object_array_length(list) || json_object_array_length(list)>2) return false;
    p->panel_count=(int)json_object_array_length(list);
    for (int i=0;i<p->panel_count;++i) {
        RuntimeSubjectPanel *a=p->panels+i;
        json_object *obj=json_object_array_get_idx(list,i);
        if (!json_object_is_type(obj,json_type_object) ||
            !ONLY(obj,"origin_m","axis_u","axis_v","width_m","height_m","radiance_450_550_650") ||
            !vector(json_object_object_get(obj,"origin_m"),&a->origin) ||
            !vector(json_object_object_get(obj,"axis_u"),&a->axis_u) ||
            !vector(json_object_object_get(obj,"axis_v"),&a->axis_v) ||
            !number(json_object_object_get(obj,"width_m"),.0001,100,&a->width) ||
            !number(json_object_object_get(obj,"height_m"),.0001,100,&a->height) ||
            !(vec3_length(a->axis_u)>1e-9 && vec3_length(a->axis_v)>1e-9)) return false;
        a->axis_u=vec3_normalize(a->axis_u);
        a->axis_v=vec3_normalize(a->axis_v);
        if (!(fabs(vec3_dot(a->axis_u,a->axis_v))<=1e-8)) return false;
        a->normal=vec3_cross(a->axis_u,a->axis_v);
        json_object *g=json_object_object_get(obj,"radiance_450_550_650");
        if (!json_object_is_type(g,json_type_array) || json_object_array_length(g)!=3) return false;
        for (int j=0;j<3;j++)
            if (!number(json_object_array_get_idx(g,j),0,10,a->gain+j)) return false;
    }
    return true;
}

static bool surface_caustics_parse(json_object *q, RuntimeSpectralPencil *out) {
    RuntimeSpectralSurfacePathConfig *p = &out->surface_path;
    json_object *options = NULL;
    bool has_options = json_object_object_get_ex(q, "caustics", &options);
    if (!out->glass_id[0]) return !has_options;
    if (p->sky && !p->disk_count) return false;
    /* Mixed emitters use path continuation for dielectric paths. The photon
     * map owns paths from a single explicitly configured area light. */
    bool mixed=p->native_sources || json_object_object_get_ex(q,"surface_emission_v1",NULL);
    p->caustic_passes = mixed && !has_options ? 0 : 4;
    p->caustic_photons_per_pass = 16384;
    p->caustic_seed = 19;
    p->caustic_bands = 48;
    if (!has_options) return true;
    json_object *launch=NULL;
    const char diffuse[]="diffuse_glass_guided";
    if (json_object_object_get_ex(options,"photon_launch",&launch) &&
        json_object_is_type(launch,json_type_string) &&
        json_object_get_string_len(launch)==(int)sizeof(diffuse)-1 &&
        !strcmp(json_object_get_string(launch),diffuse))
        p->diffuse_launch=p->caustic_guided=true;
    json_object *guide=NULL;
    if (json_object_object_get_ex(options,"pupil_guide_m",&guide)) {
        if (!json_object_is_type(guide,json_type_object) || !ONLY(guide,"center","half_u","half_v") ||
            !vector(json_object_object_get(guide,"center"),&p->pupil_center) ||
            !vector(json_object_object_get(guide,"half_u"),&p->pupil_u) ||
            !vector(json_object_object_get(guide,"half_v"),&p->pupil_v)) return false;
        p->pupil_guide=true;
    }
    if (!surface_sampling_choice(options,"screen_color","camera_band","deposited_xyz",&p->deposited_xyz))
        return false;
    if (!surface_sampling_choice(options,"optical_sampling","standard","studio",&p->studio_sampling) ||
        (json_object_object_get_ex(options,"subject_half_slope",NULL) &&
         !number(json_object_object_get(options,"subject_half_slope"),.01,2,&p->subject_half_slope)) ||
        !subject_panels(options,p) ||
        !surface_sampling_choice(options,"glossy_sampling","bsdf","panel_mis",&p->subject_mis) ||
        !surface_sampling_choice(options,"matte_bounce","off","one",&p->subject_bounce) ||
        !ONLY(options, "glossy_sampling","matte_bounce","subject_panels", "subject_half_slope", "optical_sampling", "screen_color", "pupil_guide_m", "passes", "photons_per_pass", "seed", "bins", "radius_m", "photon_launch", "camera_fresnel", "continuation", "dielectric_interface_reserve") ||
        !surface_sampling_choice(options,"continuation","bsdf","area_mis",&p->area_continuation) ||
        (!p->diffuse_launch && !surface_sampling_choice(options,"photon_launch","cosine","glass_guided",&p->caustic_guided)) ||
        !surface_fresnel_choice(options,p) ||
        (json_object_object_get_ex(options, "dielectric_interface_reserve", NULL) &&
         !integer(options, "dielectric_interface_reserve", 0, 4, &p->dielectric_interface_reserve)) ||
        (json_object_object_get_ex(options, "passes", NULL) && !integer(options, "passes", 0, 64, &p->caustic_passes)) ||
        (json_object_object_get_ex(options, "photons_per_pass", NULL) &&
         !integer(options, "photons_per_pass", 256, 262144, &p->caustic_photons_per_pass)) ||
        (json_object_object_get_ex(options, "seed", NULL) && !integer(options, "seed", 0, INT_MAX, &p->caustic_seed)) ||
        (json_object_object_get_ex(options, "bins", NULL) && !integer(options, "bins", 8, 128, &p->caustic_bands)) ||
        (json_object_object_get_ex(options, "radius_m", NULL) &&
         !number(json_object_object_get(options, "radius_m"), .00001, 10, &out->receiver_radius_m)))
        return false;
    if (p->area_continuation && (mixed || p->caustic_passes || p->medium ||
        json_object_object_get_ex(q,"thermal_volume_v1",NULL) ||
        json_object_object_get_ex(q,"ember_sphere_v1",NULL))) return false;
    return (int64_t)p->caustic_passes * p->caustic_photons_per_pass <= 262144;
}
#include "spectral_thermal_snapshot_profile.h"
#include "spectral_thermal_volume_profile.h"

static bool surface_path_parse(json_object *s, const char *dir, int width, int height,
                               RuntimeSpectralPencil *out) {
    RuntimeSpectralSurfacePathConfig *p = &out->surface_path;
    json_object *q = json_object_object_get(s, "surface_path_v1");
    json_object *light = json_object_object_get(q, "light");
    json_object *spectrum = json_object_object_get(light, "spectrum");
    json_object *materials = json_object_object_get(q, "materials");
    json_object *probes = json_object_object_get(q, "probes");
    json_object *display = NULL;
    const char *kind;
    RuntimeSpectralSurfacePath_Defaults(out);
    p->enabled=false;p->knot_count=p->line_count=0;
    p->native_sources=!json_object_object_get_ex(q,"light",NULL);
    p->native_materials=!json_object_object_get_ex(q,"materials",NULL);
    json_object *quality = NULL;
    if (json_object_object_get_ex(s, "quality_profile", &quality) && (!json_object_is_type(quality, json_type_string) ||
        strcmp(json_object_get_string(quality), "surface_path_v1") ||
        json_object_get_string_len(quality) != (int)sizeof("surface_path_v1") - 1)) return false;
    if (!ONLY(s, "surface_path_v1", "exposure", "display_transform", "quality_profile") ||
        !ONLY(q, "samples", "sample_grid", "max_depth", "seed", "light", "materials", "probes", "medium", "output_component", "path_trace", "caustics", "linear_components", "camera_sampler", "wavelength_sampler", "sample_audit", "medium_sampling", "continuation_roulette", "volume_direction_sampling", "camera_lens", "surface_emission_v1", "growth_surface_v1", "growth_surfaces_v1", "ember_sphere_v1", "thermal_volume_v1") ||
        !surface_lens_parse(q, p) ||
        !surface_volume_direction_choice(q,p) ||
        !surface_sampling_choice(q,"continuation_roulette","throughput","fog_survival",&p->fog_survival) ||
        !surface_sampling_choice(q,"medium_sampling","analog","split_first",&p->medium_split_first) ||
        !surface_wavelength_choice(q,p) ||
        !surface_sampling_choice(q,"camera_sampler","hashed_v1","scrambled_path_v1",&p->camera_qmc) ||
        (json_object_object_get_ex(q, "samples", NULL) && !integer(q, "samples", 1, 8192, &p->samples)) ||
        (json_object_object_get_ex(q, "max_depth", NULL) && !integer(q, "max_depth", 1, 12, &p->max_depth)) ||
        (json_object_object_get_ex(q, "seed", NULL) && !integer(q, "seed", 0, INT_MAX, &p->seed)) ||
        (width > 0 && height > 0 && (int64_t)width * height * p->samples * p->max_depth > INT64_C(1200000000)) ||
        (json_object_object_get_ex(s, "exposure", NULL) &&
         !number(json_object_object_get(s, "exposure"), 1e-20, 1e12, &out->exposure)) ||
        (!p->native_sources && (!RayTracingJsonGetString(light, "type", &kind) ||
        !ONLY(spectrum, "lines", "continuum"))))
        return false;
    if (json_object_object_get_ex(s, "display_transform", &display)) {
        if (!json_object_is_type(display, json_type_string)) return false;
        const char *name = json_object_get_string(display);
        if (strlen(name) != (size_t)json_object_get_string_len(display)) return false;
        if (!strcmp(name, "legacy_clip")) out->soft_display = false;
        else if (strcmp(name, "spectral_soft_v1")) return false;
    }
    json_object *export = NULL;
    if (json_object_object_get_ex(q,"linear_components",&export)) {
        if (!json_object_is_type(export,json_type_boolean)) return false;
        p->linear_components=json_object_get_boolean(export);
    }
    json_object *component = NULL;
    if (json_object_object_get_ex(q, "output_component", &component)) {
        if (!json_object_is_type(component, json_type_string)) return false;
        const char *name = json_object_get_string(component);
        if (strlen(name) != (size_t)json_object_get_string_len(component)) return false;
        const char *choices[] = {OPTIC_SURFACE_COMPONENT_NAMES};
        int i = 0;
        int count = (int)(sizeof(choices) / sizeof(choices[0]));
        while (i < count && strcmp(name, choices[i])) ++i;
        if (i == count) return false;
        p->output_component = i;
    }
    json_object *audit=NULL;
    if(json_object_object_get_ex(q,"sample_audit",&audit)) {
        p->sample_audit_limit=8;
        if(!ONLY(audit,"x","y","limit") ||
           !integer(audit,"x",0,width>0?width-1:4095,&p->sample_audit_x) ||
           !integer(audit,"y",0,height>0?height-1:4095,&p->sample_audit_y) ||
           (json_object_object_get_ex(audit,"limit",NULL) && !integer(audit,"limit",1,SPECTRAL_SAMPLE_AUDIT_LIMIT,&p->sample_audit_limit)))return false;
        p->sample_audit_enabled=true;
    }
    double pairs[32][2];
    json_object *values = NULL;
    if (json_object_object_get_ex(spectrum, "lines", &values)) {
        if (!spectrum_pairs(values, pairs, 16, &p->line_count)) return false;
        for (int i = 0; i < p->line_count; ++i)
            p->lines[i] = (RuntimeSpectralLine){pairs[i][0], pairs[i][1]};
    }
    if (json_object_object_get_ex(spectrum, "continuum", &values)) {
        if (!spectrum_pairs(values, pairs, 32, &p->knot_count) || p->knot_count < 2) return false;
        for (int i = 0; i < p->knot_count; ++i)
            p->knots[i] = (RuntimeSpectralKnot){pairs[i][0], pairs[i][1]};
    }
    if (p->native_sources) {
        p->knot_count=2;p->knots[0]=(RuntimeSpectralKnot){380,1};p->knots[1]=(RuntimeSpectralKnot){780,1};
    } else if (!p->line_count && !p->knot_count) return false;
    if (p->native_sources) {
        /* Native illumination is resolved once against the prepared scene. */
    } else if (!strcmp(kind, "area")) {
        if (!ONLY(light, "type", "origin_m", "axis_u", "axis_v", "width_m", "height_m", "spectrum") ||
            !vector(json_object_object_get(light, "origin_m"), &p->origin) ||
            !vector(json_object_object_get(light, "axis_u"), &p->axis_u) ||
            !vector(json_object_object_get(light, "axis_v"), &p->axis_v) ||
            !number(json_object_object_get(light, "width_m"), .0001, 100, &p->width) ||
            !number(json_object_object_get(light, "height_m"), .0001, 100, &p->height) ||
            vec3_length(p->axis_u) < 1e-9 || vec3_length(p->axis_v) < 1e-9)
            return false;
        p->axis_u = vec3_normalize(p->axis_u);
        p->axis_v = vec3_normalize(p->axis_v);
        if (fabs(vec3_dot(p->axis_u, p->axis_v)) > 1e-8) return false;
        p->normal = vec3_cross(p->axis_u, p->axis_v);
    } else if (!strcmp(kind, "studio_disks_v1")) {
        json_object *disks=json_object_object_get(light,"disks");
        if (!ONLY(light,"type","disks","spectrum") || !json_object_is_type(disks,json_type_array) ||
            !json_object_array_length(disks) || json_object_array_length(disks)>8) return false;
        p->sky=true;
        p->disk_count=(int)json_object_array_length(disks);
        for (int i=0;i<p->disk_count;++i) {
            json_object *disk=json_object_array_get_idx(disks,i);
            Vec3 axis;
            double angle,gain;
            if (!ONLY(disk,"axis","half_angle_deg","gain") ||
                !vector(json_object_object_get(disk,"axis"),&axis) ||
                !(vec3_length(axis)>1e-9) || !isfinite(vec3_length(axis)) ||
                !number(json_object_object_get(disk,"half_angle_deg"),1,180,&angle) ||
                !number(json_object_object_get(disk,"gain"),1e-6,10000,&gain)) return false;
            p->disks[i].axis=vec3_normalize(axis);
            p->disks[i].cosine=cos(angle*M_PI/180);
            p->disks[i].gain=gain;
            p->disks[i].mass=gain*2*M_PI*(1-p->disks[i].cosine);
            p->disk_mass+=p->disks[i].mass;
        }
    } else if (!strcmp(kind, "sky_cap")) {
        if (!ONLY(light, "type", "axis", "half_angle_deg", "spectrum") ||
            !vector(json_object_object_get(light, "axis"), &p->sky_axis) ||
            vec3_length(p->sky_axis) < 1e-9 ||
            !number(json_object_object_get(light, "half_angle_deg"), 1, 180, &p->sky_angle))
            return false;
        p->sky = true;
        p->sky_axis = vec3_normalize(p->sky_axis);
    } else {
        return false;
    }
    if (!p->native_materials && (!json_object_is_type(materials, json_type_array) ||
        json_object_array_length(materials) < 1 ||
        json_object_array_length(materials) > SPECTRAL_PATH_MATERIALS)) return false;
    int count = materials ? (int)json_object_array_length(materials) : 0;
    for (int i = 0; i < count; ++i) {
        json_object *m = json_object_array_get_idx(materials, i), *two = NULL;
        const char *model;
        if (!RayTracingJsonGetString(m, "model", &model)) return false;
        if (!strcmp(model, "smooth_glass")) {
            if (!surface_glass_parse(m, out)) return false;
            continue;
        }
        RuntimeSpectralPathMaterial *mat = &p->materials[p->material_count];
        if (!object_id(m, "object_id", mat->object_id)) return false;
        for (int j = 0; j < p->material_count; ++j)
            if (!strcmp(mat->object_id, p->materials[j].object_id)) return false;
        if (!strcmp(model,"ground_glass") || !strcmp(model,"diffuse_mesh")) {
            mat->ground_glass=!strcmp(model,"ground_glass");
            mat->mesh_receiver=!mat->ground_glass;
            mat->two_sided=true;
            if (!ONLY(m,"object_id","model","reflectance","transmittance","thickness_m") ||
                !bounded_curve(json_object_object_get(m,"reflectance"),&mat->reflectance)) return false;
            if (mat->ground_glass) {
                if (json_object_object_get_ex(m,"thickness_m",NULL) &&
                    !number(json_object_object_get(m,"thickness_m"),1e-6,1,&mat->thickness_m)) return false;
                RuntimeSpectralCurve t;
                if (!bounded_curve(json_object_object_get(m,"transmittance"),&t) ||
                    t.count!=mat->reflectance.count) return false;
                for (int k=0;k<t.count;++k) {
                    if (t.points[k][0]!=mat->reflectance.points[k][0] ||
                        t.points[k][1]+mat->reflectance.points[k][1]>1) return false;
                    mat->transmittance[k]=t.points[k][1];
                }
            } else if (json_object_object_get_ex(m,"transmittance",NULL) ||
                       json_object_object_get_ex(m,"thickness_m",NULL)) return false;
            ++p->material_count;
            continue;
        }
        if (!strcmp(model, "opaque_dielectric")) {
            if (!surface_opaque_dielectric_parse(m, mat)) return false;
            ++p->material_count;
            continue;
        }
        if (!ONLY(m, "object_id", "reflectance", "model", "roughness", "two_sided", "brush_strength", "brush_axis") ||
            !bounded_curve(json_object_object_get(m, "reflectance"), &mat->reflectance)) return false;
        if (json_object_object_get_ex(m,"brush_strength",NULL) || json_object_object_get_ex(m,"brush_axis",NULL)) {
            if (strcmp(model,"ggx") || !number(json_object_object_get(m,"brush_strength"),0,1,&mat->brush_strength) ||
                !vector(json_object_object_get(m,"brush_axis"),&mat->brush_axis) ||
                !(vec3_length(mat->brush_axis)>1e-9)) return false;
            mat->brush_axis=vec3_normalize(mat->brush_axis);
        }
        if (!strcmp(model, "ggx")) {
            mat->ggx = true;
            if (!number(json_object_object_get(m, "roughness"), .03, 1, &mat->roughness)) return false;
        } else {
            mat->mirror = !strcmp(model, "mirror");
            if ((!mat->mirror && strcmp(model, "diffuse")) ||
                json_object_object_get_ex(m, "roughness", NULL)) return false;
        }
        if (json_object_object_get_ex(m, "two_sided", &two)) {
            if (!json_object_is_type(two, json_type_boolean)) return false;
            mat->two_sided = json_object_get_boolean(two);
        }
        ++p->material_count;
    }
    for (int i = 0; i < p->material_count; ++i)
        for (int j=0;j<out->glass_count;++j)
            if (!strcmp(p->materials[i].object_id,out->glasses[j].id)) return false;
    if (probes) {
        if (!json_object_is_type(probes, json_type_array) ||
            json_object_array_length(probes) > SPECTRAL_PATH_PROBES) return false;
        p->probe_count = (int)json_object_array_length(probes);
        for (int i = 0; i < p->probe_count; ++i) {
            json_object *v = json_object_array_get_idx(probes, i);
            const char *name;
            RuntimeSpectralPathProbeConfig *probe = &p->probes[i];
            if (!ONLY(v, "name", "x", "y") || !RayTracingJsonGetString(v, "name", &name) ||
                !*name || !RayTracingCopyString(probe->name, sizeof(probe->name), name) ||
                !integer(v, "x", 0, width > 0 ? width - 1 : 4095, &probe->x) ||
                !integer(v, "y", 0, height > 0 ? height - 1 : 4095, &probe->y)) return false;
            for (int j = 0; j < i; ++j)
                if (!strcmp(probe->name, p->probes[j].name)) return false;
        }
    }
    json_object *medium = NULL;
    if (json_object_object_get_ex(q, "medium", &medium)) {
        if (!ONLY(medium, "bounds_min_m", "bounds_max_m", "sigma_a_per_m", "sigma_s_per_m", "g", "caustic_cell_m") ||
            !vector(json_object_object_get(medium, "bounds_min_m"), &p->medium_lo) ||
            !vector(json_object_object_get(medium, "bounds_max_m"), &p->medium_hi) ||
            p->medium_lo.x >= p->medium_hi.x || p->medium_lo.y >= p->medium_hi.y ||
            p->medium_lo.z >= p->medium_hi.z ||
            !number(json_object_object_get(medium, "g"), -.95, .95, &p->g)) return false;
        RuntimeSpectralCurve *curves[] = {&p->sigma_a, &p->sigma_s};
        const char *keys[] = {"sigma_a_per_m", "sigma_s_per_m"};
        for (int i = 0; i < 2; ++i) {
            RuntimeSpectralCurve *c = curves[i];
            if (!spectrum_pairs(json_object_object_get(medium, keys[i]), c->points, 32, &c->count) ||
                c->count < 2 || c->points[0][0] != 380 || c->points[c->count-1][0] != 780)
                return false;
        }
        if (json_object_object_get_ex(medium, "caustic_cell_m", NULL) &&
            (!out->glass_id[0] || !number(json_object_object_get(medium, "caustic_cell_m"), .005, 1,
                                          &p->caustic_cell_m))) return false;
        p->medium = true;
    }
    json_object *trace=NULL;
    if (json_object_object_get_ex(q,"path_trace",&trace)) {
        if (!ONLY(trace,"x","y","sample") ||
            !integer(trace,"x",0,width>0?width-1:4095,&p->trace_x) ||
            !integer(trace,"y",0,height>0?height-1:4095,&p->trace_y) ||
            !integer(trace,"sample",0,p->samples-1,&p->trace_sample)) return false;
        p->trace_enabled=true;
    }
    json_object *grid=NULL;
    if (json_object_object_get_ex(q,"sample_grid",&grid)) {
        if (p->trace_enabled || p->sample_audit_enabled || p->probe_count ||
            !json_object_is_type(grid,json_type_string) || json_object_get_string_len(grid)!=256 ||
            strspn(json_object_get_string(grid),"01")!=256) return false;
        memcpy(p->sample_grid,json_object_get_string(grid),sizeof(p->sample_grid));
    }
    if (!surface_caustics_parse(q, out) || (p->output_component >= 4 && p->output_component < VIEW_BASE_COLOR && !out->glass_id[0]) ||
        (p->output_component == 6 && !p->medium)) return false;
    if (!surface_thermal_parse(q, p, out->glass_id[0] != 0) ||
        !thermal_volume_parse(q, dir, p, out->glass_id[0] != 0)) return false;
    if (!spectral_glass_budget_valid(out)) return false;
    p->enabled = true;
    return true;
}
