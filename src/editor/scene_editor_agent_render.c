#include "editor/scene_editor_spectral_profile.h"
#include "editor/scene_editor_agent_render.h"
#include "editor/scene_editor_render_control.h"
#include "editor/scene_editor_document.h"
#include "render/ray_tracing_integrator_catalog.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
static json_object* get(json_object* p,const char* key) {json_object* v=NULL;if(json_object_is_type(p,json_type_object)) json_object_object_get_ex(p,key,&v);return v;}
static bool integer(json_object* p,const char* key,int* out) {json_object* v=get(p,key);if(!json_object_is_type(v,json_type_int) || json_object_get_int64(v)<0 || json_object_get_int64(v)>INT_MAX) return false;*out=json_object_get_int(v);return true;}
bool SceneEditorAgentRenderReadOnly(const char* name) {return !strcmp(name,"render.shutter_read") || !strcmp(name,"render.profile_read") || !strcmp(name,"render.read") || !strcmp(name,"render.status") || !strcmp(name,"render.results");}
bool SceneEditorAgentRenderDispatch(const char* name,json_object* p,json_object* response,char* message,size_t size) {
    if(!json_object_is_type(p,json_type_object)) goto invalid;
    if (!strcmp(name,"render.shutter_read")) {
        SceneEditorShutter settings;
        if (json_object_object_length(p) || !SceneEditorShutterRead(&settings)) goto invalid;
        json_object_object_add(response,"shutter",SceneEditorShutterJSON(&settings));
        return true;
    }
    if (!strcmp(name,"render.shutter_set")) {
        SceneEditorShutter settings;
        if (json_object_object_length(p)!=2 || !SceneEditorShutterParse(get(p,"shutter"),&settings)) goto invalid;
        return SceneEditorShutterSet(&settings,message,size);
    }
    if (!strcmp(name,"render.shutter_start") || !strcmp(name,"render.shutter_start_override")) {
        bool override = !strcmp(name,"render.shutter_start_override");
        json_object *id = get(p,"request_id");
        SceneEditorRenderOptions o = {.temporal_frames=1,.integrator=RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL};
        if (json_object_object_length(p)!=(override ? 6 : 5) ||
            !json_object_is_type(id,json_type_string) ||
            strlen(json_object_get_string(id))!=(size_t)json_object_get_string_len(id) ||
            !integer(p,"width",&o.width) || !integer(p,"height",&o.height) ||
            !integer(p,"frame",&o.frame) ||
            !(override ? SceneEditorShutterParse(get(p,"shutter"),&o.shutter) : SceneEditorShutterRead(&o.shutter)))
            goto invalid;
        bool ok = SceneEditorRenderStart(json_object_get_string(id),&o,SceneEditorDocumentRevision(),message,size);
        json_object_object_add(response,"render",SceneEditorRenderRead());
        return ok;
    }
    if(!strcmp(name,"render.profile_read")) {
        if(json_object_object_length(p))goto invalid;
        json_object *value=SceneEditorSpectralProfileRead();if(!value)goto invalid;
        json_object_object_add(response,"spectral_profile",value);return true;
    }
    if(!strcmp(name,"render.profile_set")) {
        if(json_object_object_length(p)!=2)goto invalid;
        return SceneEditorSpectralProfileSet(get(p,"profile"),SceneEditorDocumentRevision(),message,size);
    }
    if(!strcmp(name,"render.read")) {if(json_object_object_length(p)) goto invalid;json_object_object_add(response,"render",SceneEditorRenderRead());return true;}
    if(!strcmp(name,"render.status") || !strcmp(name,"render.results")) {
        if(json_object_object_length(p)!=1 || !json_object_is_type(get(p,"job_id"),json_type_string)) goto invalid;
        json_object* r=SceneEditorRenderJobRead(json_object_get_string(get(p,"job_id")),!strcmp(name,"render.results"),message,size);if(!r) return false;json_object_object_add(response,"render",r);return true;
    }
    if(!strcmp(name,"render.cancel")) {
        if(json_object_object_length(p)!=2 || !json_object_is_type(get(p,"job_id"),json_type_string)) goto invalid;
        return SceneEditorRenderCancel(json_object_get_string(get(p,"job_id")),message,size);
    }
    if(!strcmp(name,"render.start") || !strcmp(name,"render.start_seeded")) {
        SceneEditorRenderOptions o={0};bool seeded=!strcmp(name,"render.start_seeded");json_object* mode=get(p,"integrator"),*id=get(p,"request_id");
        json_object *deposition=get(p,"spectral_deposition");
        if(deposition) {
            if(!json_object_is_type(deposition,json_type_string) || !json_object_is_type(mode,json_type_string) ||
               strcmp(json_object_get_string(mode),"disney_v3_spectral")) goto invalid;
            const char *value=json_object_get_string(deposition);
            if(!strcmp(value,"surface")) o.deposition=EDITOR_SPECTRAL_SURFACE;
            else if(!strcmp(value,"surface_volume")) o.deposition=EDITOR_SPECTRAL_SURFACE_VOLUME;
            else if(strcmp(value,"scene") && strcmp(value,"direct")) goto invalid;
        }
        json_object *camera_samples=get(p,"camera_samples_override");
        if(camera_samples && !integer(p,"camera_samples_override",&o.spectral_camera_samples))goto invalid;
        json_object *sampling=get(p,"sampling_override"),*maximum=get(p,"max_passes_override");
        if(sampling && !integer(p,"sampling_override",&o.spectral_sampling)) goto invalid;
        if(maximum && !integer(p,"max_passes_override",&o.spectral_max_passes)) goto invalid;
        json_object *gather=get(p,"gather_override");
        if(gather) {
            if(!o.deposition || !json_object_is_type(gather,json_type_string)) goto invalid;
            const char *value=json_object_get_string(gather);
            if(strlen(value)!=(size_t)json_object_get_string_len(gather)) goto invalid;
            if(!strcmp(value,"adaptive_scattered")) o.gather=EDITOR_GATHER_ADAPTIVE;
            else if(!strcmp(value,"fixed")) o.gather=EDITOR_GATHER_FIXED;
            else if(strcmp(value,"scene")) goto invalid;
        }
        json_object *photons=get(p,"photons_per_source_override"),*exposure=get(p,"exposure_stops");
        if(photons && (!o.deposition || !integer(p,"photons_per_source_override",&o.spectral_photons))) goto invalid;
        if(exposure) {
            if(!o.deposition || !json_object_is_type(exposure,json_type_int) ||
               json_object_get_int64(exposure)<-1 || json_object_get_int64(exposure)>2) goto invalid;
            o.spectral_exposure_stops=json_object_get_int(exposure);
        }
        if(json_object_object_length(p)!=(seeded?8:7)+(deposition!=NULL)+(exposure!=NULL)+(photons!=NULL)+(gather!=NULL)+(sampling!=NULL)+(maximum!=NULL)+(camera_samples!=NULL) || !json_object_is_type(mode,json_type_string) || !json_object_is_type(id,json_type_string) || !integer(p,"width",&o.width) || !integer(p,"height",&o.height) || !integer(p,"temporal_frames",&o.temporal_frames) || !integer(p,"frame",&o.frame)) goto invalid;
        if(seeded) {
            json_object *sequence=get(p,"sample_sequence");
            if(!json_object_is_type(sequence,json_type_int)||json_object_get_int64(sequence)<1||json_object_get_int64(sequence)>UINT32_MAX)goto invalid;
            o.sample_sequence=(uint32_t)json_object_get_int64(sequence);
        }
        const char* label=json_object_get_string(mode);o.integrator=!strcmp(label,"direct_light")?0:!strcmp(label,"disney_v2")?5:!strcmp(label,"disney_v3_spectral")?6:-1;
        bool ok=SceneEditorRenderStart(json_object_get_string(id),&o,SceneEditorDocumentRevision(),message,size);
        json_object_object_add(response,"render",SceneEditorRenderRead());return ok;
    }
invalid:snprintf(message,size,"Invalid or unsupported render command arguments.");return false;
}
