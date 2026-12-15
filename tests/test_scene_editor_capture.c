/* Pass a fresh absolute session directory as argv[1]. */
#include "editor/scene_editor_capture.h"
#include <assert.h>
#include <dirent.h>

static int count_events(const char *dir) {
    DIR *directory=opendir(dir);
    assert(directory);
    int count=0;
    struct dirent *entry;
    while ((entry=readdir(directory))) {
        if (!strcmp(entry->d_name,".") || !strcmp(entry->d_name,"..")) continue;
        assert(!strncmp(entry->d_name,"optic-",6));
        char path[4096];
        snprintf(path,sizeof path,"%s/%s",dir,entry->d_name);
        json_object *row=json_object_from_file(path);
        assert(row && !strstr(json_object_to_json_string(row),"secret"));
        json_object *details=json_object_object_get(row,"parameters");
        if (!strcmp(json_object_get_string(json_object_object_get(row,"kind")),"camera"))
            assert(json_object_get_int(json_object_object_get(details,"yaw_degrees"))==45);
        json_object_put(row);
        count++;
    }
    closedir(directory);
    return count;
}

int main(int argc,char **argv) {
    assert(argc==2 && !mkdir(argv[1],0700));
    unsetenv("OPTIC_CAPTURE_DIR");
    capture_observe("object.create",1,NULL,NULL,NULL);
    assert(!setenv("OPTIC_CAPTURE_DIR",argv[1],1));
    capture_observe("object.read",1,NULL,NULL,NULL);
    assert(!chmod(argv[1],0755));
    capture_observe("object.create",1,NULL,NULL,NULL);
    assert(!chmod(argv[1],0700));
    assert(!count_events(argv[1]));
    json_object *params=json_tokener_parse("{\"object_id\":\"sphere1\",\"name\":\"secret\",\"path\":\"/secret\",\"value\":\"secret\",\"yaw_degrees\":45}");
    capture_observe("camera.set_pose",2,NULL,params,NULL);
    json_object_put(params);
    capture_observe("render.started",2,"proof",NULL,NULL);
    capture_observe("render.verified",2,"proof",NULL,NULL);
    capture_observe("render.failed",3,"retry",NULL,NULL);
    capture_observe("render.canceled",4,"other",NULL,NULL);
    assert(count_events(argv[1])==5);
    return 0;
}
