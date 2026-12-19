#include "editor/scene_editor_chrome_actions.h"
#include "editor/scene_editor_viewport_material.h"
#include "editor/scene_editor_material_stack.h"
#include "editor/scene_editor_object_list.h"
#include "editor/scene_editor_rename.h"
#include "editor/material_editor_internal.h"
#include "editor/scene_editor_mesh_preview_render.h"
#include "editor/scene_editor_object_move_gizmo.h"
#include "editor/object_editor_selection_tracker.h"
#include "editor/scene_editor_mesh_preview_store.h"
#include <limits.h>
#include "editor/scene_editor_lifecycle.h"
#include "editor/scene_editor_tool_state.h"
#include "editor/scene_editor_sidebar.h"
#include "editor/scene_editor_workspace_layout.h"
#include "editor/scene_editor_workspace_profile.h"
#include "editor/material_editor.h"
#include "editor/scene_editor_transform_panel.h"
#include "editor/object_editor_panels.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <SDL2/SDL_ttf.h>
#include "editor/scene_editor.h"
#include "editor/scene_editor_internal.h"
#include "editor/scene_editor_session_runtime.h"
#include "editor/scene_editor_chrome_shell.h"
#include "editor/scene_editor_document.h"
#include "editor/object_editor_selection_tracker.h"
#include "vk_renderer.h"
#include "editor/scene_editor_viewport_nav.h"
#include "editor/scene_editor_digest_overlay_internal.h"

/* Acceptance failures are ordinary test exits, not OS crash reports. */
static SceneEditor* active_editor;
static void fail_check(const char* expression, int line) {
    fprintf(stderr, "UI acceptance failed at line %d: %s\n", line, expression);
    if (active_editor) DestroySceneEditor(active_editor);
    TTF_Quit(); SDL_Quit(); exit(EXIT_FAILURE);
}
#undef assert
#define assert(expression) do { if (!(expression)) fail_check(#expression, __LINE__); } while (0)

static void click(SceneEditor* editor, SDL_Rect rect) {
    SDL_Event event = {0};
    event.type = SDL_MOUSEBUTTONDOWN;
    event.button.windowID = SDL_GetWindowID(editor->window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = rect.x + rect.w / 2;
    event.button.y = rect.y + rect.h / 2;
    SceneEditorSessionRuntimeHandleEvent(editor, &event);
    event.type = SDL_MOUSEBUTTONUP;
    SceneEditorSessionRuntimeHandleEvent(editor, &event);
    SceneEditorSessionRuntimeRender(editor);
}

static void choose_menu(SceneEditor* editor,int menu,int row) {
    /* Direct command calls may change document/modal ownership between clicks. */
    SceneEditorSessionRuntimeRender(editor);
    SceneEditorPaneLayout layout; SceneEditorWorkspaceChrome chrome;
    assert(SceneEditorGetPaneLayout(&layout));
    SceneEditorWorkspaceLayoutChrome(&layout,&chrome);
    SDL_Rect anchor=menu==3 ? chrome.display_mode : menu<0 ? chrome.workspace : chrome.menus[menu];
    click(editor,anchor);
    assert(SceneEditorWorkspaceProfileMenuOpen());
    click(editor,(SDL_Rect){menu==3 ? anchor.x+anchor.w-140 : anchor.x,anchor.y+anchor.h+4+row*(anchor.h+4),menu==3 ? 140 : 230,anchor.h+4});
    assert(!SceneEditorWorkspaceProfileMenuOpen());
}

static void key(SceneEditor* editor, SDL_Keycode code) {
    SDL_Event event = {0};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = code;
    SceneEditorSessionRuntimeHandleEvent(editor, &event);
}

static void capture(SceneEditor* editor, const char* path) {
    VkRenderer* renderer = (VkRenderer*)editor->renderer;
    assert(vk_renderer_request_capture(renderer, path) == VK_SUCCESS);
    for (int i = 0; i < 8 && !renderer->debug_capture.dumped; ++i) {
        SDL_PumpEvents();
        SceneEditorSessionRuntimeRender(editor);
    }
    assert(renderer->debug_capture.dumped);
}

static void verify_display_modes(SceneEditor* editor) {
    unsigned long long revision=SceneEditorDocumentRevision();
    int selected=ObjectEditorGetSelectedObjectIndex();
    for(int mode=0;mode<SCENE_EDITOR_MESH_DISPLAY_COUNT;++mode) {
        choose_menu(editor,3,mode);
        assert((int)SceneEditorMeshPreviewModeGet()==mode);
        char name[80];snprintf(name,sizeof(name),"viewport_display_%d.ppm",mode);capture(editor,name);
        for(int workspace=0;workspace<SCENE_WORKSPACE_PROFILE_COUNT;++workspace) {
            choose_menu(editor,-1,workspace);
            assert((int)SceneEditorMeshPreviewModeGet()==mode);
            assert(SceneEditorDocumentRevision()==revision);
            assert(ObjectEditorGetSelectedObjectIndex()==selected);
        }
        choose_menu(editor,-1,SCENE_WORKSPACE_SCENE);
    }
    choose_menu(editor,3,SCENE_EDITOR_MESH_DISPLAY_MATERIAL);
}

static void rename_key(SceneEditor* editor, SDL_Keycode keycode, SDL_Keymod mod) {
    SDL_Event e={0};e.type=SDL_KEYDOWN;e.key.keysym.sym=keycode;e.key.keysym.mod=mod;
    SceneEditorSessionRuntimeHandleEvent(editor,&e);
}
static void rename_text(SceneEditor* editor,const char* text) {
    SDL_Event e={0};e.type=SDL_TEXTINPUT;snprintf(e.text.text,sizeof(e.text.text),"%s",text);
    SceneEditorSessionRuntimeHandleEvent(editor,&e);
}
static void verify_rename(SceneEditor* editor) {
    SceneEditorDocumentObjectInfo before,after;
    assert(SceneEditorDocumentObjectById(ObjectEditorSelectionTrackerId(),&before));
    unsigned long long revision=SceneEditorDocumentRevision();
    SDL_Rect row;assert(SceneEditorObjectListRowRects(before.id,&row,NULL,NULL));
    SDL_Event dbl={0};dbl.type=SDL_MOUSEBUTTONDOWN;dbl.button.button=SDL_BUTTON_LEFT;dbl.button.clicks=2;
    dbl.button.x=row.x+10;dbl.button.y=row.y+row.h/2;
    SceneEditorSessionRuntimeHandleEvent(editor,&dbl);assert(SceneEditorRenameActive());
    capture(editor,"object_rename_selected.ppm");
    rename_key(editor,SDLK_ESCAPE,KMOD_NONE);
    rename_key(editor,SDLK_F2,KMOD_NONE);assert(SceneEditorRenameActive());
    rename_text(editor,"ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    rename_text(editor,"ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    rename_text(editor,"ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    capture(editor,"object_rename_long.ppm");
    rename_key(editor,SDLK_HOME,KMOD_NONE);rename_key(editor,SDLK_END,KMOD_SHIFT);
    rename_text(editor,"Cancelled");rename_key(editor,SDLK_ESCAPE,KMOD_NONE);
    assert(!SceneEditorRenameActive() && SceneEditorDocumentRevision()==revision);
    rename_key(editor,SDLK_F2,KMOD_NONE);rename_text(editor,"Café 星");
    rename_key(editor,SDLK_LEFT,KMOD_NONE);rename_key(editor,SDLK_DELETE,KMOD_NONE);
    rename_key(editor,SDLK_BACKSPACE,KMOD_NONE);rename_key(editor,SDLK_BACKSPACE,KMOD_NONE);
    rename_text(editor,"é mirror");
    rename_key(editor,SDLK_HOME,KMOD_NONE);rename_key(editor,SDLK_RIGHT,KMOD_SHIFT);
    rename_text(editor,"c");
    capture(editor,"object_rename_caret.ppm");
    rename_key(editor,SDLK_RETURN,KMOD_NONE);assert(!SceneEditorRenameActive());
    assert(SceneEditorDocumentObjectById(before.id,&after) && strcmp(after.name,"café mirror")==0);
    char diagnostics[256];assert(SceneEditorDocumentUndo(diagnostics,sizeof(diagnostics)));
    assert(SceneEditorDocumentObjectById(before.id,&after) && strcmp(after.name,before.name)==0);
    assert(SceneEditorDocumentRedo(diagnostics,sizeof(diagnostics)));
    assert(SceneEditorDocumentObjectById(before.id,&after) && strcmp(after.name,"café mirror")==0);
    assert(SceneEditorDocumentUndo(diagnostics,sizeof(diagnostics)));
    rename_key(editor,SDLK_F2,KMOD_NONE);rename_key(editor,SDLK_BACKSPACE,KMOD_NONE);
    rename_key(editor,SDLK_RETURN,KMOD_NONE);assert(SceneEditorRenameActive());
    capture(editor,"object_rename_empty.ppm");
    rename_text(editor,"Replacement");rename_key(editor,SDLK_a,KMOD_GUI);rename_text(editor,"Final");
    rename_key(editor,SDLK_RETURN,KMOD_NONE);assert(!SceneEditorRenameActive());
    assert(SceneEditorDocumentObjectById(before.id,&after) && strcmp(after.name,"Final")==0);
    assert(SceneEditorDocumentUndo(diagnostics,sizeof(diagnostics)));
    SceneEditorSessionRuntimeRender(editor);
}

#include "editor/scene_editor_surface_material_panel.h"
static void verify_material_inspector(SceneEditor* editor) {
    unsigned long long revision=SceneEditorDocumentRevision();
    int selected=ObjectEditorGetSelectedObjectIndex();
    SceneEditorPaneLayout layout; assert(SceneEditorGetPaneLayout(&layout));
    SDL_Rect control;
    const char* sections[]={"Appearance","Sources","Coordinates","Preview"};
    for(int i=0;i<4;++i) {
        char name[80];snprintf(name,sizeof(name),"section:%s",sections[i]);
        assert(SceneEditorSurfaceMaterialPanelControl(name,&control));
        assert(control.x>=layout.right_content_rect.x && control.w>0 && control.h>0);
        click(editor,control);assert(SceneEditorSurfaceMaterialSection()==i);
        assert(ObjectEditorGetSelectedObjectIndex()==selected);
        assert(SceneEditorDocumentRevision()==revision);
        snprintf(name,sizeof(name),"material_inspector_section_%d.ppm",i);capture(editor,name);
    }
    /* Legacy Pattern/Layers/Graph controls remain available inside common Sources. */
    assert(SceneEditorSurfaceMaterialPanelControl("section:Sources",&control));click(editor,control);
    const MaterialEditorSubPane legacy_sources[]={MATERIAL_EDITOR_SUBPANE_TEXTURES,
        MATERIAL_EDITOR_SUBPANE_STACK,MATERIAL_EDITOR_SUBPANE_GRAPH};
    for(int i=0;i<3;++i) {
        control=s_material_editor_compact_layout_rects.tab_rects[legacy_sources[i]];
        assert(control.w>0 && control.h>0);click(editor,control);
        assert(MaterialEditorGetActiveSubPane()==legacy_sources[i]);
        assert(SceneEditorSurfaceMaterialSection()==1 && SceneEditorDocumentRevision()==revision);
        if(i<2) {char name[80];snprintf(name,sizeof(name),"material_inspector_section_%d.ppm",i+4);capture(editor,name);}
    }
    assert(SceneEditorSurfaceMaterialPanelControl("section:Appearance",&control));click(editor,control);
    assert(s_recipe_action_rects[0].w>0 && s_recipe_action_rects[0].x>=layout.right_content_rect.x);
    click(editor,s_recipe_action_rects[0]);
    assert(MaterialEditorGetRecipeMenuAxis()==MATERIAL_EDITOR_RECIPE_AXIS_FAMILY);
    capture(editor,"material_inspector_preset_menu.ppm");
    /* Dismissing the popup must not click the property beneath it. */
    assert(SceneEditorSurfaceMaterialPanelControl("section:Sources",&control));click(editor,control);
    assert(MaterialEditorGetRecipeMenuAxis()==MATERIAL_EDITOR_RECIPE_AXIS_NONE);
    assert(SceneEditorSurfaceMaterialSection()==0);
    click(editor,s_recipe_action_rects[0]);
    key(editor,SDLK_ESCAPE);
    assert(MaterialEditorGetRecipeMenuAxis()==MATERIAL_EDITOR_RECIPE_AXIS_NONE);
    bool found=false;
    for(int y=layout.left_content_rect.y;y<layout.left_content_rect.y+layout.left_content_rect.h;++y) {
        int x=layout.left_content_rect.x+30;
        int candidate=ObjectEditorObjectListIndexAtPoint(x,y);
        if(candidate>=0 && candidate!=selected) {
            click(editor,(SDL_Rect){x,y,1,1});
            assert(ObjectEditorGetSelectedObjectIndex()==candidate);
            assert(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_MATERIALS);
            found=true;break;
        }
    }
    assert(found);
    ObjectEditorSetSelectedObjectIndex(selected);
    SceneEditorSessionRuntimeRender(editor);
    assert(SceneEditorDocumentRevision()==revision);
}

static void verify_viewport_material(SceneEditor* editor) {
    int count=sceneSettings.objectCount;
    SceneObject* saved=malloc(sizeof(SceneObject)*count);assert(saved);
    memcpy(saved,sceneSettings.sceneObjects,sizeof(SceneObject)*count);
    RuntimeMaterialTextureStack* stacks=calloc(count,sizeof(*stacks));bool* has=calloc(count,sizeof(*has));assert(stacks && has);
    SceneEditorWorkspaceProfile profile=SceneEditorWorkspaceProfileGet();
    SceneEditorMeshDisplayMode display=SceneEditorMeshPreviewModeGet();
    SceneEditorDigestOverlayNavState nav=*SceneEditorGetViewportNavState();
    for(int i=0;i<count;++i) {
        has[i]=SceneEditorMaterialStackGetObjectStack(i,&stacks[i]);
        SceneObject* o=&sceneSettings.sceneObjects[i];o->color=0xc2a780;o->hasMirrorResponseOverride=false;
        o->material_id=i%3==0 ? MATERIAL_PRESET_MIRROR : i%3==1 ? MATERIAL_PRESET_ROUGH_METAL : MATERIAL_PRESET_DEFAULT;
        o->reflectivity=i%3==0 ? 0.98 : i%3==1 ? 0.75 : 0.03;o->roughness=i%3==0 ? 0.02 : i%3==1 ? 0.55 : 0.85;
        RuntimeMaterialTextureStack stack=RuntimeMaterialTextureStackEmpty();stack.layerCount=1;
        stack.layers[0]=RuntimeMaterialTextureLayerMakeBase(i%3==1 ? RUNTIME_MATERIAL_TEXTURE_LAYER_KIND_BRUSHED_METAL : RUNTIME_MATERIAL_TEXTURE_LAYER_KIND_SOLID);
        assert(SceneEditorMaterialStackSetObjectStack(i,&stack));
    }
    SceneEditorMeshPreviewModeSet(SCENE_EDITOR_MESH_DISPLAY_SOLID);
    SceneEditorSessionRuntimeRender(editor);
    Uint64 solid_start=SDL_GetPerformanceCounter();
    for(int i=0;i<12;++i) {SceneEditorDigestOverlayNavState orbit=nav;orbit.orbit_yaw_deg+=i*2;SceneEditorRestoreViewportNav(&orbit);SceneEditorSessionRuntimeRender(editor);}
    fprintf(stderr,"SOLID ORBIT average_ms=%.3f\n",(SDL_GetPerformanceCounter()-solid_start)*1000.0/SDL_GetPerformanceFrequency()/12);
    SceneEditorRestoreViewportNav(&nav);
    capture(editor,"viewport_solid_comparison.ppm");
    SceneEditorMeshPreviewModeSet(SCENE_EDITOR_MESH_DISPLAY_MATERIAL);
    capture(editor,"viewport_material_studio.ppm");
    unsigned long long builds=SceneEditorViewportMaterialBuildCount();
    Uint64 start=SDL_GetPerformanceCounter();
    for(int i=0;i<12;++i) {SceneEditorDigestOverlayNavState orbit=nav;orbit.orbit_yaw_deg+=i*2;SceneEditorRestoreViewportNav(&orbit);SceneEditorSessionRuntimeRender(editor);}
    double ms=(SDL_GetPerformanceCounter()-start)*1000.0/SDL_GetPerformanceFrequency()/12;
    fprintf(stderr,"MATERIAL ORBIT average_ms=%.3f material_bakes=%llu\n",ms,SceneEditorViewportMaterialBuildCount()-builds);
    assert(SceneEditorViewportMaterialBuildCount()==builds);
    capture(editor,"viewport_material_orbit.ppm");
    SceneEditorRestoreViewportNav(&nav);
    for(int i=0;i<5;++i) {
        SceneEditorWorkspaceProfileSelect(editor,(SceneEditorWorkspaceProfile)i);
        assert(SceneEditorMeshPreviewModeGet()==SCENE_EDITOR_MESH_DISPLAY_MATERIAL);
        char filename[80];snprintf(filename,sizeof(filename),"viewport_material_workspace_%d.ppm",i);capture(editor,filename);
    }
    SceneEditorWorkspaceProfileSelect(editor,SCENE_WORKSPACE_SCENE);
    RuntimeMaterialTextureStack pattern=RuntimeMaterialTextureStackEmpty();pattern.layerCount=1;
    pattern.layers[0]=RuntimeMaterialTextureLayerMakeBase(RUNTIME_MATERIAL_TEXTURE_LAYER_KIND_WOOD);
    assert(SceneEditorMaterialStackSetObjectStack(0,&pattern));
    capture(editor,"viewport_material_wood.ppm");
    pattern.layers[0]=RuntimeMaterialTextureLayerMakeBase(RUNTIME_MATERIAL_TEXTURE_LAYER_KIND_BRICK);
    assert(SceneEditorMaterialStackSetObjectStack(0,&pattern));
    capture(editor,"viewport_material_brick.ppm");
    /* Editing a response with the camera stationary must invalidate the cached frame. */
    sceneSettings.sceneObjects[0].roughness=0.8;SceneEditorSessionRuntimeRender(editor);
    assert(SceneEditorViewportMaterialBuildCount()>builds);
    for(int i=0;i<count;++i) {if(has[i]) SceneEditorMaterialStackSetObjectStack(i,&stacks[i]);else SceneEditorMaterialStackClearObjectStack(i);}
    memcpy(sceneSettings.sceneObjects,saved,sizeof(SceneObject)*count);free(saved);free(stacks);free(has);
    SceneEditorRestoreViewportNav(&nav);SceneEditorWorkspaceProfileSelect(editor,profile);SceneEditorMeshPreviewModeSet(display);
    SceneEditorSessionRuntimeRender(editor);
}

static void verify_geometry_selection(SceneEditor* editor) {
    SceneEditorDigestOverlayNavState saved=*SceneEditorGetViewportNavState(), nav=saved;
    int selected=ObjectEditorGetSelectedObjectIndex();
    SceneEditorObjectTransformMode saved_tool=SceneEditorObjectTransformModeGet();
    bool saved_select_only=SceneEditorObjectSelectionOnly();
    unsigned long long revision=SceneEditorDocumentRevision();
    nav.orbit_yaw_deg=0;nav.orbit_pitch_deg=0;nav.overlay_zoom=1;
    SceneEditorRestoreViewportNav(&nav);
    SceneEditorPaneLayout layout; RuntimeSceneBridge3DDigestState digest;
    SceneEditorDigestOverlayProjector projector;
    assert(SceneEditorGetPaneLayout(&layout));
    assert(SceneEditorDigestOverlayResolve(&digest));
    assert(SceneEditorViewportNavFitDigestOverlayForTarget(&nav,&layout.viewport_rect,false,EDITOR_MODE_OBJECT,-1));
    SceneEditorRestoreViewportNav(&nav);
    assert(SceneEditorDigestOverlayBuildProjector(&digest,&layout.viewport_rect,&nav,&projector));
    /* Known fixture geometry, not coordinates obtained from the picker under test.
       Sphere centers overlap the floor; the frontmost surface must win. */
    const double points[][3]={{-2,.3,.75},{0,.3,.75},{2,.3,.75},{3,-2,0}};
    const int expected[]={3,4,5,0};
    for(int mode=0;mode<2;++mode) {
        ObjectEditorSetSelectedObjectIndex(-1);
        ObjectEditorSelectionTrackerReset();
        choose_menu(editor,-1,mode ? 1 : 0);
        assert(ObjectEditorGetSelectedObjectIndex()==-1);
        if(mode) assert(MaterialEditorResolveFocusedObjectIndex()==-1);
        SceneEditorRestoreViewportNav(&nav);
        if(!mode) {
            SceneEditorWorkspaceChrome pick_chrome;SceneEditorWorkspaceLayoutChrome(&layout,&pick_chrome);
            click(editor,pick_chrome.actions[0]);
        }
        for(int i=0;i<4;++i) {
            int x,y;assert(SceneEditorDigestOverlayProjectPoint(&projector,points[i][0],points[i][1],points[i][2],&x,&y));
            click(editor,(SDL_Rect){x,y,1,1});
            fprintf(stderr,"PICK mode=%d sample=%d xy=%d,%d expected=%d actual=%d query=%d\n",mode,i,x,y,expected[i],ObjectEditorGetSelectedObjectIndex(),SceneEditorViewportPickObject(&projector,x,y));
            assert(ObjectEditorGetSelectedObjectIndex()==expected[i]);
            assert(SceneEditorDocumentRevision()==revision);
        }
        capture(editor,mode ? "viewport_material_pick.ppm" : "viewport_scene_pick.ppm");
        /* An empty corner must not reuse the preceding hover/selection. */
        click(editor,(SDL_Rect){layout.viewport_rect.x+2,layout.viewport_rect.y+2,1,1});
        assert(ObjectEditorGetSelectedObjectIndex()==-1);
    }
    /* Looking from below, the floor occludes the same sphere: primitive and mesh
       hits must compete by depth instead of always preferring meshes. */
    projector.pitch_rad=3.141592653589793;
    int bx,by;assert(SceneEditorDigestOverlayProjectPoint(&projector,2,.3,.75,&bx,&by));
    assert(SceneEditorViewportPickObject(&projector,bx,by)==0);
    SceneEditorWorkspaceProfileSelect(editor,SCENE_WORKSPACE_SCENE);
    SceneEditorObjectTransformModeSet(saved_tool);
    if(saved_select_only) SceneEditorObjectSelectTool();
    ObjectEditorSetSelectedObjectIndex(selected);
    SceneEditorRestoreViewportNav(&saved);
    SceneEditorSessionRuntimeRender(editor);
}

static void verify_viewport_gestures_for_fixture(SceneEditor* editor,bool pick_fixture_spheres) {
    SceneEditorPaneLayout layout;
    assert(SceneEditorGetPaneLayout(&layout));
    int x=layout.viewport_rect.x+layout.viewport_rect.w/2;
    int y=layout.viewport_rect.y+layout.viewport_rect.h/2;
    unsigned long long revision=SceneEditorDocumentRevision();
    int selected=ObjectEditorGetSelectedObjectIndex();
    SDL_WarpMouseInWindow(editor->window,x,y);
    SDL_PumpEvents();
    SceneEditorDigestOverlayNavState before=*SceneEditorGetViewportNavState();
    SDL_Keymod previous_mods=SDL_GetModState();
    SDL_SetModState(KMOD_ALT);
    SDL_Event event={0}; event.type=SDL_MOUSEMOTION;
    event.motion.windowID=SDL_GetWindowID(editor->window);
    event.motion.x=x; event.motion.y=y;
    event.motion.xrel=32; event.motion.yrel=12;
    event.motion.state=SDL_BUTTON_LMASK;
    SceneEditorSessionRuntimeHandleEvent(editor,&event);
    SceneEditorSessionRuntimeRender(editor);
    assert(SceneEditorGetViewportNavState()->orbit_yaw_deg!=before.orbit_yaw_deg);
    SDL_SetModState(previous_mods);
    event=(SDL_Event){0}; event.type=SDL_MOUSEBUTTONUP;
    event.button.button=SDL_BUTTON_LEFT; event.button.x=x; event.button.y=y;
    SceneEditorSessionRuntimeHandleEvent(editor,&event);
    before=*SceneEditorGetViewportNavState();
    event.type=SDL_MOUSEBUTTONDOWN; event.button.button=SDL_BUTTON_MIDDLE;
    SceneEditorSessionRuntimeHandleEvent(editor,&event);
    event=(SDL_Event){0}; event.type=SDL_MOUSEMOTION;
    event.motion.x=x+20; event.motion.y=y+10;
    event.motion.xrel=20; event.motion.yrel=10; event.motion.state=SDL_BUTTON_MMASK;
    SceneEditorSessionRuntimeHandleEvent(editor,&event);
    SceneEditorSessionRuntimeRender(editor);
    const SceneEditorDigestOverlayNavState* current=SceneEditorGetViewportNavState();
    assert(current->target_x!=before.target_x || current->target_y!=before.target_y ||
           current->target_z!=before.target_z);
    event=(SDL_Event){0}; event.type=SDL_MOUSEBUTTONUP;
    event.button.button=SDL_BUTTON_MIDDLE; event.button.x=x; event.button.y=y;
    SceneEditorSessionRuntimeHandleEvent(editor,&event);
    before=*SceneEditorGetViewportNavState();
    event=(SDL_Event){0}; event.type=SDL_MOUSEWHEEL;
    /* Framing a tiny imported mesh may already be at maximum zoom. */
    event.wheel.y = before.overlay_zoom >= before.zoom_max ? -1 : 1;
    event.wheel.preciseY = (float)event.wheel.y;
#if SDL_VERSION_ATLEAST(2,26,0)
    event.wheel.mouseX=x; event.wheel.mouseY=y;
#endif
    SceneEditorSessionRuntimeHandleEvent(editor,&event);
    SceneEditorSessionRuntimeRender(editor);
    assert(SceneEditorGetViewportNavState()->overlay_zoom!=before.overlay_zoom);
    key(editor,SDLK_f);
    SceneEditorSessionRuntimeRender(editor);
    SceneEditorWorkspaceChrome chrome;
    SceneEditorWorkspaceLayoutChrome(&layout,&chrome);
    choose_menu(editor,2,0);
    assert(SceneEditorDocumentRevision()==revision);
    assert(ObjectEditorGetSelectedObjectIndex()==selected);
    RuntimeSceneBridge3DDigestState digest={0};
    SceneEditorDigestOverlayProjector projector;
    assert(SceneEditorDigestOverlayResolve(&digest));
    assert(SceneEditorDigestOverlayBuildProjector(&digest,&layout.viewport_rect,
        SceneEditorGetViewportNavState(),&projector));
    if(!pick_fixture_spheres)return; /* Navigation also qualifies simple primitive fixtures. */
    /* The fixture contains three visible mesh spheres above a primitive floor.
       Pick their projected centers through ordinary session input. */
    for (int i=3;i<=5;++i) {
        SceneEditorDocumentTransform transform; char diagnostics[256];
        assert(SceneEditorDocumentGetTransformForSceneIndex(i,&transform,diagnostics,sizeof(diagnostics)));
        int px,py;
        assert(SceneEditorDigestOverlayProjectPoint(&projector,transform.position[0],
            transform.position[1],transform.position[2],&px,&py));
        click(editor,(SDL_Rect){px,py,1,1});
        assert(ObjectEditorGetSelectedObjectIndex()==i);
        char picked_id[128];assert(runtime_scene_bridge_get_last_object_id_for_scene_index(i,picked_id,sizeof(picked_id)));
        assert(strcmp(ObjectEditorSelectionTrackerId(),picked_id)==0);
    }
    ObjectEditorSetSelectedObjectIndex(selected);
    SceneEditorSessionRuntimeRender(editor);
}

static void verify_viewport_gestures(SceneEditor *editor) {verify_viewport_gestures_for_fixture(editor,true);}

#include "scene_editor_move_acceptance.h"
#include "scene_editor_transform_acceptance.h"
#include "scene_editor_selection_acceptance.h"

#include "scene_editor_material_parity_probe.h"
#include "scene_editor_surface_mapping_m1.h"
#include "scene_editor_surface_mapping_m2.h"
#include "scene_editor_surface_mapping_m3.h"
#include "scene_editor_surface_mapping_m4.h"
#include "scene_editor_surface_mapping_m5.h"
#include "scene_editor_surface_graph_m6.h"
#include "scene_editor_surface_lifecycle_t0.h"
#include "scene_editor_material_authoring_t1.h"
#include "scene_editor_weather_preview.h"
#include "scene_editor_surface_resources_t2.h"
#include "scene_editor_surface_resources_t2_cache.h"
#include "scene_editor_surface_candidate_t2.h"
#include "scene_editor_surface_composition_t3.h"
#include "scene_editor_composition_authoring_t3.h"
#include "scene_editor_secondary_footprint_t4.h"
#include "scene_editor_material_performance_t4.h"

#include "scene_editor_skull_placement_acceptance.h"
#include "scene_editor_timeline_acceptance.h"

#include "scene_editor_render_authoring_acceptance.h"
#include "scene_editor_dm1_acceptance.h"
#include "scene_editor_timeline_dock_acceptance.h"
#include "scene_editor_timeline_selection_acceptance.h"
#include "scene_editor_object_timeline_acceptance.h"
#include "scene_editor_entry_acceptance.h"
#include "scene_editor_key_insert_acceptance.h"
#include "scene_editor_motion_interaction_acceptance.h"
#include "scene_editor_dm2_acceptance.h"
#include "scene_editor_dm2_usability.h"
#include "scene_editor_dm2_repairs.h"
#include "scene_editor_dm3_camera.h"
#include "scene_editor_dm3_light.h"
#include "scene_editor_dm3_completion.h"
#include "scene_editor_dm4_spatial.h"
#include "scene_editor_dm4_temporal.h"
#include "scene_editor_dm4_feedback.h"
#include "scene_editor_dm4_trail.h"
#include "scene_editor_dm4_combined.h"
#include "scene_editor_dm5.h"
#include "scene_editor_path_usability.h"
#include "scene_editor_path_viewport_rotation.h"
#include "scene_editor_camera_orientation.h"
#include "scene_editor_orientation_stress.h"
#include "scene_editor_path_gizmo.h"
#include "scene_editor_path_smoothing.h"

#include "scene_editor_atmosphere_acceptance.h"
#include "scene_editor_atmosphere_usability.h"
#include "scene_editor_atmosphere_water_acceptance.h"
#include "scene_editor_atmosphere_optics_acceptance.h"
#include "scene_editor_atmosphere_snapshot_acceptance.h"
#include "scene_editor_material_mcp_acceptance.h"
#include "editor/scene_editor_solid_graph.h"
#include "import/runtime_mesh_asset_loader.h"
#include "scene_editor_solid_graph_acceptance.h"
#include "scene_editor_object_mcp_acceptance.h"
#include "scene_editor_managed_stl_mcp_acceptance.h"
#include "editor/scene_editor_camera_inspector.h"
#include "app/preview_camera_sample.h"
#include "motion/scene_motion_paths.h"
#include "scene_editor_camera_mcp_acceptance.h"
#include "scene_editor_animation_mcp_acceptance.h"
#include "scene_editor_timeline_controls_acceptance.h"
#include "scene_editor_spatial_paths_acceptance.h"
#include "scene_editor_motion_orientation_acceptance.h"
#include "scene_editor_optical_response_acceptance.h"
#include "scene_editor_optical_matrices_acceptance.h"
#include "scene_editor_lighting_mcp_acceptance.h"
#include "scene_editor_render_mcp_acceptance.h"
#include "scene_editor_preview_range_acceptance.h"
#include "scene_editor_shutter_acceptance.h"
#include "scene_editor_lens_acceptance.h"
#include "scene_editor_live_lens_acceptance.h"
#include "scene_editor_pick_focus_acceptance.h"
#include "scene_editor_focus_keys_acceptance.h"
#include "render/runtime_spectral_film.h"
#include "app/evaluated_scene_service.h"
#include "scene_editor_scene_lifecycle_acceptance.h"
#include "scene_editor_particle_recording_acceptance.h"
#include "scene_editor_cloud_view_acceptance.h"
#include "scene_editor_l5_input_acceptance.h"
#include "scene_editor_l5_closeout_acceptance.h"
#include "scene_editor_cross_save_as_acceptance.h"
#include "editor/scene_editor_shared_ui.h"
#include "scene_editor_shared_ui_acceptance.h"
#include "scene_editor_shared_fields_hud_acceptance.h"
#include "scene_editor_rigid_ui_acceptance.h"
#include "scene_editor_sequence_acceptance.h"
#include "animation/event_camera_geometry.h"
#include "scene_editor_event_camera_acceptance.h"
#include "scene_editor_event_planner_acceptance.h"
#include "preview_shared_ui_native_test.h"
#include "scene_editor_spectral_sampling_case.h"
#include "scene_editor_l3_process_acceptance.h"
#include "scene_editor_l3_render_acceptance.h"
#include "scene_editor_v3_transport_case.h"
#include "scene_editor_viewport_framing.h"

int main(int argc, char** argv) {
    SceneEditor editor;
    SceneEditorPaneLayout before, after;
    assert(argc == 3 || argc == 4 || argc == 5);
    bool reopen_only = argc == 4 && strcmp(argv[3], "--reopen") == 0;
    bool review_only = argc == 4 && strcmp(argv[3], "--review") == 0; /* Task-owned working directory and copied runtime scene. */
    assert(chdir(argv[1]) == 0);
    assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) == 0);
    assert(TTF_Init() == 0);
    animSettings.sceneSource = SCENE_SOURCE_RUNTIME_SCENE;
    animSettings.spaceMode = SPACE_MODE_3D;
    snprintf(animSettings.runtimeScenePath, sizeof(animSettings.runtimeScenePath), "%s", argv[2]);
    if(argc==4 && !strcmp(argv[3],"--dm2"))dm2_sampler_contract();
    if(argc==4 && (!strncmp(argv[3],"--rigid-ui",10) || !strcmp(argv[3],"--shared-fields-hud"))) rigid_ui_validation_begin();
    assert(InitializeSceneEditor(&editor));
    active_editor = &editor;
    if(getenv("OPTIC_UI_REQUIRE_VALIDATION")) {
        VkRenderer *v=(VkRenderer*)editor.renderer;
        assert(v->context.device && v->context.device->validation_enabled && v->context.device->debug_messenger);
        fprintf(stderr,"Vulkan validation enabled with active debug messenger: PASS\n");
    }
    SDL_SetWindowTitle(editor.window, "optiC E0/E1 isolated source proof");
    SDL_SetWindowSize(editor.window, 1280, 800);
    /* Test the entry state itself. A corrective Scene selection hid regressions. */
    /* Resize/swapchain recreation may skip the first present. Qualify controls
     * only after the actual native window has settled and painted. */
    for(int i=0;i<3;i++) {SDL_Delay(40);SDL_PumpEvents();SceneEditorSessionRuntimeRender(&editor);}
    assert(SceneEditorDocumentIsOpen());
    if (argc==4 && (!strcmp(argv[3],"--solid-graph") || !strcmp(argv[3],"--solid-graph-reopen"))) {
        solid_graph_acceptance(&editor,argv[2],!strcmp(argv[3],"--solid-graph-reopen"));
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--recorded-lamp")) {
        recorded_lamp_acceptance(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && (!strcmp(argv[3],"--cloud-view") || !strcmp(argv[3],"--cloud-fraction"))) {
        cloud_acceptance(&editor,!strcmp(argv[3],"--cloud-fraction"));
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--floor-recording")) {
        floor_recording_acceptance(&editor);
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc>=4 && !strcmp(argv[3],"--particle-recording")) {
        particle_recording_acceptance(&editor,argc==5?argv[4]:NULL);
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc == 5 && !strcmp(argv[3], "--source-open-control")) {
        char status[512]={0};
        assert(!SceneEditorSceneCommand("open",argv[4],SceneEditorDocumentRevision(),status,sizeof(status)));
        assert(!strcmp(SceneEditorDocumentPath(),argv[2]));
        printf("Opening producer index as runtime scene refused: %s\n",status);
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc == 5 && (!strcmp(argv[3], "--l5-input") || !strcmp(argv[3], "--l5-closeout"))) {
        if (!strcmp(argv[3], "--l5-input")) l5_input_ownership(&editor, argv[4]);
        else l5_closeout_acceptance(&editor, argv[4]);
        DestroySceneEditor(&editor);
        active_editor = NULL;
        vk_shared_device_shutdown();
        TTF_Quit();
        SDL_Quit();
        return 0;
    }
    if (argc == 4 && (!strcmp(argv[3], "--preview-optics") || !strcmp(argv[3], "--preview-optics-reopen"))) {
        animation_optical_preview_acceptance(&editor, argv[2], !strcmp(argv[3], "--preview-optics-reopen"));
        DestroySceneEditor(&editor);
        active_editor = NULL;
        vk_shared_device_shutdown();
        TTF_Quit();
        SDL_Quit();
        return 0;
    }
    if (argc == 4 && (!strcmp(argv[3], "--preview-range") || !strcmp(argv[3], "--preview-range-reopen"))) {
        animation_preview_range_acceptance(&editor, argv[2], !strcmp(argv[3], "--preview-range-reopen"));
        DestroySceneEditor(&editor);
        active_editor = NULL;
        vk_shared_device_shutdown();
        TTF_Quit();
        SDL_Quit();
        return 0;
    }
    if (argc == 4 && !strcmp(argv[3], "--focus-keys")) {
        focus_keyframes_workflow(&editor);
        DestroySceneEditor(&editor);
        active_editor = NULL;
        vk_shared_device_shutdown();
        TTF_Quit();
        SDL_Quit();
        return 0;
    }
    if (argc == 4 && !strcmp(argv[3], "--pick-focus")) {
        pick_focus_workflow(&editor);
        DestroySceneEditor(&editor);
        active_editor = NULL;
        vk_shared_device_shutdown();
        TTF_Quit();
        SDL_Quit();
        return 0;
    }
    if (argc == 4 && (!strcmp(argv[3],"--live-design-original") || !strcmp(argv[3],"--live-design-solar") ||
        !strcmp(argv[3],"--live-definition") || !strcmp(argv[3],"--live-lens") || !strcmp(argv[3],"--live-reopen") || !strcmp(argv[3],"--solar-workflow") || !strcmp(argv[3],"--solar-reopen"))) {
        if(!strncmp(argv[3],"--live-",7))live_workflow(&editor,!strcmp(argv[3],"--live-reopen"),
            !strcmp(argv[3],"--live-definition"),argv[3]);
        else solar_workflow(&editor,!strcmp(argv[3],"--solar-reopen"));
        DestroySceneEditor(&editor);
        active_editor=NULL;
        vk_shared_device_shutdown();
        TTF_Quit();
        SDL_Quit();
        return 0;
    }
    if (argc == 4 && (!strcmp(argv[3], "--lens-workflow") || !strcmp(argv[3], "--lens-reopen"))) {
        lens_workflow(&editor, !strcmp(argv[3], "--lens-reopen"));
        DestroySceneEditor(&editor);
        active_editor = NULL;
        vk_shared_device_shutdown();
        TTF_Quit();
        SDL_Quit();
        return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--shutter-workflow") || !strcmp(argv[3],"--shutter-reopen"))) {
        shutter_workflow(&editor,argv[2],!strcmp(argv[3],"--shutter-reopen"));
        DestroySceneEditor(&editor);active_editor=NULL;vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--v3-integrated") || !strcmp(argv[3],"--v3-integrated-reopen"))) {v3_transport_acceptance(&editor,!strcmp(argv[3],"--v3-integrated-reopen"));DestroySceneEditor(&editor);active_editor=NULL;vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--l3-render")){l3_render_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);active_editor=NULL;vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--l3-process")){l3_process_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);active_editor=NULL;vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--event-planner")||!strcmp(argv[3],"--event-planner-reopen"))){event_planner_acceptance(&editor,argv[2],!strcmp(argv[3],"--event-planner-reopen"));DestroySceneEditor(&editor);vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--event-camera")||!strcmp(argv[3],"--event-camera-reopen"))){event_camera_acceptance(&editor,argv[2],!strcmp(argv[3],"--event-camera-reopen"));DestroySceneEditor(&editor);vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--sequence")||!strcmp(argv[3],"--sequence-reopen"))){sequence_acceptance(&editor,argv[2],!strcmp(argv[3],"--sequence-reopen"));DestroySceneEditor(&editor);vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--rigid-ui")) {rigid_ui_acceptance(&editor);DestroySceneEditor(&editor);vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--rigid-ui-baseline")) {rigid_ui_baseline(&editor);DestroySceneEditor(&editor);vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--preview-shared-ui")) {preview_shared_ui_native_acceptance(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--shared-fields-hud")) {shared_fields_hud_acceptance(&editor);DestroySceneEditor(&editor);vk_shared_device_shutdown();TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--shared-ui")) {shared_editor_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--material-mcp-legacy-save")) {
        assert(SceneEditorChromeActionsSaveAuthoring());DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--material-mcp") || !strcmp(argv[3],"--material-mcp-reopen"))) {
        material_mcp_acceptance(&editor,argv[2],!strcmp(argv[3],"--material-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--mesh-mcp") || !strcmp(argv[3],"--mesh-mcp-reopen"))) {
        mesh_mcp_acceptance(&editor,argv[2],!strcmp(argv[3],"--mesh-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--optical-mcp") || !strcmp(argv[3],"--optical-mcp-reopen"))) {
        optical_mcp_acceptance(&editor,argv[2],!strcmp(argv[3],"--optical-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--optical-matrices")) {
        optical_matrices_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--object-mcp") || !strcmp(argv[3],"--object-mcp-reopen"))) {
        object_mcp_acceptance(&editor,argv[2],!strcmp(argv[3],"--object-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--cross-save-as")) {cross_save_as_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--cross-save-as-reopen")) {assert(RuntimeSurfaceSamplingActive(0));assert(SceneEditorDocumentObjectCount()==4);assert(!SceneEditorDocumentIsDirty());DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--spectral-ui") || !strcmp(argv[3],"--spectral-sampling-ui"))) {
        bool sampling_test=!strcmp(argv[3],"--spectral-sampling-ui");
        SceneEditorWorkspaceProfileSelect(&editor,SCENE_WORKSPACE_RENDER);
        SceneEditorSessionRuntimeRender(&editor);
        render_mcp_control(&editor,"toggle");
        render_mcp_control(&editor,"mode"); /* Direct Light -> V2 -> V3 */
        render_mcp_control(&editor,"mode");
        render_mcp_control(&editor,"width"); authoring_text(&editor,sampling_test?"64":"320");
        render_mcp_control(&editor,"height"); authoring_text(&editor,sampling_test?"48":"128");
        int modes=getenv("OPTIC_TEST_PRISM") ? 3 : 1;
        if(modes==1) {
            SceneEditorRenderOptions missing={.width=32,.height=16,.temporal_frames=1,
                .integrator=RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL,.deposition=EDITOR_SPECTRAL_SURFACE_VOLUME};
            char message[256];
            assert(!SceneEditorRenderStart("missing-profile",&missing,SceneEditorDocumentRevision(),message,sizeof(message)));
            assert(strstr(message,"spectral_transport_v1"));
            assert(access(".optic-renders/missing-profile",F_OK)!=0);
        }
        for (int i=modes==1?0:1;i<modes + (sampling_test && modes==3);++i) {
            if (i==1 || i==2) render_mcp_control(&editor,"deposition");
            if (i==2) render_mcp_control(&editor,"gather");
            if(i==1) {
                render_mcp_control(&editor,"photons");
                render_mcp_control(&editor,"photons");
                render_mcp_control(&editor,"exposure");
            }
            if(sampling_test && i==1) {
                render_mcp_control(&editor,"sampling");
                render_mcp_control(&editor,"temporal_frames");authoring_text(&editor,"16");
            }
            /* A sparse second checkpoint can request validation but cannot
             * count toward two consecutive full-camera checkpoints. Repeat
             * the same volume settings with room for two more batches. */
            if (i==3) {
                render_mcp_control(&editor,"temporal_frames");
                authoring_text(&editor,"32");
            }
            render_mcp_control(&editor,"start"); render_mcp_wait(&editor);
            char why[256];
            json_object *job=SceneEditorRenderJobRead(SceneEditorRenderLatestId(),true,why,sizeof(why));
            if (job) fprintf(stderr,"%s\n",json_object_to_json_string(job));
            assert(job && json_object_get_boolean(json_object_object_get(job,"artifact_integrity")));
            if(sampling_test) {
                json_object *stats=json_object_object_get(job,"spectral_sampling");
                assert(json_object_get_int(json_object_object_get(stats,"passes"))==(i==3 ? 32 : 16));
                assert(json_object_get_int(json_object_object_get(job,"completed_subpasses"))==(i==3 ? 32 : 16));
            }
            const char *names[]={"direct.json","surface.json","volume.json","volume_validated.json"};
            assert(json_object_to_file(names[i],job)==0);json_object_put(job);
        }
        /* Normal native selection also prepares the saved scene without the
         * Render frame panel's explicit per-job optical override. */
        animSettings.integratorMode3D=RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
        RayEvaluatedSceneServiceResult evaluated={0};
        TimelineSample sample={.subframe_denominator=1};
        assert(RayEvaluatedSceneCaptureSample(sample,&evaluated));
        RuntimeNative3DPreparedFrame frame={0};
        assert(RuntimeNative3DPrepareFrameWithSamplingForEvaluatedScene(&frame,32,16,&evaluated.snapshot,NULL));
        assert((frame.spectralFrame!=NULL)==(modes==3));
        if(frame.spectralFrame) assert(frame.spectralFrame->stats.deposits>0 && frame.spectralFrame->stats.volume_frame_sha[0]);
        if(sampling_test) spectral_sampling_frame_checks(&frame);
        RuntimeNative3DPreparedFrame_Free(&frame);
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--scene-lifecycle-reopen")) {
        assert(SceneEditorDocumentObjectCount()==1);assert(!SceneEditorDocumentIsDirty());
        char message[512];assert(SceneEditorDocumentStaticCameraEditable(message,sizeof(message)));
        assert(SceneEditorLightingPrimaryEditable(message,sizeof(message)));
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--scene-lifecycle")) {scene_lifecycle_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--render-mcp") || !strcmp(argv[3],"--render-mcp-reopen"))) {
        render_mcp_acceptance(&editor,argv[2],!strcmp(argv[3],"--render-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--lighting-mcp") || !strcmp(argv[3],"--lighting-mcp-reopen"))) {
        lighting_mcp_acceptance(&editor,argv[2],!strcmp(argv[3],"--lighting-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--timeline-controls-mcp") || !strcmp(argv[3],"--timeline-controls-mcp-reopen"))) {
        timeline_controls_acceptance(&editor,argv[2],!strcmp(argv[3],"--timeline-controls-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--animation-mcp") || !strcmp(argv[3],"--animation-mcp-reopen"))) {
        animation_mcp_acceptance(&editor,argv[2],!strcmp(argv[3],"--animation-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--camera-mcp") || !strcmp(argv[3],"--camera-mcp-reopen"))) {
        camera_mcp_acceptance(&editor,argv[2],!strcmp(argv[3],"--camera-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--atmosphere-snapshot")) {
        atmosphere_snapshot_native(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--atmosphere-optics") || !strcmp(argv[3],"--atmosphere-optics-reopen"))) {
        atmosphere_optics_native(&editor,argv[2],!strcmp(argv[3],"--atmosphere-optics-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--atmosphere-usability") || !strcmp(argv[3],"--atmosphere-usability-reopen"))) {
        atmosphere_usability(&editor,argv[2],!strcmp(argv[3],"--atmosphere-usability-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--atmosphere-water") || !strcmp(argv[3],"--atmosphere-water-reopen"))) {
        atmosphere_water_native(&editor,argv[2],!strcmp(argv[3],"--atmosphere-water-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--atmosphere-mcp")) {
        atmosphere_mcp_native(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--atmosphere") || !strcmp(argv[3],"--atmosphere-reopen"))) {
        atmosphere_native(&editor,argv[2],!strcmp(argv[3],"--atmosphere-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--motion-orientation-mcp")||!strcmp(argv[3],"--motion-orientation-mcp-reopen"))){motion_orientation_acceptance(&editor,argv[2],!strcmp(argv[3],"--motion-orientation-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--spatial-paths-legacy")){spatial_paths_legacy_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--spatial-paths-mcp") || !strcmp(argv[3],"--spatial-paths-mcp-reopen"))) {spatial_paths_acceptance(&editor,argv[2],!strcmp(argv[3],"--spatial-paths-mcp-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--path-smoothing")) {path_smoothing_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--path-gizmo")) {path_gizmo_acceptance(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--path-light-setup")) {path_light_setup_acceptance(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--path-review")) {path_usability_review(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--orientation-stress")) {orientation_stress(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--camera-orientation")) {stable_camera_orientation(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--path-viewport-rotation")) {path_viewport_rotation(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--path-library")) {path_usability_library(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--dm4-temporal-ui") || !strcmp(argv[3],"--dm4-temporal-reopen"))) {dm4_temporal_ui(&editor,argv[2],!strcmp(argv[3],"--dm4-temporal-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--dm4-trail") || !strcmp(argv[3],"--dm4-trail-reopen"))) {dm4_trail(&editor,argv[2],!strcmp(argv[3],"--dm4-trail-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--dm5") || !strcmp(argv[3],"--dm5-reopen"))) {dm5(&editor,argv[2],!strcmp(argv[3],"--dm5-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--dm4-combined") || !strcmp(argv[3],"--dm4-combined-reopen"))) {dm4_combined(&editor,argv[2],!strcmp(argv[3],"--dm4-combined-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--dm4-feedback")) {dm4_feedback(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && !strcmp(argv[3],"--dm4-temporal")) {dm4_temporal(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;}
    if(argc==4 && (!strcmp(argv[3],"--dm4-spatial") || !strcmp(argv[3],"--dm4-spatial-reopen"))) {
        dm4_spatial(&editor,!strcmp(argv[3],"--dm4-spatial-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--dm3-complete") || !strcmp(argv[3],"--dm3-complete-reopen"))) {
        dm3_completion(&editor,argv[2],!strcmp(argv[3],"--dm3-complete-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--dm3-light") || !strcmp(argv[3],"--dm3-light-reopen"))) {
        dm3_light_acceptance(&editor,argv[2],!strcmp(argv[3],"--dm3-light-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--dm3-camera") || !strcmp(argv[3],"--dm3-camera-reopen"))) {
        dm3_camera_acceptance(&editor,argv[2],!strcmp(argv[3],"--dm3-camera-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--dm2-repairs") || !strcmp(argv[3],"--dm2-repairs-reopen"))) {
        dm2_repairs(&editor,argv[2],!strcmp(argv[3],"--dm2-repairs-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--dm2-usability")) {
        dm2_usability(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--dm2-compact")) {
        choose_menu(&editor,-1,SCENE_WORKSPACE_RENDER);dm2_compact(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--dm2")||!strcmp(argv[3],"--dm2-reopen"))) {
        dm2_acceptance(&editor,argv[2],!strcmp(argv[3],"--dm2-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && (!strcmp(argv[3],"--dm1") || !strcmp(argv[3],"--dm1-reopen"))) {
        dm1_acceptance(&editor,argv[2],!strcmp(argv[3],"--dm1-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--motion-interaction")) {
        motion_interaction_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--object-key-insert-reopen")) {
        key_insert_reopen_acceptance(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--object-key-insert")) {
        key_insert_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--scene-entry")) {
        entry_acceptance(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--object-timeline-reopen")) {
        object_timeline_reopen_acceptance(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--object-timeline")) {
        object_timeline_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--timeline-selection")) {
        timeline_selection_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--timeline-dock")) {
        timeline_dock_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--render-authoring")) {
        render_authoring_acceptance(&editor,argv[2]);
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--render-entry")) {
        SceneEditorWorkspaceProfileSelect(&editor,SCENE_WORKSPACE_RENDER);
        bool ok=SceneEditorTimelineActivate();
        fprintf(stderr,"RENDER ENTRY: %s: %s\n",ok?"PASS":"FAIL",SceneEditorTimelineStatus());
        capture(&editor,"render_entry.ppm");
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return ok?0:1;
    }
    if (argc==4 && !strcmp(argv[3],"--timeline")) {
        timeline_native_acceptance(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==5 && !strcmp(argv[3],"--skull-placement")) {
        skull_placement_acceptance(&editor,argv);
        return 0;
    }
    if (argc == 4 && !strcmp(argv[3], "--opaque-preview")) {
        FILE *samples = fopen("viewport.csv", "w");
        assert(samples);
        fprintf(samples, "object,angle,r,g,b\n");
        for (int i = 0; i < sceneSettings.objectCount; ++i) {
            RuntimeMaterialSurfaceEval eval;
            if (SceneEditorMeshPreviewStoreHasSceneObject(i)) {
                const RayTracingRuntimeMeshAssetInstance *mesh = NULL;
                for (int j=0;j<SceneEditorMeshPreviewStoreInstanceCount();++j) {
                    const RayTracingRuntimeMeshAssetInstance *candidate=SceneEditorMeshPreviewStoreGetInstance(j);
                    if (candidate->scene_object_index == i) mesh=candidate;
                }
                assert(mesh);
                const double weights[3]={.25,.25,.5};
                assert(RuntimeSurfaceMaterialSampleMesh(i,mesh->asset_index,0,weights,vec3(0,0,0),
                    vec3(0,0,1),SceneEditorMeshPreviewStoreGet(mesh->asset_index),&eval));
            } else {
                assert(RuntimeSurfaceMaterialSamplePrimitive(i, 0, .5, .5, &eval));
            }
            assert(eval.coatedDielectric);
            for (int a = 0; a <= 60; a += 15) {
                double radians = a * M_PI / 180;
                SceneEditorMeshPreviewShadeNormal view = {sin(radians), 0, cos(radians)};
                SDL_Color color = SceneEditorViewportMaterialShadeSample(&eval, 0,
                    (SceneEditorMeshPreviewShadeNormal){0,0,1}, view);
                fprintf(samples, "%d,%d,%u,%u,%u\n", i, a, color.r, color.g, color.b);
            }
        }
        assert(!fclose(samples));
        SceneEditorWorkspaceProfileSelect(&editor,SCENE_WORKSPACE_SCENE);
        ObjectEditorSetSelectedObjectIndex(-1);
        SceneEditorSessionRuntimeRender(&editor);
        assert(SceneEditorFrameViewport(false));
        SceneEditorMeshPreviewModeSet(SCENE_EDITOR_MESH_DISPLAY_MATERIAL);
        SceneEditorSessionRuntimeRender(&editor);
        SDL_Delay(180);
        capture(&editor,"viewport.ppm");
        DestroySceneEditor(&editor); TTF_Quit(); SDL_Quit(); return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--mapping-panel")) {
        surface_mapping_panel_probe(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--sampling-curved-m5")) {
        surface_sampling_curved_m5_probe(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--sampling-ray-motion-m5")) {
        surface_sampling_ray_motion_m5_probe();DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--weather-preview")) {
        weather_preview_probe(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--material-authoring-t1") || !strcmp(argv[3],"--material-authoring-t1-reopen"))) {
        surface_material_authoring_t1_probe(&editor,!strcmp(argv[3],"--material-authoring-t1-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--resources-t2") || !strcmp(argv[3],"--resources-t2-reopen"))) {
        surface_resources_t2_probe(&editor,!strcmp(argv[3],"--resources-t2-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--resources-t2-cache")) {
        surface_resources_t2_cache_probe(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--surface-candidate-t2")) {
        surface_candidate_t2_probe(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--composition-t3") || !strcmp(argv[3],"--composition-t3-reopen"))) {
        surface_composition_t3_probe(&editor,!strcmp(argv[3],"--composition-t3-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--composition-authoring-t3") || !strcmp(argv[3],"--composition-authoring-t3-reopen"))) {
        composition_authoring_t3_probe(&editor,!strcmp(argv[3],"--composition-authoring-t3-reopen"));DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--secondary-footprint-t4")) {
        secondary_footprint_t4_probe(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--material-performance-t4")) {
        material_performance_t4_probe(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--surface-lifecycle-t0")) {
        surface_lifecycle_t0_probe(argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--graph-m6")) {
        surface_graph_m6_probe(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--mapping-m5")) {
        surface_mapping_m5_probe(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--mapping-m4")) {
        surface_mapping_m4_probe(&editor);surface_mapping_m4_graph_probe(&editor,argv[2]);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--mapping-m3-image")) {
        surface_mapping_m3_image_probe(&editor);DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--mapping-m3") || !strcmp(argv[3],"--mapping-m3-reopen"))) {
        surface_mapping_m3_probe(&editor,!strcmp(argv[3],"--mapping-m3-reopen"));
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--mapping-m2") || !strcmp(argv[3],"--mapping-m2-reopen"))) {
        surface_mapping_m2_probe(&editor,!strcmp(argv[3],"--mapping-m2-reopen"));
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (!strcmp(argv[3],"--mapping-m1") || !strcmp(argv[3],"--mapping-m1-reopen"))) {
        surface_mapping_m1_probe(&editor,!strcmp(argv[3],"--mapping-m1-reopen"));
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && (strcmp(argv[3],"--material-parity")==0 || strcmp(argv[3],"--material-edit-proof")==0)) {
        material_parity_probe(&editor,strcmp(argv[3],"--material-edit-proof")==0);
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if(argc==4 && strcmp(argv[3],"--u23-flags")==0) {
        SceneEditorDocumentObjectInfo info;bool found=false;
        for(int i=0;i<SceneEditorDocumentObjectCount();++i) {
            assert(SceneEditorDocumentObjectAt(i,&info));
            if(strcmp(info.name,"U2.3 review mesh")==0) {
                assert(!info.visible && info.locked && info.runtime_index==-1);
                assert(ObjectEditorSelectionTrackerSelectId(info.id));found=true;break;
            }
        }
        assert(found && !SceneEditorDocumentIsDirty());
        capture(&editor,"workspace_u23_fresh_flags.ppm");
        DestroySceneEditor(&editor);active_editor=NULL;TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--solid-workbench")) {
        SDL_SetWindowTitle(editor.window,"optiC Material Workbench");
        solid_graph_focus(&editor);
        SceneEditorLoop(&editor);
        active_editor=NULL;TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && !strcmp(argv[3],"--viewport-framing")) {
        viewport_framing_test(&editor);
        DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (review_only) {
        SDL_SetWindowTitle(editor.window, "optiC E0/E1 review — isolated scene copy");
        ObjectEditorSetSelectedObjectIndex(-1);
        SceneEditorPaneLayout review_layout;
        if (SceneEditorGetPaneLayout(&review_layout))
            SceneEditorViewportNavFitDigestOverlayForTarget((SceneEditorDigestOverlayNavState*)SceneEditorGetViewportNavState(),
                &review_layout.viewport_rect,true,EDITOR_MODE_OBJECT,-1);
        SceneEditorLoop(&editor);
        active_editor = NULL; TTF_Quit(); SDL_Quit();
        fprintf(stderr,"[editor lifecycle] review process exited normally\n");
        return 0;
    }
    if (argc==4 && strcmp(argv[3],"--world-scale")==0) {
        int selected=sceneSettings.objectCount-1;char diagnostics[256],label[256];
        SceneEditorDocumentTransform original,preview,baseline,current;
        assert(SceneEditorDocumentWorldScale()==2.0 && strcmp(SceneEditorDocumentUnitLabel(),"meters")==0);
        ObjectEditorSetSelectedObjectIndex(selected);assert(SceneEditorFrameViewport(true));
        assert(SceneEditorDocumentGetTransformForSceneIndex(selected,&original,diagnostics,sizeof(diagnostics)));
        SceneEditorObjectTransformHandle h;int ex,ey;transform_handle(&editor,selected,1,&h,&ex,&ey);
        move_pointer(&editor,SDL_MOUSEBUTTONDOWN,h.x,h.y);move_pointer(&editor,SDL_MOUSEMOTION,ex,ey);
        assert(SceneEditorObjectTransformPreview(selected,&baseline,&preview));
        double pixels=(ex-h.x)*h.ux+(ey-h.y)*h.uy;
        assert(fabs(preview.position[0]-original.position[0]-pixels/(h.pixels_per_unit*2.0))<1e-9);
        assert(SceneEditorTransformOperationLabel(selected,label,sizeof(label)) && strstr(label,"meters"));
        capture(&editor,"workspace_world_scale_move.ppm");
        move_pointer(&editor,SDL_MOUSEBUTTONUP,ex,ey);
        assert(SceneEditorDocumentGetTransformForSceneIndex(selected,&current,diagnostics,sizeof(diagnostics)));
        transform_compare(&current,&preview);
        assert(SceneEditorDocumentUndo(diagnostics,sizeof(diagnostics)));
        active_editor=NULL;DestroySceneEditor(&editor);
        assert(strcmp(SceneEditorDocumentUnitLabel(),"scene units")==0);
        TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && (strcmp(argv[3],"--rotate")==0 || strcmp(argv[3],"--scale")==0 ||
                    strcmp(argv[3],"--rotate-preview")==0 || strcmp(argv[3],"--scale-preview")==0)) {
        int selected=sceneSettings.objectCount-1;char diagnostics[256],name[128];SceneEditorDocumentTransform actual,expected;
        assert(SceneEditorDocumentGetTransformForSceneIndex(selected,&actual,diagnostics,sizeof(diagnostics)));
        snprintf(name,sizeof(name),"%s_expected.txt",argv[3]+2);FILE* f=fopen(name,"r");assert(f);
        for (int i=0;i<3;++i) assert(fscanf(f,"%lf %lf %lf",&expected.position[i],&expected.rotation_degrees[i],&expected.scale[i])==3);
        fclose(f);transform_compare(&actual,&expected);assert(!SceneEditorDocumentIsDirty());
        ObjectEditorSetSelectedObjectIndex(selected);assert(SceneEditorFrameViewport(false));
        snprintf(name,sizeof(name),"workspace_%s_reopen.ppm",argv[3]+2);capture(&editor,name);
        active_editor=NULL;DestroySceneEditor(&editor);TTF_Quit();SDL_Quit();return 0;
    }
    if (argc==4 && strcmp(argv[3],"--move-reopen")==0) {
        int selected=sceneSettings.objectCount-1; char diagnostics[256];
        SceneEditorDocumentTransform transform;
        assert(SceneEditorDocumentGetTransformForSceneIndex(selected,&transform,diagnostics,sizeof(diagnostics)));
        FILE* expected=fopen("move_expected.txt","r"); assert(expected);
        for (int i=0;i<3;++i) { double value; assert(fscanf(expected,"%lf",&value)==1); assert(fabs(value-transform.position[i])<1e-9); }
        fclose(expected);
        assert(!SceneEditorDocumentIsDirty());
        ObjectEditorSetSelectedObjectIndex(selected); assert(SceneEditorFrameViewport(true));
        capture(&editor,"workspace_committed_move_reopen.ppm");
        active_editor=NULL; DestroySceneEditor(&editor); TTF_Quit(); SDL_Quit(); return 0;
    }
    if (reopen_only) {
        int selected = sceneSettings.objectCount-1;
        SceneEditorDocumentTransform loaded; char diagnostics[256];
        assert(SceneEditorDocumentGetTransformForSceneIndex(selected,&loaded,diagnostics,sizeof(diagnostics)));
        assert(fabs(loaded.position[0] - 0.25) < 1e-6);
        assert(sceneSettings.sceneObjects[selected].material_id == 1);
        ObjectEditorSetSelectedObjectIndex(selected);
        assert(SceneEditorFrameViewport(false));
        capture(&editor,"workspace_fresh_reopen.ppm");
        loaded.position[0]+=9.0;
        assert(SceneEditorDocumentSetTransformForSceneIndex(selected,&loaded,diagnostics,sizeof(diagnostics)));
        choose_menu(&editor,0,1);
        assert(SceneEditorLifecycleClosePending() && editor.running && SceneEditorDocumentIsDirty());
        SceneEditorPaneLayout close_layout;
        assert(SceneEditorGetPaneLayout(&close_layout));
        int dialog_width=close_layout.workspace_header_rect.w-32;
        if (dialog_width>580) dialog_width=580;
        int dialog_x=close_layout.workspace_header_rect.x+(close_layout.workspace_header_rect.w-dialog_width)/2;
        click(&editor,(SDL_Rect){dialog_x+12+(dialog_width-40)/3+8+10,248,1,1});
        assert(!editor.running && sceneEditorExitFlag);

        active_editor = NULL; DestroySceneEditor(&editor); TTF_Quit(); SDL_Quit();
        puts("Fresh process reopened imported object with saved transform and Mirror material");
        return 0;
    }
    if (argc == 4) {
        int original_count = sceneSettings.objectCount;
        ObjectEditorSetSelectedObjectIndex(-1);
        SceneEditorSessionRuntimeRender(&editor);
        /* Add is the single entry to import setup; keyboard choice is supported. */
        click(&editor,addButton);
        assert(SceneEditorWorkspaceProfileMenuOpen());
        capture(&editor,"workspace_add_menu.ppm");
        for(int step=0;step<2;++step) key(&editor,SDLK_DOWN);
        key(&editor,SDLK_RETURN);
        SceneEditorSessionRuntimeRender(&editor);
        assert(!SceneEditorWorkspaceProfileMenuOpen());
        SDL_Rect import_cancel;
        assert(SceneEditorTransformPanelImportControl("cancel",&import_cancel));
        click(&editor,import_cancel);
        assert(!SceneEditorTransformPanelImportControl("cancel",&import_cancel));
        click(&editor,addButton);
        for(int step=0;step<2;++step) key(&editor,SDLK_DOWN);
        key(&editor,SDLK_RETURN);
        SceneEditorSessionRuntimeRender(&editor);
        /* The fixture is 1000 mm wide. Exercise the actual source-unit control. */
        SDL_Rect import_units;
        assert(SceneEditorTransformPanelImportControl("millimeters",&import_units));
        click(&editor,import_units);
        capture(&editor, "workspace_import_units.ppm");
        SDL_Event drop = {0}; drop.type = SDL_DROPFILE;
        drop.drop.file = SDL_strdup(argv[3]);
        SceneEditorSessionRuntimeHandleEvent(&editor, &drop);
        SceneEditorSessionRuntimeRender(&editor);
        SDL_Rect import_apply;
        assert(SceneEditorTransformPanelImportApplyControl(&import_apply));
        click(&editor,import_apply);
        capture(&editor, "workspace_import_started.ppm");
        assert(SceneEditorTransformPanelInteractionActive());
        Uint32 deadline = SDL_GetTicks() + 30000;
        while (SceneEditorTransformPanelInteractionActive() && SDL_GetTicks() < deadline) {
            SceneEditorTransformPanelPoll();
            SDL_PumpEvents();
            SceneEditorSessionRuntimeRender(&editor);
            SDL_Delay(10);
        }
        assert(!SceneEditorTransformPanelInteractionActive());
        assert(sceneSettings.objectCount == original_count + 1);
        /* Managed candidate adoption publishes atomically and retains undo. */
        assert(SceneEditorDocumentCanUndo());
        choose_menu(&editor,0,0);
    }
    ObjectEditorSetSelectedObjectIndex(argc == 4 ? sceneSettings.objectCount - 1 : 0);
    SceneEditorSessionRuntimeRender(&editor);
    assert(SceneEditorGetPaneLayout(&before));
    SceneEditorViewportNavFitDigestOverlayForTarget((SceneEditorDigestOverlayNavState*)SceneEditorGetViewportNavState(),
        &before.viewport_rect, true, EDITOR_MODE_OBJECT, 0);
    unsigned long long revision = SceneEditorDocumentRevision();
    int selected = ObjectEditorGetSelectedObjectIndex();
    verify_display_modes(&editor);
    verify_geometry_selection(&editor);
    verify_viewport_gestures(&editor);
    capture(&editor, "workspace_scene.ppm");
    key(&editor,SDLK_ESCAPE);
    assert(editor.running && !sceneEditorExitFlag);
    SceneEditorToolStateSetActive(SCENE_EDITOR_TOOL_ADD);
    key(&editor,SDLK_ESCAPE);
    assert(SceneEditorToolStateGetActive()==SCENE_EDITOR_TOOL_SELECT && editor.running);
    assert(SceneEditorMeshPreviewStoreHasSceneObject(selected));
    int material_before=sceneSettings.sceneObjects[selected].material_id;
    SDL_Rect material_field;
    assert(SceneEditorTransformPanelMaterialControl("material",&material_field));
    click(&editor,material_field);
    capture(&editor,"workspace_inspector_materials.ppm");
    /* Mirror is the second preset; assignment stays in the selected-object inspector. */
    assert(SceneEditorTransformPanelMaterialControl("preset:1",&material_field));
    click(&editor,material_field);
    assert(sceneSettings.sceneObjects[selected].material_id==1);
    if (material_before!=1) assert(SceneEditorTransformPanelHistory(false));
    assert(sceneSettings.sceneObjects[selected].material_id==material_before);
    SceneEditorSessionRuntimeRender(&editor);
    SceneEditorDigestOverlayNavState before_material=*SceneEditorGetViewportNavState();
    assert(SceneEditorTransformPanelMaterialControl("edit",&material_field));
    click(&editor,material_field);
    assert(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_MATERIALS);
    assert(ObjectEditorGetSelectedObjectIndex()==selected);
    assert(MaterialEditorGetViewMode()==MATERIAL_EDITOR_VIEW_SCENE_PLACEMENT);
    assert(memcmp(&before_material,SceneEditorGetViewportNavState(),sizeof(before_material))==0);
    capture(&editor,"workspace_material_scene_context.ppm");
    verify_material_inspector(&editor);
    verify_rename(&editor);
    verify_viewport_material(&editor);
    assert(ray_tracing_shared_theme_set_preset("soft_light"));
    capture(&editor,"material_surfaces_light.ppm");
    assert(ray_tracing_shared_theme_set_preset("standard_grey"));
    capture(&editor,"material_surfaces_grey.ppm");
    assert(ray_tracing_shared_theme_set_preset("midnight_contrast"));
    capture(&editor,"material_surfaces_dark.ppm");
    /* Focusing the object is now explicit; entering Materials keeps the scene. */
    assert(SceneEditorFrameViewport(true));
    RuntimeSceneBridge3DDigestState material_digest={0};
    assert(SceneEditorDigestOverlayResolve(&material_digest));
    SceneEditorDigestOverlayProjector material_projector;
    assert(SceneEditorDigestOverlayBuildObjectProjector(&material_digest,&before.viewport_rect,
        SceneEditorGetViewportNavState(),selected,false,&material_projector));
    double lo[3],hi[3];
    assert(SceneEditorDigestOverlayResolveObjectExtents(&material_digest,selected,
        &lo[0],&lo[1],&lo[2],&hi[0],&hi[1],&hi[2],NULL));
    int minx=INT_MAX,miny=INT_MAX,maxx=INT_MIN,maxy=INT_MIN;
    for (int corner=0;corner<8;++corner) {
        int x,y;
        assert(SceneEditorDigestOverlayProjectPoint(&material_projector,
            corner&1 ? hi[0] : lo[0],corner&2 ? hi[1] : lo[1],corner&4 ? hi[2] : lo[2],&x,&y));
        if (x<minx) minx=x; if (x>maxx) maxx=x;
        if (y<miny) miny=y; if (y>maxy) maxy=y;
    }
    fprintf(stderr,"MATERIAL FIT span=%d,%d viewport=%d,%d zoom=%g scale=%g bounds=%g,%g,%g to %g,%g,%g\n",maxx-minx,maxy-miny,before.viewport_rect.w,before.viewport_rect.h,SceneEditorGetViewportNavState()->overlay_zoom,material_projector.scale,lo[0],lo[1],lo[2],hi[0],hi[1],hi[2]);
    capture(&editor,"workspace_material_fit_debug.ppm");
    assert(maxx-minx<=before.viewport_rect.w && maxy-miny<=before.viewport_rect.h);
    assert(maxx-minx>before.viewport_rect.w/4 || maxy-miny>before.viewport_rect.h/4);
    capture(&editor,"workspace_selected_material_tools.ppm");
    SceneEditorWorkspaceChrome return_chrome;
    SceneEditorWorkspaceLayoutChrome(&before,&return_chrome);
    choose_menu(&editor,-1,SCENE_WORKSPACE_SCENE);
    assert(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_SCENE);
    assert(ObjectEditorGetSelectedObjectIndex()==selected);
    assert(memcmp(&before_material,SceneEditorGetViewportNavState(),sizeof(before_material))==0);
    bool layout_dirty=SceneEditorDocumentIsDirty();
    revision=SceneEditorDocumentRevision();
    choose_menu(&editor,0,1);
    assert(SceneEditorLifecycleClosePending() && editor.running);
    capture(&editor,"workspace_close_confirmation.ppm");
    key(&editor,SDLK_RETURN);
    assert(!SceneEditorLifecycleClosePending() && editor.running);
    choose_menu(&editor,0,1);
    key(&editor,SDLK_ESCAPE);
    assert(!SceneEditorLifecycleClosePending() && editor.running);
    SDL_Event close_event={0}; close_event.type=SDL_WINDOWEVENT;
    close_event.window.windowID=SDL_GetWindowID(editor.window);
    close_event.window.event=SDL_WINDOWEVENT_CLOSE;
    SceneEditorSessionRuntimeHandleEvent(&editor,&close_event);
    assert(SceneEditorLifecycleClosePending() && editor.running);
    key(&editor,SDLK_ESCAPE);
    assert(!SceneEditorLifecycleClosePending() && editor.running);
    assert(SceneEditorDocumentRevision()==revision);

    /* Search captures typing/escape and does not alter selection or history. */
    SDL_Rect search_field={before.left_content_rect.x+12,before.left_content_rect.y+42,1,1};
    click(&editor,search_field);
    SDL_Event search_input={0}; search_input.type=SDL_TEXTINPUT;
    snprintf(search_input.text.text,sizeof(search_input.text.text),"no-such-object");
    SceneEditorSessionRuntimeHandleEvent(&editor,&search_input);
    SceneEditorSessionRuntimeRender(&editor);
    for (int y=before.left_content_rect.y+70;y<before.left_content_rect.y+before.left_content_rect.h;++y)
        assert(ObjectEditorObjectListIndexAtPoint(before.left_content_rect.x+30,y) < 0);
    SDL_Event select_all={0}; select_all.type=SDL_KEYDOWN;
    select_all.key.keysym.sym=SDLK_a; select_all.key.keysym.mod=KMOD_GUI;
    SceneEditorSessionRuntimeHandleEvent(&editor,&select_all);
    runtime_scene_bridge_get_last_object_id_for_scene_index(selected,search_input.text.text,sizeof(search_input.text.text));
    SceneEditorSessionRuntimeHandleEvent(&editor,&search_input);
    key(&editor,SDLK_ESCAPE);
    SceneEditorSessionRuntimeRender(&editor);
    ObjectEditorSetSelectedObjectIndex(0);
    bool picked=false;
    for (int y=before.left_content_rect.y+70;y<before.left_content_rect.y+before.left_content_rect.h;++y) {
        int x=before.left_content_rect.x+30;
        if (ObjectEditorObjectListIndexAtPoint(x,y)==selected) {
            click(&editor,(SDL_Rect){x,y,1,1}); picked=true; break;
        }
    }
    assert(picked && ObjectEditorGetSelectedObjectIndex()==selected);
    assert(SceneEditorDocumentRevision()==revision && editor.running);
    click(&editor,search_field);
    SceneEditorSessionRuntimeHandleEvent(&editor,&select_all);
    key(&editor,SDLK_ESCAPE);
    SceneEditorSessionRuntimeRender(&editor);

    SceneEditorWorkspaceChrome chrome;
    SceneEditorWorkspaceLayoutChrome(&before, &chrome);
    {
        SceneEditorPaneLayout menu_layout; SceneEditorWorkspaceChrome menu_chrome;
        assert(SceneEditorGetPaneLayout(&menu_layout));
        SceneEditorWorkspaceLayoutChrome(&menu_layout,&menu_chrome);
        unsigned long long menu_revision=SceneEditorDocumentRevision();
        int menu_selection=ObjectEditorGetSelectedObjectIndex();
        click(&editor,menu_chrome.workspace);
        capture(&editor,"workspace_selector_menu.ppm");
        key(&editor,SDLK_ESCAPE);
        assert(!SceneEditorWorkspaceProfileMenuOpen());
        click(&editor,menu_chrome.menus[2]);
        capture(&editor,"workspace_view_menu.ppm");
        click(&editor,menu_layout.viewport_rect);
        assert(!SceneEditorWorkspaceProfileMenuOpen());
        assert(ObjectEditorGetSelectedObjectIndex()==menu_selection);
        assert(SceneEditorDocumentRevision()==menu_revision);
        click(&editor,menu_chrome.workspace);
        key(&editor,SDLK_DOWN); key(&editor,SDLK_RETURN);
        assert(SceneEditorWorkspaceProfileGet()==SCENE_WORKSPACE_MATERIALS);
        SceneEditorSessionRuntimeRender(&editor);
        click(&editor,menu_chrome.context_views[1]);
        assert(MaterialEditorGetViewMode()==MATERIAL_EDITOR_VIEW_FOCUSED_ORIGIN);
        click(&editor,menu_chrome.context_views[0]);
        assert(MaterialEditorGetViewMode()==MATERIAL_EDITOR_VIEW_SCENE_PLACEMENT);
        choose_menu(&editor,-1,SCENE_WORKSPACE_SCENE);
        assert(SceneEditorDocumentRevision()==menu_revision);
        assert(ObjectEditorGetSelectedObjectIndex()==menu_selection);
    }
    capture(&editor,"workspace_navigation.ppm");
    assert(!SceneEditorWorkspaceProfileMenuOpen());
    assert(SceneEditorDocumentRevision()==revision);
    for (int profile=0; profile<SCENE_WORKSPACE_PROFILE_COUNT; ++profile) {
        choose_menu(&editor,-1,profile);
        assert((int)SceneEditorWorkspaceProfileGet() == profile);
        assert(SceneEditorDocumentRevision() == revision);
        assert(ObjectEditorGetSelectedObjectIndex() == selected);
        char capture_name[80]; snprintf(capture_name,sizeof(capture_name),"workspace_profile_%d.ppm",profile);
        capture(&editor,capture_name);
    }
    choose_menu(&editor,-1,SCENE_WORKSPACE_SCENE);
    choose_menu(&editor,2,2);
    assert(SceneEditorGetPaneLayout(&after) && after.viewport_expanded);
    assert(after.viewport_rect.w > before.viewport_rect.w);
    assert(SceneEditorDocumentRevision() == revision);
    assert(ObjectEditorGetSelectedObjectIndex() == selected);
    capture(&editor, "workspace_expanded.ppm");
    choose_menu(&editor,2,2);
    assert(SceneEditorGetPaneLayout(&after) && !after.viewport_expanded);
    assert(after.left_pane_rect.w == before.left_pane_rect.w);
    assert(after.right_pane_rect.w == before.right_pane_rect.w);
    choose_menu(&editor,2,3);
    assert(SceneEditorDocumentRevision() == revision);
    assert(SceneEditorDocumentIsDirty()==layout_dirty);
    SDL_SetWindowSize(editor.window, 1024, 640);
    SDL_PumpEvents();
    SceneEditorSessionRuntimeRender(&editor);
    capture(&editor, "workspace_compact.ppm");
    choose_menu(&editor,-1,SCENE_WORKSPACE_MATERIALS);
    MaterialEditorSetActiveSubPane(MATERIAL_EDITOR_SUBPANE_RESPONSE);
    SceneEditorSessionRuntimeRender(&editor);
    capture(&editor,"material_inspector_compact.ppm");
    choose_menu(&editor,-1,SCENE_WORKSPACE_SCENE);
    /* Exercise the actual inspector and Save action against the copied fixture. */
    assert(SceneEditorGetPaneLayout(&after));
    verify_geometry_selection(&editor);
    verify_viewport_gestures(&editor);
    SceneEditorDocumentTransform original, edited, reopened;
    char diagnostics[256];
    assert(SceneEditorDocumentGetTransformForSceneIndex(selected, &original,
        diagnostics, sizeof(diagnostics)));
    SDL_Rect position_x = {after.right_content_rect.x,
        after.right_content_rect.y + 48 + 25 + 22, (after.right_content_rect.w - 8) / 3, 25};
    click(&editor, position_x);
    for (int i=0; i<32; ++i) key(&editor,SDLK_BACKSPACE);
    SDL_Event invalid_input={0}; invalid_input.type=SDL_TEXTINPUT;
    snprintf(invalid_input.text.text,sizeof(invalid_input.text.text),"--");
    unsigned long long invalid_revision=SceneEditorDocumentRevision();
    SceneEditorSessionRuntimeHandleEvent(&editor,&invalid_input);
    key(&editor,SDLK_RETURN);
    assert(SceneEditorDocumentRevision()==invalid_revision);
    assert(SceneEditorTransformPanelInteractionActive());
    key(&editor,SDLK_ESCAPE);
    assert(!SceneEditorTransformPanelInteractionActive() && editor.running);
    /* An invalid draft must not trap clicks in the inspector. Use a real
       workspace action to prove the outside click continues through routing. */
    click(&editor, position_x);
    for (int i=0; i<32; ++i) key(&editor,SDLK_BACKSPACE);
    SceneEditorSessionRuntimeHandleEvent(&editor,&invalid_input);
    assert(SceneEditorTransformPanelInteractionActive());
    choose_menu(&editor,2,2);
    assert(!SceneEditorTransformPanelInteractionActive());
    assert(SceneEditorGetPaneLayout(&after) && after.viewport_expanded);
    assert(SceneEditorDocumentRevision()==invalid_revision);
    choose_menu(&editor,2,2);
    assert(SceneEditorGetPaneLayout(&after) && !after.viewport_expanded);
    click(&editor, position_x);
    SDL_Event focus_lost={0}; focus_lost.type=SDL_WINDOWEVENT;
    focus_lost.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
    SceneEditorSessionRuntimeHandleEvent(&editor,&focus_lost);
    assert(!SceneEditorTransformPanelInteractionActive());
    click(&editor, position_x);
    for (int i = 0; i < 32; ++i) key(&editor, SDLK_BACKSPACE);
    SDL_Event text = {0};
    text.type = SDL_TEXTINPUT;
    snprintf(text.text.text, sizeof(text.text.text), "%.6g", original.position[0] + 0.25);
    SceneEditorSessionRuntimeHandleEvent(&editor, &text);
    key(&editor, SDLK_RETURN);
    assert(SceneEditorDocumentGetTransformForSceneIndex(selected, &edited,
        diagnostics, sizeof(diagnostics)));
    assert(fabs(edited.position[0] - original.position[0] - 0.25) < 1e-6);
    assert(SceneEditorDocumentIsDirty());
    SceneEditorSessionRuntimeRender(&editor);
    SceneEditorWorkspaceLayoutChrome(&after,&chrome);
    choose_menu(&editor,1,0);
    assert(SceneEditorDocumentGetTransformForSceneIndex(selected, &reopened,
        diagnostics, sizeof(diagnostics)));
    assert(fabs(reopened.position[0] - original.position[0]) < 1e-6);
    choose_menu(&editor,1,1);
    assert(SceneEditorDocumentGetTransformForSceneIndex(selected, &reopened,
        diagnostics, sizeof(diagnostics)));
    assert(fabs(reopened.position[0] - edited.position[0]) < 1e-6);
    SceneEditorPaneLayout material_layout;
    assert(SceneEditorGetPaneLayout(&material_layout));
    click(&editor,(SDL_Rect){material_layout.left_content_rect.x+material_layout.left_content_rect.w*3/4,
        material_layout.left_content_rect.y+8,1,1});
    SDL_Rect scrollbar_bottom = {material_layout.left_content_rect.x + material_layout.left_content_rect.w - 8,
        material_layout.left_content_rect.y + material_layout.left_content_rect.h - 4, 2, 2};
    SceneEditorChromeShellSetActionFeedback(NULL,0);
    capture(&editor,"workspace_library_top.ppm");
    click(&editor, scrollbar_bottom);
    capture(&editor,"workspace_library_scrolled.ppm");
    int old_material = sceneSettings.sceneObjects[selected].material_id;
    bool material_clicked = false;
    for (int y=material_layout.left_content_rect.y; y<material_layout.left_content_rect.y+material_layout.left_content_rect.h; ++y) {
        int x=material_layout.left_content_rect.x+30;
        int candidate=ObjectEditorPanels_MaterialIndexAtPoint(x,y);
        if (candidate >= 0 && candidate != old_material) {
            click(&editor,(SDL_Rect){x,y,1,1});
            material_clicked = sceneSettings.sceneObjects[selected].material_id != old_material;
            if (material_clicked) break;
        }
    }
    assert(material_clicked);
    capture(&editor,"workspace_material_assignment.ppm");
    choose_menu(&editor,0,0);
    assert(!SceneEditorDocumentIsDirty());
    assert(SceneEditorDocumentOpen(argv[2], diagnostics, sizeof(diagnostics)));
    assert(SceneEditorDocumentGetTransformForSceneIndex(selected, &reopened,
        diagnostics, sizeof(diagnostics)));
    assert(fabs(reopened.position[0] - edited.position[0]) < 1e-6);
    capture(&editor, "workspace_saved_edit.ppm");
    verify_u23_selection(&editor,argv[2],selected);
    verify_move_acceptance(&editor,argv[2],selected);
    verify_primitive_move_preview(&editor,selected);
    verify_transform_acceptance(&editor,argv[2],selected);
    verify_primitive_transform_parity(&editor,selected);
    verify_mesh_transform_parity(&editor,selected);
    revision = SceneEditorDocumentRevision();
    animSettings.textZoomStep = 2;
    SceneEditorWorkspaceProfileSelect(&editor, SCENE_WORKSPACE_SCENE);
    SceneEditorSessionRuntimeRender(&editor);
    capture(&editor,"workspace_large_text.ppm");
    SceneEditorWorkspaceProfileSelect(&editor,SCENE_WORKSPACE_MATERIALS);
    SceneEditorSessionRuntimeRender(&editor);
    capture(&editor,"material_inspector_large_text.ppm");
    SceneEditorWorkspaceProfileSelect(&editor,SCENE_WORKSPACE_SCENE);
    assert(SceneEditorDocumentRevision() == revision);
    animSettings.textZoomStep = 0;
    SDL_SetWindowSize(editor.window,1440,900);
    SceneEditorSessionRuntimeRender(&editor);
    capture(&editor,"workspace_1440.ppm");
    SDL_SetWindowSize(editor.window,800,600);
    SceneEditorSessionRuntimeRender(&editor);
    assert(SceneEditorGetPaneLayout(&after) && after.viewport_expanded);
    capture(&editor,"workspace_narrow.ppm");

    assert(SceneEditorDocumentRevision()==revision);

    /* U2.4 retained primitive creation, one-step history and fresh reopen. */
    int before_add=sceneSettings.objectCount, added=-1;
    assert(SceneEditorDocumentCreatePrimitive("box",&added,diagnostics,sizeof(diagnostics)));
    assert(added==before_add && sceneSettings.objectCount==before_add+1);
    assert(SceneEditorDocumentCanUndo());
    assert(SceneEditorDocumentUndo(diagnostics,sizeof(diagnostics)));
    assert(sceneSettings.objectCount==before_add);
    assert(SceneEditorDocumentRedo(diagnostics,sizeof(diagnostics)));
    assert(sceneSettings.objectCount==before_add+1);
    assert(SceneEditorDocumentSave(diagnostics,sizeof(diagnostics)));
    assert(SceneEditorDocumentOpen(argv[2],diagnostics,sizeof(diagnostics)));
    assert(sceneSettings.objectCount==before_add+1);
    assert(SceneEditorDocumentCreatePrimitive("plane",&added,diagnostics,sizeof(diagnostics)));
    assert(sceneSettings.objectCount==before_add+2);
    assert(SceneEditorDocumentUndo(diagnostics,sizeof(diagnostics)));
    assert(sceneSettings.objectCount==before_add+1);
    assert(SceneEditorDocumentRemoveForSceneIndex(before_add,diagnostics,sizeof(diagnostics)));
    assert(SceneEditorDocumentSave(diagnostics,sizeof(diagnostics)));
    assert(SceneEditorDocumentOpen(argv[2],diagnostics,sizeof(diagnostics)));
    assert(sceneSettings.objectCount==before_add);


    assert(SceneEditorDocumentGetTransformForSceneIndex(selected,&reopened,diagnostics,sizeof(diagnostics)));
    reopened.position[0]+=1.0;
    assert(SceneEditorDocumentSetTransformForSceneIndex(selected,&reopened,diagnostics,sizeof(diagnostics)));
    assert(SceneEditorDocumentUndo(diagnostics,sizeof(diagnostics)));
    assert(SceneEditorDocumentIsDirty());
    SDL_SetWindowSize(editor.window,1280,800);
    SceneEditorSessionRuntimeRender(&editor);
    choose_menu(&editor,0,1);
    assert(SceneEditorLifecycleClosePending() && editor.running);
    SceneEditorPaneLayout close_layout;
    assert(SceneEditorGetPaneLayout(&close_layout));
    int dialog_width=close_layout.workspace_header_rect.w-32;
    if (dialog_width>580) dialog_width=580;
    int dialog_x=close_layout.workspace_header_rect.x+(close_layout.workspace_header_rect.w-dialog_width)/2;
    char unavailable_scene[4096];
    snprintf(unavailable_scene,sizeof(unavailable_scene),"%s.close-test-backup",argv[2]);
    assert(rename(argv[2],unavailable_scene)==0);
    click(&editor,(SDL_Rect){dialog_x+22,248,1,1});
    bool stayed_open=editor.running && !sceneEditorExitFlag && SceneEditorLifecycleClosePending();
    assert(rename(unavailable_scene,argv[2])==0);
    assert(stayed_open);
    capture(&editor,"workspace_close_save_failure.ppm");
    click(&editor,(SDL_Rect){dialog_x+22,248,1,1});
    assert(!editor.running && sceneEditorExitFlag && !SceneEditorDocumentIsDirty());
    active_editor = NULL;
    DestroySceneEditor(&editor);
    TTF_Quit();
    SDL_Quit();
    puts("Workspace source UI: expand/restore/resize preserves document revision and selection; inspector edit/undo/redo/save/reopen passed");
    return 0;
}
