#include "app/data_paths.h"
#include "editor/scene_editor_mesh_preview_store.h"
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>
extern char **environ;

static SDL_Rect weather_buttons[3];
static struct {
    char dir[PATH_MAX], scene[PATH_MAX], id[128];
    int index;
    pid_t pid;
    bool active, discard, final, pending;
    unsigned long long revision;
    Uint32 changed;
} weather;

static void weather_file(char path[PATH_MAX],const char *name) {
    snprintf(path,PATH_MAX,"%s/%s",weather.dir,name);
}

static void weather_revert(void) {
    SceneEditorWeatherRevert();
    weather.discard=true;
    weather.active=weather.pending=false;
    snprintf(status,sizeof(status),"Original mesh restored");
}

static void weather_start(int index,bool final) {
    const char *scene=SceneEditorDocumentPath();
    const char *renderer=getenv("OPTIC_WEATHER_RENDERER");
    const char *python=getenv("OPTIC_WEATHER_PYTHON");
    char root[PATH_MAX],script[PATH_MAX],path[PATH_MAX];
    if (weather.pid) {snprintf(status,sizeof(status),"Waiting for geometry worker");return;}
    if (!scene || !*scene || strlen(scene)>=sizeof(weather.scene) ||
        !ray_tracing_find_program_root(root,sizeof(root)) ||
        snprintf(script,sizeof(script),"%s/tools/surface_weather_preview.py",root)>=(int)sizeof(script) ||
        access(script,R_OK)!=0 || !renderer || access(renderer,X_OK)!=0) {
        snprintf(status,sizeof(status),"Set OPTIC_WEATHER_RENDERER in source build");
        return;
    }
    if (!weather.dir[0]) {
        const char *tmp=getenv("TMPDIR");
        if (snprintf(weather.dir,sizeof(weather.dir),"%s/optic-weather-XXXXXX",tmp?tmp:"/tmp")>=PATH_MAX-32 ||
            !mkdtemp(weather.dir)) {
            weather.dir[0]=0;
            snprintf(status,sizeof(status),"Cannot create weather workspace");
            return;
        }
    }
    json_object *row=current(index);
    const char *id=json_object_get_string(get(row,"object_id"));
    weather_file(path,"row.json");
    if (!id || strlen(id)>=sizeof(weather.id) ||
        json_object_to_file_ext(path,row,JSON_C_TO_STRING_PLAIN)!=0) {
        json_object_put(row);
        snprintf(status,sizeof(status),"Cannot snapshot weather graph");
        return;
    }
    strcpy(weather.id,id);
    strcpy(weather.scene,scene);
    json_object_put(row);
    weather_file(path,"message");
    unlink(path);
    char *args[]={(char*)(python?python:"python3"),"-B",script,weather.scene,(char*)renderer,
                  weather.dir,final?"bake":"preview",NULL};
    pid_t pid;
    if (posix_spawnp(&pid,args[0],NULL,NULL,args,environ)) {
        snprintf(status,sizeof(status),"Cannot launch weather Python");
        return;
    }
    weather.index=index;
    weather.revision=SceneEditorDocumentRevision();
    weather.pid=pid;
    weather.final=final;
    weather.pending=weather.discard=false;
    weather.active=true;
    snprintf(status,sizeof(status),"%s in progress",final?"Bake":"Preview");
}

static bool weather_poll(void) {
    bool changed=false;
    const char *scene=SceneEditorDocumentPath();
    if (weather.active && (!scene || strcmp(scene,weather.scene))) {
        weather_revert();
        changed=true;
    }
    if (weather.active && weather.revision!=SceneEditorDocumentRevision()) {
        weather_revert();
        snprintf(status,sizeof(status),"Scene changed. Preview again");
        changed=true;
    }
    if (weather.pid) {
        int code=0;
        pid_t done=waitpid(weather.pid,&code,WNOHANG);
        if (!done || (done<0 && errno==EINTR)) return changed;
        weather.pid=0;
        char path[PATH_MAX];
        weather_file(path,"message");
        FILE *fp=fopen(path,"r");
        char msg[200]="Weather worker failed. Check Python and NumPy";
        if (fp) {if (!fgets(msg,sizeof(msg),fp)) strcpy(msg,"No worker result"); fclose(fp);}
        weather_file(path,"mesh.bin");
        if (!weather.discard) {
            if (done<0 || !WIFEXITED(code) || WEXITSTATUS(code)!=0) {
                weather_revert();
                snprintf(status,sizeof(status),"%.195s",msg);
            } else if (!SceneEditorWeatherInstall(path,weather.id)) {
                weather_revert();
                snprintf(status,sizeof(status),"Viewport unavailable. %.190s",msg);
            } else snprintf(status,sizeof(status),"%.195s",msg);
        } else if (weather.final && done>0 && WIFEXITED(code) && !WEXITSTATUS(code))
            snprintf(status,sizeof(status),"Earlier snapshot. %.190s",msg);
        unlink(path);
        changed=true;
    }
    if (weather.pending && SDL_GetTicks()-weather.changed>=350) {
        weather.pending=false;
        weather_start(weather.index,false);
        changed=true;
    }
    return changed;
}

static void weather_edit(int index) {
    if (!weather.active || weather.index!=index) return;
    SceneEditorWeatherRevert();
    weather.revision=SceneEditorDocumentRevision();
    weather.discard=weather.pending=true;
    weather.changed=SDL_GetTicks();
    snprintf(status,sizeof(status),"Updating displacement...");
}

static void weather_shutdown(void) {
    SceneEditorWeatherRevert();
    if (weather.pid) {
        while (waitpid(weather.pid,NULL,0)<0 && errno==EINTR) {}
    }
    if (weather.dir[0]) {
        const char *files[]={"row.json","mesh.bin","message","prepared.npz","prepared.new"};
        for (size_t i=0;i<sizeof(files)/sizeof(*files);++i) {
            char path[PATH_MAX];
            weather_file(path,files[i]);
            unlink(path);
        }
        rmdir(weather.dir);
    }
    memset(&weather,0,sizeof(weather));
}
