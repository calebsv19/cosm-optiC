#include "editor/scene_editor_solid_graph.h"
#include "procedural/procedural_solid_material_graph.h"
#include <limits.h>
#include "editor/scene_editor_shared_ui.h"
#include "editor/scene_editor_shared_fields.h"
#include "editor/scene_editor_optical_response_panel.h"
#include "render/runtime_surface_graph.h"
#include "render/runtime_surface_mapping.h"
#include "editor/scene_editor_surface_material_panel.h"
#include "editor/scene_editor_surface_mapping_panel.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_typography.h"
#include "app/ray_tracing_deep_render_desktop_host.h"
#include <json-c/json.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Values are edited in the retained document; runtime stacks are readback only. */
static const char* roles[]={"Object","front","back","left","right","top","bottom"};
static const char* keys[]={"opacity","roughness_influence","offset_u","offset_v","strength","grain"};
static const char* groups[]={"","","placement","placement","placement","parameters"};
static const char* labels[]={"Opacity","Roughness","Layer U","Layer V","Strength","Grain"};
enum { GRAPH_PARAMETERS=19 };
static SDL_Rect scope_rect,layer_rect,enable_rect,reset_rect,fields[GRAPH_PARAMETERS];
static int selected=-1,scope=0,layer_index=0,editing=-1;
static unsigned long long revision;
static double field_values[GRAPH_PARAMETERS];
static bool draft_selected;
static char draft[64],status[256],layer_id[32];
static json_object* get(json_object* o,const char* k) {json_object* v=NULL;if(o) json_object_object_get_ex(o,k,&v);return v;}
static json_object* clone(json_object* o) {return o?json_tokener_parse(json_object_to_json_string(o)):NULL;}
static json_object* current(int index) {
    size_t size=SceneEditorDocumentSurfaceMaterialJSONSize(index);
    if(!size)return NULL;
    char *text=malloc(size);if(!text)return NULL;
    json_object *row=SceneEditorDocumentGetSurfaceMaterialJSON(index,text,size)?json_tokener_parse(text):NULL;
    free(text);return row;
}
static bool composition_row(json_object *row) {
    json_object *g=get(row,"surface_graph");const char *cap=json_object_get_string(get(g,"required_capability"));
    return json_object_get_int(get(g,"version"))==2 && cap && !strcmp(cap,"optic.surface_composition_v1");
}
static bool composition_index(int index) {json_object *row=current(index);bool yes=composition_row(row);if(row)json_object_put(row);return yes;}
static bool composition_resources;
static bool composition_interior;
static SDL_Rect composition_tabs[3];
static json_object *interior_source(int index){
    size_t size=SceneEditorDocumentSurfaceSamplingJSONSize(index);
    char *text=size?malloc(size):NULL;
    json_object *sampling=text && SceneEditorDocumentGetSurfaceSamplingJSON(index,text,size)?json_tokener_parse(text):NULL;
    free(text);
    json_object *g=sampling?json_object_get(get(sampling,"interior_graph")):NULL;
    if(sampling)json_object_put(sampling);
    return g;
}
static json_object *graph_panel_current(int index){
    json_object *row=current(index);
    if(row && composition_interior){
        json_object *g=interior_source(index);
        if(!g){json_object_put(row);return NULL;}
        json_object_object_add(row,"surface_graph",g);
    }
    return row;
}
static bool inside(SDL_Rect r,int x,int y) {return r.w>0 && x>=r.x && x<r.x+r.w && y>=r.y && y<r.y+r.h;}
static void cancel(void) {editing=-1;do{scene_editor_shared_field_end(draft);SDL_StopTextInput();}while(0);}
static void draw(SDL_Renderer* r,SDL_Rect b,const char* text,bool active) {
    SDL_SetRenderDrawColor(r,active?65:38,active?76:42,active?88:46,255);SDL_RenderFillRect(r,&b);
    SceneEditorLabelLeft(r,(SDL_Rect){b.x+5,b.y,b.w-10,b.h},text,(SDL_Color){222,226,230,255});
}
static json_object* region(json_object* binding) {
    json_object* regions=get(binding,"regions");
    for(size_t i=0;regions && i<json_object_array_length(regions);++i) {
        json_object* r=json_object_array_get_idx(regions,i);const char* role=json_object_get_string(get(r,"face_role"));
        if(role && !strcmp(role,roles[scope])) return r;
    }
    return NULL;
}
static json_object* layers(json_object* source,bool* graph) {
    json_object* g=get(source,"material_graph");if(!g) g=get(source,"materialGraph");
    *graph=g!=NULL;return g?get(g,"nodes"):get(get(source,"material_texture_stack"),"layers");
}
static json_object* active_layer(json_object* source) {
    bool graph;json_object* list=layers(source,&graph);int n=list?(int)json_object_array_length(list):0;
    if(!n) return NULL;layer_index%=n;
    json_object* layer=json_object_array_get_idx(list,layer_index);return graph?get(layer,"layer"):layer;
}
static void graph_panel_reset(void);
static bool graph_panel_select_coordinates(int index);
#include "scene_editor_solid_graph_panel.inc"
#include "scene_editor_material_assignment.inc"
#include "scene_editor_weather_job.inc"
#include "scene_editor_inspection.inc"
#include "scene_editor_surface_graph_panel.inc"
#include "scene_editor_surface_resources_panel.inc"
void SceneEditorSurfaceMaterialPanelInvalidateControls(void) {
    studio.shown=-1;
    SceneEditorOpticalResponsePanelInvalidate();
    solid_invalidate();
    assignment_invalidate();memset(composition_tabs,0,sizeof(composition_tabs));
    memset(fields,0,sizeof(fields));scope_rect=layer_rect=enable_rect=reset_rect=(SDL_Rect){0};
    graph_panel_invalidate();SceneEditorSurfaceMappingPanelInvalidateControls();
    resource_invalidate();
}
int SceneEditorSurfaceMaterialPanelRender(SDL_Renderer* r,SDL_Rect b,int index) {
    if(selected!=index) {cancel();graph_panel_reset();resource_reset();composition_resources=composition_interior=false;selected=index;scope=layer_index=graph_node_index=0;}
    memset(fields,0,sizeof(fields));scope_rect=layer_rect=enable_rect=reset_rect=(SDL_Rect){0};
    if(SceneEditorSurfaceMaterialSection()==1 && SceneEditorSolidGraphAttached(index)) return solid_render(r,b,index);
    solid_end();
    json_object* row=current(index);if(!row) return b.y;
    int section=SceneEditorSurfaceMaterialSection();
    bool composition=composition_row(row);
    memset(composition_tabs,0,sizeof(composition_tabs));
    if(section==0){json_object_put(row);return SceneEditorOpticalResponsePanelRender(r,b,index);}
    if(section==3) {
        int y=b.y;char line[160];json_object* graph=get(row,"surface_graph");
        const char* color=json_object_get_string(get(get(graph,"outputs"),"base_color"));
        const char* rough=json_object_get_string(get(get(graph,"outputs"),"roughness"));
        const char* lines[4]={section==0?"Appearance":"Preview and validation",
            graph?"Linear procedural source":"Retained mapped source",
            "Edit source values in Sources", "Coordinates are edited independently"};
        for(int i=0;i<4 && y+24<=b.y+b.h;++i){SceneEditorLabelLeft(r,(SDL_Rect){b.x,y,b.w,24},lines[i],(SDL_Color){193,207,217,255});y+=27;}
        if(graph && y+54<=b.y+b.h){snprintf(line,sizeof(line),"Base color: %s",color?color:"none");draw(r,(SDL_Rect){b.x,y,b.w,24},line,false);y+=27;
            snprintf(line,sizeof(line),"Roughness: %s",rough?rough:"material default");draw(r,(SDL_Rect){b.x,y,b.w,24},line,false);y+=27;}
        y=inspection_draw(r,b,y,index);
        if(section==3 && status[0] && y<b.y+b.h)
            y+=SceneEditorLabelWrapped(r,(SDL_Rect){b.x,y,b.w,b.y+b.h-y},status,(SDL_Color){230,190,145,255});
        json_object_put(row);return y;
    }
    if(section==2 && (!RuntimeSurfaceGraphActive(index) || composition)) {
        json_object_put(row);return SceneEditorSurfaceMappingPanelRender(r,b,b.y,index,true);
    }
    if(section==2 && RuntimeSurfaceGraphActive(index) && !graph_panel_select_coordinates(index)) {
        SceneEditorLabelLeft(r,(SDL_Rect){b.x,b.y,b.w,24},"This graph has no coordinate source.",(SDL_Color){193,207,217,255});
        json_object_put(row);return b.y+27;
    }
    if(section==1 && composition) {
        SDL_Rect clip;if(SDL_RenderIsClipEnabled(r)){SDL_RenderGetClipRect(r,&clip);SDL_IntersectRect(&b,&clip,&b);}
        if(b.h<29){json_object_put(row);return b.y;}
        json_object *interior=interior_source(index);
        if(!interior && composition_interior){cancel();graph_panel_reset();composition_interior=false;}
        int tabs=interior?3:2;
        for(int i=0;i<tabs;i++){
            composition_tabs[i]=(SDL_Rect){b.x+i*(b.w/tabs),b.y,b.w/tabs-2,25};
            SceneEditorSharedUiPanelButton(r,400,384+i,composition_tabs[i],
                i==2?"Interior":i?(interior?"Maps":"Image resources"):"Graph",
                i==(composition_interior?2:composition_resources?1:0),true);
        }
        if(composition_interior)json_object_object_add(row,"surface_graph",interior);
        else if(interior)json_object_put(interior);
        b.y+=29;b.h-=29;
        if(composition_resources){int end=resource_render(r,b,index);json_object_put(row);return end;}
    }
    if(RuntimeSurfaceGraphActive(index)){int end=graph_panel_render(r,b,index,row);json_object_put(row);return end;}
    if(section==1 && resource_eligible(index,row)){int end=resource_render(r,b,index);json_object_put(row);return end;}
    int y=b.y;json_object* binding=get(row,"surface_material_binding");
    if(!binding) {
        enable_rect=(SDL_Rect){b.x,y,b.w,27};SceneEditorSharedUiPanelButton(r,400,512,enable_rect,"Enable retained source editing",false,true);
        json_object_put(row);return y+31;
    }
    if(!RuntimeSurfaceMappingPreviewSupported(index)) {
        SceneEditorLabelLeft(r,(SDL_Rect){b.x,y,b.w,24},"Asset graph: renderer only; preview unavailable",(SDL_Color){230,188,145,255});y+=28;
    }
    scope_rect=(SDL_Rect){b.x,y,b.w,27};char text[180];snprintf(text,sizeof(text),"Scope: %s  >",roles[scope]);SceneEditorSharedUiPanelButton(r,400,640,scope_rect,text,false,true);y+=31;
    json_object* reg=scope?region(binding):NULL,*source=reg?get(reg,"source"):NULL;
    bool overridden=source!=NULL;if(!source) source=row;
    json_object* layer=active_layer(source);const char* id=json_object_get_string(get(layer,"id"));
    snprintf(layer_id,sizeof(layer_id),"%s",id?id:"");
    snprintf(text,sizeof(text),"Layer: %s  >",id?id:"unsupported");layer_rect=(SDL_Rect){b.x,y,b.w,27};SceneEditorSharedUiPanelButton(r,400,768,layer_rect,text,false,true);y+=31;
    bool graph=false;(void)layers(source,&graph);
    snprintf(text,sizeof(text),"%s | %s",graph?"Graph retained":"Stack retained",scope?(overridden?"Region override":"Inherited; edit creates override"):"Object default");
    SceneEditorLabelLeft(r,(SDL_Rect){b.x,y,b.w,24},text,(SDL_Color){180,198,212,255});y+=28;
    RuntimeMaterialTextureStack compiled;bool compiled_ok=RuntimeSurfaceMaterialCompileSource(source,&compiled) && layer_index<compiled.layerCount;
    for(int i=0;i<6 && layer;++i) {
        if(y+27>b.y+b.h) break;
        json_object* owner=groups[i][0]?get(layer,groups[i]):layer,*v=get(owner,keys[i]);
        double value=v?json_object_get_double(v):(i==0 || i==4?1:(i==5?.5:0));
        if(compiled_ok) {
            const RuntimeMaterialTextureLayer* actual=&compiled.layers[layer_index];
            const double values[]={actual->opacity,actual->roughnessInfluence,actual->placement.offsetU,actual->placement.offsetV,actual->placement.strength,actual->params.grain};
            value=values[i];
        }
        field_values[i]=value;
        fields[i]=(SDL_Rect){b.x+(i%2)*(b.w/2),y,b.w/2-3,25};
        if(editing==i) snprintf(text,sizeof(text),"%s: %s",labels[i],draft);
        else snprintf(text,sizeof(text),"%s: %.6g",labels[i],value);
        SceneEditorSharedUiPanelButton(r,400,896+(i),fields[i],text,editing==i,true);if(i%2) y+=29;
    }
    if(scope && y+28<b.y+b.h) {reset_rect=(SDL_Rect){b.x,y,b.w,25};SceneEditorSharedUiPanelButton(r,400,1024,reset_rect,"Reset region to object defaults",false,true);y+=29;}
    if(status[0]) {SceneEditorLabelLeft(r,(SDL_Rect){b.x,y,b.w,24},status,(SDL_Color){225,196,153,255});y+=28;}
    json_object_put(row);return y;
}
static bool apply_value(int index,double value) {
    if(RuntimeSurfaceGraphActive(index))return graph_panel_apply(index,value);
    if(editing<0 || editing>=6) return false;
    if(scope==0) return SceneEditorDocumentSetSurfaceLayerValue(index,layer_id,groups[editing],keys[editing],value,revision,status,sizeof(status));
    json_object* row=current(index);if(!row) return false;
    json_object* binding=get(row,"surface_material_binding"),*reg=region(binding);
    if(!reg) {
        json_object* list=get(binding,"regions");if(!list) {list=json_object_new_array();json_object_object_add(binding,"regions",list);}
        reg=json_object_new_object();json_object_object_add(reg,"id",json_object_new_string(roles[scope]));json_object_object_add(reg,"face_role",json_object_new_string(roles[scope]));json_object_array_add(list,reg);
    }
    json_object* source=get(reg,"source");
    if(!source) {
        source=json_object_new_object();json_object_object_add(reg,"source",source);
        const char* names[]={"material_graph","materialGraph","material_texture_stack"};
        for(int i=0;i<3;++i) if(get(row,names[i])) json_object_object_add(source,names[i],clone(get(row,names[i])));
    }
    json_object* layer=active_layer(source);if(!layer) {json_object_put(row);return false;}
    json_object* owner=layer;
    if(groups[editing][0]) {owner=get(layer,groups[editing]);if(!owner) {owner=json_object_new_object();json_object_object_add(layer,groups[editing],owner);}}
    json_object_object_add(owner,keys[editing],json_object_new_double(value));
    bool ok=SceneEditorDocumentSetSurfaceBinding(index,json_object_to_json_string(binding),revision,status,sizeof(status));json_object_put(row);return ok;
}
bool SceneEditorSurfaceMaterialPanelEvent(const SDL_Event* e,int index) {
    if(!e) return false;
    resource_release(e);
    SceneEditorSurfaceMappingPanelRelease(e);
    if(SceneEditorSurfaceMaterialHeaderEvent(e,index)) return true;
    if(assignment_mode)return true;
    if(SceneEditorSurfaceMaterialSection()==1 && SceneEditorSolidGraphAttached(index)) return solid_event(e,index);
    if(SceneEditorSurfaceMaterialSection()==3)return inspection_event(e,index);
    if(SceneEditorSurfaceMaterialSection()==0)return SceneEditorOpticalResponsePanelEvent(e,index);
    if(e->type==SDL_MOUSEBUTTONDOWN && e->button.button==SDL_BUTTON_LEFT)
        for(int i=0;i<3;++i)if(inside(composition_tabs[i],e->button.x,e->button.y)){
            cancel();graph_panel_reset();resource_reset();composition_resources=i==1;composition_interior=i==2;graph_node_index=0;return true;}
    if(resource_event(e,index))return true;
    if(SceneEditorSurfaceMaterialSection()==1 && composition_index(index) && composition_resources)return false;
    if(SceneEditorSurfaceMaterialSection()==2 && (!RuntimeSurfaceGraphActive(index) || composition_index(index)))
        return SceneEditorSurfaceMappingPanelEvent(e,index);
    if(SceneEditorSurfaceMaterialSection()!=1 && SceneEditorSurfaceMaterialSection()!=2)return false;
    if(RuntimeSurfaceGraphActive(index) && graph_panel_event(e,index)) return true;
    if(index!=selected) {cancel();return false;}
    if(editing>=0 && ((e->type==SDL_WINDOWEVENT && e->window.event==SDL_WINDOWEVENT_FOCUS_LOST) ||
       (e->type==SDL_MOUSEBUTTONDOWN && !inside(fields[editing],e->button.x,e->button.y)))) cancel();
    if(editing>=0) {
        if(revision!=SceneEditorDocumentRevision()) {cancel();return true;}
        if((editing>=0) && scene_editor_shared_field_event(draft,sizeof(draft),e))return true;
    if(e->type==SDL_TEXTINPUT) {if(draft_selected){draft[0]=0;draft_selected=false;}if(strlen(draft)+strlen(e->text.text)<sizeof(draft)) strcat(draft,e->text.text);return true;}
        if(e->type==SDL_KEYDOWN) {
            if(e->key.keysym.sym==SDLK_ESCAPE) {cancel();return true;}
            if(e->key.keysym.sym==SDLK_a && (e->key.keysym.mod&(KMOD_GUI|KMOD_CTRL))) {draft_selected=true;return true;}
            if(e->key.keysym.sym==SDLK_BACKSPACE) {if(draft_selected){draft[0]=0;draft_selected=false;}else{size_t n=strlen(draft);if(n) draft[n-1]=0;}return true;}
            if(e->key.keysym.sym==SDLK_RETURN) {
                char* end;double value=strtod(draft,&end);
                if(end==draft || *end || !isfinite(value)) {snprintf(status,sizeof(status),"Enter a finite numeric value");return true;}
                if(RayTracingDeepRenderDesktopHost_HasActiveWork()) {cancel();return true;}
                if(apply_value(index,value)) {snprintf(status,sizeof(status),"Source updated; Undo available");cancel();}return true;
            }
            return true;
        }
    }
    if(e->type!=SDL_MOUSEBUTTONDOWN || e->button.button!=SDL_BUTTON_LEFT) return false;
    int x=e->button.x,y=e->button.y;
    if(RuntimeSurfaceGraphActive(index) && !RayTracingDeepRenderDesktopHost_HasActiveWork() && graph_panel_click(index,x,y))return true;
    if(!RuntimeSurfaceGraphActive(index) && inside(scope_rect,x,y)) {
        SceneEditorDocumentObjectInfo info;int count=1;
        if(SceneEditorDocumentObjectAt(0,&info)) {
            for(int i=0;i<SceneEditorDocumentObjectCount();++i) if(SceneEditorDocumentObjectAt(i,&info) && info.runtime_index==index) {
                count=!strcmp(info.type,"rect_prism_primitive")?7:!strcmp(info.type,"plane_primitive")?2:1;break;
            }
        }
        scope=(scope+1)%count;layer_index=0;cancel();return true;
    }
    if(inside(layer_rect,x,y)) {++layer_index;++graph_node_index;cancel();return true;}
    if(RayTracingDeepRenderDesktopHost_HasActiveWork()) return false;
    if(inside(enable_rect,x,y)) {
        SceneEditorDocumentSetSurfaceBinding(index,"{\"version\":1,\"required_capability\":\"optic.surface_material_v3\"}",SceneEditorDocumentRevision(),status,sizeof(status));return true;
    }
    if(inside(reset_rect,x,y)) {
        json_object* row=current(index),*binding=get(row,"surface_material_binding"),*list=get(binding,"regions");
        for(size_t i=0;list && i<json_object_array_length(list);++i) {
            json_object* item=json_object_array_get_idx(list,i);const char* role=json_object_get_string(get(item,"face_role"));
            if(role && !strcmp(role,roles[scope])) {json_object_array_del_idx(list,i,1);break;}
        }
        SceneEditorDocumentSetSurfaceBinding(index,json_object_to_json_string(binding),SceneEditorDocumentRevision(),status,sizeof(status));json_object_put(row);return true;
    }
    for(int i=0;i<(RuntimeSurfaceGraphActive(index)?GRAPH_PARAMETERS:6);++i) if(inside(fields[i],x,y)) {
        editing=i;revision=SceneEditorDocumentRevision();snprintf(draft,sizeof(draft),"%.9g",field_values[i]);draft_selected=true;do{scene_editor_shared_field_begin(draft,sizeof(draft),1);SDL_StartTextInput();}while(0);return true;
    }
    return false;
}
bool SceneEditorSurfaceMaterialPanelActive(void) {return solid_editing>=0 || editing>=0 || assignment_mode!=0 || graph_panel_active() || resource_active() ||
    (SceneEditorSurfaceMaterialSection()==2 && SceneEditorSurfaceMappingPanelActive());}
bool SceneEditorSurfaceMaterialPanelControl(const char* name,SDL_Rect* out) {
    if(SceneEditorOpticalResponsePanelControl(name,out))return true;
    if(!name || !out) return false;
    if(!strcmp(name,"composition:interior")){*out=composition_tabs[2];return out->w>0;}
    if(!strcmp(name,"composition:graph") || !strcmp(name,"composition:resources")){*out=composition_tabs[!strcmp(name,"composition:resources")];return out->w>0;}
    if(!strcmp(name,"solid_canvas")) { *out=canvas_tab; return out->w>0; }
    if(!strcmp(name,"solid_add")) { *out=canvas_actions[1]; return out->w>0; }
    if(!strcmp(name,"solid_link_a")) { *out=solid_inputs[0]; return out->w>0; }
    if(!strncmp(name,"solid_node:",11) && canvas_open && solid_read) {
        for(size_t i=0;i<solid_graph.node_count;++i) if(!strcmp(name+11,solid_graph.nodes[i].node_id)) {
            *out=canvas_nodes[i];return out->w>0;
        }
    }
    if(!strcmp(name,"solid_next")) { *out=solid_next; return out->w>0; }
    if(!strcmp(name,"solid_scope")) { *out=solid_scope; return out->w>0; }
    if(!strcmp(name,"solid_public_field")) { *out=public_field; return out->w>0; }
    if(!strcmp(name,"solid_parameter0")) { *out=solid_fields[0]; return out->w>0; }
    if(resource_control(name,out))return true;
    if(assignment_control(name,out))return true;
    if(SceneEditorSurfaceMaterialHeaderModal() || (SceneEditorSurfaceMaterialSection()!=1 && SceneEditorSurfaceMaterialSection()!=2))return false;
    if(RuntimeSurfaceGraphActive(selected) && graph_panel_control(name,out))return true;
    if(RuntimeSurfaceGraphActive(selected) && !strncmp(name,"parameter",9)) {
        for (int k=0;k<GRAPH_PARAMETERS;++k) {
            char control[24];
            snprintf(control,sizeof(control),"parameter%d",k);
            if (!strcmp(name,control)) {
                *out=fields[k];
                return out->w>0;
            }
        }
        return false;
    }
    if(RuntimeSurfaceGraphActive(selected) && !strncmp(name,"input",5) && name[5]>='0' && name[5]<='2' && !name[6]){*out=graph_edges[name[5]-'0'];return out->w>0;}
    if(!strcmp(name,"scope")) *out=scope_rect;
    else if(!strcmp(name,"layer")) *out=layer_rect;
    else if(!strcmp(name,"enable")) *out=enable_rect;
    else if(!strcmp(name,"reset")) *out=reset_rect;
    else {for(int i=0;i<6;++i) if(!strcmp(name,keys[i])) {*out=fields[i];return out->w>0;}return false;}
    return out->w>0;
}
