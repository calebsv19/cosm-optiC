#include "import/runtime_mesh_asset_loader.h"
#include "procedural/procedural_solid_material_projection.h"
#include <float.h>
/* A compact view of the selected node and its incoming sockets. All mutations use
   the same retained command as the local agent endpoint. */
static json_object *solid_read, *solid_catalog;
static int solid_index = -1, solid_node, solid_sampled = -1;
static unsigned long long solid_revision;
static char solid_scene[PATH_MAX], solid_status[256];
static bool solid_shared;
static int solid_editing = -1;
static char solid_text[80];
enum { SOLID_PUBLIC_FIELD = 3 };
static int public_index;
static SDL_Rect public_previous, public_next, public_field;

static SDL_Rect solid_previous, solid_next, solid_scope, solid_inputs[2], solid_fields[3], solid_refresh;
static unsigned char solid_mask[48*24];
static ProceduralSolidMaterialGraphV1 solid_graph;

#include "scene_editor_solid_graph_canvas.inc"

static double public_value(void) {
    json_object *row = json_object_array_get_idx(get(solid_read, "controls"), public_index);
    return json_object_get_double(get(row, "value"));
}

static void solid_end(void) {
    if (solid_editing >= 0) {
        scene_editor_shared_field_end(solid_text);
        SDL_StopTextInput();
        solid_editing = -1;
    }
}

static void solid_invalidate(void) {
    canvas_clear();
    public_previous = public_next = public_field = (SDL_Rect){0};
    solid_previous = solid_next = solid_scope = solid_refresh = (SDL_Rect){0};
    memset(solid_inputs, 0, sizeof(solid_inputs));
    memset(solid_fields, 0, sizeof(solid_fields));
}

static void solid_load(int index) {
    const char *path = SceneEditorDocumentPath();
    bool changed = index != solid_index || strcmp(solid_scene, path ? path : "");
    if (!changed && solid_read && solid_revision == SceneEditorDocumentRevision()) return;
    if (changed) {
        canvas_open=false;canvas_socket=-1;canvas_page=canvas_layer=0;
        solid_node = 0;
        public_index = 0;
        solid_shared = false;
        solid_status[0] = 0;
    }
    solid_end();
    solid_index = index;
    solid_revision = SceneEditorDocumentRevision();
    snprintf(solid_scene, sizeof(solid_scene), "%s", path ? path : "");
    json_object_put(solid_read);
    solid_read = SceneEditorSolidGraphRead(index, solid_status, sizeof(solid_status));
    solid_sampled = -1;
    if (solid_read && !ProceduralSolidMaterialGraphV1_FromJson(get(solid_read,"graph"), &solid_graph, NULL)) {
        json_object_put(solid_read);
        solid_read = NULL;
    }
    if (solid_read && !strcmp(json_object_get_string(get(solid_read,"scope")),"object")) solid_shared=false;
    if (solid_read && solid_node >= (int)solid_graph.node_count) solid_node = 0;
    if (public_index >= (int)solid_graph.control_count) public_index = 0;
    if (!solid_catalog) solid_catalog = ProceduralSolidMaterialNodeCatalog();
}

static json_object *solid_controls(void) {
    json_object *kinds = get(solid_catalog, "nodes");
    return get(json_object_array_get_idx(kinds, solid_graph.nodes[solid_node].kind), "controls");
}

static double solid_node_sample(void *context,const ProceduralSolidMaterialRuntimeSampleV1 *sample) {
    const ProceduralSolidMaterialGraphV1 *graph=context;
    return ProceduralSolidMaterialPreparedNodeValue(graph,(size_t)solid_node,&sample->geometry);
}

static bool solid_mesh_mask(int index,double *aspect) {
    const RayTracingRuntimeMeshAssetSet *assets=ray_tracing_runtime_mesh_assets_last();
    const char *digest=json_object_get_string(get(solid_read,"graph_digest"));
    for(int i=0;i<assets->instance_count;++i) {
        const RayTracingRuntimeMeshAssetInstance *inst=&ray_tracing_mesh_instances(assets)[i];
        if(inst->scene_object_index!=index) continue;
        const RayTracingRuntimeMeshAsset *asset=&assets->assets[inst->asset_index];
        if(strcmp(digest,asset->effective_graph_digest))return false;
        double depth[48*24],values[48*24];
        if(!ProceduralSolidMaterialProjectTop(&asset->document,&asset->procedural_solid_material_runtime_program,
            48,24,depth,values,solid_node_sample,&solid_graph,NULL))return false;
        *aspect=(asset->document.contract.local_bounds.max.x-asset->document.contract.local_bounds.min.x) /
                (asset->document.contract.local_bounds.max.y-asset->document.contract.local_bounds.min.y);
        for(size_t j=0;j<sizeof(solid_mask);++j)
            solid_mask[j]=depth[j]==-DBL_MAX?0:(unsigned char)lround(255.0*values[j]);
        return true;
    }
    return false;
}

static int solid_render(SDL_Renderer *r, SDL_Rect b, int index) {
    solid_invalidate();
    solid_load(index);
    int y = b.y, end = b.y + b.h;
    if (!solid_read) return y + SceneEditorLabelWrapped(r, b, solid_status, (SDL_Color){236,180,143,255});
    const ProceduralSolidMaterialNodeV1 *node = &solid_graph.nodes[solid_node];
    char line[192];
    if (y+24 > end) return y;
    solid_scope = (SDL_Rect){b.x,y,b.w/2,24};
    solid_refresh = (SDL_Rect){b.x+solid_scope.w+2,y,b.w/4-2,24};
    draw(r,solid_scope,solid_shared ? "Edit shared instances" : "Edit this object",solid_shared);
    draw(r,solid_refresh,"Reload",false);
    canvas_tab=(SDL_Rect){b.x+3*b.w/4+1,y,b.w/4-1,24};
    draw(r,canvas_tab,canvas_open?"Inspector":"Graph",canvas_open);y+=28;
    if(canvas_open) {
        if(solid_status[0])y+=SceneEditorLabelWrapped(r,(SDL_Rect){b.x,y,b.w,end-y},solid_status,(SDL_Color){235,188,149,255});
        return canvas_render(r,b,y);
    }
    if (y+24 > end) return y;
    if (solid_graph.control_count && y+48 <= end) {
        const ProceduralSolidMaterialControl *control = &solid_graph.controls[public_index];
        snprintf(line, sizeof(line), "Control %d/%zu   %s", public_index + 1,
                 solid_graph.control_count, control->label);
        public_previous = (SDL_Rect){b.x,y,24,22};
        public_next = (SDL_Rect){b.x+b.w-24,y,24,22};
        draw(r,public_previous,"<",false);
        draw(r,public_next,">",false);
        draw(r,(SDL_Rect){b.x+26,y,b.w-52,22},line,false);
        public_field = (SDL_Rect){b.x,y+23,b.w,22};
        snprintf(line,sizeof(line),"%.8g   [%.6g, %.6g]",public_value(),
                 control->minimum,control->maximum);
        draw(r,public_field,line,solid_editing==SOLID_PUBLIC_FIELD);
        if (solid_editing==SOLID_PUBLIC_FIELD)
            scene_editor_shared_field_draw(r,solid_text,sizeof(solid_text),public_field,NULL);
        y+=48;
    }
    solid_previous=(SDL_Rect){b.x,y,24,24}; solid_next=(SDL_Rect){b.x+b.w-24,y,24,24};
    draw(r,solid_previous,"<",false); draw(r,solid_next,">",false);
    snprintf(line,sizeof(line),"%s (%s)",node->node_id,ProceduralSolidMaterialNodeKind_Name(node->kind));
    draw(r,(SDL_Rect){b.x+26,y,b.w-52,24},line,true); y+=24;
    const char *inputs[]={node->input_a,node->input_b};
    int count=ProceduralSolidMaterialNodeKind_Definition(node->kind)->input_count;
    if (count && y+32 <= end) {
        for(int i=0;i<count;++i) {
            int w=b.w/count;
            solid_inputs[i]=(SDL_Rect){b.x+i*w,y+8,w-2,23};
            SDL_SetRenderDrawColor(r,130,157,179,255);
            SDL_RenderDrawLine(r,b.x+b.w/2,y,solid_inputs[i].x+w/2,y+8);
            snprintf(line,sizeof(line),"Link %c: %s",'A'+i,inputs[i]);
            draw(r,solid_inputs[i],line,false);
        }
        y+=33;
    }
    json_object *nodes=get(get(solid_read,"graph"),"nodes");
    json_object *params=get(json_object_array_get_idx(nodes,solid_node),"parameters");
    json_object *controls=solid_controls();
    for(size_t i=0;i<json_object_array_length(controls) && y+24<=end;++i) {
        json_object *c=json_object_array_get_idx(controls,i);
        const char *id=json_object_get_string(get(c,"id"));
        json_object *parameter=get(params,id);
        char compact[48];
        snprintf(compact,sizeof(compact),"%.8g",json_object_get_double(parameter));
        const char *value=json_object_is_type(parameter,json_type_double)?compact:json_object_get_string(parameter);
        snprintf(line,sizeof(line),"%s  %s  %s",json_object_get_string(get(c,"label")),
            solid_editing==(int)i?solid_text:value,json_object_get_string(get(c,"unit")));
        solid_fields[i]=(SDL_Rect){b.x,y+2,b.w,22};
        draw(r,solid_fields[i],line,solid_editing==(int)i);
        if(solid_editing==(int)i) scene_editor_shared_field_draw(r,solid_text,sizeof(solid_text),solid_fields[i],NULL);
        y+=25;
    }
    if (solid_status[0] && y+24<=end)
        y+=SceneEditorLabelWrapped(r,(SDL_Rect){b.x,y,b.w,end-y},solid_status,(SDL_Color){235,188,149,255});
    if(y+51<=end) {
        static bool on_mesh;
        static double aspect;
        if(solid_sampled!=solid_node) {
            aspect=1.0;
            on_mesh=solid_mesh_mask(index,&aspect);
            if(!on_mesh) ProceduralSolidMaterialGraphV1_SampleSlice(&solid_graph,solid_node,solid_mask,48,24);
            solid_sampled=solid_node;
        }
        SceneEditorLabelLeft(r,(SDL_Rect){b.x,y,b.w,20},on_mesh?"Mesh mask  /  top view":"Mask slice  X / height",(SDL_Color){195,207,220,255});y+=20;
        int max_h=end-y<140?end-y:140;
        int w=(int)fmax(1.0,fmin(b.w,max_h*aspect));
        int h=(int)fmax(1.0,fmin(max_h,w/aspect));
        int left=b.x+(b.w-w)/2;
        for(int j=0;j<24;++j) for(int i=0;i<48;++i) {
            Uint8 v=solid_mask[j*48+i];
            SDL_SetRenderDrawColor(r,v,v,v,255);
            SDL_Rect px={left+i*w/48,y+j*h/24,(i+1)*w/48-i*w/48,(j+1)*h/24-j*h/24};
            SDL_RenderFillRect(r,&px);
        }
        y+=h;
    }
    return y;
}

static bool solid_event(const SDL_Event *e,int index) {
    if(index!=solid_index || !solid_read || solid_revision!=SceneEditorDocumentRevision()) {solid_end();return false;}
    if(solid_editing>=0) {
        if(e->type==SDL_KEYDOWN && e->key.keysym.sym==SDLK_RETURN) {
            json_object *op=json_object_new_object();
            if (solid_editing == SOLID_PUBLIC_FIELD) {
                json_object_object_add(op,"op",json_object_new_string("set_control"));
                json_object_object_add(op,"control_id",json_object_new_string(solid_graph.controls[public_index].id));
            } else {
                json_object *control=json_object_array_get_idx(solid_controls(),solid_editing);
                json_object_object_add(op,"op",json_object_new_string("set_parameter"));
                json_object_object_add(op,"node_id",json_object_new_string(solid_graph.nodes[solid_node].node_id));
                json_object_object_add(op,"parameter",json_object_get(get(control,"id")));
            }
            json_object_object_add(op,"value",json_object_new_string(solid_text));
            solid_commit(index,op);
            solid_end();return true;
        }
        if(e->type==SDL_KEYDOWN && e->key.keysym.sym==SDLK_ESCAPE) {solid_end();return true;}
        if(scene_editor_shared_field_event(solid_text,sizeof(solid_text),e)) return true;
        if(e->type==SDL_WINDOWEVENT && e->window.event==SDL_WINDOWEVENT_FOCUS_LOST) solid_end();
        if(e->type==SDL_MOUSEBUTTONDOWN) solid_end();
    }
    if(e->type!=SDL_MOUSEBUTTONDOWN || e->button.button!=SDL_BUTTON_LEFT) return false;
    int x=e->button.x,y=e->button.y,n=(int)solid_graph.node_count;
    if(inside(canvas_tab,x,y)) {canvas_open=!canvas_open;canvas_socket=-1;return true;}
    if(canvas_open && canvas_event(index,x,y))return true;
    if(inside(solid_scope,x,y)) {
        if(!strcmp(json_object_get_string(get(solid_read,"scope")),"object"))
            snprintf(solid_status,sizeof(solid_status),"This object owns its graph.");
        else solid_shared=!solid_shared;
        return true;
    }
    if(inside(solid_refresh,x,y)) {solid_revision=~solid_revision;solid_status[0]=0;return true;}
    if (inside(public_previous,x,y) || inside(public_next,x,y)) {
        int count = (int)solid_graph.control_count;
        public_index = (public_index + (inside(public_next,x,y) ? 1 : count-1)) % count;
        return true;
    }
    if (inside(public_field,x,y)) {
        snprintf(solid_text,sizeof(solid_text),"%.17g",
                 public_value());
        solid_editing=SOLID_PUBLIC_FIELD;
        scene_editor_shared_field_begin(solid_text,sizeof(solid_text),1);
        SDL_StartTextInput();
        return true;
    }
    if(inside(solid_previous,x,y) || inside(solid_next,x,y)) {
        solid_node=(solid_node+(inside(solid_next,x,y)?1:n-1))%n;return true;
    }
    for(int i=0;i<2;++i) if(inside(solid_inputs[i],x,y)) {
        canvas_socket=i;canvas_open=true;canvas_page=0;
        return true;
    }
    for(int i=0;i<3;++i) if(inside(solid_fields[i],x,y)) {
        json_object *control=json_object_array_get_idx(solid_controls(),i);
        json_object *node=json_object_array_get_idx(get(get(solid_read,"graph"),"nodes"),solid_node);
        const char *id=json_object_get_string(get(control,"id"));
        snprintf(solid_text,sizeof(solid_text),"%s",json_object_get_string(get(get(node,"parameters"),id)));
        solid_editing=i;scene_editor_shared_field_begin(solid_text,sizeof(solid_text),1);SDL_StartTextInput();
        return true;
    }
    return false;
}
