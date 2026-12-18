#include "render/runtime_spectral_camera_lens.h"
#include "runtime_spectral_surface_path_internal.h"
#include "runtime_spectral_surface_path_budget.h"
#include "render/runtime_spectral_transport.h"
#include "runtime_spectral_json.h"
#include <json-c/json.h>
#include <string.h>

static const char *const component_names[] = {
    OPTIC_SURFACE_COMPONENT_NAMES
};

static void write_xyz(FILE *f, const char *name, Vec3 value) {
    fprintf(f, "\"%s\":[%.17g,%.17g,%.17g]", name, value.x, value.y, value.z);
}

void RuntimeSpectralSurfacePath_Write(FILE *f, const RuntimeSpectralPencil *p,
                                     const RuntimeSpectralReadout *out) {
    const RuntimeSpectralSurfacePathReadout *s = &out->surface_path;
    fprintf(f, "  \"spectral_execution\":{\"route\":\"local_headless_surface_path_v1\","
        "\"film_threads\":%d,\"static_frames\":1,\"progressive\":false,\"denoise\":false,\"output_component\":\"%s\"},\n",
        s->film_threads, component_names[p->surface_path.output_component]);
    fprintf(f, "  \"spectral_quality\":{\"profile\":\"surface_path_v1\",\"seed\":%d,"
        "\"exposure\":%.17g,\"display_transform\":\"%s\",\"wavelength_observer\":\"cie1931_sample_wavelength\","
        "\"pixel_sampling\":\"%s\",\"camera_sampler\":\"%s\",\"direct_mis\":true,\"surface_bounces\":%s,"
        "\"medium_present\":%s,\"max_path_events\":32},\n",
        p->surface_path.seed, p->exposure, p->soft_display ? "spectral_soft_v1" : "legacy_clip",
        p->surface_path.camera_qmc?"owen_sobol_2d_v1":"jittered",p->surface_path.camera_qmc?"scrambled_path_v1":"hashed_v1",
        p->surface_path.max_depth > 1 ? "true" : "false",
        p->surface_path.medium ? "true" : "false");
    fprintf(f, "  \"spectral_surface_path\":{\"samples\":%d,\"max_surface_depth\":%d,\"paths\":%llu,"
        "\"surface_events\":%llu,\"volume_events\":%llu,\"absorbed_paths\":%llu,"
        "\"escaped_paths\":%llu,\"depth_limited_paths\":%llu,\"probes\":[",
        p->surface_path.samples, p->surface_path.max_depth+spectral_glass_reserve(p), s->paths, s->surface_events, s->volume_events,
        s->absorbed, s->escaped, s->limited);
    for (int i = 0; i < p->surface_path.probe_count; ++i) {
        const RuntimeSpectralPathProbeConfig *q = &p->surface_path.probes[i];
        const RuntimeSpectralPathProbe *v = &s->probes[i];
        json_object *name = json_object_new_string(q->name);
        fprintf(f, "%s{\"name\":%s,\"x\":%d,\"y\":%d,", i ? "," : "",
                name ? json_object_to_json_string_ext(name, JSON_C_TO_STRING_PLAIN) : "null", q->x, q->y);
        if (name) json_object_put(name);
        write_xyz(f, "direct_xyz", v->direct);
        fputc(',', f);
        write_xyz(f, "surface_indirect_xyz", v->indirect);
        fputc(',', f);
        write_xyz(f, "volume_xyz", v->volume);
        fputc(',', f);
        if (p->glass_id[0]) {
            write_xyz(f,"caustic_xyz",v->caustic);fputc(',',f);
            write_xyz(f,"caustic_bounce_xyz",v->caustic_bounce);fputc(',',f);
            if(p->surface_path.medium) {
                write_xyz(f,"volume_caustic_xyz",v->volume_caustic);fputc(',',f);
            }
        }
        write_xyz(f, "total_xyz", v->total);
        fprintf(f, ",\"luminance_standard_error\":%.17g,\"mean_wavelength_nm\":%.17g,\"surface_order_Y\":[",
                sqrt(v->luminance_variance), v->mean_nm);
        for (int k = 0; k < SPECTRAL_PATH_DEPTHS; ++k)
            fprintf(f, "%s%.17g", k ? "," : "", v->depth_radiance[k]);
        fprintf(f, "]}");
    }
    fprintf(f, "]},\n");
}

RuntimeSpectralPathEvent *spectral_path_event(RuntimeSpectralSurfacePathReadout *out,const char *event,
    const char *object,const char *reason,Vec3 position,Vec3 direction,double nm,double before,double after,
    int depth,int volumes) {
    if(!out)return NULL;
    if(out->trace_count>=SPECTRAL_PATH_TRACE_EVENTS) {out->trace_truncated=true;return NULL;}
    RuntimeSpectralPathEvent *e=&out->trace[out->trace_count++];
    *e=(RuntimeSpectralPathEvent){.position=position,.direction=direction,.wavelength_nm=nm,.beta_in=before,
        .beta_out=after,.surface_depth=depth,.volume_events=volumes};
    snprintf(e->event,sizeof(e->event),"%s",event);snprintf(e->object_id,sizeof(e->object_id),"%s",object);
    snprintf(e->reason,sizeof(e->reason),"%s",reason);return e;
}
#define ADD(o,k,v) do{if(!spectral_json_add(o,k,v))goto fail;}while(0)
#define S(o,k,v) ADD(o,k,json_object_new_string(v))
#define N(o,k,v) ADD(o,k,json_object_new_double(v))
#define I(o,k,v) ADD(o,k,json_object_new_int64(v))
#define B(o,k,v) ADD(o,k,json_object_new_boolean(v))
static json_object *event_json(const RuntimeSpectralPathEvent *e) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    S(o,"event",e->event);S(o,"object_or_source_id",e->object_id);S(o,"reason",e->reason);
    ADD(o,"position_m",spectral_json_vec(e->position));ADD(o,"direction",spectral_json_vec(e->direction));
    S(o,"occluder_id",e->occluder_id);S(o,"component",e->component);
    ADD(o,"geometric_normal",spectral_json_vec(e->normal));
    if (e->surface_sample) {
        ADD(o,"smooth_normal",spectral_json_vec(e->smooth_normal));
        ADD(o,"shading_normal",spectral_json_vec(e->shading_normal));
        ADD(o,"base_color",spectral_json_vec(e->base_color));
        N(o,"roughness",e->roughness);
        B(o,"detail_active",e->detail_active);
        N(o,"geometry_dot_light",vec3_dot(e->normal,e->direction));
        N(o,"smooth_dot_light",vec3_dot(e->smooth_normal,e->direction));
        N(o,"shading_dot_light",vec3_dot(e->shading_normal,e->direction));
        N(o,"smooth_dot_shading",vec3_dot(e->smooth_normal,e->shading_normal));
        if (e->graph_detail) {
            N(o,"detail_height_m",e->detail_height);
            N(o,"detail_coverage",e->detail_coverage);
            N(o,"slope_u",e->slope_u);
            N(o,"slope_v",e->slope_v);
            B(o,"slope_limited",e->detail_limited);
        }
    }
    B(o,"integrated_light_weight",e->integrated_light);B(o,"distant_source",e->distant_source);
    S(o,"wavelength_measure",e->wavelength_is_line?"line_atom":"continuum");
    N(o,"wavelength_pdf",e->wavelength_pdf);N(o,"wavelength_weight",e->wavelength_weight);
    N(o,"continuation_weight",e->continuation_weight);N(o,"source_selection_pdf",e->selection_pdf);N(o,"source_stratum_pdf",e->stratum_pdf);
    N(o,"vacuum_nm",e->wavelength_nm);N(o,"beta_in",e->beta_in);N(o,"beta_out",e->beta_out);
    N(o,"reflectance",e->reflectance);N(o,"distance_m",e->distance);N(o,"continuation_pdf",e->bsdf_pdf);
    N(o,"light_pdf",e->light_pdf);N(o,"mis_weight",e->mis_weight);N(o,"scalar_contribution",e->contribution);
    N(o,"roulette_survival",e->survival);N(o,"bsdf_f_cos_or_phase",e->bsdf_fcos);
    N(o,"source_weight",e->source_weight);N(o,"transmittance",e->transmittance);
    N(o,"sigma_a_per_m",e->absorption_per_m);N(o,"sigma_s_per_m",e->scattering_per_m);
    I(o,"additional_surface_interactions",e->surface_depth);I(o,"volume_events",e->volume_events);
    return o;
fail:json_object_put(o);return NULL;
}

bool RuntimeSpectralSurfacePath_AddCameraLensJSON(json_object *object,
                                                  const RuntimeSpectralSurfacePathConfig *p) {
    if (p->lens_aperture_diameter_m <= 0.0) return true;
    json_object *lens = json_object_new_object();
    if (!lens) return false;
    S(lens, "mode", SpectralLensMode(p->lens_model));
    N(lens, "focus_distance_m", p->lens_focus_distance_m);
    N(lens, "aperture_diameter_m", p->lens_aperture_diameter_m);
    return spectral_json_add(object, "camera_lens", lens);
fail:
    json_object_put(lens);
    return false;
}

static json_object *quality_json(const RuntimeSpectralPencil *profile) {
    const RuntimeSpectralSurfacePathConfig *p=&profile->surface_path;
    json_object *o=json_object_new_object();if(!o)return NULL;
    S(o,"profile","surface_path_v1");
    if (p->sample_grid[0]) {
        S(o,"sample_grid",p->sample_grid);
        I(o,"maximum_samples_per_pixel",p->samples);
        I(o,"minimum_samples_per_pixel",(p->samples+1)/2);
    } else I(o,"samples_per_pixel",p->samples);
    int reserve=spectral_glass_reserve(profile);
    I(o,"max_surface_interactions",p->max_depth+reserve);
    if (reserve) {
        I(o,"ordinary_surface_budget",p->max_depth);
        I(o,"dielectric_interface_reserve",reserve);
    }
    I(o,"max_path_events",32);I(o,"seed",p->seed);N(o,"exposure",profile->exposure);
    S(o,"display_transform",profile->soft_display?"spectral_soft_v1":"legacy_clip");S(o,"pixel_sampler",p->camera_qmc?"owen_sobol_2d_v1":"jittered_v1");
    S(o,"volume_direction_sampling",p->volume_rectangle_mis?"rectangle_mis":p->volume_light_only?"light_only":p->volume_light_mis?"light_mis":"phase");
    S(o,"continuation_roulette",p->fog_survival?"fog_survival":"throughput");
    S(o,"medium_sampling",p->medium_split_first?"split_first":"analog");
    I(o,"maximum_camera_branches",spectral_path_max_branches(p));
    S(o,"camera_sampler",p->camera_qmc?"scrambled_path_v1":"hashed_v1");
    if (!RuntimeSpectralSurfacePath_AddCameraLensJSON(o, p)) goto fail;
    S(o,"sample_error_model",p->paired_sampling?"correlated_pairs; use independent seeds for uncertainty":"within_pixel_iid_heuristic; use independent seeds for uncertainty");
    S(o,"wavelength_sampler",p->paired_sampling?"paired_observer_v1":p->observer_sampling?"observer_cdf_v1":"shifted_source_cdf_v1");S(o,"observer","cie1931_sample_wavelength");
    S(o,"component",component_names[p->output_component]);
    return o;
fail:json_object_put(o);return NULL;
}
static json_object *thermal_source_json(const RuntimeSpectralSurfacePathConfig *p,
                                        const RuntimeSpectralSurfacePathReadout *r, int index) {
    const RuntimeSpectralSurfaceEmission *emission=&p->emission[index];
    const RuntimeSpectralGrowthSurface *grid=&p->growth[index];
    json_object *o=json_object_new_object();if(!o)return NULL;
    S(o,"id",emission->object_id);
    S(o,"representation",grid->width?"growth_grid_thermal_surface":"gray_diffuse_thermal_surface");
    S(o,"provenance",grid->width?(grid->solid_model_temperature?"thermal_solid_model":"authored_optical"):"authored_uniform");
    S(o,"spectral_radiance_units","W m^-2 sr^-1 nm^-1");
    S(o,"sidedness",emission->two_sided?"both":"front");
    if (grid->width) {
        I(o,"width",grid->width);I(o,"height",grid->height);
        ADD(o,"origin_m",spectral_json_vec(grid->origin_m));N(o,"cell_size_m",grid->cell_size_m);
        S(o,"sampling",grid->bilinear?"node_centered_bilinear":"node_centered_clipped_dual_area");
        I(o,"source_time_us",grid->source.time_us);S(o,"checkpoint_sha256",grid->source.checkpoint_sha256);
        N(o,"burn_area_m2",r->growth_burn_area_m2[index]);
        const RuntimeSpectralGrowthMaterialResponse *response=&grid->material_response;
        if (response->enabled) {
            S(o,"material_response","material_response_v1");
            N(o,"fuel_reflectance_scale",response->fuel_reflectance_scale);
            N(o,"char_reflectance_scale",response->char_reflectance_scale);
            N(o,"ash_reflectance_scale",response->ash_reflectance_scale);
            N(o,"ash_emission_scale",response->ash_emission_scale);
            if (response->residue_palette) {
                S(o,"residue_palette","residue_palette_v1");
                ADD(o,"warm_rgb",spectral_json_vec(response->warm_rgb));
                ADD(o,"char_rgb",spectral_json_vec(response->char_rgb));
                ADD(o,"ash_rgb",spectral_json_vec(response->ash_rgb));
                N(o,"heating_start_k",response->heating_start_k);
                N(o,"heating_full_k",response->heating_full_k);
            }
        }
    } else {
        N(o,"temperature_k",emission->temperature_k);
    }
    N(o,"emissivity",emission->emissivity);
    N(o,"area_m2",r->surface_emission_area_m2[index]);
    B(o,"sampled",emission->emissivity>0 && (!grid->width || r->growth_burn_area_m2[index]>0));
    return o;
fail:json_object_put(o);return NULL;
}
static json_object *ember_source_json(const RuntimeSpectralEmber *ember) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    S(o,"id",ember->id);S(o,"representation","resolved_thermal_sphere");
    S(o,"spectral_radiance_units","W m^-2 sr^-1 nm^-1");
    S(o,"provenance",ember->authored_temperature?"authored_optical":"particle_sim");
    S(o,"lifecycle",ember->airborne?"airborne":ember->landed?"landed":"queued");
    I(o,"source_time_us",ember->source.time_us);S(o,"checkpoint_sha256",ember->source.checkpoint_sha256);
    ADD(o,"center_m",spectral_json_vec(ember->center_m));N(o,"radius_m",ember->radius_m);
    N(o,"temperature_k",ember->temperature_k);N(o,"emissivity",ember->emissivity);
    B(o,"sampled",ember->airborne && ember->emissivity>0);
    return o;
fail:json_object_put(o);return NULL;
}
static json_object *thermal_volume_source_json(const RuntimeSpectralThermalVolume *grid) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    S(o,"id",grid->id);
    S(o,"representation","emissive_grid_angular_integral");
    S(o,"provenance",grid->source.checkpoint_sha256[0]?"physics_sim":"authored_optical");
    if (grid->source.checkpoint_sha256[0]) {
        I(o,"source_time_us",grid->source.time_us);
        S(o,"checkpoint_sha256",grid->source.checkpoint_sha256);
    }
    return o;
fail:json_object_put(o);return NULL;
}

static json_object *sources_json(const RuntimeSpectralPencil *profile,const RuntimeScene3D *scene,const RuntimeSpectralReadout *readout) {
    json_object *a=json_object_new_array();if(!a)return NULL;
    int count=profile->surface_path.native_sources ? (scene?RuntimeLightSet3D_EnabledCount(&scene->lightSet):readout?readout->surface_path.source_count:0):1;
    for(int i=0;i<count;++i) {
        const RuntimeLightSource3D *s=profile->surface_path.native_sources && scene?RuntimeLightSet3D_GetEnabled(&scene->lightSet,i):NULL;
        if (s && s->origin == RUNTIME_LIGHT_SOURCE_3D_ORIGIN_MATERIAL_EMITTER) continue;
        json_object *o=json_object_new_object();if(!o)goto fail;
        const char *id=s?s->id:profile->surface_path.native_sources && readout?readout->surface_path.sources[i].id:profile->surface_path.sky?"sky":"area";
        int radiometry=s?s->radiometryMode:readout?readout->surface_path.sources[i].radiometry:-1;
        int kind=s?s->kind:readout?readout->surface_path.sources[i].kind:-1;
        if(!spectral_json_add(o,"id",json_object_new_string(id)) ||
           !spectral_json_add(o,"representation",json_object_new_string(profile->surface_path.native_sources?"native_rgb_basis_approximation":"explicit_spectral_distribution")) ||
           (profile->surface_path.native_sources && (!spectral_json_add(o,"radiometry_mode",json_object_new_string(radiometry==RUNTIME_LIGHT_RADIOMETRY_LAMBERTIAN_RADIANCE?"lambertian_radiance":"legacy_intensity")) ||
                  !spectral_json_add(o,"native_kind",json_object_new_int(kind)))) ||
           json_object_array_add(a,o)!=0) {json_object_put(o);goto fail;}
    }
    for (int i = 0; i < profile->surface_path.thermal_plane_count; ++i) {
        if (!readout) goto fail;
        json_object *o=thermal_source_json(&profile->surface_path,&readout->surface_path,i);
        if (!o || json_object_array_add(a,o)!=0) {if(o)json_object_put(o);goto fail;}
    }
    if (profile->surface_path.ember.id[0]) {
        json_object *o=ember_source_json(&profile->surface_path.ember);
        if (!o || json_object_array_add(a,o)!=0) {if(o)json_object_put(o);goto fail;}
    }
    const RuntimeSpectralThermalVolume *grid=&profile->surface_path.thermal_volume;
    if (grid->emitting_cells) {
        json_object *o=thermal_volume_source_json(grid);
        if (!o || json_object_array_add(a,o)!=0) {if(o)json_object_put(o);goto fail;}
    }
    return a;
fail:json_object_put(a);return NULL;
}
static json_object *components_json(const RuntimeSpectralSurfacePathReadout *s,bool glass,bool medium) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    ADD(o,"direct",spectral_json_vec(s->film_direct));ADD(o,"surface_indirect",spectral_json_vec(s->film_indirect));
    ADD(o,"volume",spectral_json_vec(s->film_volume));
    if(glass && medium) ADD(o,"volume_caustic_subset",spectral_json_vec(s->film_volume_caustic));
    Vec3 total=vec3_add(vec3_add(s->film_direct,s->film_indirect),s->film_volume);
    if (glass) {
        ADD(o,"caustic",spectral_json_vec(s->film_caustic));
        ADD(o,"caustic_bounce",spectral_json_vec(s->film_caustic_bounce));
        total=vec3_add(total,vec3_add(s->film_caustic,s->film_caustic_bounce));
    }
    ADD(o,"total",spectral_json_vec(total));
    I(o,"committed_pixels",s->pixels);S(o,"measure","unexposed_XYZ_sum; not_emitted_watts");
    return o;
fail:json_object_put(o);return NULL;
}
static json_object *orders_json(const RuntimeSpectralSurfacePathReadout *s) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    S(o,"definition","ordinary camera contributions grouped by actual medium collisions; elastic surface/glass interactions do not increment order");
    S(o,"mapped_volume_policy","volume_caustic_subset excluded; a mapped first scatter plus camera continuation may contain additional scattering");
    S(o,"measure","unexposed_XYZ_sum; counts are primary samples with nonzero ordinary contribution per group, not collision counts or watts");
    const char *names[]={"scatter_1","scatter_2","scatter_3_4","scatter_5_plus"};
    json_object *groups=json_object_new_array();if(!groups)goto fail;ADD(o,"groups",groups);
    Vec3 ordinary=vec3(0,0,0);
    for(int k=0;k<4;++k) {
        json_object *g=json_object_new_object();if(!g)goto fail;
        if(json_object_array_add(groups,g)!=0) {json_object_put(g);goto fail;}
        S(g,"name",names[k]);ADD(g,"xyz",spectral_json_vec(s->film_volume_order[k]));
        I(g,"contributing_primary_samples",s->volume_order_contributions[k]);
        ordinary=vec3_add(ordinary,s->film_volume_order[k]);
    }
    ADD(o,"ordinary_volume_xyz",spectral_json_vec(ordinary));
    ADD(o,"volume_accounting_residual_xyz",spectral_json_vec(vec3_sub(s->film_volume,vec3_add(ordinary,s->film_volume_caustic))));
    return o;
fail:json_object_put(o);return NULL;
}
static json_object *export_json(const RuntimeSpectralPencil *p,const RuntimeSpectralSurfacePathReadout *s) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    S(o,"schema","optic_v3_linear_components_v1");B(o,"enabled",p->surface_path.linear_components);
    B(o,"written",s->components_written);S(o,"file",s->components_file);
    S(o,"path_base","rendered_image_directory");S(o,"sha256",s->components_sha256);I(o,"bytes",s->components_bytes);
    S(o,"format","npy_v1");S(o,"dtype","<f8");S(o,"axes","height,width,component,XYZ; top row first");
    S(o,"measure","unexposed_CIE1931_XYZ; no clamp, display transform or denoising");
    S(o,"canonical_recombination","((direct + surface_indirect) + volume) + (caustic + caustic_bounce)");
    S(o,"surface_depth_policy","direct and surface_indirect follow camera surface depth, including dielectric interfaces; not a diffuse-only split");
    S(o,"subset_policy","volume_caustic and scatter_1/2/3_4/5_plus partition volume within floating roundoff; do not add these subsets to total");
    S(o,"exactness","canonical sum reproduces stored total bit-for-bit; regrouping or RGB conversion can introduce floating roundoff");
    json_object *names=json_object_new_array();if(!names)goto fail;ADD(o,"components",names);
    const char *labels[]={"total","direct","surface_indirect","volume","caustic","caustic_bounce","volume_caustic","scatter_1","scatter_2","scatter_3_4","scatter_5_plus"};
    for(int i=0;i<11;++i) {
        json_object *label=json_object_new_string(labels[i]);
        if(!label || json_object_array_add(names,label)!=0) {if(label)json_object_put(label);goto fail;}
    }
    return o;
fail:json_object_put(o);return NULL;
}
static json_object *termination_json(const RuntimeSpectralSurfacePathReadout *s) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    I(o,"fog_roulette_events",s->fog_roulette_events);I(o,"fog_roulette_survived",s->fog_roulette_survived);
    I(o,"medium_split_branches",s->medium_splits);I(o,"additional_glass_split_branches",s->internal_interface_splits);I(o,"specular_roulette_skipped",s->specular_roulette_skipped);
    I(o,"native_emission_hits",s->native_emission_hits);
    I(o,"native_emitter_connections",s->native_emitter_connections);
    I(o,"camera_paths",s->paths);I(o,"source_hit",s->source_hit);I(o,"dark_escape",s->dark_escape);
    I(o,"zero_surface_throughput",s->surface_absorbed);I(o,"medium_absorption",s->medium_absorbed);
    I(o,"one_sided_backface",s->backface);I(o,"bsdf_rejected",s->bsdf_rejected);I(o,"roulette",s->roulette);
    I(o,"surface_depth_limit",s->depth_limited);I(o,"path_event_limit",s->event_limited);
    unsigned long long terminal=s->source_hit+s->dark_escape+s->surface_absorbed+s->medium_absorbed+s->backface+
        s->bsdf_rejected+s->roulette+s->depth_limited+s->event_limited;
    B(o,"all_started_paths_classified",terminal==s->paths);S(o,"measure","event_counts; not_energy_conservation");
    return o;
fail:json_object_put(o);return NULL;
}
static json_object *trace_json(const RuntimeSpectralPencil *p,const RuntimeSpectralSurfacePathReadout *s,bool detailed) {
    json_object *o=json_object_new_object(),*events=NULL;if(!o)return NULL;
    B(o,"enabled",p->surface_path.trace_enabled);I(o,"x",p->surface_path.trace_x);I(o,"y",p->surface_path.trace_y);
    I(o,"sample",p->surface_path.trace_sample);I(o,"event_limit",SPECTRAL_PATH_TRACE_EVENTS);B(o,"truncated",s->trace_truncated);
    S(o,"contribution_measure","scalar_before_wavelength_weight_and_sample_average");
    events=json_object_new_array();if(!events)goto fail;
    I(o,"captured_event_count",s->trace_count);
    for(int i=0;detailed && i<s->trace_count;++i) {json_object *e=event_json(&s->trace[i]);
        if(!e || json_object_array_add(events,e)!=0) {if(e)json_object_put(e);goto fail;}}
    if(!spectral_json_add(o,"events",events)) {events=NULL;goto fail;}events=NULL;
    return o;
fail:if(events)json_object_put(events);json_object_put(o);return NULL;
}
json_object *RuntimeSpectralSurfacePath_GlassReadoutJSON(const RuntimeSpectralPencil *p,
                                                         const RuntimeSpectralReadout *r) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    const RuntimeSpectralSurfacePathConfig *c=&p->surface_path;
    S(o,"glass_id",p->glass_id);S(o,"glass_model",p->glasses[0].sampled_ior?"sampled":p->use_n_bk7?"schott_n_bk7":"constant");
    I(o,"passes",c->caustic_passes);I(o,"photons_per_pass",c->caustic_photons_per_pass);
    I(o,"seed",c->caustic_seed);I(o,"continuum_bins",c->caustic_bands);
    if (RuntimeSpectralPencil_HasElementOptics(p)) {
        json_object *rows=json_object_new_array();
        for (int i=0;i<p->glass_count;++i) {
            const RuntimeSpectralGlass *g=&p->glasses[i];
            json_object *row=json_object_new_object();
            S(row,"object_id",g->id);S(row,"glass",g->sampled_ior?"sampled":g->bk7?"schott_n_bk7":"constant");
            if (g->sampled_ior) {
                json_object *a=json_object_new_array();
                for (int j=0;j<3;j++) json_object_array_add(a,json_object_new_double(g->ior_samples[j]));
                ADD(row,"ior_450_546_650",a);
            } else if (!g->bk7) { N(row,"ior",g->ior); }
            if (g->reflection_reduction!=0) { N(row,"reflection_reduction",g->reflection_reduction); }
            if (g->tinted) {
                json_object *a=json_object_new_array();
                for (int j=0;j<3;++j) json_object_array_add(a,json_object_new_double(g->extinction[j]));
                ADD(row,"absorption_450_550_650_per_m",a);
            } else { N(row,"absorption_per_m",g->absorption); }
            json_object_array_add(rows,row);
        }
        ADD(o,"objects",rows);
    } else { N(o,"bulk_absorption_per_m",c->caustic_absorption); }
    if (c->deposited_xyz) { S(o,"screen_color","deposited_xyz"); }
    S(o,"photon_launch",c->subject_half_slope>0?"pupil_subject":c->diffuse_launch?"diffuse_glass_guided":c->caustic_guided?"glass_guided":"cosine");
    if(c->area_continuation) S(o,"continuation","area_mis");
    S(o,"camera_fresnel",c->glass_split_camera_exit?"split_camera_exit":c->glass_split_bounded?"split_bounded":c->glass_split_first?"split_first":"roulette");
    S(o,"launch_power_measure",c->subject_half_slope>0?"incident_pupil_flux":c->diffuse_launch?"importance_weighted_reflected_flux":c->caustic_guided?"importance_weighted_estimate":"emitted_flux");
    S(o,"pass_policy",c->caustic_passes?"one cumulative photon map with deterministic launch prefix":"camera continuation only");
    bool receivers=false;
    for (int i=0;i<c->material_count;++i)
        receivers |= c->materials[i].mesh_receiver || c->materials[i].ground_glass;
    S(o,"ownership",!c->caustic_passes?"camera paths; no photon map":c->medium ?
      "area to delta chain to first matte plane or first fog scatter; camera continues from both" :
      c->subject_half_slope>0 ? "subject radiance at pupil through optics to receiver" :
      c->diffuse_launch ? "area to diffuse mesh to delta chain to first diffuse receiver" :
      receivers ? "area to delta chain to first diffuse receiver; camera gathers by incident side" :
      "area to delta chain to first matte plane; camera continues from the gather");
    if (r) {
        const RuntimeSpectralMapStats *m=&r->map;
        N(o,"radius_m",r->surface_path.caustic_radius_m);S(o,"map_key",m->key);
        if(c->medium) {
            S(o,"ballistic_launch_key",m->launch_key[0]?m->launch_key:m->key);
            S(o,"volume_reconstruction","cell_average");
            N(o,"volume_cell_m",c->caustic_cell_m);
            I(o,"camera_volume_source_hits_owned_by_map",r->surface_path.replaced_volume_source_hits);
        }
        if (c->pupil_guide) {
            if(c->subject_half_slope>0){
                S(o,"optical_sampling","studio");
                S(o,"launch_bounds","pupil_square_slopes");
                N(o,"subject_half_slope",c->subject_half_slope);
                S(o,"glossy_sampling",c->subject_mis?"panel_mis":"bsdf");
                S(o,"matte_bounce",c->subject_bounce?"one":"off");
                I(o,"subject_rough",m->subject_rough);
                I(o,"subject_panels",c->panel_count);
                I(o,"subject_mirror",m->subject_mirror);
                I(o,"subject_transmitted",m->subject_transmitted);
                I(o,"subject_fresnel",m->subject_fresnel);
                I(o,"subject_limited",m->subject_limited);
                I(o,"wavelength_cdf_bins",128);
            }else if(c->studio_sampling){
                S(o,"optical_sampling","studio");
                S(o,"launch_bounds","rectangle_guard_cosine");
                N(o,"pupil_mix",.925);N(o,"guard_mix",.055);N(o,"guard_scale",1.8);
                I(o,"wavelength_cdf_bins",128);
            }else{
                S(o,"launch_bounds","pupil_rectangle");
                N(o,"pupil_mix",.90);
            }
        }
        if (p->glass_count>1 && c->caustic_passes) {
            I(o,"photon_interfaces",m->photon_interfaces);
            I(o,"multi_glass_deposits",m->multi_glass_deposits);
            if (!c->pupil_guide) { S(o,"launch_bounds",c->caustic_guided?"union_aabb_sphere":"none"); }
        }
        if (m->mesh_deposits) {
            json_object *mesh=json_object_new_object();
            S(mesh,"kernel","quadratic_normalized_per_coplanar_patch");
            I(mesh,"deposits",m->mesh_deposits);
            I(mesh,"edge_corrected",m->mesh_edge_deposits);
            N(mesh,"incident_w",m->mesh_incident_w);
            N(mesh,"reflected_w",m->mesh_reflected_w);
            N(mesh,"transmitted_w",m->mesh_transmitted_w);
            N(mesh,"absorbed_w",m->mesh_absorbed_w);
            ADD(o,"mesh_caustics",mesh);
        }
        I(o,"launched",m->launched);I(o,"deposits",m->deposits);I(o,"direct_arrivals_excluded",m->direct_arrivals);
        I(o,"camera_primary_paths",r->surface_path.paths-r->surface_path.first_interface_splits-r->surface_path.medium_splits-r->surface_path.internal_interface_splits);
        I(o,"camera_first_interface_splits",r->surface_path.first_interface_splits);
        I(o,"camera_reflections",r->surface_path.glass_reflections);
        I(o,"camera_transmissions",r->surface_path.glass_transmissions);
        I(o,"camera_total_internal_reflections",r->surface_path.glass_tir);
        I(o,"camera_source_hits_owned_by_map",r->surface_path.replaced_source_hits);
        ADD(o,"camera_replaced_source_xyz",spectral_json_vec(r->surface_path.film_replaced_source));
        json_object *a=json_object_new_array();if(!a)goto fail;
        ADD(o,"bands",a);
        for (int i=0;i<m->band_count;++i) {
            json_object *band=json_object_new_object();if(!band)goto fail;
            if (json_object_array_add(a,band)!=0) {json_object_put(band);goto fail;}
            const RuntimeSpectralBand *b=&m->bands[i];
            N(band,"vacuum_nm",b->nm);N(band,"width_nm",b->width_nm);
            N(band,"launched_w",b->launched_w);N(band,"deposited_w",b->watts);
            N(band,"all_receiver_w",b->receiver_w);N(band,"escaped_w",b->escaped_w);
            N(band,"glass_absorbed_w",b->glass_absorbed_w);N(band,"depth_limited_w",b->limited_w);
            N(band,"optical_loss_w",b->optical_loss_w);
            if (!c->medium && b->absorbed_w>0) { N(band,"stop_absorbed_w",b->absorbed_w); }
            if(c->medium) {
                N(band,"medium_absorbed_w",b->medium_absorbed_w);
                N(band,"medium_scattered_w",b->medium_scattered_w);
                N(band,"volume_caustic_scattered_w",b->first_scatter_w);
                I(band,"volume_caustic_deposits",b->collisions);
            }
            I(band,"deposits",b->count);
            ADD(band,"deposit_centroid_m",spectral_json_vec(b->watts>0?vec3_scale(b->moment,1/b->watts):vec3(0,0,0)));
        }
    }
    return o;
fail:json_object_put(o);return NULL;
}
json_object *RuntimeSpectralSurfacePath_JSON(const RuntimeSpectralPencil *p,const RuntimeSpectralReadout *readout,
    const RuntimeScene3D *scene,bool detailed,const char *status,const char *diagnostic) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    const RuntimeSpectralSurfacePathConfig *c=&p->surface_path;
    S(o,"schema","optic_v3_transport_v1");S(o,"route","surface_path_v1");S(o,"status",status);S(o,"diagnostic",diagnostic);
    bool glass=p->glass_id[0]!=0, mapped=glass && c->caustic_passes>0;
    S(o,"path_direction",mapped?"camera_to_light_and_forward_photons":"camera_to_light");
    S(o,"estimator",mapped?(c->medium?"camera_path_MIS_and_disjoint_surface_volume_caustics":
      "camera_path_MIS_and_disjoint_surface_caustics"):
      c->thermal_volume.id[0]?"thermal_grid_segment_and_angular_light_sampling":
      (c->thermal_plane_count || c->ember.id[0])?"native_incident_NEE_and_thermal_surface_MIS":
      c->native_sources?"native_incident_NEE_and_camera_continuation":"camera_path_light_BSDF_MIS");
    B(o,"ordinary_indirect",c->max_depth>1);B(o,"elastic_wavelengths",true);B(o,"photon_maps_used",mapped);
    if (glass) ADD(o,"smooth_glass",RuntimeSpectralSurfacePath_GlassReadoutJSON(p,readout));
    json_object *dielectric_f0 = NULL;
    for (int i = 0; i < c->material_count; ++i) {
        const RuntimeSpectralPathMaterial *mat = &c->materials[i];
        if (mat->ground_glass) {
            S(o,"ground_glass_model","reciprocal_lambertian");
            if (mat->thickness_m>0) S(o,"slab_coupling","parallel_faces_normal_chord");
        }
        if (!mat->opaque_dielectric) continue;
        if (!dielectric_f0) {
            dielectric_f0 = json_object_new_object();
            ADD(o,"opaque_dielectric_f0",dielectric_f0);
        }
        N(dielectric_f0,mat->object_id,mat->dielectric_f0);
    }
    bool authored = readout && readout->surface_path.authored_dielectric_count > 0;
    if (authored) {
        json_object *values = json_object_new_object();
        ADD(o,"authored_graph_dielectric_f0",values);
        for (int i = 0; i < readout->surface_path.authored_dielectric_count; ++i)
            N(values, readout->surface_path.authored_dielectrics[i].id,
              readout->surface_path.authored_dielectrics[i].f0);
    }
    S(o,"material_representation",authored?"authored_graph_dielectric_f0":dielectric_f0?"native_graph_with_explicit_dielectric_f0":c->native_materials?"native_rgb_basis_approximation":"explicit_spectral_reflectance");
    if (c->disk_count) {
        I(o,"studio_disk_count",c->disk_count);
        N(o,"studio_integrated_gain_sr",c->disk_mass);
        S(o,"studio_sampling","gain times solid angle; additive overlap; full mixture PDF");
    }
    S(o,"environment_policy",c->disk_count?"studio_disks_v1":c->sky?"explicit_spectral_sky_cap":"no_implicit_environment_illumination");
    S(o,"medium",c->thermal_volume.id[0]?"cell_centered_thermal_grid":
      c->medium?"homogeneous_HG_box":"vacuum");
    S(o,"component_partition",glass?(c->medium?
      "camera direct/indirect and volume; volume_caustic_subset is included in volume; caustic and caustic_bounce are surface-map contributions":
      "camera direct/indirect; caustic:first matte on camera path; caustic_bounce:after a matte camera interaction"):
      "direct:no_medium_no_prior_surface; surface_indirect:no_medium_prior_surface; volume:any_medium_scatter");
    ADD(o,"quality",quality_json(p));ADD(o,"sources",sources_json(p,scene,readout));
    if(readout) {
        I(o,"film_threads",readout->surface_path.film_threads);
        ADD(o,"film_components_xyz",components_json(&readout->surface_path,glass,c->medium));
        ADD(o,"scattering_orders",orders_json(&readout->surface_path));
        ADD(o,"linear_components",export_json(p,&readout->surface_path));
        ADD(o,"termination",termination_json(&readout->surface_path));
        if(c->thermal_plane_count) I(o,"thermal_surface_hit_events",readout->surface_path.thermal_surface_hits);
        if (c->thermal_volume.id[0]) {
            const RuntimeSpectralThermalVolume *grid=&c->thermal_volume;
            const RuntimeSpectralSurfacePathReadout *r=&readout->surface_path;
            json_object *volume=json_object_new_object();
            ADD(o,"thermal_volume",volume);
            S(volume,"id",grid->id);
            S(volume,"temperature_provenance",grid->source.checkpoint_sha256[0]?"physics_sim":"authored_optical");
            if (grid->source.checkpoint_sha256[0]) {
                I(volume,"source_time_us",grid->source.time_us);
                S(volume,"checkpoint_sha256",grid->source.checkpoint_sha256);
            }
            ADD(volume,"bounds_min_m",spectral_json_vec(grid->lower));
            ADD(volume,"bounds_max_m",spectral_json_vec(grid->upper));
            ADD(volume,"dimensions",spectral_json_vec(vec3(grid->dimensions[0],grid->dimensions[1],grid->dimensions[2])));
            S(volume,"sampling",grid->interpolate_cells?"cell_centered_trilinear":"cell_centered_constant");
            if (grid->asset_sha256[0]) {
                S(volume,"cells_asset_sha256",grid->asset_sha256);
                I(volume,"cells_asset_bytes",(size_t)grid->dimensions[0] * grid->dimensions[1] *
                    grid->dimensions[2] * SPECTRAL_THERMAL_VOLUME_ASSET_ROW_BYTES);
            }
            I(volume,"masked_cells",grid->masked_cells);I(volume,"emitting_cells",grid->emitting_cells);
            N(volume,"anisotropy",grid->g);B(volume,"scattering_enabled",grid->scatters);
            const RuntimeSpectralReactingOptics *reacting=&grid->reacting_optics;
            if (reacting->enabled) {
                json_object *optics=json_object_new_object();
                ADD(volume,"reacting_optics_v1",optics);
                N(optics,"reaction_emission_m2_per_w",reacting->reaction_emission_m2_per_w);
                N(optics,"soot_mass_absorption_m2_per_kg",reacting->soot_mass_absorption_m2_per_kg);
                N(optics,"smoke_mass_extinction_m2_per_kg",reacting->smoke_mass_extinction_m2_per_kg);
                N(optics,"smoke_single_scatter_albedo",reacting->smoke_single_scatter_albedo);
                I(optics,"reaction_cells",reacting->reaction_cells);
                I(optics,"hot_soot_cells",reacting->hot_soot_cells);
                I(optics,"smoke_cells",reacting->smoke_cells);
                if (reacting->visible_gas_spectrum_id[0]) {
                    json_object *gas=json_object_new_object();
                    ADD(optics,"visible_gas_emission_v1",gas);
                    S(gas,"spectrum_id",reacting->visible_gas_spectrum_id);
                    N(gas,"visible_fraction",reacting->visible_gas_fraction);
                    I(gas,"emitting_cells",reacting->visible_gas_cells);
                }
            }
            I(volume,"camera_or_delta_emission_events",r->thermal_volume_segments);
            I(volume,"scattering_events",r->thermal_volume_scattering);
            I(volume,"light_samples",r->thermal_volume_light_samples);
            I(volume,"light_contributions",r->thermal_volume_light_contributions);
        }
        ADD(o,"nonscattered_indirect",spectral_nonscattered_json(c,&readout->surface_path));
        ADD(o,"volume_light_diagnostics",spectral_volume_diagnostics_json(&readout->surface_path));
        ADD(o,"path_trace",trace_json(p,&readout->surface_path,detailed));
        ADD(o,"sample_audit",spectral_path_audit_json(c,&readout->surface_path));
    }
    return o;
fail:json_object_put(o);return NULL;
}
#undef ADD
#undef S
#undef N
#undef I
#undef B
