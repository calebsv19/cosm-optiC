/* Expand to ordinary editable nodes. No runtime family lookup or shared
 * mutable template. Optical transport remains with the target material. */
typedef struct FamilySeed {
    const char *key;
    double tints[3][3],rough[3],pitch,patch,wear;
    int seed;
} FamilySeed;
#define RGB(r,g,b) {r,g,b}
#define FAMILY(key,label,a,b,c,r,s,t,p,q,w,seed) {#key,{a,b,c},{r,s,t},p,q,w,seed},
static const FamilySeed family_seeds[]={
#include "scene_editor_family.def"
};
#undef FAMILY
#undef RGB
static json_object *family_graph(const char *name) {
    if(!name)return NULL;
    for(size_t i=0;i<sizeof(family_seeds)/sizeof(*family_seeds);i++) {
        const FamilySeed *v=family_seeds+i;
        if(strcmp(v->key,name))continue;
        char buf[4096];
        int n=snprintf(buf,sizeof buf,
          "{\"version\":3,\"required_capability\":\"optic.surface_mask_ramp_v1\",\"color_space\":\"linear\",\"nodes\":["
          "{\"id\":\"stock\",\"kind\":\"color\",\"value\":[%g,%g,%g]},"
          "{\"id\":\"stock_rough\",\"kind\":\"scalar\",\"value\":%g},"
          "{\"id\":\"grain_space\",\"kind\":\"coordinate\",\"space\":\"object_rest\",\"offset\":[0,0,0],\"scale_m\":%g},"
          "{\"id\":\"grain\",\"kind\":\"noise3d\",\"inputs\":[\"grain_space\"],\"seed\":%d},"
          "{\"id\":\"feature\",\"kind\":\"color\",\"value\":[%g,%g,%g]},"
          "{\"id\":\"feature_rough\",\"kind\":\"scalar\",\"value\":%g},"
          "{\"id\":\"made\",\"kind\":\"mix\",\"inputs\":[\"stock\",\"feature\",\"grain\"]},"
          "{\"id\":\"made_finish\",\"kind\":\"roughness_mix\",\"inputs\":[\"stock_rough\",\"feature_rough\",\"grain\"]},"
          "{\"id\":\"wear_space\",\"kind\":\"coordinate\",\"space\":\"object_rest\",\"offset\":[0,0,0],\"scale_m\":%g},"
          "{\"id\":\"use\",\"kind\":\"noise3d\",\"inputs\":[\"wear_space\"],\"seed\":%d},"
          "{\"id\":\"breakup\",\"kind\":\"mask_shape\",\"inputs\":[\"use\"],\"coverage\":0.22,\"softness\":0.35},"
          "{\"id\":\"wear_amount\",\"kind\":\"scalar\",\"value\":%g},"
          "{\"id\":\"wear\",\"kind\":\"multiply\",\"inputs\":[\"breakup\",\"wear_amount\"]},"
          "{\"id\":\"exposed\",\"kind\":\"color\",\"value\":[%g,%g,%g]},"
          "{\"id\":\"exposed_rough\",\"kind\":\"scalar\",\"value\":%g},"
          "{\"id\":\"aged\",\"kind\":\"mix\",\"inputs\":[\"made\",\"exposed\",\"wear\"]},"
          "{\"id\":\"aged_finish\",\"kind\":\"roughness_mix\",\"inputs\":[\"made_finish\",\"exposed_rough\",\"wear\"]}],"
          "\"outputs\":{\"base_color\":\"aged\",\"roughness\":\"aged_finish\"}}",
          v->tints[0][0],v->tints[0][1],v->tints[0][2],v->rough[0],v->pitch,v->seed,
          v->tints[1][0],v->tints[1][1],v->tints[1][2],v->rough[1],v->patch,v->seed+1,v->wear,
          v->tints[2][0],v->tints[2][1],v->tints[2][2],v->rough[2]);
        return n>0 && (size_t)n<sizeof buf ? json_tokener_parse(buf):NULL;
    }
    return NULL;
}

static bool resource_path(int,const char*,char*,size_t);
static bool family_stock(json_object *object,json_object *history){
    if(document_member(history,"loss_mm"))return true;
    json_object *line=document_member(document_member(object,"extensions"),"line_drawing");
    json_object *bounds=document_member(line,"local_bounds");
    const char *source=json_object_get_string(document_member(line,"runtime_mesh_path"));
    char file[PATH_MAX],sha[65];
    struct stat info;
    if(!source || strncmp(source,"assets/",7) || !resource_path(0,source,file,sizeof file) ||
       stat(file,&info) || info.st_size>32*1024*1024 || !ray_tracing_sha256_file(file,sha))return false;
    json_object_object_add(history,"stock_path",json_object_new_string(source));
    json_object_object_add(history,"stock_sha256",json_object_new_string(sha));
    const char *axis[]={"x","y","z"};
    for(int j=0;j<2;j++){
        json_object *v=document_member(bounds,j?"max":"min"),*values=json_object_new_array();
        for(int i=0;i<3;i++)json_object_array_add(values,json_object_get(document_member(v,axis[i])));
        json_object_object_add(history,j?"stock_max":"stock_min",values);
    }
    json_object_object_add(history,"contact_center",json_object_new_double(.25));
    json_object_object_add(history,"contact_width",json_object_new_double(.22));
    json_object_object_add(history,"pressure",json_object_new_double(.7));
    json_object_object_add(history,"edge_radius_m",json_object_new_double(.014));
    json_object_object_add(history,"loss_mm",json_object_new_double(.65));
    return true;
}
#include "scene_editor_trace_history.inc"
static json_object *finish_record(json_object *sampling) {
    json_object *detail=document_member(sampling,"finish_fibres_v2");
    return detail ? detail : document_member(sampling,"finish_fibres_v1");
}

/* Edit only a private copy. The document transaction owns validation, undo and rebuild. */
static void finish_inherit(json_object *sampling,json_object *grain) {
    json_object_object_del(grain,"f0");
    json_object_object_add(grain,"optics",json_object_new_string("inherit"));
    json_object_object_add(grain,"detail_strength",json_object_new_double(1));
    json_object_object_add(sampling,"finish_fibres_v2",json_object_get(grain));
    json_object_object_del(sampling,"finish_fibres_v1");
    json_object_object_add(sampling,"version",json_object_new_int(2));
    json_object_object_add(sampling,"required_capability",json_object_new_string("optic.surface_sampling_v2"));
}

static bool family_apply_finish(int index,json_object *object,const char *name,
    unsigned long long revision,char *diag,size_t size) {
    json_object *ray=material_ray(object,false);
    json_object *src=document_member(ray,"surface_sampling");
    json_object *chart=document_member(ray,"surface_mapping");
    if(!src || json_object_get_int(document_member(chart,"version"))!=3 ||
       document_member(src,"machining") || !material_composition(document_member(document_material_row(index),"surface_graph"))){
        document_diag(diag,size,"Keep maps needs a named UV composition without machining");return false;
    }
    json_object *copy=material_clone(src);
    if(!copy)return false;
    json_object *existing=finish_record(copy);
    if(!strcmp(name,"finish_graph")){
        json_object *v=document_member(copy,"interior_v1");
        if(!v || !document_member(copy,"exposure_stock_v1")){
            document_diag(diag,size,"Assign a cut interior before converting it to a graph.");
            json_object_put(copy);
            return false;
        }
        json_object *g=json_tokener_parse("{\"version\":1,\"required_capability\":\"optic.surface_graph_v1\",\"color_space\":\"linear\",\"nodes\":[{\"id\":\"cut_color\",\"kind\":\"color\"},{\"id\":\"cut_rough\",\"kind\":\"scalar\"}],\"outputs\":{\"base_color\":\"cut_color\",\"roughness\":\"cut_rough\"}}");
        if(!g)goto fail;
        json_object *nodes=document_member(g,"nodes"),*rgb=json_object_new_array();
        const char *channels[]={"interior_red","interior_green","interior_blue"};
        for(int k=0;k<3;k++)json_object_array_add(rgb,json_object_get(document_member(v,channels[k])));
        json_object_object_add(json_object_array_get_idx(nodes,0),"value",rgb);
        json_object_object_add(json_object_array_get_idx(nodes,1),"value",json_object_get(document_member(v,"interior_roughness")));
        json_object_object_del(copy,"interior_v1");
        json_object_object_add(copy,"interior_graph",g);
        json_object_object_add(copy,"version",json_object_new_int(6));
        json_object_object_add(copy,"required_capability",json_object_new_string("optic.stock_graph_v6"));
        bool ok=SceneEditorDocumentSetSurfaceSampling(index,json_object_to_json_string(copy),revision,diag,size);
        json_object_put(copy);
        return ok;
    }
    bool interior=!strcmp(name,"finish_interior");
    if(interior || !strcmp(name,"finish_inherit_interior")){
        if(!document_member(copy,"exposure_stock_v1") || interior==(document_member(copy,"interior_v1") || document_member(copy,"interior_graph"))){
            document_diag(diag,size,"Cut the stock first, then select a different interior mode.");
            json_object_put(copy);
            return false;
        }
        if(interior){
            json_object *surface=json_object_new_object();
            if(!surface)goto fail;
            json_object_object_add(surface,"interior_red",json_object_new_double(.32));
            json_object_object_add(surface,"interior_green",json_object_new_double(.18));
            json_object_object_add(surface,"interior_blue",json_object_new_double(.09));
            json_object_object_add(surface,"interior_roughness",json_object_new_double(.65));
            json_object_object_add(copy,"interior_v1",surface);
        }else {json_object_object_del(copy,"interior_v1");json_object_object_del(copy,"interior_graph");}
        json_object_object_add(copy,"version",json_object_new_int(interior?5:4));
        json_object_object_add(copy,"required_capability",json_object_new_string(
            interior?"optic.stock_interior_v5":"optic.stock_exposure_v4"));
        bool ok=SceneEditorDocumentSetSurfaceSampling(index,json_object_to_json_string(copy),revision,diag,size);
        json_object_put(copy);
        return ok;
    }
    bool cut=!strcmp(name,"finish_cut"),restore=!strcmp(name,"finish_restore");
    if (cut || restore) {
        json_object *stock=document_member(copy,"exposure_stock_v1");
        if (!document_member(copy,"exposure_mask") || cut==!!stock ||
            document_member(document_member(copy,"history_v1"),"loss_mm")) {
            document_diag(diag,size,"Select a zero-height exposure mask on closed, uncut stock first.");
            json_object_put(copy);
            return false;
        }
        if (cut) {
            stock=json_object_new_object();
            if(!stock)goto fail;
            json_object_object_add(copy,"exposure_stock_v1",stock);
            if(!family_stock(object,stock))goto fail;
            json_object_object_add(stock,"exposure_depth_mm",json_object_new_double(.25));
            json_object_object_add(stock,"abrade",json_object_new_double(0));
            json_object_object_add(stock,"loss_mm",json_object_new_double(0));
        } else {
            json_object_object_del(copy,"exposure_stock_v1");
            json_object_object_del(copy,"interior_graph");
            json_object_object_del(copy,"interior_v1");
        }
        json_object_object_add(copy,"version",json_object_new_int(cut?4:3));
        json_object_object_add(copy,"required_capability",json_object_new_string(
            cut?"optic.stock_exposure_v4":"optic.surface_exposure_v3"));
        bool ok=SceneEditorDocumentSetSurfaceSampling(index,json_object_to_json_string(copy),revision,diag,size);
        json_object_put(copy);
        return ok;
    }
    bool inherit=!strcmp(name,"finish_inherit"),film=!strcmp(name,"finish_film");
    bool uncoat=!strcmp(name,"finish_uncoat"),expose=!strcmp(name,"finish_expose");
    bool cover=!strcmp(name,"finish_cover");
    bool bound=!strcmp(name,"finish_bound"),unbound=!strcmp(name,"finish_unbound");
    if(inherit || film || uncoat || expose || cover || bound || unbound) {
        if(!existing)goto fail;
        if(inherit) {
            if(!document_member(copy,"finish_fibres_v1"))goto fail;
            finish_inherit(copy,existing);
        } else if(bound || unbound) {
            if(!document_member(copy,"finish_fibres_v2") ||
               bound==!!document_member(existing,"uv_rect") ||
               document_member(document_member(copy,"history_v1"),"loss_mm")) {
                document_diag(diag,size,"Use inherited optics without stock loss and check the existing UV region.");
                json_object_put(copy);
                return false;
            }
            if(bound) {
                json_object *bounds=json_tokener_parse("[0.25,0.25,0.75,0.75]");
                if(!bounds)goto fail;
                json_object_object_add(existing,"uv_rect",bounds);
            } else json_object_object_del(existing,"uv_rect");
        } else if(film) {
            if(document_member(existing,"coat_v1"))goto fail;
            json_object *coat=json_tokener_parse("{\"coverage\":1,\"level\":0.6,\"roughness\":0.24,\"f0\":0.04,\"depth\":0.01}");
            if(!coat)goto fail;
            json_object_object_add(existing,"coat_v1",coat);
        } else if(uncoat) {
            if(!document_member(existing,"coat_v1"))goto fail;
            json_object_object_del(existing,"coat_v1");
        } else {
            if(document_member(copy,"exposure_stock_v1") || !document_member(copy,"finish_fibres_v2") ||
               (expose && (!document_member(document_member(copy,"channels"),"height") ||
                           json_object_get_double(document_member(copy,"height_m"))!=0 ||
                           document_member(copy,"score_v1") || document_member(document_member(copy,"history_v1"),"loss_mm"))) ||
               (cover && !document_member(copy,"exposure_mask"))) {
                document_diag(diag,size,"Use inherited optics and a height map with zero displacement, without stock loss or scoring.");
                json_object_put(copy);
                return false;
            }
            json_object_object_add(copy,"version",json_object_new_int(expose?3:2));
            json_object_object_add(copy,"required_capability",json_object_new_string(
                expose?"optic.surface_exposure_v3":"optic.surface_sampling_v2"));
            if(expose)json_object_object_add(copy,"exposure_mask",json_object_new_string("height"));
            else json_object_object_del(copy,"exposure_mask");
        }
        bool changed=SceneEditorDocumentSetSurfaceSampling(index,
            json_object_to_json_string_ext(copy,JSON_C_TO_STRING_PLAIN),revision,diag,size);
        json_object_put(copy);
        return changed;
    }
    bool trace=!strcmp(name,"finish_trace") || !strcmp(name,"finish_stamp") || !strcmp(name,"finish_recall");
    const char *profile=NULL;
    if(!strcmp(name,"finish_wood"))profile="{\"structure\":\"wood\",\"pitch_m\":0.0028,\"stretch\":16,\"slope\":0.085,\"contrast\":0.17,\"gloss\":0.6,\"f0\":0.025,\"seal\":0.08,\"axis\":0,\"seed\":104729,\"density\":0.83,\"checks\":0.6,\"structure_strength\":1.1,\"coat_v1\":{\"coverage\":0.67,\"level\":0.63,\"roughness\":0.24,\"f0\":0.04,\"depth\":0.012}}";
    if(!strcmp(name,"finish_paper"))profile="{\"structure\":\"paper\",\"pitch_m\":0.00142,\"stretch\":2.1,\"slope\":0.085,\"contrast\":0.1,\"gloss\":0.6,\"f0\":0.025,\"seal\":0.08,\"axis\":0,\"seed\":104729,\"density\":0.83,\"coat_v1\":{\"coverage\":0.46,\"level\":0.63,\"roughness\":0.34,\"f0\":0.04,\"depth\":0.012}}";
    if(!strcmp(name,"finish_plaster"))profile="{\"structure\":\"plaster\",\"pitch_m\":0.005,\"stretch\":1.14,\"slope\":0.049,\"contrast\":0.1,\"gloss\":0.6,\"f0\":0.025,\"seal\":0.08,\"axis\":0,\"seed\":104729,\"density\":0.83}";
    if(!strcmp(name,"finish_canvas"))profile="{\"structure\": \"canvas\", \"pitch_m\": 0.0016, \"stretch\": 1.2, \"slope\": 0.17, \"contrast\": 0.32, \"gloss\": 0.12, \"f0\": 0.038, \"seal\": 0.08, \"axis\": 0, \"density\": 0.85, \"structure_strength\": 1}";
    if(!strcmp(name,"finish_leather"))profile="{\"structure\": \"leather\", \"pitch_m\": 0.0022, \"stretch\": 1.2, \"slope\": 0.17, \"contrast\": 0.32, \"gloss\": 0.12, \"f0\": 0.038, \"seal\": 0.08, \"axis\": 0, \"density\": 0.85, \"structure_strength\": 1}";
    if(profile) {
        json_object *grain=json_tokener_parse(profile);
        if(!grain)goto fail;
        unsigned seed=2166136261u;
        const char *id=json_object_get_string(document_member(object,"object_id"));
        for(;id && *id;id++)seed=(seed^(unsigned char)*id)*16777619u;
        json_object_object_add(grain,"seed",json_object_new_int(seed&0x7fffffff));
        if (document_member(copy,"finish_fibres_v2") || !existing) {
            /* New detail inherits optics. Preserve explicitly authored film and masks. */
            json_object_object_del(grain,"coat_v1");
            json_object *coat=document_member(existing,"coat_v1");
            json_object *bounds=document_member(existing,"uv_rect");
            json_object *gain=document_member(existing,"detail_strength");
            if(coat)json_object_object_add(grain,"coat_v1",json_object_get(coat));
            if(bounds)json_object_object_add(grain,"uv_rect",json_object_get(bounds));
            if(existing) {
                json_object_object_del(grain,"f0");
                json_object_object_add(grain,"optics",json_object_new_string("inherit"));
                json_object_object_add(grain,"detail_strength",json_object_get(gain));
                json_object_object_add(copy,"finish_fibres_v2",grain);
            } else {
                finish_inherit(copy,grain);
                json_object_put(grain);
            }
        } else json_object_object_add(copy,"finish_fibres_v1",grain);
    } else if(!finish_record(copy) || (!strncmp(name,"finish_",7) && strcmp(name,"finish_stock") && !trace))goto fail;
    json_object *history=document_member(copy,"history_v1");
    /* Choosing inherited texture must never create a wear history. */
    if(profile && document_member(copy,"finish_fibres_v2")) {
        bool changed=SceneEditorDocumentSetSurfaceSampling(index,
            json_object_to_json_string_ext(copy,JSON_C_TO_STRING_PLAIN),revision,diag,size);
        json_object_put(copy);
        return changed;
    }
    if(!history) {
        history=json_tokener_parse("{\"scale_m\":0.06,\"abrade\":0.32,\"stain\":0.23,\"deposit\":0.12,\"wipe\":0.32,\"reseal\":0.1,\"scuff\":0.14}");
        if(!history)goto fail;
        json_object_object_add(copy,"history_v1",history);
    }
    if(!strcmp(name,"finish_stock") && !family_stock(object,history))goto fail;
    if(trace && !trace_preset(object,history,name,
        document_member(copy,"exposure_mask") || document_member(finish_record(copy),"uv_rect"))){
        document_diag(diag,size,"Enable a trace once. Store a nonempty stroke or recall into an empty stroke (8 max).");
        json_object_put(copy);return false;
    }
    if((!profile && !trace && strcmp(name,"finish_stock")) || !document_member(history,"order")) {
        json_object *order=json_tokener_parse(!strcmp(name,"restore_late") ?
            "[\"abrade\",\"stain\",\"scuff\",\"deposit\",\"wipe\",\"reseal\"]":
            "[\"abrade\",\"stain\",\"deposit\",\"wipe\",\"reseal\",\"scuff\"]");
        if(!order)goto fail;
        json_object_object_add(history,"order",order);
    }
    const char *text=json_object_to_json_string_ext(copy,JSON_C_TO_STRING_PLAIN);
    bool ok=text && SceneEditorDocumentSetSurfaceSampling(index,text,revision,diag,size);
    json_object_put(copy);
    return ok;
fail:
    document_diag(diag,size,"Choose a mapped finish before setting history");
    json_object_put(copy);
    return false;
}
