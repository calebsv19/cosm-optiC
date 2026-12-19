/* Physical stock uses the original UVs and a private level-zero height mask.
 * Shared vertices take the smallest incident cut, pinning discontinuous seams. */
typedef struct ExposureEdge { int lo,hi,sign; } ExposureEdge;
static int exposure_order(const void *a,const void *b) {
    const ExposureEdge *x=a,*y=b;
    return x->lo!=y->lo ? x->lo-y->lo : x->hi-y->hi;
}
static bool exposure_mesh(const ExposureChart *chart,json_object *mesh,json_object *sampling,
                          json_object *stock,int n,double *depth) {
    json_object *corners=document_member(document_member(mesh,"surface_attributes"),"corners"),*faces=document_member(mesh,"triangles");
    json_object *image=document_member(document_member(sampling,"channels"),"height");
    const char *file=json_object_get_string(document_member(image,"path"));
    const char *sha=json_object_get_string(document_member(image,"sha256"));
    char path[PATH_MAX];
    struct stat info;
    double limit=.001*stock_number(document_member(stock,"exposure_depth_mm"));
    if (!chart ||
        !file || !resource_path(chart->index,file,path,sizeof path) || stat(path,&info) ||
        !S_ISREG(info.st_mode) || info.st_size>16*1024*1024 || !(limit>=.000001 && limit<=.004) ||
        !json_object_is_type(faces,json_type_array) || !json_object_is_type(corners,json_type_array))
        return false;
    size_t count=json_object_array_length(faces);
    if (!count || count>64000 || count%2 || json_object_array_length(corners)!=3*count) return false;
    CoreAuthoredSurfacePyramid pyramid={0};
    if(!RuntimeSurfaceExposureDecode(path,sha,&pyramid))return false;
    bool ok=false;
    ExposureEdge *edges=calloc(3*count,sizeof *edges);
    if(!edges)goto done;
    for(int i=0;i<n;i++)depth[i]=INFINITY;
    for(size_t i=0;i<count;i++) {
        TraceFace face;
        if(!trace_indices(json_object_array_get_idx(faces,i),&face,n))goto done;
        for(int j=0;j<3;j++) {
            int a=face.v[j],b=face.v[(j+1)%3];
            if(a==b)goto done;
            edges[3*i+j]=a<b?(ExposureEdge){a,b,1}:(ExposureEdge){b,a,-1};
            double p[2],zero[2]={0},sample[8]={0};
            if(!exposure_uv(chart,corners,3*i+j,p))goto done;
            if(p[0]>chart->lo[0] && p[0]<chart->hi[0] && p[1]>chart->lo[1] && p[1]<chart->hi[1] &&
               !core_authored_surface_pyramid_sample(&pyramid,p,zero,zero,sample,NULL))goto done;
            depth[a]=fmin(depth[a],limit*fmin(1,fmax(0,sample[0])));
        }
    }
    qsort(edges,count*3,sizeof *edges,exposure_order);
    for(size_t i=0;i<3*count;i+=2)
        if(exposure_order(edges+i,edges+i+1) || edges[i].sign==edges[i+1].sign ||
           (i && !exposure_order(edges+i,edges+i-1)))goto done;
    for(int i=0;i<n;i++)if(!isfinite(depth[i]))goto done;
    ok=true;
done:
    free(edges);
    core_authored_surface_pyramid_free(&pyramid);
    return ok;
}
