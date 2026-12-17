/* Local v2 packs carry the exact canonical pinned-defaults identity. Only
 * the trusted pack directory can supply settings to the native loader. */
#include <dirent.h>
#include <unistd.h>

static bool studio_regular_hash(const char *path, const char *expected) {
    struct stat st;
    char actual[65];
    return expected && !lstat(path,&st) && S_ISREG(st.st_mode) &&
           ray_tracing_sha256_file(path,actual) && !strcmp(actual,expected);
}

static bool studio_config_entry(json_object *hashes, const char *name) {
    char path[128];
    snprintf(path,sizeof(path),"config/%s",name);
    json_object *hash=json_object_object_get(hashes,name);
    return json_object_is_type(hash,json_type_string) &&
           studio_regular_hash(path,json_object_get_string(hash));
}

static bool studio_bind_defaults(const char *digest) {
    static const char *fixed[]={
        "scene_config.json","animation_config.json","materials/default.json",
        "materials/emissive.json","materials/glossy.json","materials/mirror.json",
        "materials/rough_metal.json","materials/transparent.json"
    };
    char cwd[PATH_MAX];
    if (!studio_regular_hash("config/identity.json",digest) ||
        !studio_path_unused("data/runtime/scene_config.json") ||
        !studio_path_unused("data/runtime/animation_config.json") ||
        !getcwd(cwd,sizeof(cwd)) || setenv("RAY_TRACING_PROGRAM_ROOT",cwd,1)) return false;
    json_object *identity=json_object_from_file("config/identity.json");
    if (!identity) return false;
    json_object *schema=json_object_object_get(identity,"schema");
    json_object *hashes=json_object_object_get(identity,"sha256");
    json_object *slots=json_object_object_get(identity,"slot_filenames_sha256");
    bool ok=json_object_is_type(schema,json_type_string) &&
            !strcmp(json_object_get_string(schema),"optic_pinned_defaults_v1") &&
            json_object_is_type(hashes,json_type_object) &&
            (!slots || json_object_is_type(slots,json_type_object));
    int count=ok && slots ? json_object_object_length(slots) : 0;
    ok=ok && count<=10 && json_object_object_length(hashes)==8+count;
    for (int i=0;ok && i<8;i++) ok=studio_config_entry(hashes,fixed[i]);
    for (int i=6;ok && i<6+count;i++) {
        char name[64],id[16];
        snprintf(name,sizeof(name),"pinned_slots/%d.json",i);
        snprintf(id,sizeof(id),"%d",i);
        ok=studio_config_entry(hashes,name) &&
           json_object_is_type(json_object_object_get(slots,id),json_type_string);
    }
    json_object_put(identity);
    if (!ok) return false;
    /* The preset loader enumerates this directory. Reject extra files. */
    DIR *dir=opendir("config/materials");
    if (!dir) return false;
    int entries=0;
    struct dirent *entry;
    while ((entry=readdir(dir))) {
        if (strcmp(entry->d_name,".") && strcmp(entry->d_name,"..")) ++entries;
    }
    if (closedir(dir) || entries!=6) return false;
    char n[16];
    snprintf(n,sizeof(n),"%d",count);
    return count ? !setenv("RAY_TRACING_PINNED_MATERIAL_COUNT",n,1)
                 : !unsetenv("RAY_TRACING_PINNED_MATERIAL_COUNT");
}

static bool studio_batch_context(bool poses, char digest[65]) {
    if (studio_path_unused("batch.json")) return studio_path_unused("config/identity.json");
    json_object *batch=json_object_from_file("batch.json");
    if (!batch) return false;
    json_object *schema=json_object_object_get(batch,"schema");
    json_object *context=json_object_object_get(batch,"context_sha256");
    const char *kind=json_object_is_type(schema,json_type_string)?json_object_get_string(schema):"";
    bool legacy=!strcmp(kind,poses?"optic_studio_poses_v1":"optic_studio_stills_v1");
    bool ok=legacy && !context && studio_path_unused("config/identity.json");
    if (!strcmp(kind,poses?"optic_studio_poses_v2":"optic_studio_stills_v2") &&
        json_object_is_type(context,json_type_string) && json_object_get_string_len(context)==64) {
        memcpy(digest,json_object_get_string(context),65);
        ok=studio_bind_defaults(digest);
    }
    json_object_put(batch);
    return ok;
}
