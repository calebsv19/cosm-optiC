#include "editor/scene_editor_spectral_profile.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_render_control.h"
#include "editor/scene_editor_command_guard.h"
#include "scene_editor_document_transaction.h"
#include "render/runtime_spectral_scene_profile.h"
#include "scene_editor_receipt_json.h"
#include <stdio.h>
#include <string.h>

static json_object *member(json_object *o,const char *name) {return json_object_object_get(o,name);}
static json_object *ray(json_object *root) {return member(member(root,"extensions"),"ray_tracing");}
static json_object *ensure_ray(json_object *root) {
    const char *keys[]={"extensions","ray_tracing"};
    for(int i=0;i<2;++i) {
        json_object *child=member(root,keys[i]);
        if(!child) {
            child=json_object_new_object();
            if(!child)return NULL;
            if(json_object_object_add(root,keys[i],child)!=0) {json_object_put(child);return NULL;}
        }
        if(!json_object_is_type(child,json_type_object))return NULL;
        root=child;
    }
    return root;
}
json_object *SceneEditorSpectralProfileRead(void) {
    if(!SceneEditorDocumentIsOpen())return NULL;
    json_object *profile=member(ray(document_authoring_root()),"spectral_transport_v1"),*copy=NULL;
    if(profile && (strlen(json_object_to_json_string_ext(profile,JSON_C_TO_STRING_PLAIN))>48000 ||
       json_object_deep_copy(profile,&copy,NULL)!=0)) {if(copy)json_object_put(copy);return NULL;}
    if(!copy)copy=json_tokener_parse("{\"quality_profile\":\"surface_path_v1\"}");
    json_object *out=json_object_new_object();
    if(!out || !SceneEditorReceiptJsonAdd(out,"saved",json_object_new_boolean(profile!=NULL)) ||
       !SceneEditorReceiptJsonAdd(out,"ordinary_default",json_object_new_string("surface_path_v1")) ||
       !SceneEditorReceiptJsonAdd(out,"legacy_optout",json_object_new_string("legacy_direct_v1"))) {
        if(copy)json_object_put(copy);if(out)json_object_put(out);return NULL;
    }
    if(!SceneEditorReceiptJsonAdd(out,"profile",copy)) {json_object_put(out);return NULL;}
    return out;
}
bool SceneEditorSpectralProfileSet(json_object *profile,unsigned long long revision,char *diag,size_t size) {
    if(!SceneEditorDocumentIsOpen() || revision!=SceneEditorDocumentRevision() ||
       SceneEditorRenderActive() || SceneEditorCommandInteractionActive()) {
        snprintf(diag,size,"V3 profile edit needs the current scene revision and an idle editor/render context.");return false;
    }
    if(!json_object_is_type(profile,json_type_object) ||
       strlen(json_object_to_json_string_ext(profile,JSON_C_TO_STRING_PLAIN))>48000) {
        snprintf(diag,size,"V3 profile must be a bounded JSON object.");return false;
    }
    json_object *candidate=NULL,*copy=NULL;
    if(json_object_deep_copy(document_authoring_root(),&candidate,NULL)!=0 ||
       json_object_deep_copy(profile,&copy,NULL)!=0)goto allocation;
    json_object *target=ensure_ray(candidate);
    if(!target || json_object_object_add(target,"spectral_transport_v1",copy)!=0)goto allocation;
    copy=NULL;
    RuntimeSpectralPencil parsed={0};
    bool valid=RuntimeSpectralProfile_FromScene(candidate,SceneEditorDocumentPath(),false,&parsed) &&
        (parsed.surface_path.enabled || parsed.legacy_direct);
    json_object_put(candidate);candidate=NULL;
    if(!valid) {snprintf(diag,size,"Invalid ordinary V3 profile; use surface_path_v1 or explicit legacy_direct_v1. Spectral tables and scene-light ownership must agree.");return false;}
    if(!document_begin_command(diag,size))return false;
    if(json_object_deep_copy(profile,&copy,NULL)!=0 || !ensure_ray(document_authoring_root()) ||
       json_object_object_add(ray(document_authoring_root()),"spectral_transport_v1",copy)!=0) {
        if(copy)json_object_put(copy);copy=NULL;document_rollback_command();goto allocation;
    }
    return document_finish_command(diag,size);
allocation:
    if(copy)json_object_put(copy);if(candidate)json_object_put(candidate);
    snprintf(diag,size,"Cannot allocate the V3 profile transaction.");return false;
}

bool SceneEditorSpectralLensRead(RuntimeSpectralCameraLens *lens) {
    if (!lens || !SceneEditorDocumentIsOpen()) return false;
    json_object *root = document_authoring_root();
    json_object *units = member(root, "unit_system");
    json_object *scale = member(root, "world_scale");
    if (!json_object_is_type(units, json_type_string) ||
        strcmp(json_object_get_string(units), "meters") ||
        (!json_object_is_type(scale, json_type_double) && !json_object_is_type(scale, json_type_int)) ||
        json_object_get_double(scale) != 1)
        return false;

    json_object *spectral = NULL, *surface = NULL;
    if (json_object_object_get_ex(ray(root), "spectral_transport_v1", &spectral)) {
        if (!json_object_is_type(spectral, json_type_object)) return false;
        if (json_object_object_get_ex(spectral, "surface_path_v1", &surface) &&
            !json_object_is_type(surface, json_type_object)) return false;
    }
    if (spectral && !surface) {
        json_object *quality = member(spectral, "quality_profile");
        if (json_object_object_length(spectral) != 1 ||
            !json_object_is_type(quality, json_type_string) ||
            strcmp(json_object_get_string(quality), "surface_path_v1"))
            return false;
    }
    *lens = (RuntimeSpectralCameraLens){0};
    json_object *value = NULL;
    return !json_object_object_get_ex(surface, "camera_lens", &value) ||
           RuntimeSpectralCameraLens_Parse(value, lens);
}

bool SceneEditorSpectralLensSet(RuntimeSpectralCameraLens lens, unsigned long long revision,
                                char *diag, size_t size) {
    RuntimeSpectralCameraLens saved;
    if (!SceneEditorSpectralLensRead(&saved) || !RuntimeSpectralCameraLens_Valid(lens) ||
        revision != SceneEditorDocumentRevision() || SceneEditorCommandInteractionActive()) {
        snprintf(diag, size, "Lens defaults require valid settings and an idle metric V3 surface scene.");
        return false;
    }
    if (saved.model == lens.model &&
        (lens.model != SPECTRAL_PRESCRIPTION || SpectralPrescriptionEqual(&saved.definition, &lens.definition)) &&
        saved.focus_distance_m == lens.focus_distance_m &&
        saved.aperture_diameter_m == lens.aperture_diameter_m)
        return true;

    json_object *snapshot = SceneEditorSpectralProfileRead();
    json_object *spectral = member(snapshot, "profile");
    json_object *surface = member(spectral, "surface_path_v1");
    if (spectral && !surface) {
        if (SceneEditorReceiptJsonAdd(spectral, "surface_path_v1", json_object_new_object()))
            surface = member(spectral, "surface_path_v1");
    }
    bool ok = surface != NULL;
    if (ok && lens.aperture_diameter_m > 0)
        ok = SceneEditorReceiptJsonAdd(surface, "camera_lens", RuntimeSpectralCameraLens_JSON(lens));
    else if (ok)
        json_object_object_del(surface, "camera_lens");
    if (ok)
        ok = SceneEditorSpectralProfileSet(spectral, revision, diag, size);
    else
        snprintf(diag, size, "Could not prepare the lens defaults.");
    json_object_put(snapshot);
    return ok;
}
