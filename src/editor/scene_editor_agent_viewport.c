/* Presentation navigation only. No scene edits, selection changes or camera keys. */
#include "scene_editor_agent_viewport.h"
#include "scene_editor_viewport_blend.h"
#include "editor/scene_editor.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_workspace_profile.h"
#include "editor/scene_editor_viewport_nav.h"
#include "editor/scene_editor_command_guard.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef SceneEditorDigestOverlayNavState View;
static struct {
    View from,last,to;
    unsigned long long revision;
    Uint32 start,duration;
    SDL_Rect rect;
} motion;

void SceneEditorAgentViewCancel(void) { motion.duration=0; }

static bool unchanged(const View *v) {
    return !v->orbit_active && !v->pan_active && v->target_valid &&
        v->target_x==motion.last.target_x && v->target_y==motion.last.target_y &&
        v->target_z==motion.last.target_z && v->overlay_zoom==motion.last.overlay_zoom &&
        v->orbit_pitch_deg==motion.last.orbit_pitch_deg && v->orbit_yaw_deg==motion.last.orbit_yaw_deg;
}

bool SceneEditorAgentViewMoving(void) {return motion.duration!=0;}

bool SceneEditorAgentViewTick(void) {
    if (!motion.duration) return false;
    SceneEditorPaneLayout layout;
    const View *current=SceneEditorGetViewportNavState();
    if (SceneEditorDocumentRevision()!=motion.revision || !unchanged(current) ||
        SceneEditorWorkspaceProfileGet()!=SCENE_WORKSPACE_SCENE ||
        !SceneEditorGetPaneLayout(&layout) || !SDL_RectEquals(&layout.viewport_rect,&motion.rect) ||
        SceneEditorCommandInteractionActive()) {
        SceneEditorAgentViewCancel();
        return false;
    }
    double t=(double)(SDL_GetTicks()-motion.start)/motion.duration;
    View v=SceneEditorViewportBlend(current,&motion.from,&motion.to,t);
    if (t>=1) SceneEditorAgentViewCancel();
    SceneEditorRestoreViewportNav(&v);
    motion.last=v;
    return true;
}

void SceneEditorAgentViewRead(json_object *response) {
    const View *v=SceneEditorGetViewportNavState();
    json_object *view=json_object_new_object();
    json_object_object_add(view,"moving",json_object_new_boolean(motion.duration!=0));
    json_object_object_add(view,"yaw_degrees",json_object_new_double(v->orbit_yaw_deg));
    json_object_object_add(view,"pitch_degrees",json_object_new_double(v->orbit_pitch_deg));
    json_object_object_add(view,"zoom",json_object_new_double(v->overlay_zoom));
    if (v->target_valid) {
        json_object *target=json_object_new_array();
        json_object_array_add(target,json_object_new_double(v->target_x));
        json_object_array_add(target,json_object_new_double(v->target_y));
        json_object_array_add(target,json_object_new_double(v->target_z));
        json_object_object_add(view,"target",target);
    }
    json_object_object_add(response,"viewport",view);
}

static bool numeric(json_object *params,const char *key,double lo,double hi,double *out) {
    json_object *value=NULL;
    if (!json_object_object_get_ex(params,key,&value) ||
        !(json_object_is_type(value,json_type_int)||json_object_is_type(value,json_type_double))) return false;
    *out=json_object_get_double(value);
    return isfinite(*out) && *out>=lo && *out<=hi;
}

bool SceneEditorAgentFrame(json_object *params,json_object *response,char *message,size_t size) {
    SceneEditorPaneLayout layout;
    json_object *ids=NULL,*duration=NULL;
    int indices[32];
    double fill;
    View from=*SceneEditorGetViewportNavState(),to=from;
    snprintf(message,size,"Expected visible object IDs, yaw, pitch, fill and transition_ms.");
    if (json_object_object_length(params)!=6 ||
        !json_object_object_get_ex(params,"object_ids",&ids) || !json_object_is_type(ids,json_type_array) ||
        json_object_array_length(ids)>32 ||
        !numeric(params,"yaw_degrees",-180,180,&to.orbit_yaw_deg) ||
        !numeric(params,"pitch_degrees",-85,85,&to.orbit_pitch_deg) ||
        !numeric(params,"fill",.25,.95,&fill) ||
        !json_object_object_get_ex(params,"transition_ms",&duration) ||
        !json_object_is_type(duration,json_type_int) || json_object_get_int64(duration)<0 ||
        json_object_get_int64(duration)>5000) return false;
    size_t count=json_object_array_length(ids);
    for (size_t i=0;i<count;++i) {
        SceneEditorDocumentObjectInfo obj;
        json_object *id=json_object_array_get_idx(ids,i);
        if (!json_object_is_type(id,json_type_string) ||
            strlen(json_object_get_string(id))!=(size_t)json_object_get_string_len(id) ||
            !SceneEditorDocumentObjectById(json_object_get_string(id),&obj) ||
            !obj.visible || obj.runtime_index<0) return false;
        for (size_t j=0;j<i;++j) if (indices[j]==obj.runtime_index) return false;
        indices[i]=obj.runtime_index;
    }
    if (from.orbit_active || from.pan_active || SceneEditorWorkspaceProfileGet()!=SCENE_WORKSPACE_SCENE ||
        !SceneEditorGetPaneLayout(&layout) ||
        !SceneEditorViewportNavCompose(&to,&layout.viewport_rect,indices,count,fill)) {
        snprintf(message,size,"Use an idle 3D Scene viewport with frameable geometry.");
        return false;
    }
    motion.duration=from.target_valid && from.overlay_zoom>0 ? json_object_get_int(duration) : 0;
    motion.start=SDL_GetTicks();
    motion.revision=SceneEditorDocumentRevision();
    motion.rect=layout.viewport_rect;
    motion.from=motion.last=from;
    motion.to=to;
    if (!motion.duration) SceneEditorRestoreViewportNav(&to);
    SceneEditorAgentViewRead(response);
    json_object_object_add(response,"subject_count",json_object_new_int((int)count));
    if (count) json_object_object_add(response,"object_id",json_object_get(json_object_array_get_idx(ids,0)));
    snprintf(message,size,"Viewport framing accepted.");
    return true;
}
