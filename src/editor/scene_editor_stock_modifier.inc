#include "render/runtime_stock_contact.h"
static bool resource_path(int index,const char* path,char* out,size_t capacity);
static bool resource_directory(const char* path);
static double stock_number(json_object *v){
    return json_object_is_type(v,json_type_double)||json_object_is_type(v,json_type_int)?json_object_get_double(v):NAN;
}
#include "scene_editor_trace_mesh.inc"
static bool stock_faces(json_object *mesh,Vec3 *p,Vec3 *q,size_t n,bool detach_corners){
    json_object *faces=document_member(mesh,"triangles");
    json_object *corners=document_member(document_member(mesh,"surface_attributes"),"corners");
    if(!json_object_is_type(faces,json_type_array)||!json_object_is_type(corners,json_type_array))return false;
    size_t count=json_object_array_length(faces);
    if(!count || count>64000 || json_object_array_length(corners)!=3*count)return false;
    const char *keys[]={"a","b","c"};
    for(size_t i=0;i<count;i++){
        json_object *face=json_object_array_get_idx(faces,i);
        int v[3];
        for(int j=0;j<3;j++){
            json_object *id=document_member(face,keys[j]);
            if(!json_object_is_type(id,json_type_int))return false;
            v[j]=json_object_get_int(id);
            if(v[j]<0 || (size_t)v[j]>=n)return false;
        }
        Vec3 a=vec3_cross(vec3_sub(p[v[1]],p[v[0]]),vec3_sub(p[v[2]],p[v[0]]));
        Vec3 b=vec3_cross(vec3_sub(q[v[1]],q[v[0]]),vec3_sub(q[v[2]],q[v[0]]));
        if(!(vec3_dot(a,b)>.4*vec3_dot(a,a)))return false;
        if(vec3_length(vec3_sub(a,b))<1e-16)continue;
        /* Subdivision shares corner objects between children. Rotate only
         * this face's frame, preserving all untouched incident faces. */
        if(detach_corners)for(int j=0;j<3;j++){
            size_t slot=3*i+j;
            json_object *copy=material_clone(json_object_array_get_idx(corners,slot));
            if(!copy)return false;
            if(json_object_array_put_idx(corners,slot,copy)){
                json_object_put(copy);
                return false;
            }
        }
        a=vec3_normalize(a);b=vec3_normalize(b);
        Vec3 w=vec3_cross(a,b);
        for(int j=0;j<3;j++)for(int k=0;k<2;k++){
            json_object *t=document_member(json_object_array_get_idx(corners,3*i+j),k?"tangent":"normal");
            Vec3 z=vec3(stock_number(document_member(t,"x")),stock_number(document_member(t,"y")),stock_number(document_member(t,"z")));
            Vec3 d=vec3_cross(w,z);
            z=vec3_add(z,vec3_add(d,vec3_scale(vec3_cross(w,d),1./(1.+vec3_dot(a,b)))));
            if(!isfinite(vec3_length(z)))return false;
            json_object_object_add(t,"x",json_object_new_double(z.x));
            json_object_object_add(t,"y",json_object_new_double(z.y));
            json_object_object_add(t,"z",json_object_new_double(z.z));
        }
    }
    return true;
}
/* Derive only from the pinned original, including after undo or reopening. */
#include "scene_editor_exposure_mesh.inc"
/* Refinement appends children in split order. Repack faces and their
 * per-corner attributes together so every original material span stays contiguous. */
static bool stock_groups(json_object *groups,json_object *mesh){
    if(!json_object_is_type(groups,json_type_array))return false;
    size_t count=json_object_array_length(groups);
    if(!count || count>256)return false;
    json_object *faces=document_member(mesh,"triangles");
    json_object *attr=document_member(mesh,"surface_attributes");
    json_object *corners=document_member(attr,"corners");
    size_t n=json_object_array_length(faces);
    json_object *sorted=json_object_new_array(),*uv=json_object_new_array();
    bool ok=false;
    if(!sorted || !uv)goto done;
    for(size_t g=0;g<count;g++){
        json_object *group=json_object_array_get_idx(groups,g);
        json_object *id=document_member(group,"group_id"),*span=document_member(group,"triangle_span");
        if(!json_object_is_type(span,json_type_object)||!json_object_is_type(id,json_type_string))goto done;
        for(size_t j=0;j<g;j++)if(json_object_equal(id,document_member(json_object_array_get_idx(groups,j),"group_id")))goto done;
        size_t start=json_object_array_length(sorted);
        for(size_t i=0;i<n;i++){
            json_object *face=json_object_array_get_idx(faces,i);
            if(!json_object_equal(id,document_member(face,"surface_group_id")))continue;
            json_object_array_add(sorted,json_object_get(face));
            for(int k=0;k<3;k++)json_object_array_add(uv,json_object_get(json_object_array_get_idx(corners,3*i+k)));
        }
        size_t length=json_object_array_length(sorted)-start;
        if(!length)goto done;
        json_object_object_add(span,"start",json_object_new_int((int)start));
        json_object_object_add(span,"count",json_object_new_int((int)length));
    }
    if(json_object_array_length(sorted)!=n || json_object_array_length(uv)!=3*n)goto done;
    json_object_object_add(mesh,"triangles",json_object_get(sorted));
    json_object_object_add(attr,"corners",json_object_get(uv));
    ok=true;
done:
    if(sorted)json_object_put(sorted);
    if(uv)json_object_put(uv);
    return ok;
}
static bool stock_modify(int index,json_object *object,json_object *sampling,char created[PATH_MAX]){
    json_object *h=document_member(sampling,"history_v1");
    json_object *old=document_member(material_ray(object,false),"surface_sampling");
    json_object *prior=document_member(old,"history_v1");
    TraceLog log={0};
    if(h && !trace_read(h,&log))return false;
    if ((document_member(sampling,"exposure_mask") || document_member(finish_record(sampling),"uv_rect")) &&
        document_member(h,"loss_mm"))return false;
    json_object *stock=document_member(sampling,"exposure_stock_v1");
    json_object *previous=document_member(old,"exposure_stock_v1");
    bool restore=previous && !stock;
    bool interior=stock && (document_member(sampling,"interior_v1") || document_member(sampling,"interior_graph"));
    json_object *history=h;
    if(stock || restore) {
        if(document_member(h,"loss_mm") || document_member(prior,"loss_mm"))return false;
        h=stock?stock:previous;
        prior=NULL;
        for(unsigned i=0;i<log.count;i++)if(!interior && log.items[i].cut>0)return false;
        if(!document_member(h,"loss_mm") || (stock && !document_member(sampling,"exposure_mask")))return false;
        if(previous && stock && (!json_object_equal(document_member(previous,"stock_path"),document_member(stock,"stock_path")) ||
           !json_object_equal(document_member(previous,"stock_sha256"),document_member(stock,"stock_sha256"))))return false;
    }
    bool cut=false;
    for(unsigned i=0;i<log.count;i++)cut|=log.items[i].cut*log.items[i].load>0;
    if(!document_member(h,"loss_mm"))return !cut && !document_member(prior,"loss_mm");
    json_object *line=document_member(document_member(object,"extensions"),"line_drawing");
    json_object *ref=document_member(object,"geometry_ref");
    const char *source=json_object_get_string(document_member(h,"stock_path"));
    const char *sha=json_object_get_string(document_member(h,"stock_sha256"));
    char path[PATH_MAX],digest[65],root[PATH_MAX],dir[PATH_MAX],tmp[PATH_MAX],dst[PATH_MAX];
    struct stat st;
    if(!line || !ref || !source || strncmp(source,"assets/",7) || !sha ||
       !resource_path(0,source,path,sizeof path) || stat(path,&st) || !S_ISREG(st.st_mode) || st.st_size>32*1024*1024 ||
       !ray_tracing_sha256_file(path,digest) || strcmp(sha,digest))return false;
    const char *current=json_object_get_string(document_member(line,"runtime_mesh_path"));
    const char *pinned=json_object_get_string(document_member(line,"wear_source_sha256"));
    if(!current || (pinned ? strcmp(pinned,sha) : strcmp(current,source)))return false;
    /* Color, coat and texture priority edits do not require re-tessellation. */
    if(stock && previous && pinned && json_object_equal(previous,stock) &&
       interior==(document_member(old,"interior_v1") || document_member(old,"interior_graph")) &&
       (!interior || json_object_equal(history,document_member(stock,"baked_history"))) &&
       json_object_equal(document_member(stock,"chart"),document_member(material_ray(object,false),"surface_mapping")) &&
       json_object_equal(document_member(stock,"period"),document_member(sampling,"period_tiles")) &&
       json_object_equal(document_member(stock,"image"),document_member(document_member(sampling,"channels"),"height")) &&
       json_object_equal(document_member(stock,"bounds"),document_member(finish_record(sampling),"uv_rect")))return true;
    if(restore) {
        json_object *source_asset=json_object_from_file(path);
        json_object *mesh=document_member(source_asset,"mesh");
        json_object *id=document_member(source_asset,"asset_id");
        json_object *vertices=document_member(mesh,"vertices"),*faces=document_member(mesh,"triangles");
        if(!id || !json_object_is_type(vertices,json_type_array) || !json_object_is_type(faces,json_type_array)){
            if(source_asset)json_object_put(source_asset);
            return false;
        }
        json_object_object_add(line,"runtime_mesh_path",json_object_new_string(source));
        json_object_object_add(line,"mesh_asset_id",json_object_get(id));
        json_object_object_add(ref,"id",json_object_get(id));
        json_object_object_add(line,"runtime_vertex_count",json_object_new_int((int)json_object_array_length(vertices)));
        json_object_object_add(line,"runtime_triangle_count",json_object_new_int((int)json_object_array_length(faces)));
        json_object_object_del(line,"wear_source_sha256");
        json_object_put(source_asset);
        return true;
    }
    if(!stock && pinned && !log.count && !document_member(prior,"trace_radius")){
        const char *keys[]={"stock_min","stock_max","stock_sha256","stock_path","loss_mm",
                            "edge_radius_m","abrade","pressure","contact_center","contact_width"};
        bool same=json_object_equal(document_member(finish_record(old),"seed"),
                                    document_member(finish_record(sampling),"seed"));
        for(size_t i=0;same && i<sizeof keys/sizeof keys[0];i++)
            same=json_object_equal(document_member(prior,keys[i]),document_member(h,keys[i]));
        if(same)return true;
    }
    json_object_object_add(line,"wear_source_sha256",json_object_new_string(sha));
    StockContact b={.radius=stock_number(document_member(h,"edge_radius_m")),
        .center=stock_number(document_member(h,"contact_center")),.width=stock_number(document_member(h,"contact_width")),
        .pressure=stock_number(document_member(h,"pressure")),
        .seed=(unsigned)json_object_get_int(document_member(finish_record(sampling),"seed"))};
    double loss=stock_number(document_member(h,"loss_mm"))*.001;
    double use=stock_number(document_member(h,"abrade"));
    if(stock && (loss!=0 || use!=0))return false;
    if(!(loss>=0 && loss<=.004 && use>=0 && use<=1 && b.width>=.01 && b.width<=1 && b.center>=0 && b.center<=1 && b.pressure>=0 && b.pressure<=1 && b.radius>0 && b.radius<=.1))return false;
    json_object *asset=json_object_from_file(path);
    json_object *mesh=document_member(asset,"mesh"),*vertices=document_member(mesh,"vertices");
    bool ok=false;double *depth=NULL;Vec3 *p=NULL,*q=NULL;int (*parents)[2]=NULL;
    if(!json_object_is_type(vertices,json_type_array))goto done;
    size_t n=json_object_array_length(vertices);
    if(!n || n>32000 || (!pinned && n!=(size_t)json_object_get_int(document_member(line,"runtime_vertex_count"))))goto done;
    size_t original=n;
    ExposureChart chart;
    if(stock && !exposure_chart(&chart,index,mesh,sampling))goto done;
    if(cut || stock){
        parents=calloc(32000,sizeof *parents);
        if(!parents || !trace_refine(mesh,stock?&chart:NULL,&log,stock?14:4,parents))goto done;
    }
    n=json_object_array_length(vertices);
    const char *keys[]={"x","y","z"};
    for(int j=0;j<3;j++){
        json_object *lo=document_member(h,"stock_min"),*hi=document_member(h,"stock_max");
        if(!json_object_is_type(lo,json_type_array)||!json_object_is_type(hi,json_type_array))goto done;
        b.lo[j]=stock_number(json_object_array_get_idx(lo,j));
        b.hi[j]=stock_number(json_object_array_get_idx(hi,j));
        json_object *bounds=document_member(line,"local_bounds");
        if(!(fabs(b.lo[j]-stock_number(document_member(document_member(bounds,"min"),keys[j])))<1e-6 &&
             fabs(b.hi[j]-stock_number(document_member(document_member(bounds,"max"),keys[j])))<1e-6))goto done;
        if(!(b.hi[j]-b.lo[j]>fmax(.0001,loss*16)))goto done;
    }
    p=calloc(n,sizeof *p);q=calloc(n,sizeof *q);
    if(!p||!q)goto done;
    for(size_t i=0;i<n;i++){
        json_object *v=json_object_array_get_idx(vertices,i);
        double x[3],pull[3];
        for(int j=0;j<3;j++){
            x[j]=stock_number(document_member(v,keys[j]));
            if(!(x[j]>=b.lo[j]-.00001 && x[j]<=b.hi[j]+.00001))goto done;
        }
        p[i]=vec3(x[0],x[1],x[2]);
        if(i>=original){
            /* Preserve the old worn profile exactly under subdivision. */
            q[i]=vec3_scale(vec3_add(q[parents[i][0]],q[parents[i][1]]),.5);
            json_object_array_put_idx(vertices,i,trace_point(q[i]));
            continue;
        }
        double d=loss*use*stock_exposure(&b,x,pull);
        for(int j=0;j<3;j++){
            x[j]+=d*pull[j];
            if(!isfinite(x[j]))goto done;
            json_object_object_add(v,keys[j],json_object_new_double(x[j]));
        }
        q[i]=vec3(x[0],x[1],x[2]);
    }
    if(stock) {
        depth=calloc(n,sizeof *depth);
        if(!depth || !exposure_mesh(&chart,mesh,sampling,stock,(int)n,depth))goto done;
        json_object *groups=document_member(asset,"surface_groups");
        if(!stock_groups(groups,mesh))goto done;
    }
    double mask_limit=stock?.001*stock_number(document_member(stock,"exposure_depth_mm")):0;
    if((cut || stock) && !trace_cut(mesh,&log,p,q,(int)n,depth,mask_limit,interior))goto done;
    if(!stock_faces(mesh,p,q,n,stock!=NULL))goto done;
    json_object_object_add(line,"runtime_vertex_count",json_object_new_int((int)n));
    json_object_object_add(line,"runtime_triangle_count",json_object_new_int((int)json_object_array_length(document_member(mesh,"triangles"))));
    const char *body=json_object_to_json_string_ext(asset,JSON_C_TO_STRING_PLAIN);
    if(!body || !ray_tracing_sha256_bytes(body,strlen(body),digest))goto done;
    char id[64],relative[120];
    snprintf(id,sizeof id,"wear_%.40s",digest);
    snprintf(relative,sizeof relative,"assets/derived/%s.runtime.json",id);
    json_object_object_add(asset,"asset_id",json_object_new_string(id));
    if(!document_parent_path(s_document.path,root,sizeof root) ||
       snprintf(dir,sizeof dir,"%s/assets",root)>=(int)sizeof dir || !resource_directory(dir) ||
       snprintf(dir,sizeof dir,"%s/assets/derived",root)>=(int)sizeof dir || !resource_directory(dir) ||
       snprintf(tmp,sizeof tmp,"%s/.stock-XXXXXX",dir)>=(int)sizeof tmp ||
       snprintf(dst,sizeof dst,"%s/%s",root,relative)>=(int)sizeof dst)goto done;
    int fd=mkstemp(tmp);
    if(fd<0)goto done;
    bool wrote=json_object_to_fd(fd,asset,JSON_C_TO_STRING_PLAIN)==0;
    if(close(fd) || !wrote){unlink(tmp);goto done;}
    if(!link(tmp,dst))strcpy(created,dst);
    else {
        char check[65];
        if(errno!=EEXIST || lstat(dst,&st) || !S_ISREG(st.st_mode) || !ray_tracing_sha256_file(tmp,check) ||
           !ray_tracing_sha256_file(dst,digest) || strcmp(check,digest)){unlink(tmp);goto done;}
    }
    unlink(tmp);
    if(stock) {
        if(interior && history)json_object_object_add(stock,"baked_history",material_clone(history));
        else json_object_object_del(stock,"baked_history");
        json_object_object_add(stock,"baked_depth_mm",json_object_get(document_member(stock,"exposure_depth_mm")));
        json_object_object_add(stock,"derived_id",json_object_new_string(id));
        json_object_object_add(stock,"chart",material_clone(document_member(material_ray(object,false),"surface_mapping")));
        json_object_object_add(stock,"period",material_clone(document_member(sampling,"period_tiles")));
        json_object_object_add(stock,"image",material_clone(document_member(document_member(sampling,"channels"),"height")));
        json_object *bounds=document_member(finish_record(sampling),"uv_rect");
        if(bounds)json_object_object_add(stock,"bounds",material_clone(bounds));
        else json_object_object_del(stock,"bounds");
    }
    json_object_object_add(line,"runtime_mesh_path",json_object_new_string(relative));
    json_object_object_add(line,"mesh_asset_id",json_object_new_string(id));
    json_object_object_add(ref,"id",json_object_new_string(id));
    ok=true;
done:
    free(depth);free(parents);free(p);free(q);if(asset)json_object_put(asset);
    return ok;
}
