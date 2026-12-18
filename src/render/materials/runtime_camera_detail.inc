/* Optional two-band streaming. The retained low pyramid stays valid even if
 * a source disappears. Only the preparation lane can request another band. */
#include <pthread.h>
typedef struct CameraDetail {
    json_object *images[4];
    SamplingResource *high[4];
    double near_m, far_m, reach_m, blend[2];
    unsigned finest;
    bool ready, editor_failed;
    double displayed,priority;
    unsigned long long serial;
} CameraDetail;
static pthread_rwlock_t detail_guard=PTHREAD_RWLOCK_INITIALIZER;
static _Thread_local unsigned detail_editor;

static void detail_release(CameraDetail *d) {
    for(int i=0;i<4;i++) {
        sampling_resource_release(d->high[i]);
        d->high[i]=NULL;
    }
    d->ready=false;
    d->displayed=0;
}
static void detail_destroy(CameraDetail *d) {
    if (!d) return;
    detail_release(d);
    for(int i=0;i<4;i++) if(d->images[i]) json_object_put(d->images[i]);
    free(d);
}

static bool detail_configure(CameraDetail **out,json_object *cfg,json_object *channels,
                             unsigned floor_mip) {
    CameraDetail *d=calloc(1,sizeof(*d));
    if (!d) return false;
    *out=d;
    d->priority=1.;
    if(field(cfg,"importance") && (!number(field(cfg,"importance"),&d->priority) ||
        d->priority<.1 || d->priority>10))return false;
    json_object *level=field(cfg,"finest");
    if (!json_object_is_type(level,json_type_int) || json_object_get_int64(level)<0 ||
        json_object_get_int64(level)>=floor_mip ||
        !number(field(cfg,"near_m"),&d->near_m) || d->near_m<=0 ||
        !number(field(cfg,"far_m"),&d->far_m) || d->far_m<=d->near_m ||
        !number(field(cfg,"reach_m"),&d->reach_m) || d->reach_m<0 ||
        !field(channels,"base_color")) return false;
    d->finest=(unsigned)json_object_get_int(level);
    for(int i=0;i<4;i++) {
        static const char *names[]={"base_color","roughness","normal","height"};
        json_object *entry=field(channels,names[i]);
        if(!entry)continue;
        char resolved[PATH_MAX];
        if(!sampling_resource_path(json_object_get_string(field(entry,"path")),resolved) ||
            json_object_deep_copy(entry,&d->images[i],NULL)!=0)return false;
        json_object *v=json_object_new_string(resolved);
        if (!v || json_object_object_add(d->images[i],"path",v)!=0) {
            if(v)json_object_put(v);
            return false;
        }
    }
    return true;
}
static double detail_weight(double range,double near_m,double far_m) {
    double t=fmax(0.,fmin(1.,(far_m-range)/(far_m-near_m)));
    return t*t*(3.-2.*t);
}
