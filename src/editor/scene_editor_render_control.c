#include "scene_editor_capture.h"
#include "import/particle_recording.h"
#include "scene_editor_cloud_view.h"
#include "render/runtime_spectral_transport.h"
#include "render/runtime_spectral_scene_profile.h"
#include "render/runtime_ray_3d.h"
#include "editor/scene_editor_command_guard.h"
#include "scene_editor_receipt_json.h"
/* Editor/UI command owner, using the existing native desktop render lifecycle. */
#include "editor/scene_editor_render_control.h"
#include "editor/scene_editor_spectral_profile.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_timeline.h"
#include "scene_editor_document_transaction.h"
#include "app/ray_tracing_deep_render_desktop_render_internal.h"
#include "app/ray_tracing_deep_render_completion.h"
#include "app/ray_tracing_deep_render_desktop_host.h"
#include "app/ray_tracing_durable_io.h"
#include "app/ray_tracing_sha256.h"
#include "app/agent_render_request_internal.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
static SceneEditorRenderOptions options={.width=320,.height=200,.temporal_frames=1,.frame=0,.integrator=RAY_TRACING_3D_INTEGRATOR_DIRECT_LIGHT};
static char final_id[64], final_scene[4096];
static struct {
    SceneEditorRenderOptions settings;
    float *focus_depths;
    RuntimeNative3DAsyncRenderJob* job;
    pid_t shutter_child;
    char shutter_request_sha[65], shutter_renderer_sha[65], shutter_exposure_sha[65];
    RayTracingDeepRenderSession session;
    RayTracingDeepRenderDesktopRenderUnit unit;
    RayTracingDeepRenderListener listener;
    AnimationConfig saved_config;
    bool config_owned,active,cancel_requested,verified,receipt_pending;
    unsigned long long scene_revision;
    uint64_t generation;
    uint32_t sample_sequence;
    char id[64],root[4096],image[4096],receipt[4096],scene[4096],source_hash[65],image_hash[65],diagnostic[256],state[32];
    uint64_t primitive_count,triangle_count,enabled_lights;
    bool volume_enabled,volume_attached;
    RuntimeSpectralSamplingStats sampling;
    RuntimeSpectralTransportSnapshot transport;
    bool reports_lens;
    RuntimeSpectralCameraLens lens;
    char transport_path[4096],transport_hash[65];
    int spectralDeposits, expandedDeposits;
    bool adaptiveGather;
    unsigned long long scatterEvents;
    char volumeFrameSHA[65];
    json_object *recording;
    int completed_subpasses,total_subpasses;
    size_t completed_tiles,total_tiles;
} render;
static uint64_t generation;
static json_object* get(json_object* p,const char* key) {json_object* v=NULL;if(json_object_is_type(p,json_type_object)) json_object_object_get_ex(p,key,&v);return v;}
static bool refuse(char* message,size_t size,const char* text) {if(message && size) snprintf(message,size,"%s",text);return false;}
static bool valid_id(const char* id) {
    if(!id || !*id || strlen(id)>63) return false;
    for(const char* p=id;*p;++p) if(!isalnum((unsigned char)*p) && *p!='-' && *p!='_') return false;return true;
}
static bool directory(const char* path,bool create) {
    struct stat st;if(create && mkdir(path,0700)!=0 && errno!=EEXIST) return false;
    return lstat(path,&st)==0 && S_ISDIR(st.st_mode);
}
static bool path_for(const char* id,char* root,size_t size) {
    const char* scene=SceneEditorDocumentPath();char parent[4096];
    if(!valid_id(id) || !scene || strlen(scene)>=sizeof(parent)) return false;strcpy(parent,scene);char* slash=strrchr(parent,'/');if(!slash || slash==parent) return false;*slash=0;
    return snprintf(root,size,"%s/.optic-renders/%s",parent,id)<(int)size;
}
bool SceneEditorRenderOptionsValid(const SceneEditorRenderOptions* o) {
    if (o && o->shutter.mode != EDITOR_SHUTTER_OFF) {
        json_object *settings = SceneEditorShutterJSON(&o->shutter);
        SceneEditorShutter checked;
        bool valid = SceneEditorShutterParse(settings, &checked);
        json_object_put(settings);
        if (!valid || o->integrator != RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL ||
            o->deposition || o->spectral_camera_samples || o->sample_sequence ||
            (uint64_t)o->width * o->height > 1048576) return false;
    }
    if (o && (o->spectral_workers || o->spectral_wavelength) &&
        (o->integrator!=RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL || o->deposition ||
         o->shutter.mode!=EDITOR_SHUTTER_OFF || o->spectral_workers<0 || o->spectral_workers>64 ||
         o->spectral_wavelength<0 || o->spectral_wavelength>3)) return false;
    return o && (!o->lens_live || (o->lens_preview && o->override_lens && o->lens.model)) && (!o->lens_preview ||
        (o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL &&
         !o->deposition && o->shutter.mode==EDITOR_SHUTTER_OFF &&
         o->width<=320 && o->height<=144 && (o->spectral_camera_samples==24 || (o->lens_live && o->spectral_camera_samples==6)))) &&
        (!o->override_lens ||
        (o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL &&
         !o->deposition && RuntimeSpectralCameraLens_Valid(o->lens))) &&
        o->spectral_camera_samples>=0 && o->spectral_camera_samples<=8192 &&
        (!o->spectral_camera_samples || (o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL && !o->deposition)) && o->spectral_sampling>=0 && o->spectral_sampling<=2 &&
        o->spectral_max_passes>=0 && o->spectral_max_passes<=1048576 && o->spectral_max_passes%8==0 &&
        (!o->spectral_max_passes || o->spectral_max_passes>=16) &&
        ((!o->spectral_sampling && !o->spectral_max_passes) || o->deposition) && o->width>=16 && o->width<=2048 && o->height>=16 && o->height<=2048 && o->temporal_frames>=1 && o->temporal_frames<=32 && o->frame>=0 && o->frame<=1000000000 &&
        (o->integrator==RAY_TRACING_3D_INTEGRATOR_DIRECT_LIGHT || o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V2 ||
         o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL) &&
        (o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V2 || o->temporal_frames==1) &&
        o->deposition>=EDITOR_SPECTRAL_DIRECT && o->deposition<=EDITOR_SPECTRAL_SURFACE_VOLUME &&
        (!o->deposition || o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL) &&
        (o->gather==EDITOR_GATHER_SCENE || (o->deposition && (o->gather==EDITOR_GATHER_ADAPTIVE || o->gather==EDITOR_GATHER_FIXED))) &&
        (!o->spectral_photons || (o->deposition && o->spectral_photons>=1 && o->spectral_photons<=262144)) &&
        (o->spectral_exposure_stops==0 || (o->deposition && o->spectral_exposure_stops>=-1 && o->spectral_exposure_stops<=2));
}
static int editor_integrator(const char *label) {
    if (!strcmp(label, "direct_light")) return RAY_TRACING_3D_INTEGRATOR_DIRECT_LIGHT;
    if (!strcmp(label, "disney_v2")) return RAY_TRACING_3D_INTEGRATOR_DISNEY_V2;
    if (!strcmp(label,"disney_v3_spectral")) return RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
    return -1;
}

bool SceneEditorWriteNewRenderPreset(json_object *root, const char *label) {
    json_object *ext = get(get(root, "extensions"), "ray_tracing");
    if (!label || !*label) label = "direct_light";
    if (!ext || editor_integrator(label) < 0) return false;
    if(!strcmp(label,"disney_v3_spectral") && !get(ext,"spectral_transport_v1")) {
        json_object *profile=json_tokener_parse("{\"quality_profile\":\"surface_path_v1\"}");
        if(!SceneEditorReceiptJsonAdd(ext,"spectral_transport_v1",profile))return false;
    }
    return json_object_object_add(ext, "editor_render_integrator_v1", json_object_new_string(label)) == 0;
}

bool SceneEditorReadRenderPreset(json_object *root, int *integrator) {
    json_object *ext = get(get(root, "extensions"), "ray_tracing");
    json_object *value;
    *integrator = -1;
    if (!json_object_object_get_ex(ext, "editor_render_integrator_v1", &value)) return true;
    if (!json_object_is_type(value, json_type_string)) return false;
    const char *label = json_object_get_string(value);
    if (strlen(label) != (size_t)json_object_get_string_len(value)) return false;
    *integrator = editor_integrator(label);
    return *integrator >= 0;
}

SceneEditorRenderOptions SceneEditorRenderOptionsGet(void) {
    SceneEditorRenderOptions selected = options;
    int preset;
    if (!SceneEditorRenderLatestFinalId()[0] &&
        SceneEditorReadRenderPreset(document_authoring_root(), &preset) && preset >= 0) {
        selected.integrator = preset;
        selected.deposition = EDITOR_SPECTRAL_DIRECT;
        selected.gather = EDITOR_GATHER_SCENE;
        selected.spectral_workers=selected.spectral_wavelength=0;
        selected.spectral_camera_samples=0;selected.spectral_photons=selected.spectral_exposure_stops=0;selected.spectral_sampling=selected.spectral_max_passes=0;
        if (preset != RAY_TRACING_3D_INTEGRATOR_DISNEY_V2) selected.temporal_frames = 1;
    }
    (void)SceneEditorShutterRead(&selected.shutter);
    selected.override_lens = false;
    return selected;
}
const char* SceneEditorRenderLatestId(void) {return !strcmp(render.scene,SceneEditorDocumentPath())?render.id:"";}
const char* SceneEditorRenderLatestFinalId(void) {
    return !strcmp(final_scene, SceneEditorDocumentPath()) ? final_id : "";
}
bool SceneEditorRenderActive(void) {return render.active;}
static json_object* options_json(SceneEditorRenderOptions selected) {
    json_object* o=json_object_new_object();if(!o)return NULL;if(!SceneEditorReceiptJsonAdd(o,"width",json_object_new_int(selected.width)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"height",json_object_new_int(selected.height)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"temporal_frames",json_object_new_int(selected.temporal_frames)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"frame",json_object_new_int(selected.frame)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"integrator",json_object_new_string(ray_tracing_agent_render_request_integrator_label(selected.integrator))))goto failure;if (selected.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL)
        if(!SceneEditorReceiptJsonAdd(o,"spectral_deposition",json_object_new_string(
            selected.deposition==EDITOR_SPECTRAL_SURFACE_VOLUME ? "surface_volume" :
            selected.deposition==EDITOR_SPECTRAL_SURFACE ? "surface" : "scene")))goto failure;
    if(selected.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL && !selected.deposition)
        if(!SceneEditorReceiptJsonAdd(o,"camera_samples_override",json_object_new_int(selected.spectral_camera_samples)))goto failure;
    if (selected.spectral_workers && !SceneEditorReceiptJsonAdd(o,"film_worker_limit",json_object_new_int(selected.spectral_workers)))goto failure;
    if (selected.spectral_wavelength && !SceneEditorReceiptJsonAdd(o,"wavelength_override",json_object_new_int(selected.spectral_wavelength)))goto failure;
    if (selected.deposition) {
        if(!SceneEditorReceiptJsonAdd(o,"sampling_override",json_object_new_int(selected.spectral_sampling)))goto failure;
        if(!SceneEditorReceiptJsonAdd(o,"max_passes_override",json_object_new_int(selected.spectral_max_passes)))goto failure;
        if(!SceneEditorReceiptJsonAdd(o,"gather_override",json_object_new_string(selected.gather==EDITOR_GATHER_SCENE ? "scene" :
            selected.gather==EDITOR_GATHER_ADAPTIVE ? "adaptive_scattered" : "fixed")))goto failure;
        if(!SceneEditorReceiptJsonAdd(o,"photons_per_source_override",json_object_new_int(selected.spectral_photons)))goto failure;
        if(!SceneEditorReceiptJsonAdd(o,"exposure_stops",json_object_new_int(selected.spectral_exposure_stops)))goto failure;
    }
    if (selected.lens_preview &&
        !SceneEditorReceiptJsonAdd(o, "lens_preview", json_object_new_boolean(true))) goto failure;
    if (selected.override_lens && !SceneEditorReceiptJsonAdd(o, "camera_lens_override",
            RuntimeSpectralCameraLens_JSON(selected.lens))) goto failure;
    if (selected.shutter.mode != EDITOR_SHUTTER_OFF &&
        !SceneEditorReceiptJsonAdd(o,"shutter",SceneEditorShutterJSON(&selected.shutter))) goto failure;
    if(selected.sample_sequence)if(!SceneEditorReceiptJsonAdd(o,"sample_sequence",json_object_new_int64(selected.sample_sequence)))goto failure;return o;
failure: json_object_put(o);return NULL;
}
static json_object* receipt(void) {
    json_object* o=json_object_new_object();if(!o)return NULL;if(!SceneEditorReceiptJsonAdd(o,"schema_version",json_object_new_string("optic_editor_render_v1")))goto failure;if(!SceneEditorReceiptJsonAdd(o,"job_id",json_object_new_string(render.id)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"state",json_object_new_string(render.state)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"editor_pid",json_object_new_int(getpid())))goto failure;if(!SceneEditorReceiptJsonAdd(o,"scene_path",json_object_new_string(render.scene)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"scene_revision",json_object_new_int64(render.scene_revision)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"source_sha256",json_object_new_string(render.source_hash)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"settings",options_json(render.settings)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"sample_sequence",json_object_new_int64(render.sample_sequence)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"primitive_count",json_object_new_int64(render.primitive_count)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"triangle_count",json_object_new_int64(render.triangle_count)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"enabled_lights",json_object_new_int64(render.enabled_lights)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"volume_enabled",json_object_new_boolean(render.volume_enabled)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"volume_attached",json_object_new_boolean(render.volume_attached)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"diagnostic",json_object_new_string(render.diagnostic)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"cancel_requested",json_object_new_boolean(render.cancel_requested)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"completed_subpasses",json_object_new_int(render.completed_subpasses)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"total_subpasses",json_object_new_int(render.total_subpasses)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"completed_tiles",json_object_new_int64(render.completed_tiles)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"total_tiles",json_object_new_int64(render.total_tiles)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"output_verified",json_object_new_boolean(render.verified)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"image_path",json_object_new_string(render.image)))goto failure;if(!SceneEditorReceiptJsonAdd(o,"image_sha256",json_object_new_string(render.image_hash)))goto failure;if(render.settings.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL) {
        if(render.transport.valid) {
            if(!SceneEditorReceiptJsonAdd(o,"spectral_transport",RuntimeSpectralTransportSnapshot_JSON(&render.transport,false)) ||
               !SceneEditorReceiptJsonAdd(o,"spectral_transport_path",json_object_new_string(render.transport_path)) ||
               !SceneEditorReceiptJsonAdd(o,"spectral_transport_sha256",json_object_new_string(render.transport_hash)))goto failure;
        }
        if(!SceneEditorReceiptJsonAdd(o,"spectral_sampling",RuntimeSpectralSampling_JSON(&render.sampling)))goto failure;
        if(!SceneEditorReceiptJsonAdd(o,"surface_gather",json_object_new_string(render.adaptiveGather?"adaptive_scattered":"fixed")))goto failure;
        if(!SceneEditorReceiptJsonAdd(o,"expanded_surface_deposits",json_object_new_int(render.expandedDeposits)))goto failure;
        if(!SceneEditorReceiptJsonAdd(o,"surface_deposits",json_object_new_int(render.spectralDeposits)))goto failure;
        if(!SceneEditorReceiptJsonAdd(o,"volume_scatter_events",json_object_new_int64(render.scatterEvents)))goto failure;
        if(!SceneEditorReceiptJsonAdd(o,"spectral_volume_frame_sha256",json_object_new_string(render.volumeFrameSHA)))goto failure;
    }
    if (render.recording && !SceneEditorReceiptJsonAdd(o,"recorded_observation",json_object_get(render.recording))) goto failure;
    if (render.reports_lens &&
        !SceneEditorReceiptJsonAdd(o, "camera_lens", RuntimeSpectralCameraLens_JSON(render.lens))) goto failure;
    if (render.settings.shutter.mode != EDITOR_SHUTTER_OFF &&
        (!SceneEditorReceiptJsonAdd(o,"shutter_request_sha256",json_object_new_string(render.shutter_request_sha)) ||
         !SceneEditorReceiptJsonAdd(o,"shutter_renderer_sha256",json_object_new_string(render.shutter_renderer_sha)) ||
         !SceneEditorReceiptJsonAdd(o,"shutter_exposure_sha256",json_object_new_string(render.shutter_exposure_sha)))) goto failure;
    return o;
failure: json_object_put(o);return NULL;
}
static bool write_json(const char* path,json_object* o) {
    if(!o)return false;const char *bytes=json_object_to_json_string_ext(o,JSON_C_TO_STRING_PRETTY);if(!bytes)return false;
    RayTracingDurableOutput out;bool ok=ray_tracing_durable_output_begin(&out,path);if(ok) {ok=fputs(bytes,out.stream)>=0;if(ok) ok=ray_tracing_durable_output_commit(&out);else ray_tracing_durable_output_abort(&out);}return ok;
}
/* A live frame is scratch. Keep the verified BMP available for one readback,
   without journaling the document on every slider movement. */
static int live_dir = -1;
static void retire_live(void) {
    if (live_dir < 0) return;
    struct stat held, current;
    if (fstat(live_dir,&held)==0 && lstat(render.root,&current)==0 &&
        held.st_dev==current.st_dev && held.st_ino==current.st_ino) {
        unlinkat(live_dir,"frame.bmp",0);
        rmdir(render.root);
    }
    close(live_dir);
    live_dir=-1;
}
static bool persist(void) {
    if (render.settings.lens_live) return true;
    if(render.transport.valid) {
        json_object *detail=RuntimeSpectralTransportSnapshot_JSON(&render.transport,true);
        bool written=write_json(render.transport_path,detail) && ray_tracing_sha256_file(render.transport_path,render.transport_hash);
        if(detail)json_object_put(detail);
        if(!written) {render.receipt_pending=true;snprintf(render.diagnostic,sizeof(render.diagnostic),"V3 transport report publication failed; retry this receipt ID.");return false;}
    }
    json_object *o=receipt();bool ok=write_json(render.receipt,o);render.receipt_pending=!ok;
    if(!ok)snprintf(render.diagnostic,sizeof(render.diagnostic),"Render receipt publication failed.");
    if(o)json_object_put(o);return ok;
}
static void release(void) {
    RuntimeNative3DAsyncRenderJob_Destroy(render.job);render.job=NULL;
    RayTracingDeepRenderSession_Reset(&render.session);RayTracingDeepRenderDesktopRenderUnit_Destroy(&render.unit);RayTracingDeepRenderListener_Destroy(&render.listener);
    if(render.config_owned) {animSettings=render.saved_config;render.config_owned=false;}
    render.active=false;
}
/* Read the same geometry and projector that produced the preview. The bounded
 * pick map outlives the render frame so a later click cannot see another pose. */
static void capture_focus_depths(const RuntimeNative3DPreparedFrame *frame) {
    const RuntimeCameraProjector3D *camera = &frame->projector;
    const int width = render.settings.width, height = render.settings.height;
    if (camera->viewportWidth != width || camera->viewportHeight != height) return;
    const RuntimeScene3D *scene = frame->traceScene ? frame->traceScene : &frame->scene;
    render.focus_depths = calloc((size_t)width * height, sizeof(*render.focus_depths));
    if (!render.focus_depths) return;
    const bool previous = RuntimeRay3D_SetInclusiveTriangleEdges(true);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Ray3D ray = RuntimeCameraProjector3D_MakePrimaryRay(camera, x, y);
            ray.hasDifferentials = false;
            HitInfo3D hit;
            if (RuntimeRay3D_TraceSceneFirstHit(scene, &ray, 1e-7,
                                               RUNTIME_RAY_3D_UNBOUNDED_SCENE_DISTANCE, &hit)) {
                const double depth = vec3_dot(vec3_sub(hit.position, camera->origin), camera->forward);
                render.focus_depths[(size_t)y * width + x] = (float)depth;
            }
        }
    }
    RuntimeRay3D_SetInclusiveTriangleEdges(previous);
}

bool SceneEditorRenderPickFocus(const char *job_id, int frame, int x, int y,
                                double *depth_m, char *diagnostic, size_t size) {
    if (!depth_m || !job_id || !*job_id || strcmp(SceneEditorRenderLatestId(), job_id) ||
        !render.settings.lens_preview || !render.verified || render.active ||
        render.scene_revision != SceneEditorDocumentRevision() || render.settings.frame != frame ||
        !render.focus_depths)
        return refuse(diagnostic, size, "Refresh preview before picking focus.");
    const int width = render.settings.width, height = render.settings.height;
    if (x < 0 || x >= width || y < 0 || y >= height)
        return refuse(diagnostic, size, "Pick inside the camera image.");
    const double depth = render.focus_depths[(size_t)y * width + x];
    if (!(depth > 0))
        return refuse(diagnostic, size, "No surface here. Try another point.");
    *depth_m = depth;
    return true;
}

static bool start_shutter(json_object *request, const char *helper, char *message, size_t size) {
    char path[4096];
    snprintf(path, sizeof(path), "%s/request.json", render.root);
    bool ready = write_json(path, request) && ray_tracing_sha256_file(path, render.shutter_request_sha) &&
                 ray_tracing_sha256_file(helper, render.shutter_renderer_sha);
    if (ready) {
        snprintf(render.image, sizeof(render.image), "%s/capture/still.bmp", render.root);
        SceneEditorTimelinePause();
        render.shutter_child = SceneEditorShutterLaunch(helper, render.root);
    }
    render.active = render.shutter_child > 0;
    strcpy(render.state, render.active ? "rendering" : "failed");
    if (!render.active) strcpy(render.diagnostic, "Could not launch the native shutter renderer.");
    if (!persist() && render.active) {
        kill(render.shutter_child, SIGKILL);
        while (waitpid(render.shutter_child, NULL, 0) < 0 && errno == EINTR) {}
        render.shutter_child = 0;
        render.active = false;
        strcpy(render.state, "failed");
    }
    return render.active || refuse(message, size, render.diagnostic);
}

static bool start_frame(const char* id,const SceneEditorRenderOptions* o,unsigned long long revision,const TimelineSample *pin,char* message,size_t size) {
    if(render.receipt_pending && !persist()) return refuse(message,size,"Prior render receipt publication is pending; repair its destination before another render.");
    if(!SceneEditorDocumentIsOpen() || revision!=SceneEditorDocumentRevision() || !valid_id(id) || !SceneEditorRenderOptionsValid(o)) return refuse(message,size,"Invalid render identity/settings or stale scene revision.");
    if(render.active || RayTracingDeepRenderDesktopHost_HasActiveWork()) return refuse(message,size,"A native render already owns the exclusive render context.");
    if(animSettings.spaceMode!=SPACE_MODE_3D || (animSettings.causticMode3D!=0 && o->integrator!=RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL)) return refuse(message,size,"Editor frame render requires native 3D with caustics off.");
    if(SceneEditorCommandInteractionActive()) return refuse(message,size,"Finish or cancel the active editor operation before rendering.");
    const bool shutter = o->shutter.mode != EDITOR_SHUTTER_OFF;
    char saved_sha[65], actual_sha[65], helper[4096];
    if (shutter && (!SceneEditorDocumentSavedSHA256(saved_sha) ||
        !ray_tracing_sha256_file(SceneEditorDocumentPath(), actual_sha) || strcmp(saved_sha, actual_sha)))
        return refuse(message,size,"Save the open scene and reopen any external edits before rendering a shutter exposure.");
    if (shutter && !SceneEditorShutterHelper(helper,sizeof(helper)))
        return refuse(message,size,"The native shutter render helper is unavailable in this build.");
    RuntimeSpectralPencil profile={0};
    if(!shutter && o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL &&
       !RuntimeSpectralProfile_FromScene(document_authoring_root(),SceneEditorDocumentPath(),
           o->deposition==EDITOR_SPECTRAL_SURFACE,&profile))
        return refuse(message,size,"Invalid saved V3 spectral transport profile.");
    if(o->spectral_camera_samples || o->spectral_workers || o->spectral_wavelength) {
        if(RuntimeSpectralTransport_Route(&profile)==RUNTIME_SPECTRAL_UNRESOLVED)RuntimeSpectralSurfacePath_Defaults(&profile);
        if(!profile.surface_path.enabled)return refuse(message,size,"Film override requires ordinary V3 surface transport.");
        if(o->spectral_camera_samples)profile.surface_path.samples=o->spectral_camera_samples;
        profile.surface_path.film_worker_limit=o->spectral_workers;
        if(o->spectral_wavelength) {
            profile.surface_path.observer_sampling=o->spectral_wavelength>=2;
            profile.surface_path.paired_sampling=o->spectral_wavelength==3;
        }
    }
    RuntimeSpectralCameraLens effective_lens = {0};
    const bool reports_lens = o->integrator == RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL &&
        !o->deposition && SceneEditorSpectralLensRead(&effective_lens);
    if ((o->override_lens || o->lens_preview) && !reports_lens)
        return refuse(message, size, "Lens controls require ordinary V3 surface transport.");
    if (o->override_lens) {
        effective_lens = o->lens;
        if (!shutter) {
            if (RuntimeSpectralTransport_Route(&profile)==RUNTIME_SPECTRAL_UNRESOLVED &&
                effective_lens.aperture_diameter_m > 0)
                RuntimeSpectralSurfacePath_Defaults(&profile);
            profile.surface_path.lens_focus_locked = true;
            profile.surface_path.lens_focus_distance_m = effective_lens.focus_distance_m;
            profile.surface_path.lens_aperture_diameter_m = effective_lens.aperture_diameter_m;
            profile.surface_path.lens_model = effective_lens.model;
            profile.surface_path.lens_definition = effective_lens.definition;
        }
    }
    if (o->lens_preview) profile.surface_path.linear_components = false;
    if(o->deposition) {
        if (!profile.map.enabled)
            return refuse(message,size,"Photon deposition needs a metric scene with a valid spectral_transport_v1 surface map.");
        if (o->gather!=EDITOR_GATHER_SCENE) profile.map.adaptive_scattered=(o->gather==EDITOR_GATHER_ADAPTIVE);
        if (o->spectral_sampling==1) profile.sampling=RuntimeSpectralSampling_Defaults();
        if (o->spectral_sampling==2) profile.sampling.enabled=false;
        if (o->spectral_max_passes && profile.sampling.enabled) profile.sampling.max_passes=o->spectral_max_passes;
        if(profile.sampling.enabled && profile.sampling.max_passes && profile.sampling.max_passes<profile.sampling.min_passes)
            return refuse(message,size,"V3 maximum passes must be at least the saved minimum passes.");
        if (o->spectral_photons) profile.map.samples=o->spectral_photons;
        profile.exposure=ldexp(profile.exposure,o->spectral_exposure_stops);
        if (o->deposition==EDITOR_SPECTRAL_SURFACE_VOLUME && !profile.volume.kind)
            return refuse(message,size,"Surface + volume needs a participating_volume_v1 in this scene's spectral profile.");
    }
    char root[4096],parent[4096];if(!path_for(id,root,sizeof(root))) return false;strcpy(parent,root);*strrchr(parent,'/')=0;
    if(!directory(parent,true)) return refuse(message,size,"Cannot create contained render root (symlinks are refused).");
    if(mkdir(root,0700)!=0) return refuse(message,size,"Render ID already exists or output is unavailable; inspect that ID rather than resubmitting.");
    int scratch = -1;
    if (o->lens_live && (scratch=open(root,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC))<0)
        return refuse(message,size,"Preview scratch unavailable.");
    release();
    retire_live();
    live_dir=scratch;
    free(render.focus_depths);
    if (render.recording) json_object_put(render.recording);
    memset(&render,0,sizeof(render));
    render.settings = *o;
    if (!o->lens_preview) {
        if (!pin) options = *o;
        strcpy(final_id, id);
        strcpy(final_scene, SceneEditorDocumentPath());
    }
    render.generation=++generation;
    render.reports_lens = reports_lens;
    render.lens = effective_lens;
    strcpy(render.id,id);strcpy(render.root,root);snprintf(render.image,sizeof(render.image),"%s/frame.bmp",root);snprintf(render.receipt,sizeof(render.receipt),"%s/job.json",root);snprintf(render.scene,sizeof(render.scene),"%s",SceneEditorDocumentPath());render.scene_revision=revision;strcpy(render.state,"preparing");
    if (shutter) {
        strcpy(render.source_hash, saved_sha);
        json_object *request = SceneEditorShutterRequest(&o->shutter,o->frame,o->width,o->height,saved_sha,
                                                       render.diagnostic,sizeof(render.diagnostic));
        if (request && o->override_lens && !SceneEditorReceiptJsonAdd(request, "camera_lens",
                RuntimeSpectralCameraLens_JSON(o->lens))) {
            json_object_put(request);
            request = NULL;
            snprintf(render.diagnostic, sizeof(render.diagnostic), "Could not serialize the job lens.");
        }
        if (!request) {
            strcpy(render.state,"failed");
            (void)persist();
            return refuse(message,size,render.diagnostic);
        }
        bool accepted = start_shutter(request,helper,message,size);
        json_object_put(request);
        if (accepted) capture_observe("render.started",revision,id,NULL,NULL);
        return accepted;
    }
    char source[4096];snprintf(source,sizeof(source),"%s/source_snapshot.json",root);json_object* scene=document_authoring_root();const char* bytes=json_object_to_json_string_ext(scene,JSON_C_TO_STRING_PRETTY);
    if(!o->lens_live && (!ray_tracing_sha256_bytes(bytes,strlen(bytes),render.source_hash) || !write_json(source,scene))) {strcpy(render.state,"failed");strcpy(render.diagnostic,"Source snapshot publication failed.");persist();return refuse(message,size,render.diagnostic);}
    SceneEditorTimelinePause();render.saved_config=animSettings;render.config_owned=true;
    if(o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL) animSettings.causticMode3D=0;
    animSettings.interactiveMode=false;animSettings.deepRenderMode=true;animSettings.useTiledRenderer=true;animSettings.tilePreviewEnabled=false;animSettings.renderScale3D=1;animSettings.integratorMode3D=o->integrator;animSettings.temporalFrames3D=o->temporal_frames;
    RayTracingDeepRenderSession_Init(&render.session);RayTracingDeepRenderListener_Init(&render.listener);RayTracingDeepRenderDesktopRenderUnit_Init(&render.unit);render.job=RuntimeNative3DAsyncRenderJob_Create();
    RayTracingDeepRenderSessionDesc session={.startFrameIndex=o->frame,.frameCount=1,.initialGeneration=render.generation};
    RayTracingDeepRenderDesktopStartDesc desc={.generation=render.generation,.fixedSampleSequence=o->sample_sequence,.absoluteFrameIndex=o->frame,.frameCount=1,.outputWidth=o->width,.outputHeight=o->height,.outputRoot=root,.frameDirectory=root,.finalFramePath=render.image,.spectralProfile=o->integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL?&profile:NULL};
    if (pin) { desc.subframeNumerator=pin->subframe_numerator;desc.subframeDenominator=pin->subframe_denominator; }
    const char* reason="Native render allocation/session failed.";
    if(!render.job || !RayTracingDeepRenderSession_Begin(&render.session,&session) || RayTracingDeepRenderDesktopRenderUnit_Start(&render.unit,&render.session,render.job,&desc,&reason)!=RAY_TRACING_DEEP_RENDER_DESKTOP_START_READY) {
        snprintf(render.diagnostic,sizeof(render.diagnostic),"%s",reason);strcpy(render.state,"failed");release();persist();return refuse(message,size,render.diagnostic);
    }
    const RuntimeNative3DRenderRequestSnapshot* snapshot=&render.session.frameRequest.renderSnapshot;
    render.sample_sequence=snapshot->sampling.sampleSequence;
    render.primitive_count=snapshot->preparedPrimitiveCount;render.triangle_count=snapshot->preparedTriangleCount;render.enabled_lights=snapshot->enabledLightCount;render.volume_enabled=snapshot->volumeEnabled;render.volume_attached=snapshot->volumeAttached;
    const RuntimeSpectralFrame *spectral=render.session.frameRequest.preparedFrame.spectralFrame;
    if (pin) {
        render.recording=SceneEditorCloudObservation(&render.session.frameRequest.preparedFrame.evaluatedScene);
        if (!render.recording) { RuntimeNative3DAsyncRenderJob_ShutdownCancelFirst(render.job);release();
            strcpy(render.state,"failed");persist();return refuse(message,size,"Recorded observation unavailable."); }
    }
    if (spectral) {
        if (render.reports_lens) render.lens.focus_distance_m = spectral->profile.surface_path.lens_focus_distance_m;
        if(!RuntimeSpectralTransport_Capture(&render.session.frameRequest.preparedFrame,false,&render.transport)) {
            RuntimeNative3DAsyncRenderJob_ShutdownCancelFirst(render.job);release();strcpy(render.state,"failed");persist();return refuse(message,size,"V3 transport snapshot unavailable.");
        }
        snprintf(render.transport_path,sizeof(render.transport_path),"%s/transport.json",root);
        render.sampling.enabled=spectral->profile.sampling.enabled;
        render.spectralDeposits=spectral->stats.deposits;
        render.adaptiveGather=spectral->stats.adaptive_scattered;
        render.expandedDeposits=spectral->stats.expanded_deposits;
        render.enabled_lights=spectral->profile.surface_path.enabled?render.transport.readout.surface_path.source_count:spectral->profile.map.source_count;
        render.enabled_lights+=render.transport.readout.surface_path.thermal_sources;
        for (int i=0;i<spectral->stats.band_count;++i) render.scatterEvents+=spectral->stats.bands[i].collisions;
        snprintf(render.volumeFrameSHA,sizeof(render.volumeFrameSHA),"%s",spectral->stats.volume_frame_sha);
        render.volume_enabled=render.volume_attached=spectral->profile.surface_path.enabled?
            (spectral->profile.surface_path.medium || spectral->profile.surface_path.thermal_volume.id[0]):
            spectral->profile.volume.kind!=SPECTRAL_VOLUME_NONE;
    }
    render.active=true;render.total_subpasses=render.unit.temporalFrames;strcpy(render.state,"rendering");if(!persist()) {RuntimeNative3DAsyncRenderJob_ShutdownCancelFirst(render.job);release();strcpy(render.state,"failed");return refuse(message,size,render.diagnostic);}
    capture_observe("render.started",revision,id,NULL,NULL);
    return true;
}
bool SceneEditorRenderStart(const char* id,const SceneEditorRenderOptions* o,unsigned long long revision,char* message,size_t size) {
    return start_frame(id,o,revision,NULL,message,size);
}
bool SceneEditorCloudRender(const char *id, TimelineSample sample, unsigned long long revision,
                            char *message,size_t size) {
    if (!ParticleRecordingActive() || !sample.subframe_denominator || sample.subframe_numerator>=sample.subframe_denominator ||
        sample.absolute_frame<0 || sample.absolute_frame>INT_MAX)
        return refuse(message,size,"Choose a recorded sample.");
    SceneEditorRenderOptions current=SceneEditorRenderOptionsGet();
    SceneEditorRenderOptions o={.width=current.width, .height=current.height,
        .frame=(int)sample.absolute_frame, .temporal_frames=1,
        .integrator=RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL};
    return start_frame(id,&o,revision,&sample,message,size);
}
bool SceneEditorRenderCancel(const char* id,char* message,size_t size) {
    if(!render.active || !valid_id(id) || strcmp(id,render.id)) return refuse(message,size,"Only the current active render ID can be canceled.");
    render.cancel_requested=true;strcpy(render.state,"canceling");if (render.shutter_child > 0) kill(render.shutter_child, SIGKILL);
    else RuntimeNative3DAsyncRenderJob_RequestCancel(render.job);
    persist();return true;
}
static void capture_terminal(void) {
    capture_observe(render.verified ? "render.verified" :
                    !strcmp(render.state,"canceled") ? "render.canceled" : "render.failed",
                    render.scene_revision,render.id,NULL,NULL);
}
void SceneEditorRenderPoll(void) {
    if(!render.active){if(render.receipt_pending)(void)persist();return;}
    if (render.shutter_child > 0) {
        int status = 0;
        pid_t result = waitpid(render.shutter_child, &status, WNOHANG);
        if (!result || (result < 0 && errno == EINTR)) return;
        render.shutter_child = 0;
        render.active = false;
        render.verified = !render.cancel_requested && result > 0 && WIFEXITED(status) && !WEXITSTATUS(status) &&
            SceneEditorShutterVerify(render.root,render.source_hash,render.shutter_request_sha,
                                     render.shutter_renderer_sha,render.image_hash,render.shutter_exposure_sha) &&
            RayTracingDeepRenderCompletion_VerifyFrameBMP(render.image,render.settings.width,render.settings.height,NULL);
        strcpy(render.state,render.cancel_requested ? "canceled" : render.verified ? "completed" : "failed");
        if (!render.verified)
            strcpy(render.diagnostic,render.cancel_requested ? "Shutter canceled; no result accepted." :
                "Shutter render failed verification. See renderer.log in the job directory.");
        capture_terminal();
        (void)persist();
        return;
    }
    RuntimeNative3DAsyncRenderTileProgressSnapshot progress;
    if(RuntimeNative3DAsyncRenderProgressBuffer_CopyLatestTileProgress(render.unit.progress,render.generation,&progress) && progress.valid) {
        render.completed_subpasses=progress.completedSubpasses;render.total_subpasses=progress.totalSubpasses;render.completed_tiles=progress.completedTilesInSubpass;render.total_tiles=progress.totalTilesInSubpass;
    }
    RayTracingDeepRenderListenerPollResult poll;
    if(!RayTracingDeepRenderListener_Poll(&render.listener,&render.session,render.unit.progress,render.job,NULL,NULL,&poll)) {
        strcpy(render.diagnostic,"Native progress listener failed.");strcpy(render.state,"failed");RuntimeNative3DAsyncRenderJob_ShutdownCancelFirst(render.job);
        (void)RuntimeSpectralTransport_Capture(&render.session.frameRequest.preparedFrame,true,&render.transport);
        capture_terminal();
        release();persist();return;
    }
    if(!poll.terminalObserved) return;
    RuntimeNative3DAsyncRenderJob_Join(render.job);
    if(render.session.frameRequest.preparedFrame.spectralFrame)
        (void)RuntimeSpectralTransport_Capture(&render.session.frameRequest.preparedFrame,true,&render.transport);
    if(render.session.frameRequest.preparedFrame.spectralFrame)
        render.sampling=render.session.frameRequest.preparedFrame.spectralFrame->sampling;
    if(render.cancel_requested || poll.jobResult.canceled || poll.jobResult.cancelRequested) {strcpy(render.state,"canceled");strcpy(render.diagnostic,"Canceled; no final image published.");}
    else {
        RayTracingDeepRenderPresentationView view=RayTracingDeepRenderListener_GetView(&render.listener);RayTracingDeepRenderCompletionResult result;
        if (render.settings.lens_preview && !render.settings.lens_live && poll.jobResult.succeeded && poll.jobResult.published)
            capture_focus_depths(&render.session.frameRequest.preparedFrame);
        bool ok=RayTracingDeepRenderCompletion_Process(&render.session,render.job,&poll,&view,NULL,&result);
        render.verified=ok && result.outputVerified && result.sessionCompleted && ray_tracing_sha256_file(render.image,render.image_hash);
        render.completed_subpasses=(int)poll.jobResult.completionValue;
        strcpy(render.state,render.verified?"completed":"failed");snprintf(render.diagnostic,sizeof(render.diagnostic),"%s",RayTracingDeepRenderCompletionStatus_Name(result.status));
    }
    if (!render.verified) {
        free(render.focus_depths);
        render.focus_depths = NULL;
    }
    if(render.sampling.enabled) render.total_subpasses=render.completed_subpasses=render.sampling.passes;
    capture_terminal();
    release();(void)persist(); /* A receipt failure does not roll back committed image bytes. */
}
void SceneEditorRenderShutdown(void) {
    SceneEditorRenderPanelReset();
    if (render.shutter_child > 0) {
        render.cancel_requested = true;
        kill(render.shutter_child, SIGKILL);
        while (waitpid(render.shutter_child, NULL, 0) < 0 && errno == EINTR) {}
        render.shutter_child = 0;
        render.active = false;
        strcpy(render.state,"canceled");
        strcpy(render.diagnostic,"Editor session closed; shutter canceled.");
        capture_terminal();
        (void)persist();
    }
    if(render.active) {RuntimeNative3DAsyncRenderJob_ShutdownCancelFirst(render.job);
        (void)RuntimeSpectralTransport_Capture(&render.session.frameRequest.preparedFrame,true,&render.transport);
        render.cancel_requested=true;strcpy(render.state,"canceled");strcpy(render.diagnostic,"Editor session closed; render canceled.");capture_terminal();release();persist();}
    else release();
    retire_live();
    if (render.recording) json_object_put(render.recording);render.recording=NULL;
    free(render.focus_depths);
    render.focus_depths = NULL;
}
static json_object* render_read_json(SceneEditorRenderOptions selected,const char *id,bool active) {
    json_object *o=json_object_new_object();if(!o)return NULL;
    if(!SceneEditorReceiptJsonAdd(o,"fixed_sampling_supported",json_object_new_boolean(true)) ||
       !SceneEditorReceiptJsonAdd(o,"settings",options_json(selected)) ||
       !SceneEditorReceiptJsonAdd(o,"active",json_object_new_boolean(active)) ||
       !SceneEditorReceiptJsonAdd(o,"latest_job_id",json_object_new_string(id))){json_object_put(o);return NULL;}
    return o;
}
json_object* SceneEditorRenderRead(void) {
    SceneEditorRenderPoll();return render_read_json(SceneEditorRenderOptionsGet(),SceneEditorRenderLatestId(),render.active);
}
json_object* SceneEditorRenderJobRead(const char* id,bool results,char* message,size_t size) {
    SceneEditorRenderPoll();char root[4096],path[4096];struct stat st;
    if(!path_for(id,root,sizeof(root))) {refuse(message,size,"Invalid render ID.");return NULL;}
    char parent[4096];strcpy(parent,root);*strrchr(parent,'/')=0;
    if(!directory(parent,false) || !directory(root,false)) {refuse(message,size,"Render ID is unavailable.");return NULL;}
    snprintf(path,sizeof(path),"%s/job.json",root);json_object* o=NULL;
    if(!strcmp(id,render.id) && !strcmp(render.scene,SceneEditorDocumentPath())) o=receipt();else if(lstat(path,&st)==0 && S_ISREG(st.st_mode) && st.st_size>0 && st.st_size<65536) o=json_object_from_file(path);
    if(!o || !get(o,"scene_path") || strcmp(json_object_get_string(get(o,"scene_path")),SceneEditorDocumentPath()) || !get(o,"job_id") || strcmp(json_object_get_string(get(o,"job_id")),id)) {if(o) json_object_put(o);refuse(message,size,"Render receipt identity is invalid.");return NULL;}
    if(!json_object_is_type(get(o,"state"),json_type_string) || !json_object_is_type(get(o,"image_sha256"),json_type_string) || !json_object_is_type(get(o,"settings"),json_type_object)) {json_object_put(o);refuse(message,size,"Render receipt fields are invalid.");return NULL;}
    const char* state=json_object_get_string(get(o,"state"));
    if((!strcmp(state,"rendering") || !strcmp(state,"preparing") || !strcmp(state,"canceling")) && (!render.active || strcmp(render.id,id))) {
        if(!SceneEditorReceiptJsonAdd(o,"state",json_object_new_string("interrupted")) || !SceneEditorReceiptJsonAdd(o,"diagnostic",json_object_new_string("No render in this editor session owns this receipt; inspect before a new request.")))goto allocation_failure;
    }
    if(results) {
        json_object *exposure = get(o,"shutter_exposure_sha256");
        snprintf(path,sizeof(path),exposure ? "%s/capture/still.bmp" : "%s/frame.bmp",root);json_object* settings=get(o,"settings");char sha[65];bool verified=!strcmp(json_object_get_string(get(o,"state")),"completed") && json_object_get_boolean(get(o,"output_verified")) && RayTracingDeepRenderCompletion_VerifyFrameBMP(path,json_object_get_int(get(settings,"width")),json_object_get_int(get(settings,"height")),NULL) && ray_tracing_sha256_file(path,sha) && !strcmp(sha,json_object_get_string(get(o,"image_sha256")));
        if (verified && exposure) {
            char image_sha[65], exposure_sha[65];
            verified = SceneEditorShutterVerify(root,json_object_get_string(get(o,"source_sha256")),
                    json_object_get_string(get(o,"shutter_request_sha256")),json_object_get_string(get(o,"shutter_renderer_sha256")),
                    image_sha,exposure_sha) && !strcmp(exposure_sha,json_object_get_string(exposure)) &&
                    !strcmp(image_sha,sha);
        }
        if(!SceneEditorReceiptJsonAdd(o,"artifact_integrity",json_object_new_boolean(verified)) || !SceneEditorReceiptJsonAdd(o,"image_path",json_object_new_string(path)))goto allocation_failure;
    }
    return o;
allocation_failure:
    json_object_put(o);refuse(message,size,"Render result allocation failed; retry the same ID.");return NULL;
}
