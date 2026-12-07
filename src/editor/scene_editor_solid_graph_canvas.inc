static bool canvas_open;
static int canvas_page, canvas_kind, canvas_layer, canvas_socket = -1;
static SDL_Rect canvas_nodes[64], canvas_actions[6], canvas_tab;

static void canvas_clear(void) {
    memset(canvas_nodes,0,sizeof(canvas_nodes));
    memset(canvas_actions,0,sizeof(canvas_actions));
    canvas_tab=(SDL_Rect){0};
}

static bool solid_commit(int index,json_object *operation) {
    bool ok=!RayTracingDeepRenderDesktopHost_HasActiveWork() && SceneEditorSolidGraphEdit(index,solid_revision,
        json_object_get_string(get(solid_read,"graph_digest")),solid_shared?"scene_shared":"object",
        operation,solid_status,sizeof(solid_status));
    json_object_put(operation);
    if(ok) solid_status[0]=0;
    return ok;
}

static int canvas_render(SDL_Renderer *r,SDL_Rect b,int y) {
    const int end=b.y+b.h, n=(int)solid_graph.node_count;
    if(y+51>end) return y;
    unsigned rows=(unsigned)(end-y-51)/36;
    if(rows>6)rows=6;
    if(!rows) return y;
    int page_size=(int)rows*2, pages=(n+page_size-1)/page_size;
    canvas_page%=pages;
    int start=canvas_page*page_size;
    for(int j=start;j<n && j<start+page_size;++j) {
        int slot=j-start,col=slot%2;
        canvas_nodes[j]=(SDL_Rect){b.x+col*(b.w/2+4),y+36*(slot/2),b.w/2-5,24};
    }
    SDL_SetRenderDrawColor(r,137,171,190,255);
    for(int j=start;j<n && j<start+page_size;++j) {
        const ProceduralSolidMaterialNodeV1 *node=&solid_graph.nodes[j];
        for(int k=start;k<n && k<start+page_size;++k) {
            if(strcmp(solid_graph.nodes[k].node_id,node->input_a) && strcmp(solid_graph.nodes[k].node_id,node->input_b))continue;
            SDL_Rect from=canvas_nodes[k],to=canvas_nodes[j];
            int x=from.x+from.w/2,ty=to.y+to.h/2,mid=b.x+b.w/2;
            SDL_RenderDrawLine(r,x,from.y+from.h,x,from.y+from.h+5);
            SDL_RenderDrawLine(r,x,from.y+from.h+5,mid,from.y+from.h+5);
            SDL_RenderDrawLine(r,mid,from.y+from.h+5,mid,ty);
            SDL_RenderDrawLine(r,mid,ty,to.x+(to.x<mid?to.w:0),ty);
        }
    }
    for(int j=start;j<n && j<start+page_size;++j) draw(r,canvas_nodes[j],solid_graph.nodes[j].node_id,j==solid_node);
    int visible=n-start<page_size?n-start:page_size;
    y+=36*((visible+1)/2);
    char page[32],layer[96];
    snprintf(page,sizeof(page),"Page %d/%d",canvas_page+1,pages);
    snprintf(layer,sizeof(layer),"%s",solid_graph.layers[canvas_layer].material_id);
    const char *labels[]={page,"Add node",ProceduralSolidMaterialNodeKind_Name((ProceduralSolidMaterialNodeKind)canvas_kind),
        layer,"Use as weight",canvas_socket>=0?"Pick source":"Edit node"};
    for(int j=0;j<6;++j) {
        int col=j%3;
        canvas_actions[j]=(SDL_Rect){b.x+col*b.w/3,y+(j/3)*25,b.w/3-2,23};
        draw(r,canvas_actions[j],labels[j],false);
    }
    return y+50;
}

static bool canvas_event(int index,int x,int y) {
    for(size_t i=0;i<solid_graph.node_count;++i) {
        if(!inside(canvas_nodes[i],x,y))continue;
        if(canvas_socket>=0) {
            json_object *op=json_object_new_object();
            json_object_object_add(op,"op",json_object_new_string("connect"));
            json_object_object_add(op,"node_id",json_object_new_string(solid_graph.nodes[solid_node].node_id));
            json_object_object_add(op,"input",json_object_new_string(canvas_socket?"b":"a"));
            json_object_object_add(op,"source",json_object_new_string(solid_graph.nodes[i].node_id));
            if(solid_commit(index,op)) {canvas_socket=-1;canvas_open=false;}
        } else solid_node=(int)i;
        return true;
    }
    if(inside(canvas_actions[0],x,y)) {++canvas_page;return true;}
    if(inside(canvas_actions[2],x,y)) {
        canvas_kind=(canvas_kind+1)%(int)ProceduralSolidMaterialNodeKind_Count();return true;
    }
    if(inside(canvas_actions[3],x,y)) {canvas_layer=(canvas_layer+1)%(int)solid_graph.layer_count;return true;}
    if(inside(canvas_actions[5],x,y)) {canvas_open=false;canvas_socket=-1;return true;}
    if(inside(canvas_actions[4],x,y)) {
        json_object *op=json_object_new_object();
        json_object_object_add(op,"op",json_object_new_string("set_layer_weight"));
        json_object_object_add(op,"material_id",json_object_new_string(solid_graph.layers[canvas_layer].material_id));
        json_object_object_add(op,"source",json_object_new_string(solid_graph.nodes[solid_node].node_id));
        solid_commit(index,op);return true;
    }
    if(inside(canvas_actions[1],x,y)) {
        const ProceduralSolidMaterialNodeDefinition *def=ProceduralSolidMaterialNodeKind_Definition((ProceduralSolidMaterialNodeKind)canvas_kind);
        char id[64];
        for(unsigned suffix=1;;++suffix) {
            snprintf(id,sizeof(id),"%s_%u",def->name,suffix);
            size_t i=0;
            while(i<solid_graph.node_count && strcmp(id,solid_graph.nodes[i].node_id))++i;
            if(i==solid_graph.node_count)break;
        }
        json_object *op=json_object_new_object();
        json_object_object_add(op,"op",json_object_new_string("add_node"));
        json_object_object_add(op,"node_id",json_object_new_string(id));
        json_object_object_add(op,"kind",json_object_new_string(def->name));
        for(unsigned i=0;i<def->input_count;++i)
            json_object_object_add(op,i?"b":"a",json_object_new_string(solid_graph.nodes[solid_node].node_id));
        if(canvas_kind==PROCEDURAL_SOLID_MATERIAL_NODE_REGION || canvas_kind==PROCEDURAL_SOLID_MATERIAL_NODE_NAMED_SELECTOR)
            json_object_object_add(op,"region_kind",json_object_new_string(canvas_kind==PROCEDURAL_SOLID_MATERIAL_NODE_REGION?"retained":"selector"));
        if(solid_commit(index,op)) {solid_node=(int)solid_graph.node_count;canvas_open=false;canvas_socket=-1;}
        return true;
    }
    return false;
}
