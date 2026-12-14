/* A library entry is a closed, single-overlay program. Only the published
 * parameter nodes can be substituted. Never retain document JSON in a frame. */
static bool stack_error(RuntimeSurfaceGraphDiagnostic *d,const char *id,const char *message) {
    return graph_error(d,id,"instances","invalid_instance",message);
}

static bool stack_bind(json_object *graph,json_object *bindings,json_object *parent) {
    json_object *nodes=field(graph,"nodes"), *controls=field(graph,"controls");
    json_object_object_foreach(bindings,key,ref) {
        int root=graph_reference(parent,ref);
        if (root<0 || !field(controls,key)) return false;
        json_object *src=json_object_array_get_idx(parent,root);
        bool found=false;
        for (size_t k=0;k<json_object_array_length(nodes);++k) {
            json_object *node=json_object_array_get_idx(nodes,k);
            if (!token(node,"id",key)) continue;
            if (!token(src,"kind",json_object_get_string(field(node,"kind"))) ||
                field(src,"inputs") || field(node,"inputs")) return false;
            json_object *copy=NULL;
            if (json_object_deep_copy(src,&copy,NULL)!=0) return false;
            json_object_object_add(copy,"id",json_object_new_string(key));
            json_object_array_put_idx(nodes,k,copy);
            found=true;
            break;
        }
        if (!found) return false;
    }
    return true;
}

static bool stack_compile(json_object *source,SurfaceGraph *dst,RuntimeSurfaceGraphDiagnostic *d) {
    json_object *defs=field(source,"definitions"), *list=field(source,"instances");
    const size_t max=OPTIC_MAX_FINISHES-3;
    if (!json_object_is_type(defs,json_type_object) || (size_t)json_object_object_length(defs)>max ||
        !json_object_is_type(list,json_type_array) || !json_object_array_length(list) ||
        json_object_array_length(list)>max)
        return stack_error(d,NULL,"Supply one to four nonrecursive overlay instances.");
    json_object_object_foreach(defs,key,def) {
        if (!*key || strlen(key)>63 || !json_object_is_type(def,json_type_object) ||
            !token(def,"required_capability","optic.surface_mask_ramp_v1") ||
            !json_object_is_type(field(def,"controls"),json_type_object) ||
            !RuntimeSurfaceGraphParse(def,NULL,NULL,0))
            return stack_error(d,key,"Invalid library definition. Use a closed version 3 overlay.");
        json_object *outputs=field(def,"outputs");
        if (!field(outputs,"layer_coverage")) return stack_error(d,key,"Missing layer coverage.");
        json_object_object_foreach(outputs,port,value) {
            (void)value;
            if (strcmp(port,"base_color") && strncmp(port,"layer_",6))
                return stack_error(d,key,"Only layer outputs are allowed in a definition.");
        }
    }
    if (dst) dst->detail.stacked=true;
    for (size_t i=0;i<json_object_array_length(list);++i) {
        json_object *inst=json_object_array_get_idx(list,i);
        if (!json_object_is_type(inst,json_type_object) || !group_text(field(inst,"id")) ||
            !group_text(field(inst,"definition")) || !json_object_is_type(field(inst,"bindings"),json_type_object))
            return stack_error(d,NULL,"Provide an instance ID, definition and bindings.");
        const char *id=json_object_get_string(field(inst,"id"));
        const char *name=json_object_get_string(field(inst,"definition"));
        json_object *def=field(defs,name), *bindings=field(inst,"bindings");
        if (!def) return stack_error(d,id,"Missing definition.");
        int reuse=-1;
        for (size_t j=0;j<i;++j) {
            json_object *prev=json_object_array_get_idx(list,j);
            if (token(prev,"id",id)) return stack_error(d,id,"Duplicate instance ID.");
            if (reuse<0 && token(prev,"definition",name) &&
                json_object_equal(bindings,field(prev,"bindings"))) reuse=(int)j;
        }
        if (reuse>=0) {
            if (dst) dst->detail.alias[2+i]=(unsigned char)(3+reuse);
            continue;
        }
        json_object *graph=NULL;
        if (json_object_deep_copy(def,&graph,NULL)!=0) return false;
        SurfaceGraph *tmp=dst ? calloc(1,sizeof(*tmp)) : NULL;
        bool ok=(!dst || tmp) && stack_bind(graph,bindings,field(source,"nodes")) &&
                RuntimeSurfaceGraphParse(graph,tmp ? &tmp->program : NULL,NULL,0);
        if (ok && dst) {
            json_object *nodes=field(graph,"nodes"), *outputs=field(graph,"outputs");
            ok=layer_prepare(tmp,nodes,outputs) && detail_prepare(tmp,nodes,outputs);
            dst->detail.layers[2+i]=tmp->detail.layers[0];
            dst->detail.slot[3+i]=tmp->detail.slot[1];
            dst->detail.independent |= tmp->detail.independent;
        }
        free(tmp);
        json_object_put(graph);
        if (!ok) return stack_error(d,id,"Check published names, binding types and values.");
    }
    return true;
}
