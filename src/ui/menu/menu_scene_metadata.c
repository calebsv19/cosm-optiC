#include "menu_scene_metadata.h"
#include "app/scene_atmosphere_runtime.h"
#include "config/config_manager.h"
#include "import/runtime_scene_volume_defaults.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>

/* A Desktop folder permission prompt or an offline project may stall open().
 * Keep only copied values in bounded process-lifetime slots. Never wait for
 * storage on the SDL thread, or give a worker a pointer into the menu. */
typedef struct {
    char path[PATH_MAX];
    MenuReview review;
    bool busy, readable, paired;
    int kind;
    char source[PATH_MAX];
    SceneAtmosphereAttachment attachment;
    RayTracingMenuSceneProjectSummary project;
} Metadata;
static Metadata jobs[4];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Metadata current;
static bool active, waiting;

static void *read_metadata(void *arg) {
    Metadata *m = arg;
    json_object *root = json_object_from_file(m->path);
    if (root) m->review = review_scene(root);
    SceneAtmosphereAttachmentDefaults(&m->attachment);
    m->readable =
        root && SceneAtmosphereAttachmentParse(SceneAtmosphereAuthoring(root), &m->attachment, NULL, 0);
    if (root)
        json_object_put(root);
    if (m->readable) {
        m->paired =
            runtime_scene_volume_defaults_resolve(m->path, &m->kind, m->source, sizeof(m->source));
        ray_tracing_menu_scene_project_summary_for_runtime_scene(m->path, &m->project);
    }
    pthread_mutex_lock(&lock);
    m->busy = false;
    pthread_mutex_unlock(&lock);
    return NULL;
}

bool menu_scene_metadata_poll(bool refresh) {
    const char *path =
        animSettings.sceneSource == SCENE_SOURCE_RUNTIME_SCENE ? animSettings.runtimeScenePath : "";
    bool changed = !active || strcmp(current.path, path) || refresh;
    active = true;
    if (changed) {
        memset(&current, 0, sizeof(current));
        snprintf(current.path, sizeof(current.path), "%s", path);
        waiting = path[0] != 0;
    }
    if (!waiting)
        return changed;
    pthread_mutex_lock(&lock);
    Metadata *slot = NULL;
    for (size_t i = 0; i < sizeof(jobs) / sizeof(jobs[0]); ++i) {
        Metadata *m = &jobs[i];
        if (!strcmp(m->path, path)) {
            if (m->busy) {
                pthread_mutex_unlock(&lock);
                return changed;
            }
            if (!changed) {
                current = *m;
                waiting = false;
                pthread_mutex_unlock(&lock);
                return true;
            }
            slot = m;
            break;
        }
        if (!m->busy)
            slot = m;
    }
    if (slot) {
        *slot = current;
        slot->busy = true;
        pthread_t thread;
        if (!pthread_create(&thread, NULL, read_metadata, slot))
            pthread_detach(thread);
        else {
            slot->busy = false;
            waiting = false;
        }
    }
    pthread_mutex_unlock(&lock);
    return changed;
}

void menu_scene_metadata_end(void) {
    active = false;
    waiting = false;
}
bool menu_scene_metadata_waiting(void) {
    return active && animSettings.sceneSource == SCENE_SOURCE_RUNTIME_SCENE &&
           (waiting || strcmp(current.path, animSettings.runtimeScenePath));
}
bool menu_scene_metadata_attachment(SceneAtmosphereAttachment *out) {
    if (!active)
        return false;
    if (!menu_scene_metadata_waiting() && current.readable)
        *out = current.attachment;
    return true;
}
bool menu_scene_metadata_project(RayTracingMenuSceneProjectSummary *out) {
    if (!active)
        return false;
    *out = current.project;
    if (menu_scene_metadata_waiting() || !current.readable) {
        snprintf(out->label, sizeof(out->label), "%s",
                 waiting ? "Reading scene..." : "Scene unavailable");
        snprintf(out->detail, sizeof(out->detail), "Check folder access or select another scene");
    }
    return true;
}
bool menu_scene_metadata_pair(const char *path, int *kind, char *source, size_t size) {
    if (!active || !path || strcmp(path, current.path))
        return runtime_scene_volume_defaults_resolve(path, kind, source, size);
    if (waiting || !current.paired)
        return false;
    *kind = current.kind;
    snprintf(source, size, "%s", current.source);
    return true;
}

bool menu_review_current(MenuReview *out) {
    if(!active || waiting || !current.readable || strcmp(current.path,animSettings.runtimeScenePath))return false;
    *out=current.review;
    if(!out->recipe.authored)out->recipe=RenderRecipeResolve(NULL,&animSettings);
    return true;
}
