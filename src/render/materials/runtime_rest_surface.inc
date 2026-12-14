/* Saved local positions use the same vertex order as the baked mesh. The
 * corresponding world-space field is frozen at the original translation. */
typedef struct {
    Vec3 *vertices;
    double *cut;
    double threshold[OPTIC_MAX_FINISHES-1];
    size_t count;
    double origin[3];
    char object[64];
} RestSurface;

static bool rest_prepare(RestSurface *r,json_object *o,const char *id) {
    json_object *data=field(field(field(o,"extensions"),"ray_tracing"),"rest_surface_v1");
    if (!data) return true;
    json_object *points=field(data,"positions");
    if (!token(o,"object_type","mesh_asset_instance") ||
        !json_object_is_type(points,json_type_array) ||
        !vector(data,"origin_m",r->origin,3)) return false;
    r->count=json_object_array_length(points);
    if (!r->count || r->count>2000000 || strlen(id)>=sizeof(r->object)) return false;
    strcpy(r->object,id);
    json_object *cuts=field(data,"cut_m"), *coats=field(data,"coat_depths_m");
    if (cuts || coats) {
        if (!json_object_is_type(cuts,json_type_array) || json_object_array_length(cuts)!=r->count ||
            !json_object_is_type(coats,json_type_array) ||
            json_object_array_length(coats)!=OPTIC_MAX_FINISHES-1) return false;
        double previous=0;
        for (int k=OPTIC_MAX_FINISHES-2;k>=0;--k) {
            double depth;
            if (!number(json_object_array_get_idx(coats,k),&depth) || depth<0) return false;
            if (depth==0) continue;
            if (depth<=previous || depth-previous>1.00000001) return false;
            r->threshold[k]=previous=depth;
        }
        if (!previous) return false;
    }
    /* Keep both buffers under the rest mesh's single allocation lifetime. */
    r->vertices=calloc(r->count,sizeof(Vec3)+(cuts?sizeof(double):0));
    if (!r->vertices) return false;
    if (cuts) r->cut=(double *)(r->vertices+r->count);
    for (size_t i=0;i<r->count;++i) {
        json_object *p=json_object_array_get_idx(points,i);
        double xyz[3];
        if (cuts && (!number(json_object_array_get_idx(cuts,i),&r->cut[i]) ||
                     r->cut[i]<0 || r->cut[i]>OPTIC_MAX_FINISHES)) return false;
        if (!json_object_is_type(p,json_type_array) || json_object_array_length(p)!=3) return false;
        for (int k=0;k<3;++k)
            if (!number(json_object_array_get_idx(p,k),&xyz[k])) return false;
        r->vertices[i]=vec3(xyz[0],xyz[1],xyz[2]);
    }
    return true;
}

static bool rest_resolve(const RestSurface *r,const HitInfo3D *hit,
                         const RayTracingRuntimeMeshAssetInstance *placed,double p[3],double *cut) {
    const RayTracingRuntimeMeshAssetSet *set=ray_tracing_runtime_mesh_assets_last();
    if (!set || hit->localTriangleIndex<0) return false;
    if (!placed) {
        const RayTracingRuntimeMeshAssetInstance *items=ray_tracing_mesh_instances(set);
        for (int k=0;k<set->instance_count;++k)
            if (!strcmp(items[k].object_id,r->object)) { placed=&items[k]; break; }
    }
    if (!placed || placed->asset_index<0 || placed->asset_index>=set->asset_count) return false;
    const CoreMeshAssetRuntimeDocument *mesh=&set->assets[placed->asset_index].document;
    if (mesh->vertex_count!=r->count || (size_t)hit->localTriangleIndex>=mesh->triangle_count)
        return false;
    const CoreMeshAssetRuntimeTriangle *t=&mesh->triangles[hit->localTriangleIndex];
    if (t->a>=r->count || t->b>=r->count || t->c>=r->count) return false;
    Vec3 v=vec3_add(vec3_scale(r->vertices[t->a],hit->baryU),
        vec3_add(vec3_scale(r->vertices[t->b],hit->baryV),vec3_scale(r->vertices[t->c],hit->baryW)));
    if (r->cut) *cut=r->cut[t->a]*hit->baryU+r->cut[t->b]*hit->baryV+r->cut[t->c]*hit->baryW;
    p[0]=v.x; p[1]=v.y; p[2]=v.z;
    return true;
}
