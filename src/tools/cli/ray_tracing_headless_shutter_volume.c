#include "ray_tracing_headless_shutter_volume.h"

#include "ray_tracing_headless_shutter_request.h"
#include "app/ray_tracing_request_utils.h"
#include "render/runtime_spectral_volume.h"
#include "import/particle_recording.h"
#include "import/sequence_clock_json.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SHUTTER_VOLUME_MAX_FILES 128
#define SHUTTER_VOLUME_FILE_LIMIT (128u*1024u*1024u)

typedef struct VolumePin {
    ShutterAsset source, water_frame;
    int tick;
} VolumePin;

struct ShutterRecordedVolume {
    SequenceTime rate;
    unsigned count, sample_index[SHUTTER_MAX_STRATA];
    ShutterAsset phase;
    VolumePin pins[SHUTTER_VOLUME_MAX_FILES];
};

static bool reject(char *diag,size_t size,const char *message) {
    snprintf(diag,size,"%s",message);
    return false;
}

static bool pin(const ShutterStillRequest *q, json_object *obj, const char *key,
                const char *hash, ShutterAsset *out) {
    const char *path,*sha;
    return RayTracingJsonGetString(obj,key,&path) &&
           RayTracingJsonGetString(obj,hash,&sha) &&
           strlen(sha)==64 && !sha[strspn(sha,"0123456789abcdef")] &&
           ShutterStillRequest_LocalPath(q,path,out->path) &&
           RayTracingCopyString(out->sha256,sizeof(out->sha256),sha);
}

static bool water_manifest_matches(const VolumePin *row) {
    json_object *manifest=json_object_from_file(row->source.path);
    json_object *frames=json_object_object_get(manifest,"frames");
    json_object *entry=json_object_is_type(frames,json_type_array) ? json_object_array_get_idx(frames,0) : NULL;
    const char *name;
    char dir[PATH_MAX], expected[PATH_MAX];
    RayTracingDirnameOf(row->source.path,dir,sizeof(dir));
    bool ok=manifest && json_object_is_type(frames,json_type_array) &&
        json_object_array_length(frames)==1 &&
        RayTracingJsonGetString(entry,"path",&name) && *name &&
        !strchr(name,'/') && !strchr(name,'\\') && strcmp(name,".") && strcmp(name,"..") &&
        snprintf(expected,sizeof(expected),"%s/%s",dir,name)<(int)sizeof(expected) &&
        !strcmp(expected,row->water_frame.path);
    json_object_put(manifest);
    return ok;
}

bool ShutterRecordedVolume_CheckInputs(const ShutterRecordedVolume *volume) {
    if (!volume) return true;
    if (volume->phase.path[0] &&
        !ShutterStillRequest_CheckAsset(volume->phase.path,volume->phase.sha256,32*1024*1024)) return false;
    for (unsigned i=0; i<volume->count; ++i) {
        const VolumePin *row=&volume->pins[i];
        size_t limit=row->water_frame.path[0] ? 4*1024*1024 : SHUTTER_VOLUME_FILE_LIMIT;
        if (!ShutterStillRequest_CheckAsset(row->source.path,row->source.sha256,limit) ||
            (row->water_frame.path[0] &&
            (!ShutterStillRequest_CheckAsset(row->water_frame.path,row->water_frame.sha256,SHUTTER_VOLUME_FILE_LIMIT) ||
            !water_manifest_matches(row)))) return false;
    }
    return true;
}

static bool parse_rate(json_object *spec, SequenceTime *rate) {
    json_object *r=json_object_object_get(spec,"rate");
    json_object *num=json_object_object_get(r,"numerator");
    json_object *den=json_object_object_get(r,"denominator");
    if (!json_object_is_type(r,json_type_object) || json_object_object_length(r)!=2 ||
        !json_object_is_type(num,json_type_int) || !json_object_is_type(den,json_type_int) ||
        json_object_get_int64(num)<=0 || json_object_get_int64(den)<=0 ||
        json_object_get_uint64(num)>UINT32_MAX || json_object_get_uint64(den)>UINT32_MAX) return false;
    return SequenceTimeReduce((SequenceTime){json_object_get_uint64(num),json_object_get_uint64(den)},rate)==SEQUENCE_OK;
}

bool ShutterRecordedVolume_Read(ShutterStillRequest *q,json_object *spec,char *diag,size_t size) {
    const RuntimeSpectralPencil *p=&q->profile;
    bool water=p->volume.kind==SPECTRAL_VOLUME_WATER;
    bool mie=p->volume.mie_phase_path[0];
    bool mie_nodes=mie && p->volume.direct_single_scatter && !water &&
        (p->volume.reconstruction==SPECTRAL_RECONSTRUCTION_CONTINUOUS ||
         p->volume.reconstruction==SPECTRAL_RECONSTRUCTION_ADAPTIVE);
    json_object *frames=json_object_object_get(spec,"frames");
    if ((!water && p->volume.kind!=SPECTRAL_VOLUME_VF3D) ||
        !p->map.enabled || p->map.source_count<1 || p->map.source_count>SPECTRAL_MAP_LIGHTS ||
        p->glass_id[0] || p->diffuse.enabled ||
        p->probe.enabled || p->strip_count || p->sensor_count || p->display_sensor>=0 ||
        p->sampling.enabled || p->pixel_grid>1 || p->fresnel_camera_samples || p->use_scene_texture ||
        (p->volume.reconstruction!=SPECTRAL_RECONSTRUCTION_BOX && !mie_nodes) || q->settings.spp!=1 ||
        !json_object_is_type(spec,json_type_object) || json_object_object_length(spec)!=(unsigned)(2+mie) ||
        !json_object_is_type(frames,json_type_array) || !json_object_array_length(frames) ||
        json_object_array_length(frames)>SHUTTER_VOLUME_MAX_FILES)
        return reject(diag,size,"recorded shutter needs a supported VF3D or water reconstruction and one camera sample");
    uint64_t launches=(uint64_t)p->map.samples*p->map.source_count*q->settings.strata*q->settings.replicates;
    if (launches>UINT64_C(8388608))
        return reject(diag,size,"aggregate shutter photon budget exceeds 8388608 launches");
    ShutterRecordedVolume *result=calloc(1,sizeof(*result));
    if (!result) return false;
    q->recorded_volume=result;
    result->count=(unsigned)json_object_array_length(frames);
    bool initial=false;
    json_object *ray=json_object_object_get(json_object_object_get(q->scene,"extensions"),"ray_tracing");
    json_object *spectral=json_object_object_get(ray,"spectral_transport_v1");
    json_object *profile=json_object_object_get(spectral,"participating_volume_v1");
    const char *declared_source;
    char bound[PATH_MAX];
    if (!RayTracingJsonGetString(profile,"source_path",&declared_source) ||
        !ShutterStillRequest_LocalPath(q,declared_source,bound))
        return reject(diag,size,"recorded volume source must be relative to the scene");
    uint64_t bytes=0;
    if (!parse_rate(spec,&result->rate))
        return reject(diag,size,"recorded volume needs an exact source rate");
    for (unsigned i=0; i<result->count; ++i) {
        json_object *item=json_object_array_get_idx(frames,i);
        json_object *tick=json_object_object_get(item,"tick");
        VolumePin *row=&result->pins[i];
        if (!json_object_is_type(item,json_type_object) ||
            json_object_object_length(item)!=(unsigned)(water ? 5 : 3) ||
            !json_object_is_type(tick,json_type_int) || json_object_get_int64(tick)<0 ||
            json_object_get_uint64(tick)>INT_MAX ||
            !pin(q,item,"path","sha256",&row->source) ||
            (water && !pin(q,item,"frame_path","frame_sha256",&row->water_frame)))
            return reject(diag,size,"invalid recorded volume pin");
        row->tick=json_object_get_int(tick);
        if (i && row->tick<=result->pins[i-1].tick)
            return reject(diag,size,"recorded volume pins require increasing ticks");
        if (row->tick==p->volume.frame_index)
            initial=!strcmp(bound,row->source.path);
        struct stat st;
        if (lstat(row->source.path,&st)!=0 || st.st_size<1) return false;
        bytes+=(uint64_t)st.st_size;
        if (water) {
            if (lstat(row->water_frame.path,&st)!=0 || st.st_size<1) return false;
            bytes+=(uint64_t)st.st_size;
        }
    }
    if (mie) {
        const char *sha,*path;
        if (!RayTracingJsonGetString(spec,"mie_phase_sha256",&sha) ||
            strlen(sha)!=64 || sha[strspn(sha,"0123456789abcdef")] ||
            !RayTracingJsonGetString(profile,"mie_phase_path",&path) ||
            !ShutterStillRequest_LocalPath(q,path,result->phase.path))
            return reject(diag,size,"recorded volume Mie table needs a scene-relative content pin");
        memcpy(result->phase.sha256,sha,65);
        struct stat st;
        if (lstat(result->phase.path,&st)!=0 || st.st_size<1) return false;
        bytes+=(uint64_t)st.st_size;
    }
    if (bytes>UINT64_C(512)*1024*1024)
        return reject(diag,size,"recorded volume inputs exceed 512 MiB");
    if (!initial || !ShutterRecordedVolume_CheckInputs(result))
        return reject(diag,size,"recorded volume input digest or source binding differs");
    return true;
}

bool ShutterRecordedVolume_Plan(ShutterStillRequest *q,const ShutterExposurePlan *plan,char *diag,size_t size) {
    ShutterRecordedVolume *volume=q->recorded_volume;
    if (!volume) return true;
    json_object *binding = ParticleRecordingBinding(q->scene);
    if (binding) {
        json_object *ray=json_object_object_get(json_object_object_get(q->scene,"extensions"),"ray_tracing");
        json_object *author=json_object_object_get(ray,"authoring");
        SequenceClock clock;
        if (!SequenceClockFromJson(json_object_object_get(author,"sequence"),&clock)) return false;
        for (unsigned i=0;i<q->settings.strata;i++) {
            SequenceEvaluation e;
            TimelineSample s=q->settings.held_world ? plan->held_sample : plan->samples[i];
            if (SequenceClockEvaluateHeldSample(&clock,s,&e)!=SEQUENCE_OK) return false;
            SequenceTime world=q->settings.held_world ? q->settings.held_simulation_time : plan->times[i];
            if (SequenceTimeCompare(world,e.simulation_time))
                return reject(diag,size,"particle shutter needs the recorded world clock at the requested simulation time");
            int row=ParticleRecordingIndex(binding,e.simulation_time);
            if (row<0 || (unsigned)row>=volume->count) return reject(diag,size,"no particle sample at shutter time");
            volume->sample_index[i]=(unsigned)row;
        }
        return true;
    }
    SequenceTime start=q->settings.held_world ? q->settings.held_simulation_time : plan->open;
    SequenceTime stop=q->settings.held_world ? start : plan->close;
    SequenceTime a,b;
    if (SequenceTimeMultiply(start,volume->rate,&a)!=SEQUENCE_OK ||
        SequenceTimeMultiply(stop,volume->rate,&b)!=SEQUENCE_OK ||
        SequenceTimeCompare(a,(SequenceTime){(uint64_t)volume->pins[0].tick,1})<0 ||
        SequenceTimeCompare(b,(SequenceTime){(uint64_t)volume->pins[volume->count-1].tick,1})>0)
        return reject(diag,size,"aperture is outside the pinned recorded volume interval");
    for (unsigned i=0; i<q->settings.strata; ++i) {
        SequenceTime time=q->settings.held_world ? start : plan->times[i];
        SequenceTime ticks;
        unsigned n=0;
        if (SequenceTimeMultiply(time,volume->rate,&ticks)!=SEQUENCE_OK || ticks.denominator!=1)
            return reject(diag,size,"shutter sample is between recorded volume ticks");
        while (n<volume->count && (uint64_t)volume->pins[n].tick!=ticks.numerator) ++n;
        if (n==volume->count)
            return reject(diag,size,"shutter sample has no pinned recorded volume frame");
        volume->sample_index[i]=n;
    }
    return true;
}

void ShutterRecordedVolume_Select(const ShutterStillRequest *q,unsigned stratum,RuntimeSpectralPencil *p) {
    const ShutterRecordedVolume *v=q->recorded_volume;
    if (!v) return;
    const VolumePin *row=&v->pins[v->sample_index[stratum]];
    p->volume.frame_index=row->tick;
    p->volume.content_identity=true;
    memcpy(p->volume.path,row->source.path,sizeof(p->volume.path));
    if (v->phase.path[0]) memcpy(p->volume.mie_phase_path,v->phase.path,sizeof(p->volume.mie_phase_path));
}

bool ShutterRecordedVolume_Evaluate(const ShutterStillRequest *q,const ShutterExposurePlan *plan,
    unsigned stratum,unsigned seed,RuntimeNative3DPreparedFrame *frame,RuntimeSpectralShutterFilm *film,
    char key[65],json_object **receipt,char *diag,size_t size) {
    const ShutterRecordedVolume *v=q->recorded_volume;
    const VolumePin *pin=&v->pins[v->sample_index[stratum]];
    RuntimeSpectralPencil p=frame->spectralFrame->profile;
    p.map.seed=seed;
    const RuntimeScene3D *scene=frame->traceScene ? frame->traceScene : &frame->scene;
    p.active_volume=RuntimeSpectralVolume_Load(&p.volume,diag,size);
    if (!p.active_volume) return false;
    RuntimeSpectralReadout *out=&frame->spectralFrame->readout;
    RuntimeSpectralVolume_Identity(p.active_volume,&out->map);
    SequenceTime t=q->settings.held_world ? q->settings.held_simulation_time : plan->times[stratum];
    double time=(double)t.numerator/t.denominator;
    if (ParticleRecordingBinding(q->scene))
        time=(double)pin->tick*v->rate.denominator/v->rate.numerator;
    bool ok=out->map.volume_frame==pin->tick &&
            !strcmp(out->map.volume_source_sha,pin->source.sha256) &&
            !strcmp(out->map.volume_frame_sha,pin->water_frame.path[0] ? pin->water_frame.sha256 : pin->source.sha256) &&
            fabs(out->map.volume_time-time)<=1e-10*fmax(1,time);
    if (!ok) reject(diag,size,"recorded volume header time, index or payload digest differs from its pin");
    if (ok) ok=RuntimeSpectralVolume_BindScene(p.active_volume,scene,diag,size);
    RuntimeSpectralSurfaceMap *map=NULL;
    if (ok) RuntimeSpectralSurfaceMap_Key(&p,scene,key);
    if (ok && film) {
        map=RuntimeSpectralSurfaceMap_Build(&p,scene,&out->map);
        if (!map) reject(diag,size,"recorded volume surface map preparation failed");
        ok=map && RuntimeSpectralFilm_ConsumeVolume(&p,map,frame,out,
            RuntimeSpectralShutterFilm_Accumulate,film,diag,size);
    }
    if (ok && receipt) {
        json_object *o=json_object_new_object();
        json_object_object_add(o,"tick",json_object_new_int(pin->tick));
        json_object_object_add(o,"time_s",json_object_new_double(out->map.volume_time));
        json_object_object_add(o,"source_sha256",json_object_new_string(pin->source.sha256));
        json_object_object_add(o,"frame_sha256",json_object_new_string(out->map.volume_frame_sha));
        json_object_object_add(o,"field_sha256",json_object_new_string(out->map.volume_digest));
        json_object_object_add(o,"map_key",json_object_new_string(key));
        json_object_object_add(o,"seed",json_object_new_int(seed));
        json_object *bands=json_object_new_array();
        json_object_object_add(o,"bands",bands);
        for (int i=0; i<out->map.band_count; ++i) {
            const RuntimeSpectralBand *b=&out->map.bands[i];
            json_object *band=json_object_new_object();
            json_object_object_add(band,"vacuum_nm",json_object_new_double(b->nm));
            json_object_object_add(band,"launched_w",json_object_new_double(b->launched_w));
            json_object_object_add(band,"absorbed_w",json_object_new_double(b->absorbed_w));
            json_object_object_add(band,"escaped_w",json_object_new_double(b->escaped_w));
            json_object_object_add(band,"receiver_w",json_object_new_double(b->receiver_w));
            json_object_object_add(band,"limited_w",json_object_new_double(b->limited_w));
            json_object_object_add(band,"optical_loss_w",json_object_new_double(b->optical_loss_w));
            json_object_object_add(band,"first_scatter_w",json_object_new_double(b->first_scatter_w));
            json_object_object_add(band,"higher_scatter_w",json_object_new_double(b->higher_scatter_w));
            json_object_array_add(bands,band);
        }
        *receipt=o;
    }
    RuntimeSpectralSurfaceMap_Free(map);
    RuntimeSpectralVolume_Free(p.active_volume);
    return ok;
}
