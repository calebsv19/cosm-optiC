/* Group instances are expanded at authoring time. Validate references on
 * every edit so a saved control can never silently target a missing node. */
static bool group_text(json_object *v) {
    return json_object_is_type(v,json_type_string) && json_object_get_string_len(v)>0 &&
           json_object_get_string_len(v)<64 &&
           (size_t)json_object_get_string_len(v)==strlen(json_object_get_string(v));
}

static bool graph_groups_valid(json_object *groups,json_object *nodes) {
    if (!json_object_is_type(groups,json_type_array) ||
        json_object_array_length(groups)>CORE_SURFACE_GRAPH_MAX_NODES) return false;
    bool owned[CORE_SURFACE_GRAPH_MAX_NODES]={false};
    for (size_t i=0; i<json_object_array_length(groups); ++i) {
        json_object *group=json_object_array_get_idx(groups,i);
        if (!json_object_is_type(group,json_type_object)) return false;
        json_object *name=field(group,"name"), *members=field(group,"members"),
                    *controls=field(group,"controls");
        if (!group_text(name) || !json_object_is_type(members,json_type_array) ||
            !json_object_array_length(members) || json_object_array_length(members)>json_object_array_length(nodes) ||
            !json_object_is_type(controls,json_type_object)) return false;
        for (size_t j=0; j<i; ++j)
            if (token(json_object_array_get_idx(groups,j),"name",json_object_get_string(name))) return false;
        for (size_t j=0; j<json_object_array_length(members); ++j) {
            int index=graph_reference(nodes,json_object_array_get_idx(members,j));
            if (index<0 || owned[index]) return false;
            owned[index]=true;
        }
        json_object_object_foreach(controls, key, label) {
            if (!group_text(label)) return false;
            bool found=false;
            for (size_t j=0; j<json_object_array_length(members); ++j)
                if (!strcmp(key,json_object_get_string(json_object_array_get_idx(members,j)))) found=true;
            if (!found) return false;
        }
    }
    return true;
}
