#include "render/runtime_camera_3d_rays.h"
#include "runtime_detail_admission.inc"
/* Called on the same scene preparation boundary as material adoption.
 * Editor and traced weights remain independent. Readers never decode or wait
 * on a worker job. The pin survives until both views leave its guard band. */
static void detail_view(Vec3 eye,double zoom,double pixels_per_unit,int lane,const RuntimeCameraProjector3D *view) {
    if(lane<0 || lane>1 || !isfinite(zoom) || zoom<=0 ||
       !isfinite(pixels_per_unit) || pixels_per_unit<0 ||
       !isfinite(eye.x) || !isfinite(eye.y) || !isfinite(eye.z))return;
    detail_editor=(unsigned)lane;
    unsigned configured=0,ready=0,failed=0;
    double sum=0;
    pthread_rwlock_wrlock(&detail_guard);
    bool pending=false;
    int bids=detail_admit(eye,zoom,pixels_per_unit,lane,view);
    for(int phase=0;phase<2;phase++) {
    if(phase && lane)detail_collect();
    for(int k=0;k<bids;k++) {
        int i=detail_bids[k].index;
        SurfaceSampling *s=&sampling[i];
        CameraDetail *d=s->camera;
        if(!d)continue;
        if(!phase) {
            configured++;
            if(lane && d->blend[1]<0) {
                d->displayed=0;d->editor_failed=false;
                if(!d->ready){d->serial=0;detail_release(d);}
            }
            if(d->ready && d->blend[0]<0 && d->blend[1]<0)detail_release(d);
        } else {
            if(lane && !d->ready && d->blend[1]>=0) {
                detail_request(d);
                if(d->editor_failed)failed++;
                else if(!d->ready)pending=true;
            }
            if(!lane && !d->ready && d->blend[0]>=0) {
                d->serial=0;
                detail_release(d);
                d->ready=true;
                for(int c=0;c<4;c++)if(d->images[c]) {
                    CoreAuthoredSurfacePyramid tmp={0};
                    if(!sampling_image(d->images[c],c,&tmp,&d->high[c],true,d->finest)) {
                        detail_release(d);
                        failed++;
                        break;
                    }
                }
            }
            if(lane && d->ready && d->blend[1]>=0) {
                double target=d->blend[1];
                d->displayed+=fmin(.2,fmax(-.2,target-d->displayed));
                if(fabs(d->displayed-target)>1e-8)pending=true;
                d->blend[1]=d->displayed;
            }
            if(d->ready){ready++;sum+=fmax(0,d->blend[lane]);}
        }
    }
    }
    if(lane)atomic_store(&detail_pending,pending || detail_job!=NULL);
    if(configured) {
        RuntimeSurfaceSamplingCacheStats stats;
        RuntimeSurfaceSamplingGetCacheStats(&stats);
        sampling_bytes=stats.live_bytes;
        if(getenv("OPTIC_DETAIL_TRACE"))
            fprintf(stderr,"camera-detail lane=%d configured=%u ready=%u fallback=%u weight=%.9f live=%zu resident=%zu\n",
                lane,configured,ready,failed,sum,stats.live_bytes,stats.bytes);
    }
    pthread_rwlock_unlock(&detail_guard);
}
void RuntimeSurfaceCameraDetailEndEditor(void) { detail_editor=0; }
void RuntimeSurfaceCameraDetailWorkerBegin(void) { detail_editor=1; }

void RuntimeSurfaceCameraDetailView(Vec3 eye,double zoom,double pixels_per_unit,int lane) {
    detail_view(eye,zoom,pixels_per_unit,lane,NULL);
}
void RuntimeSurfaceCameraDetailProject(const RuntimeCameraProjector3D *view,double zoom) {
    if(view)detail_view(view->origin,zoom,0.,0,view);
}
