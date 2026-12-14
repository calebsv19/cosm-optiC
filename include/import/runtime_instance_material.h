#pragma once
#include <json-c/json.h>
#include <stdbool.h>
#include <string.h>

/* A mesh keeps its own transform, BVH leaf and hit identity. A batch of
 * identical surface programs can use one legacy material slot. */
static inline const char *runtime_instance_material_owner(json_object *object) {
    json_object *ext=json_object_object_get(object,"extensions");
    json_object *ray=json_object_object_get(ext,"ray_tracing");
    json_object *owner=json_object_object_get(ray,"instance_material_owner");
    return json_object_is_type(owner,json_type_string)?json_object_get_string(owner):NULL;
}
static inline json_object *runtime_instance_index(json_object *rows) {
    if (rows && !json_object_is_type(rows,json_type_array)) return NULL;
    json_object *index=json_object_new_object();
    if(!index)return NULL;
    for(size_t i=0;rows && i<json_object_array_length(rows);i++){
        json_object *row=json_object_array_get_idx(rows,i);
        const char *id=json_object_get_string(json_object_object_get(row,"object_id"));
        if(id)json_object_object_add(index,id,json_object_get(row));
    }
    return index;
}
static inline bool runtime_instance_same_finish(json_object *a,json_object *b) {
    if(!a || !b)return a==b;
    if(!json_object_is_type(a,json_type_object) || !json_object_is_type(b,json_type_object))return false;
    if(json_object_object_length(a)!=json_object_object_length(b))return false;
    json_object_object_foreach(a,key,value) {
        if(strcmp(key,"object_id") && !json_object_equal(value,json_object_object_get(b,key)))return false;
    }
    return true;
}
/* Exact equality is checked first. Only constants which have no object
 * ownership or geometry dependency can ride on the representative. */
static inline bool runtime_instance_finish_field(const char *key, json_object *row) {
    const char *basic[] = {"object_id", "material_id", "surface_graph", "object_color",
                           "roughness", "reflectivity"};
    for (size_t i = 0; i < sizeof(basic)/sizeof(*basic); ++i)
        if (!strcmp(key, basic[i])) return true;
    json_object *thin = json_object_object_get(row, "glass_thin_walled");
    if (!json_object_is_type(thin, json_type_boolean) || !json_object_get_boolean(thin))
        return false;
    const char *glass[] = {"alpha", "glass_transport_override", "glass_transmission",
                           "glass_thin_walled", "glass_ior", "glass_absorption_distance",
                           "glass_interface_tint", "glass_absorption_color"};
    for (size_t i = 0; i < sizeof(glass)/sizeof(*glass); ++i)
        if (!strcmp(key, glass[i])) return true;
    return false;
}
static inline bool runtime_instance_compact_materials(json_object *root) {
    json_object *objects=json_object_object_get(root,"objects");
    if(!json_object_is_type(objects,json_type_array))return false;
    bool any=false;
    for(size_t i=0;i<json_object_array_length(objects);++i)
        if(runtime_instance_material_owner(json_object_array_get_idx(objects,i))){any=true;break;}
    if(!any)return true;
    json_object *ray=json_object_object_get(json_object_object_get(root,"extensions"),"ray_tracing");
    json_object *authoring=json_object_object_get(ray,"authoring");
    json_object *rows=json_object_object_get(authoring,"object_materials");
    json_object *index=runtime_instance_index(objects),*finishes=runtime_instance_index(rows);
    bool ok=index && finishes;
    for(size_t i=0;ok && i<json_object_array_length(objects);++i){
        json_object *obj=json_object_array_get_idx(objects,i);
        const char *owner=runtime_instance_material_owner(obj);
        if(!owner)continue;
        json_object *peer=json_object_object_get(index,owner);
        const char *id=json_object_get_string(json_object_object_get(obj,"object_id"));
        const char *kind=json_object_get_string(json_object_object_get(obj,"object_type"));
        json_object *row=id?json_object_object_get(finishes,id):NULL;
        const char *material_keys[]={"geometry_ref","object_type","material_ref","flags","procedural_solid_material_ref","procedural_surface_ref"};
        ok=id && kind && !strcmp(kind,"mesh_asset_instance") && peer && !runtime_instance_material_owner(peer) &&
           runtime_instance_same_finish(row,json_object_object_get(finishes,owner));
        for(size_t k=0;ok && k<sizeof(material_keys)/sizeof(*material_keys);++k)
            ok=json_object_equal(json_object_object_get(obj,material_keys[k]),json_object_object_get(peer,material_keys[k]));
        if(ok && (json_object_object_get(obj,"procedural_solid_material_ref") || json_object_object_get(obj,"procedural_surface_ref")))ok=false;
        if(row && ok) {
            json_object *graph=json_object_object_get(row,"surface_graph");
            const char *cap=json_object_get_string(json_object_object_get(graph,"required_capability"));
            if(graph && (!cap || strcmp(cap,"optic.surface_graph_v1")))ok=false;
            json_object_object_foreach(row,key,value){
                (void)value;
                if (!runtime_instance_finish_field(key, row)) ok=false;
            }
            json_object *nodes=json_object_object_get(json_object_object_get(row,"surface_graph"),"nodes");
            if(graph && !json_object_is_type(nodes,json_type_array))ok=false;
            for(size_t k=0;ok && nodes && k<json_object_array_length(nodes);++k){
                const char *type=json_object_get_string(json_object_object_get(json_object_array_get_idx(nodes,k),"kind"));
                ok=type && (!strcmp(type,"color") || !strcmp(type,"scalar") || !strcmp(type,"multiply") ||
                            !strcmp(type,"coordinate") || !strcmp(type,"noise3d") || !strcmp(type,"triplanar_checker") || !strcmp(type,"mix") || !strcmp(type,"roughness_mix"));
            }
        }
    }
    if(ok) {
        for(size_t i=rows?json_object_array_length(rows):0;i-->0;){
            const char *id=json_object_get_string(json_object_object_get(json_object_array_get_idx(rows,i),"object_id"));
            if(id && runtime_instance_material_owner(json_object_object_get(index,id)))json_object_array_del_idx(rows,i,1);
        }
        for(size_t i=json_object_array_length(objects);i-->0;)
            if(runtime_instance_material_owner(json_object_array_get_idx(objects,i)))json_object_array_del_idx(objects,i,1);
    }
    json_object_put(index);json_object_put(finishes);
    return ok;
}
