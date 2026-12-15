#ifndef SCENE_EDITOR_CAPTURE_H
#define SCENE_EDITOR_CAPTURE_H
/* Opt-in, process-local observation only. Never propagate I/O failure into an edit. */
#include <errno.h>
#include <json-c/json.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

static inline const char *capture_kind(const char *method) {
    static const struct { const char *method, *kind; } table[] = {
        {"scene.open","scene"},{"scene.create","scene"},{"scene.save_as","scene"},
        {"scene.undo","correction"},{"scene.redo","correction"},{"scene.seek","behavior"},
        {"object.create","object"},{"object.duplicate","object"},{"object.remove","object"},
        {"object.rename","object"},{"object.set_flag","object"},{"object.set_transform","object"},
        {"viewport.frame","viewport"},{"camera.set_pose","camera"},{"lighting.set_environment","lighting"},
        {"lighting.set_primary","lighting"},{"material.assign","material"},
        {"material.preset","material"},{"material.duplicate","material"},
        {"material.set_layer_value","material"},{"material.set_graph","material"},
        {"material.response_set","material"},{"material.solid_graph_edit","material"},
        {"material.reset_mapping","material"},{"material.reset_source","material"},
        {"animation.set_key","behavior"},{"animation.move_key","behavior"},
        {"animation.delete_key","behavior"},{"animation.add_channel","behavior"},
        {"animation.remove_channel","behavior"},{"animation.set_clock","behavior"},
        {"atmosphere.set","lighting"},{"atmosphere.remove","lighting"},
        {"render.started","render_start"},{"render.verified","render_finish"},
        {"render.failed","correction"},{"render.canceled","correction"}
    };
    for (size_t i=0;i<sizeof(table)/sizeof(*table);++i)
        if (!strcmp(method,table[i].method)) return table[i].kind;
    return NULL;
}

/* Only public identifiers, short numeric vectors and scalar settings. */
static inline void capture_parameters(json_object *out,json_object *params) {
    static const char *keys[]={"object_id","source_object_id","layer_id","preset","property",
        "kind","position","position_m","rotation_degrees","scale","yaw_degrees",
        "pitch_degrees","subject_count","transition_ms","fill","intensity","radius_m","frame","value","flag"};
    for (size_t i=0;params && i<sizeof(keys)/sizeof(*keys);i++) {
        json_object *v=NULL;
        if (!json_object_object_get_ex(params,keys[i],&v) || !v) continue;
        if (json_object_is_type(v,json_type_string)) {
            const char *s=json_object_get_string(v);
            if (!strcmp(keys[i],"value") || strlen(s)>80 ||
                strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=
                (size_t)json_object_get_string_len(v)) continue;
        } else if (json_object_is_type(v,json_type_array)) {
            size_t n=json_object_array_length(v),j=0;
            if (!n || n>4) continue;
            for (;j<n;j++) {
                json_object *x=json_object_array_get_idx(v,j);
                if (!json_object_is_type(x,json_type_double) && !json_object_is_type(x,json_type_int)) break;
            }
            if (j!=n) continue;
        } else if (json_object_is_type(v,json_type_object)) continue;
        json_object_object_add(out,keys[i],json_object_get(v));
    }
}

static inline void capture_publish(const char *dir,const char *method,const char *kind,
                                   unsigned long long rev,const char *job,json_object *params,json_object *reply) {
    struct stat st;
    struct timeval now;
    const char *session=strrchr(dir,'/');
    if (*dir!='/' || !session || !*++session || strlen(session)>80 ||
        session[strspn(session,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")] ||
        gettimeofday(&now,NULL) || lstat(dir,&st) || !S_ISDIR(st.st_mode) ||
        st.st_uid!=geteuid() || (st.st_mode & 077)) return;
    char tmp[4096],path[4096];
    int n=snprintf(tmp,sizeof tmp,"%s/.optic-XXXXXX",dir);
    if (n<0 || (size_t)n+6>=sizeof tmp) return;
    int fd=mkstemp(tmp);
    if (fd<0) return;
    json_object *row=json_object_new_object(),*details=json_object_new_object();
    if (row && details) {
        capture_parameters(details,params);
        capture_parameters(details,reply);
        json_object_object_add(row,"parameters",details);
        json_object_object_add(row,"schema",json_object_new_string("optic_capture_v1"));
        json_object_object_add(row,"session_id",json_object_new_string(session));
        json_object_object_add(row,"at_us",json_object_new_int64((int64_t)now.tv_sec*1000000+now.tv_usec));
        json_object_object_add(row,"method",json_object_new_string(method));
        json_object_object_add(row,"kind",json_object_new_string(kind));
        json_object_object_add(row,"revision",json_object_new_int64((int64_t)rev));
        if (job) json_object_object_add(row,"run_id",json_object_new_string(job));
        snprintf(path,sizeof path,"%s/optic-%s.json",dir,tmp+n-6);
        const char *bytes=json_object_to_json_string_ext(row,JSON_C_TO_STRING_PLAIN);
        int complete=bytes && write(fd,bytes,strlen(bytes))==(ssize_t)strlen(bytes);
        if (!close(fd) && complete && !link(tmp,path)) {
            unlink(tmp);
            json_object_put(row);
            return;
        }
    } else {
        close(fd);
        json_object_put(details);
    }
    json_object_put(row);
    unlink(tmp);
    fprintf(stderr,"optiC capture event was not published.\n");
}

static inline void capture_observe(const char *method,unsigned long long revision,
                                   const char *job,json_object *params,json_object *reply) {
    const char *dir=getenv("OPTIC_CAPTURE_DIR");
    if (!dir || !method) return;
    const char *kind=capture_kind(method);
    int saved=errno;
    if (kind) capture_publish(dir,method,kind,revision,job,params,reply);
    errno=saved;
}
#endif
