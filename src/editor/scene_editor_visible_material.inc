/* Frame-local visibility buffer for direct UV materials. The existing depth
 * test and triangle order stay authoritative, including coplanar ties. */
#include <pthread.h>
#include <stdatomic.h>
typedef struct {
    RuntimeSurfaceMeshSamplePrepared sample;
    SceneEditorMeshPreviewShadeNormal view;
    double emission;
} VisibleTriangle;
typedef struct {
    double weights[3];
    Vec3 point;
    SceneEditorMeshPreviewShadeNormal normal;
    unsigned triangle;
} VisiblePixel;
typedef struct {
    VisiblePixel *pixels;
    VisibleTriangle *triangles;
    unsigned count,capacity;
    size_t candidates;
    atomic_uint row;
    atomic_uint shaded;
    atomic_uint mismatch;
    bool compare;
} VisibleFrame;
static void visible_begin(VisibleFrame *f) {
    size_t n=(size_t)g_surface.width*g_surface.height;
    size_t budget=64u*1024*1024;
    if(!n || n>budget/sizeof(VisiblePixel))return;
    size_t cap=(budget-n*sizeof(VisiblePixel))/sizeof(VisibleTriangle);
    if(cap<2)return;
    f->capacity=cap>16384 ? 16384 : (unsigned)cap;
    f->triangles=calloc(f->capacity,sizeof(VisibleTriangle));
    if(!f->triangles)return;
    f->pixels=calloc(n,sizeof(VisiblePixel));
    f->compare=getenv("OPTIC_VERIFY_VISIBLE")!=NULL;
    atomic_init(&f->row,0);
    atomic_init(&f->shaded,0);
    atomic_init(&f->mismatch,0);
}
static void *visible_rows(void *data) {
    VisibleFrame *f=data;
    RuntimeSurfaceCameraDetailWorkerBegin();
    unsigned count=0,errors=0;
    for(;;){
        unsigned y=atomic_fetch_add(&f->row,1);
        if(y>=(unsigned)g_surface.height)break;
        size_t first=(size_t)y*g_surface.width;
        unsigned last=0;
        RuntimeSurfaceMeshSamplePrepared prepared;
        for(size_t i=first;i<first+g_surface.width;i++){
            VisiblePixel *p=&f->pixels[i];
            if(!p->triangle)continue;
            VisibleTriangle *t=&f->triangles[p->triangle];
            if(last!=p->triangle){prepared=t->sample;last=p->triangle;}
            RuntimeMaterialSurfaceEval e;
            Vec3 n=vec3(p->normal.x,p->normal.y,p->normal.z);
            SDL_Color color=RuntimeSurfaceMaterialSamplePreparedMesh(&prepared,p->weights,p->point,n,&e)
                ? SceneEditorViewportMaterialShadeSample(&e,t->emission,p->normal,t->view)
                : (SDL_Color){255,0,255,255};
            unsigned char *dest=g_surface.rgba+4*i;
            if(f->compare && memcmp(dest,&color,4))errors++;
            memcpy(dest,&color,4);
            count++;
        }
    }
    atomic_fetch_add(&f->shaded,count);
    atomic_fetch_add(&f->mismatch,errors);
    RuntimeSurfaceCameraDetailEndEditor();
    return NULL;
}
static void visible_finish(VisibleFrame *f) {
    if(f->count) {
        pthread_t workers[2];int n=0;
        while(n<2 && !pthread_create(&workers[n],NULL,visible_rows,f))n++;
        visible_rows(f);
        for(int i=0;i<n;i++)pthread_join(workers[i],NULL);
        if(getenv("OPTIC_DETAIL_TRACE"))
            fprintf(stderr,"visible candidates=%zu shaded=%u compared=%d mismatch=%u triangles=%u\n",
                    f->candidates,atomic_load(&f->shaded),f->compare,atomic_load(&f->mismatch),f->count);
    }
    free(f->triangles);free(f->pixels);
}
