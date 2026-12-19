#include "core_authored_surface_graph.h"
static const char *const graph_output_keys[] = {"base_color", "roughness", "dielectric_f0", OPTIC_DETAIL_OUTPUTS, OPTIC_LAYER_OUTPUTS, OPTIC_FINISH_DETAILS};
enum { GRAPH_PORT_COUNT = sizeof(graph_output_keys) / sizeof(graph_output_keys[0]) };
static const char *const graph_labels[GRAPH_PORT_COUNT] = {
    "Color", "Roughness", "Coating F0", "Height", "Relief coverage", "Tangent normal",
    "Height (m)", "Sample step (m)", "Max slope", "Detail strength",
    "Layer coverage", "Layer color", "Layer roughness", "Layer reflection", "Layer dielectric F0",
    "Top coverage", "Top color", "Top roughness", "Top reflection", "Top dielectric F0",
#define FINISH_LABELS(P) P " height", P " relief mask", P " tangent normal", P " height (m)", \
                         P " step (m)", P " max slope", P " relief strength"
    FINISH_LABELS("Base"), FINISH_LABELS("Layer"), FINISH_LABELS("Top")
#undef FINISH_LABELS
};
#include "editor/scene_editor_shared_fields.h"
#include "editor/scene_editor_shared_ui.h"
/* Typed graph controls edit the retained document through validated commands. */
static int graph_node_index, graph_scroll, graph_picker, graph_page, graph_input;
static bool graph_search_active;
static int graph_scope;
static SDL_Rect graph_scope_rect,graph_resource_rect;
static char graph_node_id[64], graph_key[GRAPH_PARAMETERS][24], graph_search[64];
static int graph_component[GRAPH_PARAMETERS];
static SDL_Rect graph_controls;
static bool graph_controls_only;
static SDL_Rect graph_edges[3], graph_outputs[GRAPH_PORT_COUNT], graph_list, graph_add, graph_delete;
static SDL_Rect graph_search_rect, graph_cancel_rect, graph_prev, graph_next, graph_bounds;
static SDL_Rect graph_choices[32];
static char graph_choice_ids[32][64];
static bool graph_choice_valid[32];
static int graph_choice_count, graph_page_size, graph_total_rows;
static unsigned long long graph_picker_revision;
#include "render/runtime_structure_nodes.h"
static const char *graph_kinds[] = {
    "scalar", "color", "coordinate", "noise3d", "triplanar_checker", "multiply", "mix", "image_color", "image_scalar", "roughness_mix",
    "surface_up", "surface_elevation", "mask_shape",
    "surface_cavity", "surface_convexity", "surface_curvature", "sky_visibility", "surface_proximity","weather_field",STRUCTURAL_NODES};
enum { WEATHER_LOCAL_COUNT=7 };
static const char *const weather_keys[GRAPH_PARAMETERS]={
    "age","erosion","streak","scale_m","seed","buildup_m","pit_m",
    "min_edge_m","max_edge_m","tolerance_m","triangle_budget","max_levels","separate_sheets","track_stock",
    "expose_layers","cut_depth_m","cut_width_m","cut_offset_m","cut_angle_deg"};
static const char *const weather_labels[GRAPH_PARAMETERS]={
    "Age","Erosion","Streak","Pattern scale (m)","Seed","Buildup (m)","Pit depth (m)",
    "Mesh min edge (m)","Mesh max edge (m)","Mesh tolerance (m)","Mesh face budget",
    "Mesh levels","Separate sheets (0/1)","Track substrate loss (0/1)",
    "Expose coats (0/1)","Cut depth (m)","Cut width (m)","Cut offset (m)","Cut angle (deg)"};
static json_object *weather_defaults(void) {
    return json_tokener_parse("{\"min_edge_m\":0.004,\"max_edge_m\":0.016,"
        "\"tolerance_m\":0.00052,\"triangle_budget\":320000,\"max_levels\":2,\"separate_sheets\":false}");
}
static bool graph_probe_kind(const char *kind) {
    if (!strcmp(kind,"weather_field") || structure_kind(kind)) return false;
    for (size_t i=13; i<sizeof(graph_kinds)/sizeof(graph_kinds[0]); ++i)
        if (!strcmp(kind,graph_kinds[i])) return true;
    return false;
}

static int graph_panel_type(json_object *node) {
    const char *kind = json_object_get_string(get(node, "kind"));
    if (!kind)
        return -1;
    return !strcmp(kind, "coordinate") ? 2
                                       : (!strcmp(kind, "color") || !strcmp(kind, "mix") || !strcmp(kind,"image_color") || !strcmp(kind,"color_ramp") ? 1 : 0);
}
static bool graph_channel_available(int index,const char *resource) {
    size_t size=SceneEditorDocumentSurfaceSamplingJSONSize(index);char *text=size?malloc(size):NULL;
    json_object *sampling=text && SceneEditorDocumentGetSurfaceSamplingJSON(index,text,size)?json_tokener_parse(text):NULL;
    bool yes=get(get(sampling,"channels"),!strcmp(resource,"base_color_alpha")?"base_color":resource)!=NULL;
    if(sampling)json_object_put(sampling);free(text);return yes;
}
static json_object *graph_scoped_outputs(json_object *graph,bool create) {
    if(!graph_scope)return get(graph,"outputs");
    json_object *regions=get(graph,"regions");
    for(size_t i=0;regions && i<json_object_array_length(regions);++i){json_object *region=json_object_array_get_idx(regions,i);
        const char *role=json_object_get_string(get(region,"face_role"));if(role && !strcmp(role,roles[graph_scope]))return get(region,"outputs");}
    if(!create)return NULL;
    if(!regions){regions=json_object_new_array();json_object_object_add(graph,"regions",regions);}
    json_object *region=json_object_new_object(),*outputs=json_object_new_object();
    json_object_object_add(region,"face_role",json_object_new_string(roles[graph_scope]));
    json_object_object_add(region,"outputs",outputs);json_object_array_add(regions,region);return outputs;
}
static json_object *graph_node(json_object *row) {
    json_object *nodes = get(get(row, "surface_graph"), "nodes");
    int count = (int)json_object_array_length(nodes);
    if (!count)
        return NULL;
    if (graph_node_index < 0)
        graph_node_index = 0;
    graph_node_index %= count;
    return json_object_array_get_idx(nodes, graph_node_index);
}
static bool graph_panel_select_coordinates(int index) {
    json_object *row=graph_panel_current(index), *nodes=get(get(row,"surface_graph"),"nodes");
    int count=nodes?(int)json_object_array_length(nodes):0;
    bool found=false;
    for(int n=0;n<count;++n) {
        int i=(graph_node_index+n)%count;
        const char *kind=json_object_get_string(get(json_object_array_get_idx(nodes,i),"kind"));
        if(kind && !strcmp(kind,"coordinate")){graph_node_index=i;found=true;break;}
    }
    if(row)json_object_put(row);
    return found;
}
static void graph_panel_invalidate(void) {
    memset(weather_buttons,0,sizeof(weather_buttons));
    graph_controls=graph_scope_rect=graph_resource_rect=(SDL_Rect){0};
    memset(graph_edges,0,sizeof(graph_edges));memset(graph_outputs,0,sizeof(graph_outputs));
    memset(graph_choices,0,sizeof(graph_choices));
    graph_list=graph_add=graph_delete=graph_search_rect=graph_cancel_rect=graph_prev=graph_next=graph_bounds=(SDL_Rect){0};
}
static void graph_panel_reset(void) {
    graph_panel_invalidate();
    graph_node_index = graph_scroll = graph_picker = graph_page = graph_scope = 0;
    graph_search_active = false;
    graph_search[0] = 0;
    graph_bounds = (SDL_Rect){0};
    memset(graph_choices, 0, sizeof(graph_choices));
}
static bool graph_panel_active(void) { return graph_picker != 0; }
static const char *graph_port(json_object *node, int input) {
    const char *kind = json_object_get_string(get(node, "kind"));
    if (!strcmp(kind, "mix"))
        return (const char *[]){"a", "b", "factor"}[input];
    if (!strcmp(kind,"mask_shape")) return "mask";
    if(!strcmp(kind,"roughness_mix"))return (const char *[]){"a","b","mask"}[input];
    if (!strcmp(kind, "multiply"))
        return input ? "b" : "a";
    return "coordinates";
}
static const char *graph_port_label(json_object *node, int input) {
    const char *kind = json_object_get_string(get(node, "kind"));
    if (!strcmp(kind, "mix"))
        return (const char *[]){"Color A", "Color B", "Mask"}[input];
    if (!strcmp(kind,"mask_shape")) return "Mask";
    if(!strcmp(kind,"roughness_mix"))return (const char *[]){"Roughness A","Roughness B","Mask"}[input];
    if (!strcmp(kind, "multiply"))
        return input ? "Scalar B" : "Scalar A";
    return "Coordinates";
}
static void graph_picker_close(void) {
    graph_picker = 0;
    graph_search_active = false;
    do{scene_editor_shared_field_end(graph_search);SDL_StopTextInput();}while(0);
}
static void graph_picker_open(int mode) {
    cancel();
    graph_controls_only=false;
    graph_picker = mode;
    graph_page = 0;
    graph_search[0] = 0;
    graph_picker_revision = SceneEditorDocumentRevision();
    graph_search_active = true;
    do{scene_editor_shared_field_begin(graph_search,sizeof(graph_search),0);SDL_StartTextInput();}while(0);
}
/* A single logical row helper omits offscreen hit targets as well as drawing. */
static void graph_row(SDL_Renderer *r, SDL_Rect b, int row, SDL_Rect *control, const char *text,
                      bool active) {
    int y = b.y + (row - graph_scroll) * 29;
    *control = (SDL_Rect){0};
    if (row >= graph_scroll && y + 25 <= b.y + b.h) {
        *control = (SDL_Rect){b.x, y, b.w, 25};
        SceneEditorSharedUiPanelButton(r,401,128+(unsigned)row,*control,text,active,true);
    }
}
static bool graph_candidate_valid(json_object *row, const char *id) {
    json_object *candidate = clone(get(row, "surface_graph"));
    if (!candidate)
        return false;
    if (graph_picker == 3) {
        json_object *node = json_object_array_get_idx(get(candidate, "nodes"), graph_node_index);
        json_object_array_put_idx(get(node, "inputs"), graph_input, json_object_new_string(id));
    } else {
        json_object *outputs = graph_scoped_outputs(candidate,true);
        const char *key = graph_output_keys[graph_picker - 4];
        if (id[0])
            json_object_object_add(outputs, key, json_object_new_string(id));
        else
            json_object_object_del(outputs, key);
    }
    CoreSurfaceGraph compiled;
    char diagnostic[256];
    bool valid = RuntimeSurfaceGraphParse(candidate, &compiled, diagnostic, sizeof(diagnostic));
    json_object_put(candidate);
    return valid;
}
static bool graph_control_label(json_object *row,const char *id,char *text,size_t size) {
    json_object *groups=get(get(row,"surface_graph"),"node_groups");
    if (!groups) return false;
    for (size_t i=0; i<json_object_array_length(groups); ++i) {
        json_object *g=json_object_array_get_idx(groups,i);
        const char *label=json_object_get_string(get(get(g,"controls"),id));
        if (label) {
            snprintf(text,size,"%s / %s",json_object_get_string(get(g,"name")),label);
            return true;
        }
    }
    return false;
}

static int graph_picker_render(SDL_Renderer *r, SDL_Rect b, json_object *row) {
    char text[180];
    int y = b.y;
    graph_choice_count = 0;
    memset(graph_choices, 0, sizeof(graph_choices));
    graph_prev = graph_next = graph_search_rect = graph_cancel_rect = (SDL_Rect){0};
    if (b.h < 60)
        return b.y;
    graph_search_rect = (SDL_Rect){b.x, y, b.w - 65, 25};
    graph_cancel_rect = (SDL_Rect){b.x + b.w - 61, y, 61, 25};
    snprintf(text, sizeof(text), "Search: %s", graph_search);
    if(graph_search_active)scene_editor_shared_field_draw(r,graph_search,sizeof(graph_search),graph_search_rect,"Search:");
    else SceneEditorSharedUiPanelButton(r,401,256,graph_search_rect,text,false,true);
    SceneEditorSharedUiPanelButton(r,401,384,graph_cancel_rect,"Cancel",false,true);
    y += 29;
    json_object *nodes = get(get(row, "surface_graph"), "nodes"), *node = graph_node(row);
    const char *ids[CORE_SURFACE_GRAPH_MAX_NODES+1];
    bool valid[CORE_SURFACE_GRAPH_MAX_NODES+1];
    int count = 0;
    const char *port = graph_picker >= 4 ? graph_output_keys[graph_picker - 4] : "";
    bool layer = RuntimeSurfaceGraphLayerOutput(port);
    int expected =
        (graph_picker == 4 || strstr(port,"detail_normal") || (layer && strstr(port,"_color"))) ? 1
        : graph_picker >= 5
            ? 0
            : (!strcmp(json_object_get_string(get(node, "kind")), "mix") ? (graph_input < 2 ? 1 : 0)
               : (!strcmp(json_object_get_string(get(node, "kind")), "multiply") || !strcmp(json_object_get_string(get(node,"kind")),"roughness_mix") || !strcmp(json_object_get_string(get(node,"kind")),"mask_shape")) ? 0
                                                                                : 2);
    if ((graph_picker >= 5 || (graph_scope && graph_picker==4)) && !graph_search[0]) {
        ids[count] = "";
        valid[count++] = true;
    }
    int total = graph_picker == 2 ? (int)(sizeof(graph_kinds)/sizeof(graph_kinds[0])) :
                                   (int)json_object_array_length(nodes);
    int version = json_object_get_int(get(get(row,"surface_graph"),"version"));
    for (int i = 0; i < total && count < CORE_SURFACE_GRAPH_MAX_NODES+1; ++i) {
        json_object *item = graph_picker == 2 ? NULL : json_object_array_get_idx(nodes, i);
        const char *id =
            graph_picker == 2 ? graph_kinds[i] : json_object_get_string(get(item, "id"));
        const char *kind = item ? json_object_get_string(get(item, "kind")) : id;
        if (graph_picker == 2) {
            if (composition_interior ? (i == 7 || i == 8 || (i >= 10 && i != 12)) : composition_row(row) ? (i >= 10 && !structure_kind(kind)) : (i == 7 || i == 8 || structure_kind(kind))) continue;
            if ((!strcmp(kind,"mask_shape") || !strcmp(kind,"weather_field")) && version < 3) continue;
            if (!strcmp(kind,"roughness_mix") && version < 2) continue;
        }
        if (graph_picker == 1 && assignment_section == 2 && strcmp(kind,"coordinate"))
            continue;
        char control[140]={0};
        if (graph_controls_only && !graph_control_label(row,id,control,sizeof(control))) continue;
        if (graph_search[0] && !strstr(id, graph_search) && !strstr(kind, graph_search) &&
            !strstr(control,graph_search))
            continue;
        if ((graph_picker == 6 || (RuntimeSurfaceGraphDetailOutput(port) && !strstr(port,"coverage") && !strstr(port,"normal") && (!strstr(port,"height") || strstr(port,"height_m"))) || strstr(port,"_reflection") || strstr(port,"_dielectric_f0")) && strcmp(kind, "scalar")) continue;
        if (graph_picker >= 3 && graph_panel_type(item) != expected)
            continue;
        ids[count] = id;
        valid[count] = graph_picker < 3 || graph_candidate_valid(row, id);
        ++count;
    }
    graph_page_size = (b.h - (status[0] ? 91 : 62)) / 29;
    if (graph_page_size < 1)
        graph_page_size = 1;
    if (graph_page_size > 32)
        graph_page_size = 32;
    int pages = (count + graph_page_size - 1) / graph_page_size;
    if (!pages)
        pages = 1;
    if (graph_page >= pages)
        graph_page = pages - 1;
    if (graph_page < 0)
        graph_page = 0;
    for (int i = graph_page * graph_page_size; i < count && graph_choice_count < graph_page_size;
         ++i) {
        int slot = graph_choice_count++;
        snprintf(graph_choice_ids[slot], sizeof(graph_choice_ids[slot]), "%s", ids[i]);
        graph_choice_valid[slot] = valid[i];
        graph_choices[slot] = (SDL_Rect){b.x, y, b.w, 25};
        snprintf(text, sizeof(text), "%s%s", ids[i][0] ? ids[i] : (graph_scope?"Inherit object output":graph_picker >= 7?"Disconnect / default":graph_picker == 6?"Use legacy response":"Use base roughness"),
                 valid[i] ? "" : " (cycle: unavailable)");
        if (graph_controls_only) graph_control_label(row,ids[i],text,sizeof(text));
        SceneEditorSharedUiPanelButton(r,401,512+(slot),graph_choices[slot],text,false,true);
        y += 29;
    }
    if (!count) {
        SceneEditorLabelLeft(r, (SDL_Rect){b.x, y, b.w, 24}, "No matching nodes",
                             (SDL_Color){210, 190, 160, 255});
        y += 29;
    }
    if (status[0] && y + 25 <= b.y + b.h) {
        SceneEditorLabelLeft(r, (SDL_Rect){b.x, y, b.w, 24}, status,
                             (SDL_Color){230, 190, 145, 255});
        y += 29;
    }
    if (y + 25 <= b.y + b.h) {
        graph_prev = (SDL_Rect){b.x, y, b.w / 2 - 2, 25};
        graph_next = (SDL_Rect){b.x + b.w / 2, y, b.w / 2, 25};
        snprintf(text, sizeof(text), "Previous (%d/%d)", graph_page + 1, pages);
        SceneEditorSharedUiPanelButton(r,401,640,graph_prev,text,false,true);
        SceneEditorSharedUiPanelButton(r,401,768,graph_next,"Next",false,true);
        y += 29;
    }
    return y;
}
static int graph_panel_render(SDL_Renderer *r, SDL_Rect b, int index, json_object *row) {
    SDL_Rect clip;if(SDL_RenderIsClipEnabled(r)){SDL_RenderGetClipRect(r,&clip);SDL_IntersectRect(&b,&clip,&b);}
    graph_bounds = b;
    memset(weather_buttons,0,sizeof(weather_buttons));
    graph_controls=graph_scope_rect=graph_resource_rect=(SDL_Rect){0};
    memset(graph_edges, 0, sizeof(graph_edges));
    memset(graph_outputs, 0, sizeof(graph_outputs));
    graph_list = graph_add = graph_delete = scope_rect = layer_rect = (SDL_Rect){0};
    memset(fields, 0, sizeof(fields));
    memset(graph_key, 0, sizeof(graph_key));
    json_object *node = graph_node(row);
    if (!node)
        return b.y;
    const char *id = json_object_get_string(get(node, "id")),
               *kind = json_object_get_string(get(node, "kind"));
    snprintf(graph_node_id, sizeof(graph_node_id), "%s", id);
    if (graph_picker)
        return graph_picker_render(r, b, row);
    memset(graph_choices, 0, sizeof(graph_choices));
    graph_choice_count = 0;
    graph_search_rect = graph_cancel_rect = graph_prev = graph_next = (SDL_Rect){0};
    int parameter_count = !strcmp(kind, "coordinate") ? 5
                          : !strcmp(kind, "color")
                              ? 3
                              : (!strcmp(kind, "scalar") || !strcmp(kind, "noise3d") ||
                                         !strcmp(kind, "triplanar_checker")
                                     ? 1
                                     : 0);
    if (!strcmp(kind,"surface_elevation") || !strcmp(kind,"mask_shape")) parameter_count=2;
    if (graph_probe_kind(kind)) parameter_count=1;
    if (!strcmp(kind,"weather_field")) parameter_count=GRAPH_PARAMETERS;
    json_object *declared_inputs = get(node, "inputs");
    int input_count = declared_inputs ? (int)json_object_array_length(declared_inputs) : 0;
    int output_count = graph_scope ? 2 : (composition_interior || composition_row(row)) ? 3 : GRAPH_PORT_COUNT;
    bool has_groups = get(get(row,"surface_graph"),"node_groups") && assignment_section != 2;
    int maximum = (parameter_count==GRAPH_PARAMETERS?4:0) + 1 + has_groups + parameter_count + input_count + (!composition_interior && composition_row(row)?1:0) + (!strncmp(kind,"image_",6)?1:0) + output_count + 2 + (status[0] ? 1 : 0) - b.h / 29;
    if (maximum < 0)
        maximum = 0;
    if (graph_scroll > maximum)
        graph_scroll = maximum;
    char text[180];
    int row_number = 0;
    snprintf(text, sizeof(text), "Node: %s (%s)", id, kind);
    if (has_groups) {
        graph_row(r,b,row_number++,&graph_controls,"Group controls...",false);
        graph_control_label(row,id,text,sizeof(text));
    }
    graph_row(r, b, row_number++, &graph_list, text, false);
    if (graph_list.w > 40) {
        graph_list.w -= 34;
        layer_rect = (SDL_Rect){graph_list.x + graph_list.w + 4, graph_list.y, 30, 25};
        SceneEditorSharedUiPanelButton(r,401,896,layer_rect,">",false,true);
    }
    int count = 0;
    if (!strcmp(kind, "scalar")) {
        strcpy(graph_key[0], "value");
        graph_component[0] = -1;
        count = 1;
    }
    if (!strcmp(kind, "color"))
        for (int a = 0; a < 3; ++a) {
            strcpy(graph_key[a], "value");
            graph_component[a] = a;
            count = 3;
        }
    if (!strcmp(kind, "coordinate")) {
        strcpy(graph_key[0], "scale_m");
        graph_component[0] = -1;
        count = 4;
        for (int a = 1; a < 4; ++a) {
            strcpy(graph_key[a], "offset");
            graph_component[a] = a - 1;
        }
        snprintf(text, sizeof(text), "Space: %s", json_object_get_string(get(node, "space")));
        graph_row(r, b, row_number++, &scope_rect, text, false);
    }
    if (!strcmp(kind,"weather_field")) {
        for(int a=0;a<GRAPH_PARAMETERS;++a) {
            strcpy(graph_key[a],weather_keys[a]);
            graph_component[a]=-1;
        }
        count=GRAPH_PARAMETERS;
    }
    if (!strcmp(kind, "noise3d")) {
        strcpy(graph_key[0], "seed");
        graph_component[0] = -1;
        count = 1;
    }
    if (graph_probe_kind(kind)) {
        strcpy(graph_key[0],"radius_m");
        graph_component[0]=-1;
        count=1;
    }
    if (!strcmp(kind,"surface_elevation") || !strcmp(kind,"mask_shape")) {
        bool mask = !strcmp(kind,"mask_shape");
        strcpy(graph_key[0],mask ? "coverage" : "low_m");
        strcpy(graph_key[1],mask ? "softness" : "high_m");
        graph_component[0]=graph_component[1]=-1;
        count=2;
    }
    if (!strcmp(kind, "triplanar_checker")) {
        strcpy(graph_key[0], "sharpness");
        graph_component[0] = -1;
        count = 1;
    }
    json_object *settings=get(get(row,"surface_graph"),"refinement");
    json_object *defaults=count>WEATHER_LOCAL_COUNT && !settings ? weather_defaults() : NULL;
    for (int a = 0; a < count; ++a) {
        json_object *owner=a<WEATHER_LOCAL_COUNT ? node : (settings ? settings : defaults);
        json_object *value = get(owner, graph_key[a]);
        if (graph_component[a] >= 0)
            value = json_object_array_get_idx(value, graph_component[a]);
        field_values[a] = json_object_get_double(value);
        const char *label = count==GRAPH_PARAMETERS ? weather_labels[a] : graph_key[a];
        if (count==GRAPH_PARAMETERS && a==5 && json_object_get_boolean(get(settings,"expose_layers")))
            label="Coat thickness (m)";
        char component[40];
        if (graph_component[a] >= 0) {
            snprintf(component, sizeof(component), "%s %s", label,
                     (!strcmp(label, "value")
                          ? (const char *[]){"R", "G", "B"}
                          : (const char *[]){"X", "Y", "Z"})[graph_component[a]]);
            label = component;
        }
        if (editing == a)
            snprintf(text, sizeof(text), "%s: %s", label, draft);
        else
            snprintf(text, sizeof(text), "%s: %.9g", label, field_values[a]);
        graph_row(r, b, row_number++, &fields[a], text, editing == a);
    }
    if (defaults) json_object_put(defaults);
    if (count==GRAPH_PARAMETERS) {
        const char *actions[]={"Preview displacement","Bake displacement","Revert to original"};
        for (int i=0;i<3;i++) graph_row(r,b,row_number++,&weather_buttons[i],actions[i],false);
        SDL_Rect message;
        graph_row(r,b,row_number++,&message,status[0]?status:"Preview uses saved pose",false);
    }
    json_object *inputs = get(node, "inputs");
    for (size_t a = 0; inputs && a < json_object_array_length(inputs) && a < 3; ++a) {
        snprintf(text, sizeof(text), "%s: %s", graph_port_label(node, (int)a),
                 json_object_get_string(json_object_array_get_idx(inputs, a)));
        graph_row(r, b, row_number++, &graph_edges[a], text, false);
    }
    if(!strncmp(kind,"image_",6)){
        snprintf(text,sizeof(text),"Image resource: %s >",json_object_get_string(get(node,"resource")));
        graph_row(r,b,row_number++,&graph_resource_rect,text,false);
    }
    if(!composition_interior && composition_row(row)){
        SceneEditorDocumentObjectInfo info;int count=1;
        if(assignment_object(index,&info))count=!strcmp(info.type,"rect_prism_primitive")?7:!strcmp(info.type,"plane_primitive")?2:1;
        graph_scope%=count;
        snprintf(text,sizeof(text),"Output scope: %s >",roles[graph_scope]);
        graph_row(r,b,row_number++,&graph_scope_rect,text,false);
    }
    json_object *outputs = graph_scoped_outputs(get(row,"surface_graph"),false);
    for (int a = 0; a <= output_count; ++a) {
        if (a == (output_count < 3 ? output_count : 3)) {
            graph_row(r, b, row_number++, &graph_add, "Add node...", false);
            graph_row(r, b, row_number++, &graph_delete, "Delete selected node", false);
        }
        if (a == output_count) break;
        const char *output = json_object_get_string(get(outputs, graph_output_keys[a]));
        snprintf(text, sizeof(text), "%s output: %s", graph_labels[a],
                 output ? output : a >= 3 ? "default" : a == 2 ? "legacy response" : graph_scope?"inherit object":"base response");
        graph_row(r, b, row_number++, &graph_outputs[a], text, false);
    }
    if (status[0]) {
        SDL_Rect message;
        graph_row(r, b, row_number++, &message, status, false);
    }
    graph_total_rows = row_number;
    return b.y + (row_number - graph_scroll) * 29;
}
static bool graph_panel_commit(int index, json_object *row, unsigned long long rev) {
    bool ok = (composition_interior ? SceneEditorDocumentSetInteriorGraph : SceneEditorDocumentSetSurfaceGraph)(
        index, json_object_to_json_string(get(row, "surface_graph")), rev, status, sizeof(status));
    if (ok)
        snprintf(status, sizeof(status), "Graph updated; Undo available");
    return ok;
}
static bool graph_panel_apply(int index, double value) {
    json_object *row = graph_panel_current(index), *node = graph_node(row);
    bool ok = false;
    if (node && editing >= 0 && editing < GRAPH_PARAMETERS &&
        !strcmp(graph_node_id, json_object_get_string(get(node, "id")))) {
        json_object *v = !strcmp(graph_key[editing], "seed") && value >= 0 && value <= UINT32_MAX &&
                                 floor(value) == value
                             ? json_object_new_int64((int64_t)value)
                             : json_object_new_double(value);
        if (editing>=WEATHER_LOCAL_COUNT) {
            json_object *graph=get(row,"surface_graph");
            node=get(graph,"refinement");
            if (!node) {
                node=weather_defaults();
                json_object_object_add(graph,"refinement",node);
            }
            if ((!strcmp(graph_key[editing],"separate_sheets") || !strcmp(graph_key[editing],"track_stock") ||
                 !strcmp(graph_key[editing],"expose_layers")) && (value==0 || value==1)) {
                json_object_put(v);
                v=json_object_new_boolean(value==1);
            } else if ((!strcmp(graph_key[editing],"triangle_budget") ||
                        !strcmp(graph_key[editing],"max_levels")) &&
                       value>=0 && value<=1000000 && floor(value)==value) {
                json_object_put(v);
                v=json_object_new_int((int)value);
            }
        }
        if (graph_component[editing] >= 0)
            json_object_array_put_idx(get(node, graph_key[editing]), graph_component[editing], v);
        else
            json_object_object_add(node, graph_key[editing], v);
        ok = graph_panel_commit(index, row, revision);
        if (ok && (editing>=WEATHER_LOCAL_COUNT || get(node,"buildup_m") || get(node,"pit_m"))) weather_edit(index);
    }
    if (row)
        json_object_put(row);
    return ok;
}
static const char *graph_first_type(json_object *nodes, int type) {
    for (size_t i = 0; i < json_object_array_length(nodes); ++i) {
        json_object *node = json_object_array_get_idx(nodes, i);
        if (graph_panel_type(node) == type)
            return json_object_get_string(get(node, "id"));
    }
    return NULL;
}
static bool graph_add_kind(int index, json_object *row, const char *kind) {
    json_object *nodes = get(get(row, "surface_graph"), "nodes"), *node = json_object_new_object();
    char id[64];
    int serial = 1;
    bool used;
    do {
        snprintf(id, sizeof(id), "%s_%d", kind, serial++);
        used = false;
        for (size_t i = 0; i < json_object_array_length(nodes); ++i)
            if (!strcmp(id, json_object_get_string(get(json_object_array_get_idx(nodes, i), "id"))))
                used = true;
    } while (used);
    json_object_object_add(node, "id", json_object_new_string(id));
    json_object_object_add(node, "kind", json_object_new_string(kind));
    if (!strcmp(kind, "scalar"))
        json_object_object_add(node, "value", json_object_new_double(.5));
    else if (!strcmp(kind, "color"))
        json_object_object_add(node, "value", json_tokener_parse("[0.5,0.5,0.5]"));
    else if (!strcmp(kind, "coordinate")) {
        json_object_object_add(node, "space", json_object_new_string("object_rest"));
        json_object_object_add(node, "scale_m", json_object_new_double(.2));
        json_object_object_add(node, "offset", json_tokener_parse("[0,0,0]"));
    } else if (!strcmp(kind,"weather_field")) {
        json_object_object_add(node,"age",json_object_new_double(.5));
        json_object_object_add(node,"erosion",json_object_new_double(.2));
        json_object_object_add(node,"streak",json_object_new_double(.7));
        json_object_object_add(node,"scale_m",json_object_new_double(.04));
        json_object_object_add(node,"seed",json_object_new_int(37));
    } else if (structure_kind(kind)) {
        /* Property-free scalar source, configured through the mapped finish. */
    } else if (graph_probe_kind(kind)) {
        json_object_object_add(node,"radius_m",json_object_new_double(.01));
    } else if (!strcmp(kind,"surface_up") || !strcmp(kind,"surface_elevation")) {
        if (!strcmp(kind,"surface_elevation")) {
            json_object_object_add(node,"low_m",json_object_new_double(0));
            json_object_object_add(node,"high_m",json_object_new_double(1));
        }
    } else if(!strcmp(kind,"image_color") || !strcmp(kind,"image_scalar")) {
        const char *resource=NULL;
        if(!strcmp(kind,"image_color")){if(graph_channel_available(index,"base_color"))resource="base_color";}
        else {const char *choices[]={"roughness","height","base_color_alpha"};for(int i=0;i<3 && !resource;++i)if(graph_channel_available(index,choices[i]))resource=choices[i];}
        if(!resource){snprintf(status,sizeof(status),"Assign a compatible channel in Image resources first");json_object_put(node);return false;}
        json_object_object_add(node,"resource",json_object_new_string(resource));
    } else {
        json_object *inputs = json_object_new_array();
        json_object_object_add(node, "inputs", inputs);
        int count = (!strcmp(kind, "mix") || !strcmp(kind,"roughness_mix")) ? 3 : !strcmp(kind, "multiply") ? 2 : 1;
        for (int i = 0; i < count; ++i) {
            int type = !strcmp(kind, "mix") ? (i < 2 ? 1 : 0) : (!strcmp(kind, "multiply") || !strcmp(kind,"roughness_mix") || !strcmp(kind,"mask_shape")) ? 0 : 2;
            const char *source = graph_first_type(nodes, type);
            if (!source) {
                snprintf(status, sizeof(status), "Add a %s node first",
                         type == 2   ? "coordinate"
                         : type == 1 ? "color"
                                     : "scalar");
                json_object_put(node);
                return false;
            }
            json_object_array_add(inputs, json_object_new_string(source));
        }
        if (!strcmp(kind,"mask_shape")) {
            json_object_object_add(node,"coverage",json_object_new_double(.5));
            json_object_object_add(node,"softness",json_object_new_double(.2));
        }
        if (!strcmp(kind, "noise3d"))
            json_object_object_add(node, "seed", json_object_new_int(17));
        if (!strcmp(kind, "triplanar_checker"))
            json_object_object_add(node, "sharpness", json_object_new_double(2));
    }
    int next = (int)json_object_array_length(nodes);
    bool ok = SceneEditorDocumentSurfaceGraphAddNodeAt(index, composition_interior, json_object_to_json_string(node),
                                                     graph_picker_revision, status, sizeof(status));
    if (ok) {
        graph_node_index = next;
        graph_scroll = 0;
    }
    json_object_put(node);
    return ok;
}
static bool graph_panel_click(int index, int x, int y) {
    if (graph_picker)
        return false;
    for (int i=0;i<3;i++) if (inside(weather_buttons[i],x,y)) {
        cancel();
        if (i==2) weather_revert();
        else weather_start(index,i==1);
        return true;
    }
    if (inside(graph_controls,x,y)) {
        graph_picker_open(1);
        graph_controls_only=true;
        return true;
    }
    if (inside(graph_list, x, y)) {
        graph_picker_open(1);
        return true;
    }
    if (inside(graph_add, x, y)) {
        graph_picker_open(2);
        return true;
    }
    json_object *row = graph_panel_current(index), *node = graph_node(row);
    if (!node) {
        if (row)
            json_object_put(row);
        return false;
    }
    bool handled = false;
    if(inside(graph_scope_rect,x,y)) {
        SceneEditorDocumentObjectInfo info;int count=1;
        if(assignment_object(index,&info))count=!strcmp(info.type,"rect_prism_primitive")?7:!strcmp(info.type,"plane_primitive")?2:1;
        graph_scope=(graph_scope+1)%count;cancel();handled=true;
    } else if(inside(graph_resource_rect,x,y)) {
        const char *kind=json_object_get_string(get(node,"kind"));
        if(!strcmp(kind,"image_scalar")){
            const char *choices[]={"roughness","height","base_color_alpha"};const char *old=json_object_get_string(get(node,"resource"));int at=0;
            for(int i=0;i<3;++i)if(!strcmp(old,choices[i]))at=i;
            for(int step=1;step<=3;++step){const char *next=choices[(at+step)%3];if(graph_channel_available(index,next)){json_object_object_add(node,"resource",json_object_new_string(next));graph_panel_commit(index,row,SceneEditorDocumentRevision());break;}}
        }else snprintf(status,sizeof(status),"Color images use the base_color card");
        handled=true;
    } else if (inside(graph_delete, x, y)) {
        if (SceneEditorDocumentSurfaceGraphDeleteNodeAt(index, composition_interior, graph_node_id, SceneEditorDocumentRevision(), status, sizeof(status))) {
            graph_node_index = 0;
            graph_scroll = 0;
            snprintf(status, sizeof(status), "Node deleted; Undo available");
        }
        handled = true;
    } else if (inside(scope_rect, x, y)) {
        const char *space = json_object_get_string(get(node, "space"));
        json_object_object_add(
            node, "space",
            json_object_new_string(!strcmp(space, "world") ? "object_rest" : "world"));
        graph_panel_commit(index, row, SceneEditorDocumentRevision());
        handled = true;
    }
    for (int a = 0; a < 3; ++a)
        if (inside(graph_edges[a], x, y)) {
            graph_input = a;
            graph_picker_open(3);
            handled = true;
        }
    for (int a = 0; a < GRAPH_PORT_COUNT; ++a)
        if (inside(graph_outputs[a], x, y)) {
            graph_picker_open(4 + a);
            handled = true;
        }
    json_object_put(row);
    return handled;
}
static bool graph_panel_event(const SDL_Event *e, int index) {
    if (!RuntimeSurfaceGraphActive(index))
        return false;
    if (e->type == SDL_MOUSEWHEEL) {
        int x, y;
        SDL_GetMouseState(&x, &y);
        if (!inside(graph_bounds, x, y))
            return false;
        if (graph_picker) {
            graph_page -= e->wheel.y;
            if (graph_page < 0)
                graph_page = 0;
        } else {
            cancel();
            graph_scroll -= e->wheel.y;
            int visible = graph_bounds.h / 29;
            int maximum = graph_total_rows - visible;
            if (maximum < 0)
                maximum = 0;
            if (graph_scroll > maximum)
                graph_scroll = maximum;
            if (graph_scroll < 0)
                graph_scroll = 0;
        }
        return true;
    }
    if (!graph_picker)
        return false;
    if (e->type == SDL_WINDOWEVENT && e->window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
        graph_picker_close();
        return true;
    }
    if (e->type == SDL_KEYDOWN) {
        if (e->key.keysym.sym == SDLK_ESCAPE) {
            graph_picker_close();
            return true;
        }
        if (e->key.keysym.sym == SDLK_BACKSPACE) {
            size_t n = strlen(graph_search);
            if (n)
                graph_search[n - 1] = 0;
            graph_page = 0;
            return true;
        }
        if (e->key.keysym.sym == SDLK_a && (e->key.keysym.mod & (KMOD_GUI | KMOD_CTRL))) {
            graph_search[0] = 0;
            graph_page = 0;
            return true;
        }
        return true;
    }
    if(graph_search_active && scene_editor_shared_field_event(graph_search,sizeof(graph_search),e)){graph_page=0;return true;}
    if (e->type == SDL_TEXTINPUT && graph_search_active) {
        if (strlen(graph_search) + strlen(e->text.text) < sizeof(graph_search))
            strcat(graph_search, e->text.text);
        graph_page = 0;
        return true;
    }
    if (e->type != SDL_MOUSEBUTTONDOWN || e->button.button != SDL_BUTTON_LEFT)
        return false;
    int x = e->button.x, y = e->button.y;
    if (inside(graph_cancel_rect, x, y)) {
        graph_picker_close();
        return true;
    }
    if (inside(graph_search_rect, x, y)) {
        graph_search_active = true;
        do{scene_editor_shared_field_begin(graph_search,sizeof(graph_search),0);SDL_StartTextInput();}while(0);
        return true;
    }
    if (inside(graph_prev, x, y)) {
        if (graph_page)
            --graph_page;
        return true;
    }
    if (inside(graph_next, x, y)) {
        ++graph_page;
        return true;
    }
    for (int a = 0; a < graph_choice_count; ++a)
        if (inside(graph_choices[a], x, y)) {
            if (!graph_choice_valid[a]) {
                snprintf(status, sizeof(status),
                         "Connection would create a cycle; choose another node");
                return true;
            }
            if (RayTracingDeepRenderDesktopHost_HasActiveWork()) {
                snprintf(status, sizeof(status), "Wait for active rendering before editing");
                return true;
            }
            json_object *row = graph_panel_current(index), *node = graph_node(row),
                        *nodes = get(get(row, "surface_graph"), "nodes");
            bool ok = false;
            if (graph_picker == 1) {
                for (size_t j = 0; j < json_object_array_length(nodes); ++j)
                    if (!strcmp(graph_choice_ids[a],
                                json_object_get_string(
                                    get(json_object_array_get_idx(nodes, j), "id")))) {
                        graph_node_index = (int)j;
                        graph_scroll = 0;
                        ok = true;
                        break;
                    }
            } else if (graph_picker == 2)
                ok = graph_add_kind(index, row, graph_choice_ids[a]);
            else if (graph_picker == 3)
                ok = SceneEditorDocumentSurfaceGraphConnectAt(index, composition_interior, json_object_get_string(get(node, "id")), graph_port(node, graph_input),
                    graph_choice_ids[a], graph_picker_revision, status, sizeof(status));
            else if(graph_scope && !composition_interior)
                ok=SceneEditorDocumentSurfaceGraphSetRegionOutput(index,roles[graph_scope],graph_picker==4?"base_color":"roughness",graph_choice_ids[a][0]?graph_choice_ids[a]:NULL,graph_picker_revision,status,sizeof(status));
            else
                ok = SceneEditorDocumentSurfaceGraphSetOutputAt(index, composition_interior, graph_output_keys[graph_picker - 4],
                    graph_choice_ids[a][0] ? graph_choice_ids[a] : NULL, graph_picker_revision,
                    status, sizeof(status));
            if (row)
                json_object_put(row);
            if (ok)
                graph_picker_close();
            return true;
        }
    return inside(graph_bounds, x, y);
}
static bool graph_panel_control(const char *name, SDL_Rect *out) {
    if(!strcmp(name,"weather_preview"))*out=weather_buttons[0];
    else if(!strcmp(name,"weather_bake"))*out=weather_buttons[1];
    else if(!strcmp(name,"weather_revert"))*out=weather_buttons[2];
    else if(!strcmp(name,"graph_scope"))*out=graph_scope_rect;
    else if(!strcmp(name,"image_resource"))*out=graph_resource_rect;
    else if (!strcmp(name, "group_controls")) *out=graph_controls;
    else if (!strcmp(name, "node_list"))
        *out = graph_list;
    else if (!strcmp(name, "node_search"))
        *out = graph_search_rect;
    else if (!strcmp(name, "add_node"))
        *out = graph_add;
    else if (!strcmp(name, "delete_node"))
        *out = graph_delete;
    else if (!strcmp(name, "output_color"))
        *out = graph_outputs[0];
    else if (!strcmp(name, "output_dielectric_f0"))
        *out = graph_outputs[2];
    else if (!strcmp(name, "output_roughness"))
        *out = graph_outputs[1];
    else if (!strncmp(name, "output_", 7)) {
        int i = 3;
        while (i < GRAPH_PORT_COUNT && strcmp(name + 7, graph_output_keys[i])) ++i;
        if (i == GRAPH_PORT_COUNT) return false;
        *out = graph_outputs[i];
    }
    else if (!strcmp(name, "picker_cancel"))
        *out = graph_cancel_rect;
    else if (!strcmp(name, "picker_prev"))
        *out = graph_prev;
    else if (!strcmp(name, "picker_next"))
        *out = graph_next;
    else {
        const char *id = strchr(name, ':');
        if (!id || (strncmp(name, "node:", 5) && strncmp(name, "kind:", 5) &&
                    strncmp(name, "candidate:", 10)))
            return false;
        ++id;
        for (int i = 0; i < graph_choice_count; ++i)
            if (!strcmp(id, graph_choice_ids[i])) {
                *out = graph_choices[i];
                return out->w > 0;
            }
        return false;
    }
    return out->w > 0;
}
