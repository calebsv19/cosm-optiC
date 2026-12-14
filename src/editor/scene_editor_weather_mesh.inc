/* A transient viewport overlay. Never change the document or runtime asset set. */
static CoreMeshPreviewLodMesh weather_lod;
static double *weather_cuts,weather_depths[6];
const double *SceneEditorWeatherCuts(const CoreMeshPreviewLodMesh *mesh,const double **depths) {
    *depths=mesh==&weather_lod && weather_cuts ? weather_depths : NULL;
    return *depths ? weather_cuts : NULL;
}
static CoreObjectVec3 *weather_normals,*weather_rest;
const CoreObjectVec3 *SceneEditorWeatherRest(const CoreMeshPreviewLodMesh *mesh) {
    return mesh==&weather_lod ? weather_rest : NULL;
}
static CoreMeshAssetBounds3 weather_bounds;
static int weather_asset = -1;

static uint64_t weather_generation;
uint64_t SceneEditorWeatherGeneration(void) { return weather_generation; }

void SceneEditorWeatherRevert(void) {
    if (weather_asset>=0) ++weather_generation;
    free(weather_lod.vertices);
    free(weather_lod.indices);
    free(weather_normals);
    free(weather_rest);
    free(weather_cuts);
    weather_cuts=NULL;
    weather_rest=NULL;
    weather_normals=NULL;
    weather_lod=(CoreMeshPreviewLodMesh){0};
    weather_asset=-1;
}

bool SceneEditorWeatherInstall(const char *path,const char *id) {
    const RayTracingRuntimeMeshAssetInstance *inst=SceneEditorMeshPreviewStoreGetInstance(0);
    if (!inst || SceneEditorMeshPreviewStoreInstanceCount()!=1 || strcmp(inst->object_id,id) ||
        !SceneEditorMeshPreviewStoreIsValid(inst->asset_index)) return false;
    FILE *fp=fopen(path,"rb");
    if (!fp) return false;
    uint32_t n[2];
    double *cuts=NULL,depths[6]={0};
    CoreObjectVec3 *v=NULL,*norm=NULL,*rest=NULL;
    uint32_t *idx=NULL;
    _Static_assert(sizeof(CoreObjectVec3)==3*sizeof(double),"packed xyz required");
    bool ok=fread(n,sizeof(n),1,fp)==1 && n[0] && n[1] && n[0]<=3000000 && n[1]<=1000000;
    if (ok) {
        v=malloc(n[0]*sizeof(*v));
        norm=malloc(n[0]*sizeof(*norm));
        rest=malloc(n[0]*sizeof(*rest));
        idx=malloc(n[1]*3*sizeof(*idx));
        ok=v && norm && rest && idx && fread(v,sizeof(*v),n[0],fp)==n[0] &&
           fread(norm,sizeof(*norm),n[0],fp)==n[0] &&
           fread(rest,sizeof(*rest),n[0],fp)==n[0] &&
           fread(idx,sizeof(*idx),n[1]*3,fp)==n[1]*3;
        int marker=ok ? fgetc(fp) : EOF;
        if (marker!=EOF) {
            cuts=malloc(n[0]*sizeof(*cuts));
            ok=marker=='C' && fgetc(fp)=='U' && fgetc(fp)=='T' && fgetc(fp)=='1' &&
                cuts && fread(depths,sizeof(depths),1,fp)==1 &&
                fread(cuts,sizeof(*cuts),n[0],fp)==n[0] && fgetc(fp)==EOF;
            for (int k=0;ok && k<6;k++) ok=isfinite(depths[k]) && depths[k]>=0;
        }
        ok=ok && !ferror(fp);
    }
    fclose(fp);
    CoreMeshAssetBounds3 bounds={0};
    for (size_t i=0;ok && i<n[1]*3;i++) ok=idx[i]<n[0];
    for (size_t i=0;ok && i<n[0];i++) {
        if (!i) bounds.min=bounds.max=v[i];
        ok=(!cuts || (isfinite(cuts[i]) && cuts[i]>=0)) && isfinite(v[i].x)&&isfinite(v[i].y)&&isfinite(v[i].z)&&
            isfinite(rest[i].x)&&isfinite(rest[i].y)&&isfinite(rest[i].z)&&
            isfinite(norm[i].x)&&isfinite(norm[i].y)&&isfinite(norm[i].z);
        bounds.min=(CoreObjectVec3){fmin(bounds.min.x,v[i].x),fmin(bounds.min.y,v[i].y),fmin(bounds.min.z,v[i].z)};
        bounds.max=(CoreObjectVec3){fmax(bounds.max.x,v[i].x),fmax(bounds.max.y,v[i].y),fmax(bounds.max.z,v[i].z)};
    }
    if (!ok) {free(v);free(norm);free(rest);free(cuts);free(idx);return false;}
    SceneEditorWeatherRevert();
    ++weather_generation;
    weather_asset=inst->asset_index;
    weather_bounds=bounds;
    weather_normals=norm;
    weather_rest=rest;
    weather_cuts=cuts;
    memcpy(weather_depths,depths,sizeof(depths));
    weather_lod=(CoreMeshPreviewLodMesh){.vertices=v,.indices=idx,.vertex_count=n[0],
        .triangle_count=n[1],.source_vertex_count=n[0],.source_triangle_count=n[1]};
    return true;
}
