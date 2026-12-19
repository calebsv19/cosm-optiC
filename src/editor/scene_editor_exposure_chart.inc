/* Refine intersecting faces and their shared edges in the same UV space
 * used by the filtered optical layer. The chart borrows the source UV id. */
typedef struct ExposureChart {
    int index;
    CoreAuthoredSurfaceMapping map;
    const char *id;
    double tiles[2],lo[2],hi[2];
} ExposureChart;
static bool exposure_chart(ExposureChart *c,int index,json_object *mesh,json_object *sampling) {
    CoreAuthoredSurfaceMapping map;
    json_object *attr=document_member(mesh,"surface_attributes");
    const char *id=json_object_get_string(document_member(attr,"uv_set_id"));
    if(!id || !RuntimeSurfaceMappingDefinition(index,&map) || map.version!=3)return false;
    *c=(ExposureChart){.index=index,.map=map,.id=id};
    json_object *period=document_member(sampling,"period_tiles");
    json_object *bounds=document_member(finish_record(sampling),"uv_rect");
    if (!json_object_is_type(period,json_type_array) || json_object_array_length(period)!=2 ||
        (bounds && (!json_object_is_type(bounds,json_type_array) || json_object_array_length(bounds)!=4))) return false;
    for(int i=0;i<2;i++) {
        c->tiles[i]=stock_number(json_object_array_get_idx(period,i));
        c->lo[i]=bounds?stock_number(json_object_array_get_idx(bounds,i)):-INFINITY;
        c->hi[i]=bounds?stock_number(json_object_array_get_idx(bounds,i+2)):INFINITY;
        if(!(c->tiles[i]>=1 && c->tiles[i]<=32 && c->lo[i]<c->hi[i]))return false;
    }
    return true;
}
static bool exposure_uv(const ExposureChart *c,json_object *corners,size_t k,double p[2]) {
    json_object *uv=document_member(json_object_array_get_idx(corners,k),"uv");
    if(!json_object_is_type(uv,json_type_array)||json_object_array_length(uv)!=2)return false;
    double v[]={stock_number(json_object_array_get_idx(uv,0)),stock_number(json_object_array_get_idx(uv,1))};
    CoreAuthoredSurfaceCoordinates q;
    if(!core_authored_surface_uv_coordinates(&c->map,c->id,v,&q))return false;
    for(int i=0;i<2;i++)p[i]=q.uv_tiles[i]/c->tiles[i];
    return isfinite(p[0]) && isfinite(p[1]);
}
static bool exposure_overlap(const ExposureChart *c,json_object *corners,int face) {
    double p[3][2];
    for(int i=0;i<3;i++)if(!exposure_uv(c,corners,3*face+i,p[i]))return false;
    for(int i=0;i<2;i++)
        if(fmax(p[0][i],fmax(p[1][i],p[2][i]))<=c->lo[i] ||
           fmin(p[0][i],fmin(p[1][i],p[2][i]))>=c->hi[i])return false;
    return true;
}
