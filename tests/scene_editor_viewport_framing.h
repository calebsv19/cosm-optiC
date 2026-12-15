#include "editor/scene_editor_agent_control.h"
#include "../src/editor/scene_editor_viewport_blend.h"

static void viewport_test_frame(json_object *ids,int yaw,int pitch,int ms,int offset,bool success) {
    json_object *req=json_tokener_parse("{\"method\":\"viewport.frame\",\"params\":{\"fill\":0.82}}");
    json_object *params=json_object_object_get(req,"params");
    json_object_object_add(params,"object_ids",json_object_get(ids));
    json_object_object_add(params,"yaw_degrees",json_object_new_int(yaw));
    json_object_object_add(params,"pitch_degrees",json_object_new_int(pitch));
    json_object_object_add(params,"transition_ms",json_object_new_int(ms));
    json_object_object_add(params,"expected_revision",json_object_new_int64(SceneEditorDocumentRevision()+offset));
    json_object *reply=SceneEditorAgentControlDispatch(req);
    assert(json_object_get_boolean(json_object_object_get(reply,"ok"))==success);
    if (success) {
        json_object *v=json_object_object_get(reply,"viewport");
        assert(v && json_object_get_boolean(json_object_object_get(v,"moving"))==(ms>0));
    }
    json_object_put(req);
    json_object_put(reply);
}

static void viewport_tour(SceneEditor *editor,json_object *group) {
    json_object *all=json_object_new_array();
    viewport_test_frame(all,86,24,0,0,true);
    unsigned frame=0;
    for (int stage=0;stage<3;++stage) {
        SceneEditorDigestOverlayNavState a=*SceneEditorGetViewportNavState();
        if (stage==0) viewport_test_frame(all,132,41,0,0,true);
        if (stage==1) viewport_test_frame(group,153,57,0,0,true);
        if (stage==2) viewport_test_frame(group,178,79,0,0,true);
        SceneEditorDigestOverlayNavState b=*SceneEditorGetViewportNavState();
        for (int k=0;k<48;++k) {
            SceneEditorDigestOverlayNavState view=SceneEditorViewportBlend(&a,&a,&b,k/47.);
            SceneEditorRestoreViewportNav(&view);
            char name[64];
            snprintf(name,sizeof name,"tour_%03u.ppm",frame++);
            capture(editor,name);
        }
    }
    json_object_put(all);
}

/* Run with three visible subjects followed by context geometry in a disposable scene. */
static void viewport_framing_test(SceneEditor *editor) {
    unsigned long long rev=SceneEditorDocumentRevision();
    bool dirty=SceneEditorDocumentIsDirty();
    json_object *camera=json_tokener_parse("{\"method\":\"camera.read\",\"params\":{}}");
    json_object *before=SceneEditorAgentControlDispatch(camera);
    assert(json_object_get_boolean(json_object_object_get(before,"ok")));
    json_object *ids=json_object_new_array();
    viewport_test_frame(ids,42,34,0,0,true);
    capture(editor,"overview.ppm");
    SceneEditorDocumentObjectInfo info;
    for (int i=0;i<3;++i) {
        assert(SceneEditorDocumentObjectAt(i,&info));
        json_object_array_add(ids,json_object_new_string(info.id));
    }
    viewport_test_frame(ids,161,68,0,1,false);
    viewport_test_frame(ids,10,86,0,0,false);
    viewport_test_frame(ids,161,68,5001,0,false);
    assert(SceneEditorGetViewportNavState()->orbit_yaw_deg==42);
    viewport_test_frame(ids,161,68,600,0,true);
    SDL_Delay(120);
    SceneEditorAgentControlPoll();
    double midway=SceneEditorGetViewportNavState()->orbit_yaw_deg;
    assert(midway>42 && midway<161);
    capture(editor,"transition.ppm");
    SDL_Delay(600);
    SceneEditorAgentControlPoll();
    assert(SceneEditorGetViewportNavState()->orbit_yaw_deg==161);
    capture(editor,"group.ppm");
    if (getenv("OPTIC_TEST_VIEWPORT_SEQUENCE")) viewport_tour(editor,ids);
    json_object_array_add(ids,json_object_new_string(info.id));
    viewport_test_frame(ids,0,0,0,0,false);
    json_object_put(ids);
    ids=json_tokener_parse("[\"missing-view-subject\"]");
    viewport_test_frame(ids,0,0,0,0,false);
    json_object_put(ids);
    ids=json_object_new_array();
    viewport_test_frame(ids,0,0,0,0,true);
    capture(editor,"overhead.ppm");
    json_object_array_add(ids,json_object_new_string(info.id));
    viewport_test_frame(ids,145,51,0,0,true);
    capture(editor,"detail.ppm");
    json_object_put(ids);
    json_object *after=SceneEditorAgentControlDispatch(camera);
    assert(json_object_equal(before,after));
    assert(SceneEditorDocumentRevision()==rev && SceneEditorDocumentIsDirty()==dirty);
    json_object_put(before);json_object_put(after);json_object_put(camera);
}
