/* One bounded producer. All scene and cache ownership stays with the
 * preparation lane. Workers only touch private copies and unpublished pixels. */
#include <stdatomic.h>
typedef struct DetailInput {
    char path[PATH_MAX], hash[65], key[96];
    bool srgb;
    CoreAuthoredSurfacePyramid built;
} DetailInput;
typedef struct DetailJob {
    pthread_t thread;
    unsigned long long serial;
    unsigned finest;
    bool ok;
    atomic_bool done;
    DetailInput inputs[4];
} DetailJob;
static DetailJob *detail_job;
static unsigned long long detail_serial;
static atomic_bool detail_pending;
bool RuntimeSurfaceCameraDetailPending(void) {return atomic_load(&detail_pending);}
static void *detail_build(void *arg) {
    DetailJob *j=arg;
    j->ok=true;
    for(int c=0;c<4;c++) {
        DetailInput *a=j->inputs+c;
        if(!a->path[0])continue;
        char digest[65];
        struct stat st;
        if(stat(a->path,&st) || !S_ISREG(st.st_mode) || st.st_size>16*1024*1024 ||
           !ray_tracing_sha256_file(a->path,digest) || strcmp(digest,a->hash) ||
           !sampling_decode(a->path,a->hash,c,a->srgb,true,j->finest,NULL,&a->built)) {
            j->ok=false;
            break;
        }
    }
    atomic_store(&j->done,true);
    return NULL;
}
static void detail_stream_drain(void) {
    if(detail_job) {
        pthread_join(detail_job->thread,NULL);
        for(int c=0;c<4;c++)core_authored_surface_pyramid_free(&detail_job->inputs[c].built);
        free(detail_job);
        detail_job=NULL;
    }
    atomic_store(&detail_pending,false);
}
/* Called after the current camera has invalidated out-of-range generations. */
static void detail_collect(void) {
    DetailJob *j=detail_job;
    if(!j || !atomic_load(&j->done))return;
    for(int i=0;i<MAX_OBJECTS;i++) {
        CameraDetail *d=sampling[i].camera;
        if(!d || d->serial!=j->serial || d->ready || d->blend[1]<0)continue;
        for(int c=0;c<4 && j->ok;c++) {
            DetailInput *a=j->inputs+c;
            if(!a->path[0])continue;
            d->high[c]=sampling_resource_find(a->key);
            if(!d->high[c]) {
                CoreAuthoredSurfacePyramid *p=&a->built;
                SamplingResource *slot=sampling_resource_slot(sampling_pyramid_bytes(p->width,p->height,4));
                if(!slot){j->ok=false;break;}
                d->high[c]=sampling_resource_publish(slot,a->key,p);
                ++sampling_cache_stats.image_builds;
            }
        }
        if(j->ok)d->ready=true;
        else {detail_release(d);d->editor_failed=true;}
        break;
    }
    detail_stream_drain();
}
static void detail_request(CameraDetail *d) {
    if(detail_job || d->editor_failed)return;
    DetailJob *j=calloc(1,sizeof(*j));
    if(!j){d->editor_failed=true;return;}
    atomic_init(&j->done,false);
    j->finest=d->finest;
    bool missing=false;
    for(int c=0;c<4;c++)if(d->images[c]) {
        DetailInput *a=j->inputs+c;
        const char *path=json_object_get_string(field(d->images[c],"path"));
        const char *digest=json_object_get_string(field(d->images[c],"sha256"));
        if(!path || strlen(path)>=sizeof(a->path) || !digest || !ray_tracing_sha256_is_valid_hex(digest))goto fail;
        a->srgb=token(d->images[c],"color_space","srgb");
        snprintf(a->key,sizeof(a->key),"image-m%u-v%d:%d:%d:%s",j->finest,c==2?2:1,c,a->srgb,digest);
        d->high[c]=sampling_resource_find(a->key);
        if(!d->high[c]) {
            strcpy(a->path,path);
            strcpy(a->hash,digest);
            missing=true;
            ++sampling_cache_stats.decodes;
        }
    }
    if(!missing){d->ready=true;free(j);return;}
    j->serial=d->serial=++detail_serial;
    if(!pthread_create(&j->thread,NULL,detail_build,j)){detail_job=j;return;}
fail:
    free(j);detail_release(d);d->editor_failed=true;
}
