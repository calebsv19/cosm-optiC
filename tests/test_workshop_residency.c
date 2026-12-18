/* Standalone, linked against headless dependencies instead of the CLI and
 * mapping objects. Exercise the real serialized loader with two live sets. */
#include "../src/render/materials/runtime_surface_mapping.c"
#include <assert.h>
static SurfaceSampling *stage(const char *path, bool expect) {
    assert(RuntimeSurfaceSamplingSetScenePathContext(path));
    json_object *root=json_object_from_file(path);
    assert(root);
    SurfaceSampling *set=calloc(MAX_OBJECTS,sizeof(*set));
    assert(set);
    json_object *objs=field(root,"objects");
    size_t count=json_object_array_length(objs);
    assert(count<=MAX_OBJECTS);
    bool ok=true;
    for (size_t i=0;i<count;i++) {
        json_object *o=json_object_array_get_idx(objs,i);
        if (!sampling_declaration(o)) continue;
        const char *id=json_object_get_string(field(o,"object_id"));
        if (!sampling_read(o,material_row(root,id),&set[i])) {ok=false;break;}
    }
    json_object_put(root);
    RuntimeSurfaceSamplingCacheStats stats;
    RuntimeSurfaceSamplingGetCacheStats(&stats);
    printf("%s ok=%d live=%zu allocated=%zu budget=%zu builds=%llu hits=%llu\n",
           path,ok,stats.live_bytes,stats.bytes,stats.budget_bytes,stats.image_builds,stats.cache_hits);
    fflush(stdout);
    assert(ok==expect && stats.bytes<=stats.budget_bytes);
    return set;
}
static void drop(SurfaceSampling *set) {
    for(int i=0;i<MAX_OBJECTS;++i) sampling_free(&set[i]);
    free(set);
}
int main(int argc,char **argv) {
    assert(argc>=4);
    /* Test the startup policy separately from the small-budget fault injector. */
    if (!strncmp(argv[1], "startup:", 8)) {
        RuntimeSurfaceSamplingCacheStats stats;
        RuntimeSurfaceSamplingGetCacheStats(&stats);
        assert(stats.budget_bytes == strtoull(argv[1]+8, NULL, 10));
    } else {
        assert(RuntimeSurfaceSamplingSetCacheBudgetForTests(strtoull(argv[1],NULL,10)));
    }
    SurfaceSampling *active=stage(argv[2],true);
    size_t live=sampling_unique_bytes(active);
    for(int i=3;i<argc;++i) {
        bool expect=argv[i][0]!='!';
        SurfaceSampling *next=stage(argv[i]+!expect,expect);
        drop(next);
        RuntimeSurfaceSamplingPurgeUnusedResources();
        RuntimeSurfaceSamplingCacheStats stats;
        RuntimeSurfaceSamplingGetCacheStats(&stats);
        assert(stats.live_bytes==live && stats.bytes==live);
    }
    drop(active);
    assert(RuntimeSurfaceSamplingCacheResetForTests());
    puts("PASS staging, rollback and final release");
}
