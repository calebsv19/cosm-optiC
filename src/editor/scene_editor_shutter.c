#include "editor/scene_editor_shutter.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_command_guard.h"
#include "scene_editor_document_transaction.h"
#include "animation/shutter_exposure.h"
#include "app/ray_tracing_sha256.h"
#include "import/runtime_camera_rig.h"
#include "import/runtime_scene_timeline.h"
#include <SDL.h>
#include <fcntl.h>
#include <limits.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { PATH_SIZE = 4096 };
static const char *const modes[] = {"off", "physical", "held_world"};
static const char preset_key[] = "editor_shutter_v1";
extern char **environ;

static json_object *get(json_object *value, const char *key) {
    return json_object_object_get(value, key);
}

static const char *word(json_object *value, const char *key) {
    json_object *item = get(value, key);
    if (!json_object_is_type(item, json_type_string)) return "";
    const char *text = json_object_get_string(item);
    return strlen(text) == (size_t)json_object_get_string_len(item) ? text : "";
}

static bool number(json_object *value, const char *key, int64_t max, uint64_t *out) {
    json_object *item = get(value, key);
    int64_t n = json_object_get_int64(item);
    if (!json_object_is_type(item, json_type_int) || n < 0 || n > max ||
        json_object_get_uint64(item) > (uint64_t)max) return false;
    *out = (uint64_t)n;
    return true;
}

static bool ratio(json_object *item, SequenceTime *out) {
    SequenceTime value;
    return json_object_is_type(item, json_type_object) && json_object_object_length(item) == 2 &&
           number(item, "numerator", INT64_MAX, &value.numerator) &&
           number(item, "denominator", INT64_MAX, &value.denominator) &&
           SequenceTimeReduce(value, out) == SEQUENCE_OK;
}

static json_object *ratio_json(SequenceTime time) {
    json_object *obj = json_object_new_object();
    json_object_object_add(obj, "numerator", json_object_new_uint64(time.numerator));
    json_object_object_add(obj, "denominator", json_object_new_uint64(time.denominator));
    return obj;
}

static json_object *ray(void) {
    return get(get(document_authoring_root(), "extensions"), "ray_tracing");
}

SceneEditorShutter SceneEditorShutterDefaults(void) {
    return (SceneEditorShutter){.duration={1,48}, .hold={0,1}, .strata=4, .spp=1, .seed=1};
}

bool SceneEditorShutterParse(json_object *value, SceneEditorShutter *out) {
    if (!json_object_is_type(value, json_type_object) || json_object_object_length(value) != 8)
        return false;
    const char *mode = word(value, "mode");
    const char *alignment = word(value, "alignment");
    uint64_t strata, spp, seed;
    SceneEditorShutter settings = {0};
    if (!strcmp(mode, modes[EDITOR_SHUTTER_PHYSICAL])) settings.mode = EDITOR_SHUTTER_PHYSICAL;
    else if (!strcmp(mode, modes[EDITOR_SHUTTER_HELD_WORLD])) settings.mode = EDITOR_SHUTTER_HELD_WORLD;
    else if (strcmp(mode, modes[EDITOR_SHUTTER_OFF])) return false;
    if (!strcmp(alignment, "open")) settings.open_aligned = true;
    else if (strcmp(alignment, "center")) return false;
    json_object *reconstruct = get(value, "rigid_subtick");
    if (!json_object_is_type(reconstruct, json_type_boolean) ||
        !ratio(get(value, "duration_s"), &settings.duration) || !settings.duration.numerator ||
        !ratio(get(value, "held_simulation_time_s"), &settings.hold) ||
        !number(value, "time_strata", SHUTTER_MAX_STRATA, &strata) || !strata ||
        !number(value, "camera_spp_per_stratum", 8192, &spp) || !spp ||
        !number(value, "seed", INT_MAX, &seed)) return false;
    settings.reconstruct = json_object_get_boolean(reconstruct);
    if (settings.reconstruct && settings.mode != EDITOR_SHUTTER_PHYSICAL) return false;
    settings.strata = (unsigned)strata;
    settings.spp = (unsigned)spp;
    settings.seed = (unsigned)seed;
    *out = settings;
    return true;
}

json_object *SceneEditorShutterJSON(const SceneEditorShutter *value) {
    if (!value || value->mode < EDITOR_SHUTTER_OFF || value->mode > EDITOR_SHUTTER_HELD_WORLD)
        return NULL;
    json_object *obj = json_object_new_object();
    if (!obj) return NULL;
    json_object_object_add(obj, "mode", json_object_new_string(modes[value->mode]));
    json_object_object_add(obj, "alignment", json_object_new_string(value->open_aligned ? "open" : "center"));
    json_object_object_add(obj, "duration_s", ratio_json(value->duration));
    json_object_object_add(obj, "held_simulation_time_s", ratio_json(value->hold));
    json_object_object_add(obj, "time_strata", json_object_new_int64(value->strata));
    json_object_object_add(obj, "camera_spp_per_stratum", json_object_new_int64(value->spp));
    json_object_object_add(obj, "seed", json_object_new_int64(value->seed));
    json_object_object_add(obj, "rigid_subtick", json_object_new_boolean(value->reconstruct));
    return obj;
}

bool SceneEditorShutterRead(SceneEditorShutter *out) {
    *out = SceneEditorShutterDefaults();
    json_object *stored = NULL;
    return !json_object_object_get_ex(ray(), preset_key, &stored) || SceneEditorShutterParse(stored, out);
}

bool SceneEditorShutterSet(const SceneEditorShutter *value, char *diag, size_t size) {
    SceneEditorShutter checked;
    json_object *settings = SceneEditorShutterJSON(value);
    if (!SceneEditorDocumentIsOpen() || !ray() || SceneEditorCommandInteractionActive() ||
        !SceneEditorShutterParse(settings, &checked)) {
        json_object_put(settings);
        snprintf(diag, size, "Shutter defaults need valid settings and an idle open scene.");
        return false;
    }
    json_object_put(settings);
    if (!document_begin_command(diag, size)) return false;
    settings = SceneEditorShutterJSON(&checked);
    if (!settings || json_object_object_add(ray(), preset_key, settings)) {
        json_object_put(settings);
        document_rollback_command();
        snprintf(diag, size, "Could not update shutter defaults.");
        return false;
    }
    return document_finish_command(diag, size);
}

json_object *SceneEditorShutterRequest(const SceneEditorShutter *value, int frame,
                                     int width, int height, const char *scene_sha256,
                                     char *diag, size_t size) {
    TimelineRate rate;
    TimelineRange range;
    SequenceTime timestamp;
    json_object *document = document_authoring_root();
    json_object *rig = get(get(ray(), "authoring"), "camera_rig");
    json_object *cameras = get(rig, "cameras");
    if (RuntimeSceneTimelineClock(&rate, &range) != TIMELINE_STATUS_OK ||
        SequenceTimeMultiply((SequenceTime){(uint64_t)frame,1},
                             (SequenceTime){rate.frames_per_second_denominator,rate.frames_per_second_numerator}, &timestamp) != SEQUENCE_OK ||
        !json_object_is_type(cameras, json_type_array)) {
        snprintf(diag, size, "Shutter needs an authored camera rig and rational timeline.");
        return NULL;
    }
    const char *camera = NULL;
    for (size_t i = 0; i < json_object_array_length(cameras); ++i) {
        const char *id = word(json_object_array_get_idx(cameras, i), "id");
        CameraSequenceSample selected;
        if (*id && RuntimeCameraRigDeclaredClock(document, id, (TimelineSample){frame,0,1}, &selected) &&
            selected.selected) {
            camera = id;
            break;
        }
    }
    if (!camera) {
        snprintf(diag, size, "No authored shot selects a camera at this frame.");
        return NULL;
    }
    json_object *request = json_object_new_object();
    if (!request) return NULL;
    json_object_object_add(request, "schema", json_object_new_string("optic_v3_shutter_capture_v1"));
    json_object *scene = json_object_new_object();
    json_object_object_add(request, "scene", scene);
    json_object_object_add(scene, "runtime_scene_path", json_object_new_string(SceneEditorDocumentPath()));
    json_object_object_add(scene, "sha256", json_object_new_string(scene_sha256));
    json_object *capture = json_object_new_object();
    json_object_object_add(request, "capture", capture);
    bool held = value->mode == EDITOR_SHUTTER_HELD_WORLD;
    json_object_object_add(capture, "camera_id", json_object_new_string(camera));
    json_object_object_add(capture, "domain", json_object_new_string(held ? "presentation" : "simulation"));
    json_object_object_add(capture, "timestamp_s", ratio_json(timestamp));
    if (held) json_object_object_add(capture, "held_simulation_time_s", ratio_json(value->hold));
    if (value->reconstruct)
        json_object_object_add(capture, "rigid_reconstruction", json_object_new_string("linear_slerp"));
    json_object *shutter = json_object_new_object();
    json_object_object_add(request, "shutter", shutter);
    json_object_object_add(shutter, "mode", json_object_new_string(modes[value->mode]));
    json_object_object_add(shutter, "alignment", json_object_new_string(value->open_aligned ? "open" : "center"));
    json_object_object_add(shutter, "response", json_object_new_string("normalized"));
    json_object_object_add(shutter, "duration_s", ratio_json(value->duration));
    json_object *sampling = json_object_new_object();
    json_object_object_add(request, "sampling", sampling);
    json_object_object_add(sampling, "time_strata", json_object_new_int64(value->strata));
    json_object_object_add(sampling, "camera_spp_per_stratum", json_object_new_int64(value->spp));
    json_object_object_add(sampling, "replicates", json_object_new_int(1));
    json_object_object_add(sampling, "seed", json_object_new_int64(value->seed));
    json_object *render = json_object_new_object();
    json_object_object_add(request, "render", render);
    json_object_object_add(render, "width", json_object_new_int(width));
    json_object_object_add(render, "height", json_object_new_int(height));
    json_object *output = json_object_new_object();
    json_object_object_add(request, "output", output);
    json_object_object_add(output, "root", json_object_new_string("capture"));
    return request;
}

bool SceneEditorShutterHelper(char *path, size_t size) {
    char *base = SDL_GetBasePath();
    if (!base) return false;
    const char *locations[] = {"", "tools/cli/", "../tools/cli/", "../MacOS/"};
    bool found = false;
    for (size_t i = 0; i < sizeof(locations)/sizeof(locations[0]); ++i) {
        if (snprintf(path, size, "%s%sray_tracing_render_headless", base, locations[i]) < (int)size &&
            access(path, X_OK) == 0) {
            found = true;
            break;
        }
    }
    SDL_free(base);
    return found;
}

pid_t SceneEditorShutterLaunch(const char *helper, const char *root) {
    char request[PATH_SIZE], log[PATH_SIZE];
    if (snprintf(request, sizeof(request), "%s/request.json", root) >= (int)sizeof(request) ||
        snprintf(log, sizeof(log), "%s/renderer.log", root) >= (int)sizeof(log)) return -1;
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions)) return -1;
    int error = posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, log, O_WRONLY|O_CREAT|O_EXCL, 0600);
    if (!error) error = posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);
    pid_t child;
    char *const args[] = {(char *)helper, "--shutter-request", request, "--render", NULL};
    if (!error) error = posix_spawn(&child, helper, &actions, NULL, args, environ);
    posix_spawn_file_actions_destroy(&actions);
    return error ? -1 : child;
}

bool SceneEditorShutterVerify(const char *root, const char *source_sha,
                              const char *request_sha, const char *renderer_sha,
                              char image_sha[65], char exposure_sha[65]) {
    if (!ray_tracing_sha256_is_valid_hex(source_sha) || !ray_tracing_sha256_is_valid_hex(request_sha) ||
        !ray_tracing_sha256_is_valid_hex(renderer_sha)) return false;
    char path[PATH_SIZE], digest[65];
    struct stat statbuf;
    if (snprintf(path, sizeof(path), "%s/request.json", root) >= (int)sizeof(path) ||
        lstat(path, &statbuf) || !S_ISREG(statbuf.st_mode) ||
        !ray_tracing_sha256_file(path, digest) || strcmp(digest,request_sha)) return false;
    if (snprintf(path, sizeof(path), "%s/capture/exposure.json", root) >= (int)sizeof(path) ||
        lstat(path, &statbuf) || !S_ISREG(statbuf.st_mode) || statbuf.st_size > 64*1024*1024 ||
        !ray_tracing_sha256_file(path, exposure_sha)) return false;
    json_object *receipt = json_object_from_file(path);
    bool ok = !strcmp(word(receipt, "schema"), "optic_v3_shutter_exposure_v1") &&
        json_object_get_boolean(get(receipt, "complete")) &&
        !strcmp(word(get(receipt, "photograph"), "scene_sha256"), source_sha) &&
        !strcmp(word(receipt, "request_sha256"), request_sha) &&
        !strcmp(word(receipt, "renderer_sha256"), renderer_sha);
    const char *roles[] = {"image", "linear_components"};
    const char *names[] = {"still.bmp", "still.bmp.components.npy"};
    for (int i = 0; ok && i < 2; ++i) {
        if (snprintf(path, sizeof(path), "%s/capture/%s", root, names[i]) >= (int)sizeof(path)) {
            ok = false;
            break;
        }
        ok = !strcmp(word(get(receipt, roles[i]), "file"),names[i]) && !lstat(path, &statbuf) && S_ISREG(statbuf.st_mode) &&
             ray_tracing_sha256_file(path, digest) && !strcmp(digest, word(get(receipt, roles[i]), "sha256"));
        if (ok && !i) memcpy(image_sha, digest, 65);
    }
    json_object_put(receipt);
    return ok;
}
