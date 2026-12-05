#define _XOPEN_SOURCE 700
#include "scene_editor_animation_preview.h"
#include "editor/scene_editor_shutter.h"
#include "app/data_paths.h"
#include "editor/scene_editor_document.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

typedef enum { PREVIEW_IDLE, PREVIEW_PLAN, PREVIEW_RENDER, PREVIEW_ACCEPT, PREVIEW_DISCARD,
               PREVIEW_STATUS, PREVIEW_RESULTS, PREVIEW_OPEN, PREVIEW_FINAL_CHECK, PREVIEW_STORAGE } PreviewAction;
typedef enum { PREVIEW_MOTION, PREVIEW_OPTICS, PREVIEW_TRANSITION } PreviewKind;

static const char *const actions[] = {"idle", "plan", "render", "accept", "discard", "status", "results", "results", "final_check", "storage"};
static const char *const kinds[] = {"motion", "optics", "transition"};
static struct {
    pid_t child;
    PreviewAction action;
    unsigned long long operation, plan_revision, requested_revision;
    uint64_t next_progress;
    bool cancel_pending;
    PreviewKind kind;
    char work[PATH_MAX], diagnostic[512], plan_id[65];
    const char *state;
    json_object *plan, *review, *optics_review, *transition_review, *progress, *result;
} preview;

static json_object *get(json_object *object, const char *key) {
    return json_object_object_get(object, key);
}

static const char *word(json_object *object, const char *key) {
    json_object *value = get(object, key);
    if (!json_object_is_type(value, json_type_string)) return "";
    const char *text = json_object_get_string(value);
    return strlen(text) == (size_t)json_object_get_string_len(value) ? text : "";
}

static bool fail(char *message, size_t size, const char *why) {
    snprintf(message, size, "%s", why);
    return false;
}

static bool file_path(char out[PATH_MAX], const char *file) {
    return snprintf(out, PATH_MAX, "%s/%s", preview.work, file) < PATH_MAX;
}

static void remove_stage(void) {
    if (!preview.work[0]) return;
    const char *const files[] = {"request.json", "result.json", "diagnostic.log",
                                "progress.json", "progress.tmp", "cancel"};
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); ++i) {
        char path[PATH_MAX];
        if (file_path(path, files[i])) unlink(path);
    }
    rmdir(preview.work);
    preview.work[0] = 0;
}

static bool helper_path(char script[PATH_MAX]) {
    const char *bundled = getenv("RAY_TRACING_ANIMATION_PREVIEW_HELPER");
    char root[PATH_MAX];
    int length = bundled ? snprintf(script, PATH_MAX, "%s", bundled) :
        ray_tracing_find_program_root(root, sizeof(root)) ?
        snprintf(script, PATH_MAX, "%s/tools/animation_preview_editor.py", root) : -1;
    return length > 0 && length < PATH_MAX && access(script, R_OK) == 0;
}

static int spawn_helper(char *script, char *request, const char *output, const char *error_path) {
    posix_spawn_file_actions_t files;
    posix_spawnattr_t attr;
    int error = posix_spawn_file_actions_init(&files);
    if (error) return error;
    error = posix_spawnattr_init(&attr);
    if (!error) {
        error = posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
        if (!error) error = posix_spawnattr_setpgroup(&attr, 0);
        /* PATH lookup can replay file actions before it finds Python on macOS.
         * The private mkdtemp directory makes those log opens safe to repeat. */
        const int log_flags = O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW;
        if (!error) error = posix_spawn_file_actions_addopen(&files, STDOUT_FILENO, output,
                                                           log_flags, 0600);
        if (!error) error = posix_spawn_file_actions_addopen(&files, STDERR_FILENO, error_path,
                                                           log_flags, 0600);
        char *const args[] = {"python3", "-B", script, request, NULL};
        if (!error) error = posix_spawnp(&preview.child, "python3", &files, &attr, args, environ);
        posix_spawnattr_destroy(&attr);
    }
    posix_spawn_file_actions_destroy(&files);
    return error;
}

static bool launch(PreviewAction action, PreviewKind kind, json_object *request, char *message, size_t size) {
    char script[PATH_MAX], input[PATH_MAX], output[PATH_MAX], error_path[PATH_MAX];
    if (!helper_path(script))
        return fail(message, size, "Preview helper is missing from this optiC build.");
    const char *tmp = getenv("TMPDIR");
    if (!tmp || !*tmp) tmp = "/tmp";
    if (snprintf(preview.work, sizeof(preview.work), "%s/optic-preview-XXXXXX", tmp) >=
        (int)sizeof(preview.work) || !mkdtemp(preview.work)) {
        preview.work[0] = 0;
        return fail(message, size, "Cannot create preview working directory.");
    }
    int error = EIO;
    if (file_path(input, "request.json") && file_path(output, "result.json") &&
        file_path(error_path, "diagnostic.log") &&
        json_object_to_file_ext(input, request, JSON_C_TO_STRING_PLAIN) == 0)
        error = spawn_helper(script, input, output, error_path);
    if (error) {
        preview.child = 0;
        remove_stage();
        snprintf(message, size, "Cannot start preview helper: %s", strerror(error));
        return false;
    }
    preview.action = action;
    preview.kind = kind;
    preview.requested_revision = SceneEditorDocumentRevision();
    preview.operation++;
    preview.cancel_pending = false;
    preview.diagnostic[0] = 0;
    preview.next_progress = 0;
    preview.state = "running";
    json_object_put(preview.progress);
    preview.progress = NULL;
    json_object_put(preview.result);
    preview.result = NULL;
    snprintf(message, size, "Preview %s started.", actions[action]);
    return true;
}

static bool cancel_job(json_object *params, char *message, size_t size) {
    if (!preview.child || preview.action != PREVIEW_RENDER ||
        !json_object_is_type(get(params, "operation_id"), json_type_int) ||
        json_object_get_uint64(get(params, "operation_id")) != preview.operation)
        return fail(message, size, "Select the active preview render operation.");
    if (!preview.cancel_pending) {
        char path[PATH_MAX];
        int fd = file_path(path, "cancel") ? open(path, O_WRONLY | O_CREAT | O_EXCL, 0600) : -1;
        if (fd < 0) return fail(message, size, "Cannot request preview cancellation.");
        close(fd);
        preview.cancel_pending = true;
    }
    snprintf(message, size, "Cancel requested.");
    return true;
}

static bool current_plan(void) {
    return preview.plan && preview.plan_revision == SceneEditorDocumentRevision() &&
        !SceneEditorDocumentIsDirty();
}

bool SceneEditorPreviewCommand(const char *name, json_object *params, char *message, size_t size) {
    SceneEditorPreviewPoll();
    if (!strcmp(name, "cancel")) return cancel_job(params, message, size);
    if (preview.child) return fail(message, size, "A preview operation is already running.");
    if (!SceneEditorDocumentIsOpen()) return fail(message, size, "Open a saved authored scene.");

    PreviewKind kind = PREVIEW_MOTION;
    if (!strncmp(name, "optics_", 7)) { kind = PREVIEW_OPTICS; name += 7; }
    if (!strncmp(name, "transition_", 11)) { kind = PREVIEW_TRANSITION; name += 11; }
    PreviewAction action;
    if (!strcmp(name, "plan") && kind == PREVIEW_MOTION) action = PREVIEW_PLAN;
    else if (!strcmp(name, "start")) action = PREVIEW_RENDER;
    else if (!strcmp(name, "accept")) action = PREVIEW_ACCEPT;
    else if (!strcmp(name, "discard")) action = PREVIEW_DISCARD;
    else if (!strcmp(name, "refresh")) action = PREVIEW_STATUS;
    else if (!strcmp(name, "results")) action = PREVIEW_RESULTS;
    else if (!strcmp(name, "open")) action = PREVIEW_OPEN;
    else if (!strcmp(name, "final_check") && kind == PREVIEW_MOTION) action = PREVIEW_FINAL_CHECK;
    else if ((!strcmp(name, "storage") || !strcmp(name, "storage_inventory")) && kind == PREVIEW_MOTION) {
        const char *storage_kind = word(params, "kind");
        if (!strcmp(storage_kind, "optics")) kind = PREVIEW_OPTICS;
        else if (!strcmp(storage_kind, "transition")) kind = PREVIEW_TRANSITION;
        else if (strcmp(storage_kind, "motion")) return fail(message, size, "Select a preview review kind.");
        action = PREVIEW_STORAGE;
    }
    else return fail(message, size, "Unknown preview action.");

    char sha[65] = "";
    if ((action == PREVIEW_PLAN || action == PREVIEW_RENDER || action == PREVIEW_ACCEPT ||
         action == PREVIEW_FINAL_CHECK) &&
        !SceneEditorDocumentSavedSHA256(sha))
        return fail(message, size, "Save the current scene before planning, rendering or accepting.");

    char renderer[PATH_MAX];
    const char *job = word(params, "job_id");
    const char *storage_op = !strcmp(name, "storage_inventory") ? "inventory" : word(params, "operation");
    if (action == PREVIEW_STORAGE && strcmp(storage_op, "inventory") && strcmp(storage_op, "keep") &&
        strcmp(storage_op, "unkeep") && strcmp(storage_op, "prune-plan") && strcmp(storage_op, "prune"))
        return fail(message, size, "Select a preview storage operation.");
    if (action == PREVIEW_RENDER) {
        if (!current_plan() || strcmp(word(params, "plan_id"), preview.plan_id))
            return fail(message, size, "Plan the current range and supply its plan ID.");
        if (!SceneEditorShutterHelper(renderer, sizeof(renderer)))
            return fail(message, size, "Native headless renderer is missing from this optiC build.");
    }
    if (action == PREVIEW_ACCEPT || action == PREVIEW_DISCARD || action == PREVIEW_RESULTS ||
        action == PREVIEW_OPEN || (action == PREVIEW_STORAGE && strcmp(storage_op, "inventory"))) {
        if (strlen(job) != 32 || strspn(job, "0123456789abcdef") != 32)
            return fail(message, size, "Supply a preview result job ID.");
    }
    if (action == PREVIEW_PLAN && !json_object_is_type(params, json_type_object))
        return fail(message, size, "Supply preview range settings.");

    json_object *request = json_object_new_object();
    json_object_object_add(request, "action", json_object_new_string(actions[action]));
    json_object_object_add(request, "kind", json_object_new_string(kinds[kind]));
    json_object_object_add(request, "scene", json_object_new_string(SceneEditorDocumentPath()));
    json_object_object_add(request, "scene_sha256", json_object_new_string(sha));
    if (action == PREVIEW_PLAN) json_object_object_add(request, "settings", json_object_get(params));
    if (action == PREVIEW_RENDER) {
        json_object_object_add(request, "plan", json_object_get(preview.plan));
        json_object_object_add(request, "renderer", json_object_new_string(renderer));
        if (kind != PREVIEW_MOTION) json_object_object_add(request, "options", json_object_get(get(params, "options")));
    }
    if (action == PREVIEW_FINAL_CHECK)
        json_object_object_add(request, "options", json_object_get(get(params, "options")));
    if (action == PREVIEW_STORAGE)
        json_object_object_add(request, "operation", json_object_new_string(storage_op));
    if (*job) json_object_object_add(request, "job_id", json_object_new_string(job));
    bool started = launch(action, kind, request, message, size);
    if (started && action == PREVIEW_PLAN) {
        json_object_put(preview.plan);
        preview.plan = NULL;
        preview.plan_id[0] = 0;
    }
    json_object_put(request);
    return started;
}

static json_object *read_stage(const char *file, off_t limit) {
    struct stat info;
    char path[PATH_MAX];
    if (!file_path(path, file) || lstat(path, &info) || !S_ISREG(info.st_mode) || info.st_size > limit)
        return NULL;
    return json_object_from_file(path);
}

static json_object **current_review(void) {
    if (preview.kind == PREVIEW_OPTICS) return &preview.optics_review;
    if (preview.kind == PREVIEW_TRANSITION) return &preview.transition_review;
    return &preview.review;
}

bool SceneEditorPreviewOpenLocalFile(const char *path) {
    if (path[0] != '/' || strlen(path) >= PATH_MAX) return false;
    static const char hex[] = "0123456789ABCDEF";
    char url[3 * PATH_MAX + 8] = "file://";
    size_t at = 7;
    for (const unsigned char *c = (const unsigned char *)path; *c; ++c) {
        if (strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~/", *c))
            url[at++] = (char)*c;
        else {
            url[at++] = '%';
            url[at++] = hex[*c >> 4];
            url[at++] = hex[*c & 15];
        }
    }
    url[at] = 0;
    return SDL_OpenURL(url) == 0;
}

static bool open_result(void) {
    return SceneEditorPreviewOpenLocalFile(word(preview.result, preview.kind == PREVIEW_OPTICS ? "image" : "video"));
}

static void read_helper_error(void) {
    char path[PATH_MAX], buffer[512];
    snprintf(preview.diagnostic, sizeof(preview.diagnostic), "Preview helper failed; check Python 3.11+, FFmpeg and ffprobe.");
    FILE *stream = file_path(path, "diagnostic.log") ? fopen(path, "r") : NULL;
    if (!stream) return;
    while (fgets(buffer, sizeof(buffer), stream))
        if (buffer[0] != '\n') snprintf(preview.diagnostic, sizeof(preview.diagnostic), "%s", buffer);
    fclose(stream);
}

void SceneEditorPreviewPoll(void) {
    if (!preview.child) return;
    int status;
    pid_t waited = waitpid(preview.child, &status, WNOHANG);
    if (!waited || (waited < 0 && errno == EINTR)) {
        uint64_t now = SDL_GetTicks64();
        if (now >= preview.next_progress) {
            preview.next_progress = now + 120;
            json_object *progress = read_stage("progress.json", 4096);
            if (progress) {
                json_object_put(preview.progress);
                preview.progress = progress;
            }
        }
        return;
    }
    preview.child = 0;
    json_object *output = waited > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0 ?
        read_stage("result.json", 4 * 1024 * 1024) : NULL;
    const char *error = word(output, "diagnostic");
    const bool canceled = json_object_get_boolean(get(output, "canceled"));
    if (!output) read_helper_error();
    else if (*error) snprintf(preview.diagnostic, sizeof(preview.diagnostic), "%s", error);
    else if (preview.action == PREVIEW_PLAN) {
        preview.plan = json_object_get(get(output, "plan"));
        preview.plan_revision = preview.requested_revision;
        snprintf(preview.plan_id, sizeof(preview.plan_id), "%s", word(output, "plan_id"));
    } else {
        if (get(output, "review")) {
            json_object **review = current_review();
            json_object_put(*review);
            *review = json_object_get(get(output, "review"));
        }
        preview.result = json_object_get(get(output, "result"));
        if (preview.action == PREVIEW_OPEN && !open_result())
            snprintf(preview.diagnostic, sizeof(preview.diagnostic), "The verified clip could not be opened.");
    }
    preview.state = canceled ? "canceled" : preview.diagnostic[0] ? "failed" : "completed";
    json_object_put(output);
    remove_stage();
}

bool SceneEditorPreviewBusy(void) { return preview.child != 0; }

json_object *SceneEditorPreviewRead(void) {
    SceneEditorPreviewPoll();
    json_object *reply = json_object_new_object();
    json_object_object_add(reply, "state", json_object_new_string(
        preview.cancel_pending && preview.child ? "canceling" : preview.state ? preview.state : "idle"));
    json_object_object_add(reply, "action", json_object_new_string(actions[preview.action]));
    json_object_object_add(reply, "operation_id", json_object_new_uint64(preview.operation));
    json_object_object_add(reply, "diagnostic", json_object_new_string(preview.diagnostic));
    json_object_object_add(reply, "review", json_object_get(preview.review));
    json_object_object_add(reply, "optical_review", json_object_get(preview.optics_review));
    json_object_object_add(reply, "optical_operation", json_object_new_boolean(preview.kind == PREVIEW_OPTICS));
    json_object_object_add(reply, "transition_review", json_object_get(preview.transition_review));
    json_object_object_add(reply, "transition_operation", json_object_new_boolean(preview.kind == PREVIEW_TRANSITION));
    json_object_object_add(reply, "result", json_object_get(preview.result));
    json_object_object_add(reply, "progress", json_object_get(preview.progress));
    if (current_plan()) {
        json_object *summary = json_object_new_object();
        json_object_object_foreach(preview.plan, key, value) {
            if (strcmp(key, "frame_map")) json_object_object_add(summary, key, json_object_get(value));
        }
        json_object_object_add(summary, "plan_id", json_object_new_string(preview.plan_id));
        json_object_object_add(reply, "plan", summary);
    }
    return reply;
}

void SceneEditorPreviewReset(void) {
    if (preview.child) {
        /* Ordinary close/switch waits for the operator to finish or cancel.
         * Forced teardown reaps the private process group. */
        kill(-preview.child, SIGTERM);
        while (waitpid(preview.child, NULL, 0) < 0 && errno == EINTR) {}
    }
    remove_stage();
    json_object_put(preview.plan);
    json_object_put(preview.review);
    json_object_put(preview.optics_review);
    json_object_put(preview.transition_review);
    json_object_put(preview.progress);
    json_object_put(preview.result);
    unsigned long long operation = preview.operation;
    memset(&preview, 0, sizeof(preview));
    preview.operation = operation;
}
