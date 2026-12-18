#include "scene_editor_runtime_upgrade.h"
#include "import/runtime_scene_light_timeline_io.h"
#include <stdlib.h>
#include <string.h>

static bool put(json_object *object, const char *name, json_object *value) {
    if (!value)
        return false;
    if (json_object_object_add(object, name, value) == 0)
        return true;
    json_object_put(value);
    return false;
}

static bool ensure_string(json_object *track, const char *key, const char *expected) {
    json_object *current = NULL;
    if (!json_object_object_get_ex(track, key, &current))
        return put(track, key, json_object_new_string(expected));
    return json_object_is_type(current, json_type_string) &&
           !strcmp(json_object_get_string(current), expected);
}

bool SceneEditorUpgradeRuntime(json_object *root) {
    json_object *version = NULL;
    if (!json_object_object_get_ex(root, "schema_version", &version)) {
        if (!put(root, "schema_version", json_object_new_int(1)))
            return false;
    } else if (!json_object_is_type(version, json_type_int) || json_object_get_int64(version) != 1)
        return false;

    json_object *ext = json_object_object_get(root, "extensions");
    json_object *ray = json_object_object_get(ext, "ray_tracing");
    json_object *author = json_object_object_get(ray, "authoring");
    json_object *timeline = NULL;
    if (!json_object_object_get_ex(author, "light_timeline", &timeline))
        return true;
    version = json_object_object_get(timeline, "version");
    if (!json_object_is_type(version, json_type_int))
        return false;
    if (json_object_get_int64(version) == RUNTIME_SCENE_LIGHT_TIMELINE_SCHEMA_VERSION)
        return true;
    if (json_object_get_int64(version) != RUNTIME_SCENE_LIGHT_TIMELINE_SCHEMA_VERSION_LEGACY ||
        json_object_object_get_ex(timeline, "tracks", NULL))
        return false;

    /* Reuse the original track and keys so unowned annotations survive the upgrade. */
    json_object *track = json_object_object_get(timeline, "progress_track");
    if (!json_object_is_type(track, json_type_object) ||
        !ensure_string(track, "property_id", "light/path_progress") ||
        !ensure_string(track, "value_type", "scalar") || !ensure_string(track, "unit", "unitless"))
        return false;
    json_object *tracks = json_object_new_array();
    if (!put(timeline, "tracks", tracks))
        return false;
    if (json_object_array_add(tracks, json_object_get(track)) != 0) {
        json_object_put(track);
        return false;
    }
    json_object_object_del(timeline, "progress_track");
    if (!put(timeline, "version", json_object_new_int(RUNTIME_SCENE_LIGHT_TIMELINE_SCHEMA_VERSION)))
        return false;
    RuntimeSceneLightTimelineDocument *check = malloc(sizeof(*check));
    json_object *scale = json_object_object_get(root, "world_scale");
    bool ok = check &&
              RuntimeSceneLightTimelineParseAuthoring(author, scale ? json_object_get_double(scale) : 1,
                                                      check, NULL, 0) == TIMELINE_STATUS_OK;
    free(check);
    return ok;
}
