/* Local qualification only. A pinned, trusted pack in a private working
 * directory. Never selected by the managed worker protocol or advertised
 * as a deployable capability. The caller independently verifies results. */
#include <json-c/json.h>
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static const char *studio_string(json_object *obj,const char *key) {
    json_object *v=json_object_object_get(obj,key);
    return json_object_is_type(v,json_type_string) ? json_object_get_string(v) : "";
}

static bool studio_matches(const char *path,const char *hash) {
    struct stat st;
    char digest[65];
    return !lstat(path,&st) && S_ISREG(st.st_mode) && ray_tracing_sha256_file(path,digest)
        && !strcmp(hash,digest);
}

static bool studio_files(json_object *files,const char *pin) {
    if (!studio_matches("batch.json",pin) || !json_object_is_type(files,json_type_object)) return false;
    json_object_object_foreach(files,path,value) {
        if (!*path || *path=='/' || strstr(path,"..") || !json_object_is_type(value,json_type_string)
            || !studio_matches(path,json_object_get_string(value))) return false;
    }
    return true;
}

static bool studio_digest(json_object *row,const char *key,const char *path) {
    char hash[65];
    if (!ray_tracing_sha256_file(path,hash)) return false;
    json_object_object_add(row,key,json_object_new_string(hash));
    return true;
}

static bool studio_result(int index,json_object *row,const char *context) {
    char path[96];
    snprintf(path,sizeof(path),"request_%d.json",index);
    json_object *request=json_object_from_file(path);
    if (!request) return false;
    const char *id=studio_string(request,"run_id");
    bool ok=*id && studio_digest(row,"request",path);
    json_object_object_add(row,"index",json_object_new_int(index));
    json_object_object_add(row,"run_id",json_object_new_string(id));
    for (int pass=0;ok && pass<2;++pass) {
        const char *op=pass?"render":"preflight";
        snprintf(path,sizeof(path),"%s_%d.json",op,index);
        json_object *summary=json_object_from_file(path);
        ok=summary && !strcmp(studio_string(summary,"context_sha256"),context)
            && !strcmp(studio_string(summary,"run_id"),id)
            && !strcmp(studio_string(summary,"schema_version"),"ray_tracing_headless_summary_v1")
            && json_object_get_int(json_object_object_get(summary,"frames_rendered"))==pass
            && json_object_get_boolean(json_object_object_get(summary,"scene_applied"))
            && studio_digest(row,op,path);
        json_object_put(summary);
    }
    json_object_put(request);
    snprintf(path,sizeof(path),"output_%d/frames/frame_0000.bmp",index);
    json_object_object_add(row,"path",json_object_new_string(path));
    return ok && studio_digest(row,"bmp",path);
}

static int studio_local(const char *cli,const char *pin,const char *runtime_hash) {
    struct stat st;
    char binary[65];
    if (!cli || cli[0]!='/' || !ray_tracing_sha256_is_valid_hex(runtime_hash) ||
        !studio_matches("batch.json",pin) || !ray_tracing_sha256_file(cli,binary) ||
        lstat("receipt.json",&st)==0 || errno!=ENOENT) return 2;
    json_object *batch=json_object_from_file("batch.json");
    if (!batch) return 2;
    json_object *files=json_object_object_get(batch,"files");
    json_object *rows=json_object_object_get(batch,"rows");
    const char *schema=studio_string(batch,"schema");
    bool poses=!strcmp(schema,"optic_studio_poses_v1") || !strcmp(schema,"optic_studio_poses_v2");
    bool pinned=!strcmp(schema,"optic_studio_poses_v2") || !strcmp(schema,"optic_studio_stills_v2");
    const char *context=studio_string(batch,"context_sha256");
    int code=2;
    char ids[16][16],*args[20]={(char *)cli,poses?"--studio-poses":"--studio-batch","--render"};
    if (pinned ? (!ray_tracing_sha256_is_valid_hex(context) ||
                  strcmp(context,studio_string(files,"config/identity.json"))) : *context!=0) goto done;
    if ((!poses && !pinned && strcmp(schema,"optic_studio_stills_v1")) || !studio_files(files,pin) ||
        !json_object_is_type(rows,json_type_array)) goto done;
    size_t count=json_object_array_length(rows);
    if (!count || count>16) goto done;
    int previous=-1;
    for (size_t i=0;i<count;++i) {
        json_object *row=json_object_array_get_idx(rows,i);
        json_object *v=json_object_object_get(row,"index");
        int64_t n=json_object_get_int64(v);
        if (!json_object_is_type(v,json_type_int) || n<=previous || n>INT_MAX) goto done;
        previous=(int)n;
        char path[64];
        snprintf(path,sizeof(path),"request_%d.json",previous);
        if (!*studio_string(files,path)) goto done;
        snprintf(path,sizeof(path),"scene_%d.json",previous);
        const char *hash=studio_string(files,poses?path:"scene.json");
        if (!*hash || strcmp(hash,studio_string(json_object_object_get(row,"origin"),"runtime"))) goto done;
        snprintf(ids[i],sizeof(ids[i]),"%d",previous);
        args[3+i]=ids[i];
    }
    pid_t child=fork();
    if (child<0) goto done;
    if (!child) {
        if (setenv("RAY_TRACING_RENDERER_BUILD_SHA256",binary,1)) _exit(126);
        execv(cli,args);
        _exit(127);
    }
    int status;
    pid_t waited;
    do { waited=waitpid(child,&status,0); } while (waited<0 && errno==EINTR);
    if (waited!=child || !WIFEXITED(status) || WEXITSTATUS(status)!=0 ||
        !studio_files(files,pin) || !studio_matches(cli,binary)) goto done;
    json_object *receipt=json_object_new_object(),*results=json_object_new_array();
    json_object_object_add(receipt,"schema",json_object_new_string("optic_studio_results_v1"));
    json_object_object_add(receipt,"batch",json_object_new_string(pin));
    json_object_object_add(receipt,"cli",json_object_new_string(binary));
    json_object_object_add(receipt,"worker",json_object_new_string(runtime_hash));
    if (pinned) json_object_object_add(receipt,"context_sha256",json_object_new_string(context));
    json_object_object_add(receipt,"rows",results);
    bool ok=true;
    for (size_t i=0;ok && i<count;++i) {
        json_object *row=json_object_new_object();
        json_object_array_add(results,row);
        ok=studio_result(atoi(ids[i]),row,context);
    }
    if (ok) {
        FILE *out=fopen("receipt.json","wx");
        if (out) {
            int written=fprintf(out,"%s\n",json_object_to_json_string_ext(receipt,JSON_C_TO_STRING_PLAIN));
            if (fclose(out)==0 && written>0) code=0;
        }
    }
    json_object_put(receipt);
done:
    json_object_put(batch);
    return code;
}
