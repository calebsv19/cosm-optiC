/* A retained print from a circular foot resting on horizontal stock.
 * Keep evidence (source id and measured local radius) when the source moves. */
static bool print_transform(json_object *o,Vec3 *pos){
    json_object *tr=document_member(o,"transform");
    *pos=trace_vec(document_member(tr,"position"));
    Vec3 r=trace_vec(document_member(tr,"rotation")),s=trace_vec(document_member(tr,"scale"));
    return vec3_length(r)<1e-7 && vec3_length(vec3_sub(s,vec3(1,1,1)))<1e-7 && isfinite(vec3_length(*pos));
}
static bool print_fit(json_object *o,json_object *src,double x[3],double *radius){
    Vec3 a,b;
    if(!print_transform(o,&a)||!print_transform(src,&b))return false;
    json_object *line=document_member(document_member(src,"extensions"),"line_drawing");
    json_object *box=document_member(document_member(document_member(o,"extensions"),"line_drawing"),"local_bounds");
    Vec3 lo=trace_vec(document_member(box,"min")),hi=trace_vec(document_member(box,"max"));
    const char *path=json_object_get_string(document_member(line,"runtime_mesh_path"));
    char resolved[PATH_MAX];
    struct stat st;
    if(!path || strncmp(path,"assets/",7) || !resource_path(0,path,resolved,sizeof resolved) ||
       stat(resolved,&st)|| !S_ISREG(st.st_mode) || st.st_size>32*1024*1024)return false;
    json_object *asset=json_object_from_file(resolved);
    json_object *verts=document_member(document_member(asset,"mesh"),"vertices");
    bool ok=false;
    if(!json_object_is_type(verts,json_type_array))goto done;
    size_t n=json_object_array_length(verts);
    if(n<12 || n>32000)goto done;
    double z=INFINITY,r=0;
    for(size_t i=0;i<n;i++){
        Vec3 p=trace_vec(json_object_array_get_idx(verts,i));
        if(!isfinite(vec3_length(p)))goto done;
        z=fmin(z,p.z);
    }
    if(!(fabs(b.z+z-a.z-hi.z)<=.00025))goto done;
    for(size_t i=0;i<n;i++){
        Vec3 p=trace_vec(json_object_array_get_idx(verts,i));
        if(p.z<=z+.0001)r=fmax(r,hypot(p.x,p.y));
    }
    unsigned sectors=0;
    for(size_t i=0;i<n;i++){
        Vec3 p=trace_vec(json_object_array_get_idx(verts,i));
        if(p.z<=z+.0001 && hypot(p.x,p.y)>.96*r)
            sectors|=1u<<((unsigned)((atan2(p.y,p.x)+M_PI)*8/M_PI)%16);
    }
    x[0]=b.x-a.x;x[1]=b.y-a.y;x[2]=hi.z;*radius=r;
    ok=sectors==65535 && r>.001 && r<1 && x[0]-r>=lo.x && x[0]+r<=hi.x &&
       x[1]-r>=lo.y && x[1]+r<=hi.y;
done:
    if(asset)json_object_put(asset);
    return ok;
}
bool SceneEditorDocumentContactPrint(int index,int source,unsigned long long revision,char *diag,size_t size){
    if(index==source || !material_guard(index,revision,diag,size))return false;
    json_object *o=document_object_for_scene_index(index,diag,size);
    json_object *src=document_object_for_scene_index(source,diag,size);
    json_object *sampling=resource_sampling(index);
    double x[3],radius;
    if(!src || !o || !document_member(sampling,"finish_fibres_v1") ||
       !document_member(sampling,"history_v1") || !print_fit(o,src,x,&radius)){
        document_diag(diag,size,"Use a mapped finish and a seated round foot on flat level stock, unit scale");return false;
    }
    json_object *copy=material_clone(sampling),*h=document_member(copy,"history_v1");
    if(document_member(h,"trace_radius") &&
       (json_object_get_double(document_member(h,"trace_load")) || json_object_get_double(document_member(h,"moisture")))){
        json_object_put(copy);document_diag(diag,size,"Store the current stroke first");return false;
    }
    const char *keys[]={"from_x","from_y","from_z","to_x","to_y","to_z"};
    for(int i=0;i<6;i++)json_object_object_add(h,keys[i],json_object_new_double(x[i%3]));
    json_object_object_add(h,"contact_source",json_object_get(document_member(src,"object_id")));
    json_object_object_add(h,"trace_radius",json_object_new_double(radius));
    json_object_object_add(h,"trace_load",json_object_new_double(.23));
    json_object_object_add(h,"moisture",json_object_new_double(.78));
    json_object_object_add(h,"cut_mm",json_object_new_double(0));
    bool ok=SceneEditorDocumentSetSurfaceSampling(index,json_object_to_json_string(copy),revision,diag,size);
    json_object_put(copy);return ok;
}
