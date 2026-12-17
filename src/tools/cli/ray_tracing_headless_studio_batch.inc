/* A trusted, private working directory contains one scene or indexed poses and indexed v1
 * still requests. Keep native zero-based scene sampling separate from the
 * caller's source addresses. No worker or queue authority is implied. */
#include "app/ray_tracing_request_utils.h"
#include <errno.h>
#include <sys/stat.h>

#define STUDIO_BATCH_MAX 16

static bool studio_path_unused(const char *path) {
    struct stat info;
    return lstat(path,&info)!=0 && errno==ENOENT;
}

#include "ray_tracing_studio_defaults.inc"

static int studio_batch(int argc,char **argv,RayTracingAgentRenderRequest *request,
                        RayTracingHeadlessPreflight *report) {
    bool render=argc>=4 && !strcmp(argv[2],"--render");
    int count=argc-3;
    if (count<1 || count>STUDIO_BATCH_MAX || (!render && strcmp(argv[2],"--preflight"))) {
        ray_tracing_render_headless_usage(argv[0]);
        return 2;
    }
    char hashes[STUDIO_BATCH_MAX][65],scene_hash[STUDIO_BATCH_MAX][65],current[65],scene[PATH_MAX];
    int width=0,height=0,passes=0;
    const bool poses=!strcmp(argv[1],"--studio-poses");

    char digest[65]={0};
    if (!studio_batch_context(poses,digest)) {
        fprintf(stderr,"studio batch defaults missing or inconsistent\n");
        return 2;
    }
    /* Finish every preflight before publishing even the first image. */
    for (int pass=0;pass<=(int)render;++pass) {
        long previous=-1;
        for (int i=0;i<count;++i) {
            const char *id=argv[3+i];
            char *end=NULL;
            long index=strtol(id,&end,10);
            if (!*id || *end || index<=previous || index>INT_MAX ||
                strspn(id,"0123456789")!=strlen(id) || (*id=='0' && id[1])) {
                fprintf(stderr,"studio batch needs increasing canonical nonnegative indices\n");
                return 2;
            }
            previous=index;
            char pose[64];
            snprintf(pose,sizeof(pose),"scene_%ld.json",index);
            if (!RayTracingResolveRequestInputPath(".",poses?pose:"scene.json",scene,sizeof(scene)) ||
                !ray_tracing_sha256_file(scene,current) || (pass && strcmp(current,scene_hash[i])) ||
                (!poses && i && strcmp(current,scene_hash[0]))) return 2;
            strcpy(scene_hash[i],current);
            char input[64],folder[64],summary[64],expected[PATH_MAX],diag[256]={0};
            snprintf(input,sizeof(input),"request_%ld.json",index);
            snprintf(folder,sizeof(folder),"output_%ld",index);
            snprintf(summary,sizeof(summary),"%s_%ld.json",pass?"render":"preflight",index);
            if (!studio_path_unused(folder) || !studio_path_unused(summary) ||
                !ray_tracing_sha256_file(input,current) || (pass && strcmp(current,hashes[i])) ||
                !RayTracingResolveRequestOutputPath(".",folder,expected,sizeof(expected)) ||
                !ray_tracing_agent_render_request_load_file(input,request,diag,sizeof(diag)) ||
                strcmp(request->schema_version,"ray_tracing_agent_render_request_v1") ||
                strcmp(request->runtime_scene_path,scene) || strcmp(request->output_root,expected) ||
                request->inspection_preset!=RAY_TRACING_AGENT_RENDER_PRESET_GLASS_STUDIO ||
                !request->has_camera_position_override || !request->has_camera_look_at_override ||
                !request->has_camera_zoom_override || !request->studio_environment.enabled ||
                request->overwrite || request->video_enabled || request->progress_path[0] ||
                request->summary_path[0] || request->has_compound_scene_ingestion_path ||
                request->volume_enabled || request->start_frame || request->frame_count!=1 ||
                (i && (width!=request->width || height!=request->height ||
                       passes!=request->temporal_frames))) {
                fprintf(stderr,"studio batch rejected %s (check paths, controls, sizes and fresh outputs): %s\n",input,diag);
                return 2;
            }
            width=request->width;
            height=request->height;
            passes=request->temporal_frames;
            strcpy(hashes[i],current);
            if (setenv("RAY_TRACING_REQUEST_SHA256",current,1)!=0) return 2;
            char *args[]={argv[0],"--request",input,pass?"--render":"--preflight",
                          "--summary",summary,"--summary-file-only",NULL};
            memset(request,0,sizeof(*request));
            memset(report,0,sizeof(*report));
            if (*digest && !studio_bind_defaults(digest)) return 2;
            int code=run_cli(7,args,request,report,digest);
            if (*digest && !studio_bind_defaults(digest)) return 2;
            if (code) {
                fprintf(stderr,"studio batch stopped at %ld: %s\n",index,report->diagnostics);
                return code;
            }
        }
    }
    return 0;
}
