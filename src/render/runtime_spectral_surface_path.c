#include "render/runtime_spectral_rows.h"
_Thread_local RuntimeSpectralRows runtime_spectral_rows;
#include "runtime_spectral_native_material.h"
#include "runtime_spectral_glass.h"
#include "runtime_spectral_surface_path_internal.h"
#include "runtime_spectral_surface_path_budget.h"
#include "render/runtime_spectral_observer.h"
#include "render/runtime_spectral_volume.h"
#include "app/ray_tracing_sha256.h"
#include "render/runtime_incident_light_3d.h"
#include "render/runtime_specular_bsdf_3d.h"
#include "render/runtime_dielectric_transport_3d.h"
#include "render/runtime_scene_accel_3d_internal.h"
#include "render/runtime_surface_graph.h"
#include "render/runtime_opaque_response_3d.h"
#include "runtime_spectral_optical_capture.h"
#include <float.h>
#include <math.h>
#include <json-c/json.h>
#include <stdlib.h>
#include <string.h>

#include "runtime_spectral_solar.h"
#include "runtime_spectral_lens_bench_impl.h"

/* Only the coordinator allocates and frees this object. Band workers copy
 * state by value and borrow the immutable trailing table through bindings. */
typedef struct {
    RuntimeSpectralSurfacePath state;
    SpectralPrimitiveBinding bindings[];
} SpectralFrameStorage;

static bool supported(const RuntimeSpectralPencil *profile,const RuntimeScene3D *scene,
    SpectralFrameStorage *storage,char *diag,size_t size) {
    RuntimeSpectralSurfacePath *state=&storage->state;
    int *glass=&state->glass_primitive;
    int authored=0;
    int count=profile->glass_count;
    const RuntimeSpectralGlass *rows=profile->glasses;
    if (!count && profile->glass_id[0]) {
        state->fallback=(RuntimeSpectralGlass){.bk7=profile->use_n_bk7,.ior=profile->constant_ior,
            .absorption=profile->surface_path.caustic_absorption};
        strcpy(state->fallback.id,profile->glass_id);
        rows=&state->fallback; count=1;
    }
    bool bound[SPECTRAL_PATH_MATERIALS]={0};
    const RuntimeSpectralSurfacePathConfig *p=&profile->surface_path;
    bool hybrid=profile->glass_id[0]!=0;
    bool allow_native_fallback = hybrid;
    for (int i = 0; i < p->material_count; ++i)
        allow_native_fallback |= p->materials[i].opaque_dielectric;
    *glass=-1;
    if (hybrid && p->caustic_passes && (p->native_sources || p->thermal_plane_count)) {
        snprintf(diag,size,"surface_path_v1: glass %s cannot map caustics from %s; use passes=0 for path continuation",
                 profile->glass_id,p->thermal_plane_count?p->emission[0].object_id:"native room lights");
        return false;
    }
    if(scene->volume.enabled || scene->curveInstanceCount) {
        snprintf(diag,size,"surface_path_v1: use planes, boxes or meshes and an explicit homogeneous box for a medium");return false;
    }
    state->native_transport = spectral_native_scene(profile);
    bool used[SPECTRAL_PATH_MATERIALS]={0};
    for(int i=0;i<scene->primitiveCount;++i) {
        SpectralPrimitiveBinding *binding=&storage->bindings[i];
        binding->material=-1;
        const RuntimePrimitive3D *prim=&scene->primitives[i];
        if(prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_PLANE && prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_RECT_PRISM &&
           prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH) {
            snprintf(diag,size,"surface_path_v1: unsupported primitive %s",prim->source.objectId);return false;
        }
        int slot=0;
        while (slot<count && strcmp(prim->source.objectId,rows[slot].id)) ++slot;
        if (slot<count) {
            if (bound[slot] || prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH ||
                !RuntimeSpectralFilm_IsClosedMesh(rows[slot].id)) {
                snprintf(diag,size,"surface_path_v1: glass %s requires one closed runtime mesh",rows[slot].id);
                return false;
            }
            bound[slot]=true;
            binding->glass=&rows[slot];
            if (!slot) *glass=i;
            continue;
        }
        int j=0;
        while(j<p->material_count && strcmp(prim->source.objectId,p->materials[j].object_id))++j;
        const RuntimeSpectralPathMaterial *row=j<p->material_count ? &p->materials[j] : NULL;
        if (spectral_receiver(row) && (!spectral_receiver_valid(row) || p->medium || p->native_sources || p->area_continuation ||
            p->sky || p->thermal_plane_count || p->thermal_volume.id[0] || p->ember.id[0] ||
            (prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH &&
             !(row->ground_glass && row->thickness_m==0 && prim->kind==RUNTIME_PRIMITIVE_3D_KIND_PLANE)))) {
            snprintf(diag,size,"surface_path_v1: %s requires a mesh or ground-glass plane in vacuum with one area source",prim->source.objectId);
            return false;
        }
        if (p->subject_half_slope>0 && row && (row->mirror || row->ggx) && row->two_sided &&
            prim->kind==RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH) {
            used[j]=true;binding->material=j;continue;
        }
        if (hybrid && p->caustic_passes && !spectral_receiver(row) && prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_PLANE &&
            (prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH || p->medium ||
             j==p->material_count || !spectral_black_stop(&p->materials[j]))) {
            snprintf(diag,size,"surface_path_v1: caustic map for %s requires a matte plane receiver; %s needs diffuse_mesh, ground_glass or a black stop in vacuum",profile->glass_id,prim->source.objectId);
            return false;
        }
        bool dielectric = j < p->material_count && p->materials[j].opaque_dielectric;
        bool graph_dielectric = j == p->material_count &&
            RuntimeSurfaceGraphDielectricF0(prim->source.sceneObjectIndex, &binding->graph_f0);
        binding->graph_dielectric=graph_dielectric;
        if (graph_dielectric && ++authored>SPECTRAL_PATH_MATERIALS) {
            snprintf(diag,size,"surface_path_v1: %s exceeds 32 authored dielectric readback slots, "
                     "reduce graph overrides or use explicit opaque_dielectric rows",prim->source.objectId);
            return false;
        }
        if ((dielectric || graph_dielectric) && p->caustic_passes) {
            snprintf(diag,size,"surface_path_v1: opaque_dielectric %s requires camera-path transport (caustic passes=0)",prim->source.objectId);
            return false;
        }
        if(dielectric || graph_dielectric || p->native_materials || (j==p->material_count && allow_native_fallback && !p->caustic_passes)) {
            RuntimeMaterialPayload3D payload;
            if(!RuntimeMaterialPayload3D_ResolveFromSceneObjectIndex(prim->source.sceneObjectIndex,&payload) ||
               !payload.valid) {
                snprintf(diag,size,"surface_path_v1: object %s needs opaque material or explicit smooth_glass on a closed mesh",prim->source.objectId);return false;
            }
            const double *f0 = dielectric ? &p->materials[j].dielectric_f0 : NULL;
            RuntimeOpaqueResponse3D response;
            if (!spectral_native_response(&payload, f0, state->native_transport, &response)) {
                snprintf(diag,size,"surface_path_v1: object %s has unsupported transmission",prim->source.objectId);return false;
            }
            if (dielectric) used[j] = true;
            binding->material = dielectric ? j : -1;
            continue;
        }
        if(j==p->material_count) {snprintf(diag,size,"surface_path_v1: missing spectral material for %s",prim->source.objectId);return false;}
        if (hybrid && p->caustic_passes && (p->materials[j].ggx || p->materials[j].mirror)) {
            snprintf(diag,size,"surface_path_v1: caustic receiver %s for glass %s must be diffuse",prim->source.objectId,profile->glass_id);return false;
        }
        if (p->materials[j].mirror && (p->medium || prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_PLANE)) {
            snprintf(diag,size,"surface_path_v1: mirrors require planes in vacuum");return false;
        }
        used[j]=true;binding->material=j;
    }
    for (int k=0;k<count;++k) if (!bound[k]) {
        snprintf(diag,size,"surface_path_v1: missing glass object %s", rows[k].id);return false;
    }
    for(int j=0;j<p->material_count;++j)if(!used[j]) {
        snprintf(diag,size,"surface_path_v1: unused spectral material %s",p->materials[j].object_id);return false;
    }
    int sources = 0;
    for(int i=0;p->native_sources && i<scene->lightSet.lightCount;++i) {
        const RuntimeLightSource3D *source=&scene->lightSet.lights[i];
        if (!source->enabled || (state->native_transport &&
            source->origin == RUNTIME_LIGHT_SOURCE_3D_ORIGIN_MATERIAL_EMITTER)) continue;
        if (++sources > 32) {
            snprintf(diag,size,"surface_path_v1: at most 32 native sources are qualified");return false;
        }
        if(!RuntimeIncidentLight3D_SampleCount(source) || source->origin==RUNTIME_LIGHT_SOURCE_3D_ORIGIN_MATERIAL_EMITTER) {
            snprintf(diag,size,"surface_path_v1: source %s has no qualified native incident-light adapter",source->id);return false;
        }
    }
    return true;
}

void RuntimeSpectralSurfacePath_SetPixelConsumer(RuntimeSpectralSurfacePath *state,
                                                RuntimeSpectralPixelConsumer consumer,
                                                void *context) {
    state->pixel_consumer = consumer;
    state->pixel_consumer_context = context;
}

void RuntimeSpectralSurfacePath_Defaults(RuntimeSpectralPencil *p) {
    p->glass_count=0;
    p->glass_id[0]=0;
    memset(p->glasses,0,sizeof(p->glasses));
    p->surface_path=(RuntimeSpectralSurfacePathConfig){.enabled=true,.native_sources=true,.native_materials=true,.linear_components=true,
        .samples=512,.max_depth=12,.seed=19,.caustic_cell_m=.04,.knot_count=2,.knots={{380,1},{780,1}}};
    p->exposure=1;p->soft_display=true;
}

#include "runtime_glass_bounds.h"

static double glass_bounds(const RuntimeScene3D *scene,int glass,Vec3 *lo,Vec3 *hi) {
    RuntimeSceneAcceleration3DInstanceBounds *bounds=NULL;
    int count=0;double radius=0;
    if (!RuntimeSceneAcceleration3D_CaptureInstanceBounds(scene,&bounds,&count,NULL)) return 0;
    for (int i=0;i<count;++i) if (bounds[i].primitiveIndex==glass) {
        if (lo) *lo=bounds[i].min;
        if (hi) *hi=bounds[i].max;
        Vec3 extents=vec3_sub(bounds[i].max,bounds[i].min);
        radius=.03*fmax(extents.x,fmax(extents.y,extents.z));
        break;
    }
    RuntimeSceneAcceleration3D_FreeInstanceIdentityMaps(bounds,count);
    free(bounds);
    return radius;
}

/* Prove that the entire source rectangle starts in air. A separating
 * projection is sufficient, even for an oblique source. */
static bool emitter_clear(const RuntimeSpectralSurfacePathConfig *p, GlassBound g) {
    Vec3 center=vec3_scale(vec3_add(g.lo,g.hi),.5);
    Vec3 half=vec3_scale(vec3_sub(g.hi,g.lo),.5);
    Vec3 axes[]={vec3(1,0,0),vec3(0,1,0),vec3(0,0,1),p->normal,p->axis_u,p->axis_v};
    for (int k=0;k<6;++k) {
        Vec3 a=axes[k];
        double radius=fabs(a.x)*half.x+fabs(a.y)*half.y+fabs(a.z)*half.z+
            .5*(p->width*fabs(vec3_dot(a,p->axis_u))+p->height*fabs(vec3_dot(a,p->axis_v)));
        if (fabs(vec3_dot(a,vec3_sub(p->origin,center)))>radius+1e-6) return true;
    }
    return false;
}

static bool setup_caustics(RuntimeSpectralSurfacePath *state,char *diag,size_t size) {
    const RuntimeSpectralPencil *profile=state->profile;
    const RuntimeSpectralSurfacePathConfig *p=&profile->surface_path;
    if (state->glass_primitive<0 || p->caustic_passes==0) return true;
    RuntimeSpectralPencil *map=state->photon_profile=malloc(sizeof(*map));
    if (!map) {snprintf(diag,size,"surface_path_v1: cannot allocate caustic profile");return false;}
    *map=*profile;
    /* Canonicalize the private map copy. Camera bindings retain their own order. */
    for (int i=1;i<map->glass_count;++i) {
        RuntimeSpectralGlass g=map->glasses[i];
        int j=i;
        while (j && strcmp(g.id,map->glasses[j-1].id)<0) {
            map->glasses[j]=map->glasses[j-1];
            --j;
        }
        map->glasses[j]=g;
    }
    if (map->glass_count>1) {
        strcpy(map->glass_id,map->glasses[0].id);
        map->constant_ior=map->glasses[0].ior;
        map->use_n_bk7=map->glasses[0].bk7;
    }
    if (!(map->receiver_radius_m>0)) {
        for (int i=0;i<state->scene->primitiveCount;++i)
            if (state->bindings[i].glass)
                map->receiver_radius_m=fmax(map->receiver_radius_m,glass_bounds(state->scene,i,NULL,NULL));
    }
    if (!(map->receiver_radius_m>0)) {
        snprintf(diag,size,"surface_path_v1: cannot resolve caustic radius from glass bounds");return false;
    }
    map->exterior_ior=1;
    map->fresnel_camera_samples=1; /* Sample the smooth Fresnel branches in the forward tracer. */
    map->map=(RuntimeSpectralMapConfig){.enabled=true,.samples=p->caustic_passes*p->caustic_photons_per_pass,
        .bins=p->caustic_bands,.source_count=1,.seed=(unsigned)p->caustic_seed,.absorption_per_m=map->glass_count>1 ? 0 : p->caustic_absorption};
    RuntimeSpectralLamp *lamp=&map->map.sources[0];
    lamp->origin=p->origin;lamp->direction=p->normal;lamp->nlines=p->line_count;lamp->nknots=p->knot_count;
    double projected_area=M_PI*p->width*p->height;
    for (int i=0;i<p->line_count;++i)
        lamp->lines[i]=(RuntimeSpectralLine){p->lines[i].nm,p->lines[i].watts*projected_area};
    for (int i=0;i<p->knot_count;++i)
        lamp->knots[i]=(RuntimeSpectralKnot){p->knots[i].nm,p->knots[i].watts_per_nm*projected_area};
    return true;
}

static bool nonzero_curve(const RuntimeSpectralCurve *curve) {
    for (int i=0;i<curve->count;++i) if (curve->points[i][1]>0) return true;
    return false;
}

static bool prepare_caustic_medium(RuntimeSpectralPencil *map,char *diag,size_t size) {
    const RuntimeSpectralSurfacePathConfig *p=&map->surface_path;
    if (!p->medium || (!nonzero_curve(&p->sigma_s) && !nonzero_curve(&p->sigma_a))) return true;
    RuntimeSpectralVolumeConfig cfg={.kind=SPECTRAL_VOLUME_BOX,.lo=p->medium_lo,.hi=p->medium_hi,
        .absorption=p->sigma_a,.scattering=p->sigma_s,.g=p->g,.cell_m=p->caustic_cell_m};
    RayTracingSha256Context hash;
    ray_tracing_sha256_init(&hash);
    const char tag[]="ordinary-glass-homogeneous-v1";
    ray_tracing_sha256_update(&hash,tag,sizeof(tag));
    ray_tracing_sha256_update(&hash,&cfg.cell_m,sizeof(cfg.cell_m));
    ray_tracing_sha256_update(&hash,&cfg.g,sizeof(cfg.g));
    ray_tracing_sha256_update(&hash,&cfg.absorption.count,sizeof(cfg.absorption.count));
    ray_tracing_sha256_update(&hash,cfg.absorption.points,(size_t)cfg.absorption.count*sizeof(cfg.absorption.points[0]));
    ray_tracing_sha256_update(&hash,&cfg.scattering.count,sizeof(cfg.scattering.count));
    ray_tracing_sha256_update(&hash,cfg.scattering.points,(size_t)cfg.scattering.count*sizeof(cfg.scattering.points[0]));
    ray_tracing_sha256_finish_hex(&hash,cfg.profile_hash);
    map->active_volume=RuntimeSpectralVolume_Load(&cfg,diag,size);
    return map->active_volume!=NULL;
}

bool RuntimeSpectralSurfacePath_SurfaceMapKey(const RuntimeSpectralSurfacePath *state,
                                             unsigned seed,char key[65]) {
    if (!state->photon_profile) return false;
    RuntimeSpectralPencil map=*state->photon_profile;
    map.active_volume=NULL;
    char diag[256];
    if (!prepare_caustic_medium(&map,diag,sizeof(diag))) return false;
    map.map.seed=seed;
    RuntimeSpectralSurfaceMap_Key(&map,state->scene,key);
    RuntimeSpectralVolume_Free(map.active_volume);
    return true;
}

static bool build_caustics(RuntimeSpectralSurfacePath *state,RuntimeSpectralReadout *out,char *diag,size_t size) {
    if (state->photon_profile && !state->caustic_map) {
        memset(&state->caustic_stats,0,sizeof(state->caustic_stats));
        state->volume_caustics=state->profile->surface_path.medium &&
            nonzero_curve(&state->profile->surface_path.sigma_s);
        if (!prepare_caustic_medium(state->photon_profile,diag,size)) return false;
        bool old=RuntimeRay3D_SetInclusiveTriangleEdges(true);
        state->caustic_map=RuntimeSpectralSurfaceMap_Build(state->photon_profile,state->scene,&state->caustic_stats);
        RuntimeRay3D_SetInclusiveTriangleEdges(old);
        if (!state->caustic_map) {
            RuntimeSpectralVolume_Free(state->photon_profile->active_volume);
            state->photon_profile->active_volume=NULL;
            snprintf(diag,size,"surface_path_v1: could not build smooth glass caustic map");return false;
        }
        RuntimeSpectralSurfaceMap_Key(state->photon_profile,state->scene,state->caustic_stats.key);
        if (state->photon_profile->active_volume)
            RuntimeSpectralSurfaceMap_LaunchKey(state->photon_profile,state->scene,state->caustic_stats.launch_key);
    }
    if (state->photon_profile) {
        out->map=state->caustic_stats;
        out->surface_path.caustic_radius_m=state->photon_profile->receiver_radius_m;
    }
    return true;
}

static double observer_importance(double nm) {
    Vec3 xyz=RuntimeSpectral_CIE1931(nm);
    /* A positive floor keeps support even at the edges of the visible band. */
    return 0.05 + xyz.x + xyz.y + xyz.z;
}

RuntimeSpectralSurfacePath *RuntimeSpectralSurfacePath_Create(const RuntimeSpectralPencil *profile,
    const RuntimeScene3D *scene,int width,int height,char *diag,size_t size) {
    const RuntimeSpectralSurfacePathConfig *p=&profile->surface_path;
    /* Deposited XYZ bypasses the camera-band weights. Do not combine
     * that physical screen path with a second modeled taking lens. */
    if (p->lens_model && p->deposited_xyz) {
        snprintf(diag,size,"Modeled camera lenses require camera-band transport");
        return NULL;
    }
    if (p->lens_model && !(
        p->lens_focus_distance_m>=.30 && p->lens_focus_distance_m<=1e6 &&
        p->lens_aperture_diameter_m>=.004 && p->lens_aperture_diameter_m<=.028)) {
        snprintf(diag,size,"Modeled lens requires focus >= 0.30 m and a 4 to 28 mm aperture");
        return NULL;
    }
    if (p->lens_model) {
        const SpectralPrescription *lens = solar_definition(p);
        double scale;
        if (!lens || !SpectralPrescriptionValid(lens)) {
            snprintf(diag,size,"Invalid modeled lens construction");
            return NULL;
        }
        double film = solar_focus(lens, p->lens_focus_distance_m, &scale);
        if (!isfinite(film) || !isfinite(scale) || scale < 1e-6 || film <= lens->faces[2*lens->count-1].z) {
            snprintf(diag,size,"Modeled lens cannot focus behind the last element");
            return NULL;
        }
    }
    if(width<1 || height<1 || width>4096 || height>4096 || p->samples<1 || p->samples>8192 ||
       p->max_depth<1 || p->max_depth>12 || !spectral_glass_budget_valid(profile) ||
       (int64_t)width*height*p->samples*(p->max_depth+spectral_glass_reserve(profile))*
           spectral_path_max_branches(p)>INT64_C(1200000000)) {
        snprintf(diag,size,"surface_path_v1: invalid film or work budget (%d x %d, %d SPP, depth %d, reserve %d, branches %d, limit 1200000000)",
                 width,height,p->samples,p->max_depth,spectral_glass_reserve(profile),spectral_path_max_branches(p));
        return NULL;
    }
    for(int i=0;i<p->probe_count;++i)if(p->probes[i].x>=width || p->probes[i].y>=height) {
        snprintf(diag,size,"surface_path_v1: probe %s lies outside the effective film",p->probes[i].name);return NULL;
    }
    if(p->trace_enabled && (p->trace_x>=width || p->trace_y>=height || p->trace_sample>=p->samples)) {
        snprintf(diag,size,"surface_path_v1: path_trace lies outside the effective film/sample range");return NULL;
    }
    if(p->sample_audit_enabled && (p->sample_audit_x<0 || p->sample_audit_y<0 ||
       p->sample_audit_x>=width || p->sample_audit_y>=height ||
       p->sample_audit_limit<1 || p->sample_audit_limit>SPECTRAL_SAMPLE_AUDIT_LIMIT)) {
        snprintf(diag,size,"surface_path_v1: sample_audit lies outside effective film or retained limit");return NULL;
    }
    if (p->material_count<0 || p->material_count>SPECTRAL_PATH_MATERIALS ||
        scene->primitiveCount<1 || !scene->primitives ||
        (size_t)scene->primitiveCount>(SIZE_MAX-sizeof(SpectralFrameStorage))/sizeof(SpectralPrimitiveBinding)) {
        snprintf(diag,size,"surface_path_v1: invalid material or primitive count");return NULL;
    }
    size_t bytes=sizeof(SpectralFrameStorage)+(size_t)scene->primitiveCount*sizeof(SpectralPrimitiveBinding);
    SpectralFrameStorage *storage=calloc(1,bytes);
    if(!storage) {snprintf(diag,size,"surface_path_v1: cannot allocate %zu bytes for frame bindings",bytes);return NULL;}
    RuntimeSpectralSurfacePath *state=&storage->state;
    state->profile=profile;state->scene=scene;
    state->binding_count=scene->primitiveCount;
    state->bindings=storage->bindings;
    if(!supported(profile,scene,storage,diag,size)) {free(storage);return NULL;}
    if (RuntimeSpectralPencil_HasElementOptics(profile)) {
        GlassBound glass[SPECTRAL_PATH_MATERIALS];
        int n=0;
        for (int i=0;i<scene->primitiveCount;++i)
            if (state->bindings[i].glass) glass[n++]=(GlassBound){.primitive=i,.id=state->bindings[i].glass->id};
        if (!glass_separation(scene,glass,n,p->lens_aperture_diameter_m,diag,size)) {
            free(storage);return NULL;
        }
        for (int i=0;p->caustic_passes && i<n;++i) {
            if (p->subject_half_slope>0) {
                Vec3 n=vec3_cross(p->pupil_u,p->pupil_v);
                Vec3 mid=vec3_scale(vec3_add(glass[i].lo,glass[i].hi),.5);
                Vec3 r=vec3_scale(vec3_sub(glass[i].hi,glass[i].lo),.5);
                if (fabs(vec3_dot(vec3_sub(mid,p->pupil_center),n))<=
                    fabs(n.x)*r.x+fabs(n.y)*r.y+fabs(n.z)*r.z) {
                    snprintf(diag,size,"pupil plane intersects glass bounds %s",glass[i].id);
                    free(storage);return NULL;
                }
            }
            if (!emitter_clear(p,glass[i])) {
                snprintf(diag,size,"move area source clear of glass %s bounds",glass[i].id);
                free(storage);return NULL;
            }
        }
    }
    if (p->area_continuation && !(glass_bounds(scene,state->glass_primitive,&state->guide_lo,&state->guide_hi)>0)) {
        snprintf(diag,size,"surface_path_v1: missing glass bounds for window guidance");
        free(storage);return NULL;
    }
    if(!spectral_path_prepare_sources(state,diag,size)) {RuntimeSpectralSurfacePath_Free(state);return NULL;}
    const RuntimeSpectralThermalVolume *grid = &p->thermal_volume;
    state->thermal_cells = grid->cells;
    if (grid->asset_path[0]) {
        size_t count = (size_t)grid->dimensions[0] * grid->dimensions[1] * grid->dimensions[2];
        state->owned_thermal_cells = malloc(count * sizeof(*state->owned_thermal_cells));
        if (!state->owned_thermal_cells ||
            !RuntimeSpectralThermalVolume_ReadAsset(grid, NULL, state->owned_thermal_cells)) {
            snprintf(diag, size, "surface_path_v1: thermal grid asset allocation or verification failed");
            RuntimeSpectralSurfacePath_Free(state);
            return NULL;
        }
        state->thermal_cells = state->owned_thermal_cells;
    }
    spectral_thermal_prepare_light(state);
    const RuntimeSpectralReactingOptics *reacting = &p->thermal_volume.reacting_optics;
    if (reacting->visible_gas_cells) {
        const RuntimeSpectralCurve *band = &reacting->visible_gas_spectrum;
        RuntimeSpectralKnot proposal[SPECTRAL_MAP_KNOTS];
        for (int i = 0; i < band->count; ++i)
            proposal[i] = (RuntimeSpectralKnot){band->points[i][0], 1 + 100 * band->points[i][1]};
        state->spectrum = RuntimeSpectral_Prepare(proposal, band->count, NULL, 0);
    } else if (!p->native_sources && p->thermal_plane_count) {
        RuntimeSpectralKnot uniform[]={{380,1},{780,1}};
        state->area_spectrum=RuntimeSpectral_Prepare(p->knots,p->knot_count,p->lines,p->line_count);
        if (!state->area_spectrum) {
            snprintf(diag,size,"surface_path_v1: invalid area spectrum");
            RuntimeSpectralSurfacePath_Free(state);return NULL;
        }
        state->spectrum=RuntimeSpectral_Prepare(uniform,2,p->lines,p->line_count);
    } else {
        state->spectrum = RuntimeSpectral_Prepare(p->knots, p->knot_count, p->lines, p->line_count);
    }
    if(!state->spectrum) {snprintf(diag,size,"surface_path_v1: invalid spectrum or unrepresentable CDF mass");RuntimeSpectralSurfacePath_Free(state);return NULL;}
    if (p->observer_sampling) {
        state->camera_proposal=RuntimeSpectral_Reweight(state->spectrum,observer_importance);
        if (!state->camera_proposal) {
            snprintf(diag,size,"surface_path_v1: invalid observer proposal");
            RuntimeSpectralSurfacePath_Free(state);
            return NULL;
        }
    }
    if (!setup_caustics(state,diag,size)) {RuntimeSpectralSurfacePath_Free(state);return NULL;}
    for(int i=380;i<780;++i)state->native_normalization+=RuntimeSpectral_CIE1931(i+.5).y;
    if (p->film_worker_limit>0) {
        RuntimeNative3DResourceBudget budget={.maxWorkerThreads=p->film_worker_limit};
        RuntimeSpectralSurfacePath_SetWorkerBudget(state,height,&budget);
    }
    return state;
}
void RuntimeSpectralSurfacePath_GetMetadata(const RuntimeSpectralSurfacePath *state,
    const RuntimeScene3D *scene,RuntimeSpectralReadout *out) {
    RuntimeSpectralSurfacePathReadout *s=&out->surface_path;
    s->authored_dielectric_count = 0;
    for (int i = 0; i < scene->primitiveCount; ++i) {
        const RuntimePrimitive3D *prim = &scene->primitives[i];
        if (!state->bindings[i].graph_dielectric) continue;
        int slot = s->authored_dielectric_count++;
        snprintf(s->authored_dielectrics[slot].id, sizeof(s->authored_dielectrics[slot].id),
                 "%s", prim->source.objectId);
        s->authored_dielectrics[slot].f0 = state->bindings[i].graph_f0;
    }
    s->source_count=state->profile->surface_path.native_sources?state->source_count:1;
    for (int i = 0; i < state->profile->surface_path.thermal_plane_count; ++i) {
        s->surface_emission_area_m2[i] = state->thermal_planes[i].area_m2;
        s->growth_burn_area_m2[i] = state->thermal_planes[i].burn_area_m2;
    }
    s->thermal_sources=state->emitting_plane_count + state->ember_emits +
        (state->profile->surface_path.thermal_volume.emitting_cells>0);
    for(int i=0;i<s->source_count;++i) {
        const RuntimeLightSource3D *source=state->profile->surface_path.native_sources?
            &scene->lightSet.lights[state->native_source_indices[i]]:NULL;
        snprintf(s->sources[i].id,sizeof(s->sources[i].id),"%s",source?source->id:state->profile->surface_path.sky?"sky":"area");
        s->sources[i].kind=source?source->kind:-1;s->sources[i].radiometry=source?source->radiometryMode:-1;
    }
}
void RuntimeSpectralSurfacePath_Free(RuntimeSpectralSurfacePath *state) {
    if(state) {
        for (int i=0;i<SPECTRAL_THERMAL_PLANES;++i) free(state->thermal_planes[i].faces);
        spectral_components_abort(state->component_writer);
        RuntimeSpectralSurfaceMap_Free(state->caustic_map);
        if (state->photon_profile)
            RuntimeSpectralVolume_Free(state->photon_profile->active_volume);
        free(state->photon_profile);
        free(state->owned_thermal_cells);
        RuntimeSpectral_Free(state->camera_proposal);
        RuntimeSpectral_Free(state->area_spectrum);RuntimeSpectral_Free(state->spectrum);
        free((SpectralFrameStorage *)state);
    }
}

bool RuntimeSpectralSurfacePath_Region(RuntimeSpectralSurfacePath *state,
    const RuntimeNative3DPreparedFrame *frame,int x0,int y0,int x1,int y1,uint8_t *pixels,float *radiance,
    int stride,RuntimeSpectralReadout *out,const RuntimeNative3DTileSchedulerCancelToken *cancel,
    char *diag,size_t size) {
    state->scene=frame->traceScene?frame->traceScene:&frame->scene;
    if (state->scene->primitiveCount!=state->binding_count) {
        snprintf(diag,size,"surface_path_v1: scene changed after binding, prepare the frame again");
        return false;
    }
    const RuntimeSpectralPencil *profile=state->profile;
    const RuntimeSpectralSurfacePathConfig *p=&profile->surface_path;
    if(frame->physicalAtmosphere || x0<0 || y0<0 || x1>frame->width || y1>frame->height) {
        snprintf(diag,size,"surface_path_v1: unsupported atmosphere or film region");return false;
    }
    if (RuntimeNative3DTileSchedulerCancelToken_IsRequested(cancel)) {
        snprintf(diag,size,"surface_path_v1: canceled before caustic or film work");return false;
    }
    if (!build_caustics(state,out,diag,size)) return false;
    bool previous=RuntimeRay3D_SetInclusiveTriangleEdges(true),ok=true;
    const RuntimeSpectralProfile *proposal=state->camera_proposal ? state->camera_proposal : state->spectrum;
    double total=RuntimeSpectral_TotalWatts(proposal);
    /* A paired stream has identical pixel and lens draws. Cache unshaded
     * geometry only. Limit scratch per concurrent band and fall back on OOM. */
    int pairs=p->paired_sampling && !p->lens_model ? p->samples/2 : 0;
    if (pairs>128) pairs=128;
    SpectralPrimary *primary=pairs ? malloc(sizeof(*primary)*pairs) : NULL;
    for(int y=y0;y<y1 && ok;++y)for(int x=x0;x<x1 && ok;++x) {
        Vec3 surface_view={0};
        RuntimeSpectralPathProbe value={0};double sum_y2=0;
        uint64_t pixel=(uint64_t)y*frame->width+x;
        double shift=RuntimeSpectral_Uniform64(pixel^((uint64_t)p->seed<<32));
        /* The grid is frozen before this pass. Never stop on this pixel's
         * own draws, which would bias rare high-contribution paths. */
        int spp=p->samples;
        if (p->sample_grid[0] && p->sample_grid[(16*y/frame->height)*16+16*x/frame->width]=='0')
            spp=(spp+1)/2;
        for(int sample=0;sample<spp && total>0;++sample) {
            if((sample%64)==0 && RuntimeNative3DTileSchedulerCancelToken_IsRequested(cancel)) {
                snprintf(diag,size,"surface_path_v1: canceled before pixel commitment");ok=false;break;
            }
            RuntimeSpectralDraw draw;double u=(sample+shift)/spp;
            if(!RuntimeSpectral_Sample(proposal,u,&draw)) {snprintf(diag,size,"surface_path_v1: wavelength proposal failed");ok=false;break;}
            /* Reuse transport draws across opposite CDF strata. Every wavelength
             * retains its own PDF and path evaluation. Odd counts leave one singleton. */
            unsigned stream=p->paired_sampling ? sample%((spp+1)/2) : sample;
            PathRandom rng=spectral_path_random_init(pixel,(unsigned)p->seed,stream,p->camera_qmc);
            if (primary && stream<(unsigned)pairs) {
                rng.primary=&primary[stream];
                rng.reuse_primary=stream!=(unsigned)sample;
            }
            double px=x+spectral_path_random(&rng)-.5,py=y+spectral_path_random(&rng)-.5;
            Ray3D ray=RuntimeCameraProjector3D_MakePrimaryRay(&frame->projector,px,py);
            double lens_weight=1;
            if (p->lens_aperture_diameter_m > 0.0) {
                PathRandom aperture_rng = rng;
                spectral_path_random_fork(&aperture_rng, UINT64_C(0xe93ac59f6957ac91));
                double radius_sample = spectral_path_random(&aperture_rng);
                double angle_sample = spectral_path_random(&aperture_rng);
                if (p->lens_model)
                    lens_weight=solar_camera_ray(&frame->projector,p,draw.nm,radius_sample,angle_sample,&ray);
                else ray = RuntimeCameraProjector3D_ApplyThinLens(&frame->projector, ray,
                    p->lens_focus_distance_m, p->lens_aperture_diameter_m,
                    radius_sample, angle_sample);
            }
            bool traced=p->trace_enabled && x==p->trace_x && y==p->trace_y && sample==p->trace_sample;
            bool audit=p->sample_audit_enabled && x==p->sample_audit_x && y==p->sample_audit_y;
            unsigned long long hits_before=out->surface_path.source_hit,volume_before=out->surface_path.volume_events;
            PathSignal signal={0};
            if(lens_weight>0) signal=spectral_path_trace(state,ray,draw.nm,draw.measure,&rng,&out->surface_path,traced?&out->surface_path:NULL);
            if(state->optical_sites)
                ((OpticalSite*)state->optical_sites)[pixel]=(OpticalSite){signal.face,signal.peer,
                    signal.screen_xyz,signal.rho,signal.tau,signal.prim,signal.face_tri,signal.peer_tri};
            if(signal.failed) {snprintf(diag,size,"surface_path_v1: %s on %s at pixel(%d,%d), sample %d",signal.failure_reason?signal.failure_reason:"path evaluation failed",signal.failure_object?signal.failure_object:"scene",x,y,sample);ok=false;break;}
            double spectrum = p->native_sources || state->area_spectrum ? 1 : RuntimeSpectral_Value(state->spectrum, draw.nm, draw.measure);
            double weight = (spectrum / draw.probability)*lens_weight;
            if(traced && out->surface_path.trace_count) {
                RuntimeSpectralPathEvent *first=&out->surface_path.trace[0];
                first->wavelength_pdf=draw.probability;first->wavelength_weight=weight;first->wavelength_is_line=draw.measure==SPECTRAL_LINE;
            }

            Vec3 color=vec3_scale(RuntimeSpectral_CIE1931(draw.nm),weight);
            if (p->output_component>=VIEW_BASE_COLOR) {
                Vec3 v=p->output_component>=VIEW_DIRECT_DIFFUSE ?
                    vec3_scale(color,signal.surface_view.x) : signal.surface_view;
                surface_view=vec3_add(surface_view,vec3_scale(v,1.0/spp));
            }
            if(audit)spectral_path_audit_sample(&out->surface_path,p->sample_audit_limit,sample,draw.nm,weight,px,py,color,&signal,
                out->surface_path.source_hit-hits_before,out->surface_path.volume_events-volume_before);
            value.direct=vec3_add(value.direct,vec3_scale(color,signal.direct/spp));
            value.indirect=vec3_add(value.indirect,vec3_scale(color,signal.indirect/spp));
            value.volume=vec3_add(value.volume,vec3_scale(color,signal.volume/spp));
            value.volume_caustic=vec3_add(value.volume_caustic,vec3_scale(color,signal.volume_caustic/spp));
            if (signal.replaced_source>0)
                out->surface_path.film_replaced_source=vec3_add(out->surface_path.film_replaced_source,
                    vec3_scale(color,signal.replaced_source/spp));
            value.caustic=vec3_add(value.caustic,vec3_scale(color,signal.caustic/spp));
            value.caustic_bounce=vec3_add(value.caustic_bounce,vec3_scale(color,signal.caustic_bounce/spp));
            double sy=color.y*(signal.direct+signal.indirect+signal.volume+signal.caustic+signal.caustic_bounce);
            if (p->deposited_xyz) {
                value.caustic=vec3_add(value.caustic,vec3_scale(signal.screen_xyz,1.0/spp));
                sy+=signal.screen_xyz.y;
            }
            sum_y2+=sy*sy;
            for(int k=0;k<4;++k) {
                value.volume_order[k]=vec3_add(value.volume_order[k],vec3_scale(color,signal.volume_order[k]/spp));
                if(signal.volume_order[k]!=0)++out->surface_path.volume_order_contributions[k];
            }
            for(int k=0;k<5;++k)value.nonscattered_indirect[k]=vec3_add(value.nonscattered_indirect[k],vec3_scale(color,signal.nonscattered_indirect[k]/spp));
            value.mean_nm+=draw.nm/spp;
            for(int k=0;k<SPECTRAL_PATH_DEPTHS;++k)value.depth_radiance[k]+=color.y*signal.depth[k]/spp;
        }
        if(!ok)break;
        value.total=vec3_add(vec3_add(value.direct,value.indirect),value.volume);
        if (state->photon_profile)
            value.total=vec3_add(value.total,vec3_add(value.caustic,value.caustic_bounce));
        if(spp>1)value.luminance_variance=fmax(0,sum_y2-spp*value.total.y*value.total.y)/(spp*(spp-1.));
        for(int i=0;i<p->probe_count;++i)if(x==p->probes[i].x && y==p->probes[i].y)out->surface_path.probes[i]=value;
        if(x==frame->width/2 && y==frame->height/2)out->center_pixel_xyz=value.total;
        out->surface_path.film_direct=vec3_add(out->surface_path.film_direct,value.direct);
        for(int k=0;k<5;++k)out->surface_path.film_nonscattered_indirect[k]=vec3_add(out->surface_path.film_nonscattered_indirect[k],value.nonscattered_indirect[k]);
        out->surface_path.film_indirect=vec3_add(out->surface_path.film_indirect,value.indirect);
        out->surface_path.film_volume=vec3_add(out->surface_path.film_volume,value.volume);++out->surface_path.pixels;
        out->surface_path.film_caustic=vec3_add(out->surface_path.film_caustic,value.caustic);
        out->surface_path.film_caustic_bounce=vec3_add(out->surface_path.film_caustic_bounce,value.caustic_bounce);
        out->surface_path.film_volume_caustic=vec3_add(out->surface_path.film_volume_caustic,value.volume_caustic);
        for(int k=0;k<4;++k)out->surface_path.film_volume_order[k]=vec3_add(out->surface_path.film_volume_order[k],value.volume_order[k]);
        if(state->component_writer && !spectral_components_pixel(state->component_writer,&value)) {
            snprintf(diag,size,"surface_path_v1: linear component write failed");ok=false;break;
        }
        if (state->pixel_consumer && !state->pixel_consumer(&value, state->pixel_consumer_context)) {
            snprintf(diag, size, "surface_path_v1: linear film consumer refused pixel");
            ok = false;
            break;
        }
        if (!pixels && !radiance) continue;
        Vec3 components[]={value.total,value.direct,value.indirect,value.volume,value.caustic,value.caustic_bounce,
                           value.volume_caustic};
        Vec3 rgb;
        if (p->output_component<VIEW_BASE_COLOR)
            rgb=RuntimeSpectral_LinearRGB(vec3_scale(components[p->output_component],profile->exposure));
        else if (p->output_component>=VIEW_DIRECT_DIFFUSE)
            rgb=RuntimeSpectral_LinearRGB(vec3_scale(surface_view,profile->exposure));
        else rgb=surface_view;
        if(pixels)RuntimeSpectral_DisplayPixelWithTransform(pixels+((size_t)y*frame->width+x)*4,rgb,profile->soft_display);
        if(radiance) {size_t i=((size_t)(y-y0)*stride+x-x0)*RUNTIME_NATIVE_3D_RADIANCE_CHANNELS;
            radiance[i]=rgb.x;radiance[i+1]=rgb.y;radiance[i+2]=rgb.z;radiance[i+3]=0;}
    }
    free(primary);
    RuntimeRay3D_SetInclusiveTriangleEdges(previous);
    return ok;
}

#include "runtime_spectral_surface_path_bands.inc"

bool RuntimeSpectralSurfacePath_Render(RuntimeSpectralSurfacePath *state,
    const RuntimeNative3DPreparedFrame *frame,uint8_t *pixels,RuntimeSpectralReadout *out,
    const RuntimeNative3DTileSchedulerCancelToken *cancel,RuntimeNative3DTileSchedulerProgressCallback callback,
    void *user,char *diag,size_t size) {
    /* Prepared frames move into native job storage after creation. Rebind the
     * borrowed scene before either metadata or traversal reads it. */
    state->scene=frame->traceScene?frame->traceScene:&frame->scene;
    if (state->scene->primitiveCount!=state->binding_count) {
        snprintf(diag,size,"surface_path_v1: scene changed after binding, prepare the frame again");
        return false;
    }
    out->surface_path=(RuntimeSpectralSurfacePathReadout){0};
    RuntimeSpectralSurfacePath_GetMetadata(state,state->scene,out);
    const int first = runtime_spectral_rows.begin;
    const int stop = runtime_spectral_rows.end ? runtime_spectral_rows.end : frame->height;
    if (runtime_spectral_rows.end && (first < 0 || stop <= first || stop > frame->height ||
        state->band_workers > 1 || !state->component_path[0] || getenv("OPTIC_V3_FILM"))) {
        snprintf(diag,size,"row output requires serial linear-component rendering");
        return false;
    }
    if(state->component_path[0]) {
        state->component_writer=spectral_components_begin(state->component_path,frame->width,stop-first);
        if(!state->component_writer) {snprintf(diag,size,"surface_path_v1: cannot open linear component output");return false;}
    }
    if(getenv("OPTIC_V3_FILM")) {
        const RuntimeSpectralSurfacePathConfig *cfg=&state->profile->surface_path;
        if(frame->width!=OC_SIDE || frame->height!=OC_SIDE || !cfg->deposited_xyz ||
            !cfg->diffuse_launch || cfg->samples!=1 || cfg->lens_aperture_diameter_m!=0 ||
            !(state->optical_sites=calloc(OC_PIXELS,sizeof(OpticalSite)))) {
            snprintf(diag,size,"V3 fixed ground-glass capture requires 1024 square deposited XYZ");goto abort;
        }
    }
    out->surface_path.film_threads=state->band_workers>1 ? state->band_workers : 1;
    int bands=(stop-first+7)/8;
    if (state->band_workers > 1) {
        if (RuntimeNative3DTileSchedulerCancelToken_IsRequested(cancel)) {
            snprintf(diag,size,"surface_path_v1: canceled before band dispatch");goto abort;
        }
        if (!build_caustics(state,out,diag,size) ||
            !render_parallel_bands(state,frame,pixels,out,cancel,callback,user,diag,size)) goto abort;
    } else for(int band=0;band<bands;++band) {
        int y=first+band*8,end=y+8<stop?y+8:stop;
        if(!RuntimeSpectralSurfacePath_Region(state,frame,0,y,frame->width,end,pixels,NULL,0,out,cancel,diag,size))goto abort;
        IntegratorTile tile={.originX=0,.originY=y,.width=frame->width,.height=end-y};
        RuntimeNative3DTileSchedulerProgress progress={.dirtyTiles=&tile,.dirtyTileCount=1,.startedSubpasses=1,
            .completedSubpasses=band+1==bands?1:0,.totalSubpasses=1,.completedTilesInSubpass=band+1,.totalTilesInSubpass=bands};
        if(callback && !callback(&progress,user)) {snprintf(diag,size,"surface_path_v1: progress consumer refused update");goto abort;}
    }
    if(RuntimeNative3DTileSchedulerCancelToken_IsRequested(cancel)) {snprintf(diag,size,"surface_path_v1: canceled before final commitment");goto abort;}
    if(state->optical_sites) {
        if(!optical_run(state,cancel)) {snprintf(diag,size,"V3 optical capture failed");goto abort;}
        free(state->optical_sites);state->optical_sites=NULL;
    }
    if(state->component_writer) {
        bool written=spectral_components_finish(state->component_writer,state->component_path,state->component_overwrite,&out->surface_path);
        state->component_writer=NULL;
        if(!written) {snprintf(diag,size,"surface_path_v1: linear component publication failed");return false;}
    }
    snprintf(diag,size,"ok");return true;
abort:
    free(state->optical_sites);state->optical_sites=NULL;
    spectral_components_abort(state->component_writer);state->component_writer=NULL;return false;
}

bool RuntimeSpectralSurfacePath_Run(const RuntimeSpectralPencil *profile,
    const RuntimeNative3DPreparedFrame *frame,uint8_t *pixels,RuntimeSpectralReadout *out,char *diag,size_t size) {
    const RuntimeScene3D *scene=frame->traceScene?frame->traceScene:&frame->scene;
    RuntimeSpectralSurfacePath *state=RuntimeSpectralSurfacePath_Create(profile,scene,frame->width,frame->height,diag,size);
    if(!state)return false;
    RuntimeSpectralSurfacePath_GetMetadata(state,state->scene,out);
    bool ok=!frame->physicalAtmosphere && (!pixels || RuntimeSpectralSurfacePath_Render(state,frame,pixels,out,NULL,NULL,NULL,diag,size));
    if(frame->physicalAtmosphere)snprintf(diag,size,"surface_path_v1: physical atmosphere is not qualified");
    RuntimeSpectralSurfacePath_Free(state);return ok;
}
