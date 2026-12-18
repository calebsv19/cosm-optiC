#include "runtime_scene_legacy_np2.h"
#ifdef RAY_RIGID_RESULT_ENABLED
#include "core_scene_rigid_result.h"
#include "cJSON.h"
#include <string.h>

/* Older NP2 exporters appended their metadata again on each save. Only the two
 * producer-owned dictionaries can repeat keys. The ordinary JSON reader keeps
 * the final occurrence. No relaxation applies to rigid bindings or bundles. */
typedef struct {
    const cJSON *objects, *summary;
    size_t nodes, instances, repeats;
} LegacyNP2;

static const cJSON *field(const cJSON *item, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(item, name);
}
static const cJSON *metadata(const cJSON *item) {
    return field(field(item, "extensions"), "line_drawing");
}
static bool matches(const cJSON *item, const char *value) {
    return cJSON_IsString(item) && !strcmp(item->valuestring, value);
}
static bool repeatable(const char *name, bool summary) {
    static const char *const global[] = {
        "producer",          "authoring_contract",    "active_anchor_count",
        "active_wall_count", "active_object3d_count", NULL};
    static const char *const object[] = {"geometry_source",
                                         "source_lane",
                                         "layout_object_id",
                                         "mesh_asset_id",
                                         "runtime_mesh_path",
                                         "runtime_vertex_count",
                                         "runtime_triangle_count",
                                         "local_bounds",
                                         "primitive_kind",
                                         "is_layout_authoring_object",
                                         NULL};
    for (const char *const *key = summary ? global : object; *key; ++key)
        if (!strcmp(name, *key))
            return true;
    return false;
}
static bool inspect(LegacyNP2 *scene, const cJSON *item, const cJSON *object_meta, unsigned depth) {
    if (depth > 32 || ++scene->nodes > CORE_SCENE_RIGID_RESULT_JSON_NODES)
        return false;
    for (const cJSON *x = item->child; x; x = x->next) {
        if (!inspect(scene, x, item == scene->objects ? metadata(x) : object_meta, depth + 1))
            return false;
        if (!cJSON_IsObject(item))
            continue;
        if (!strcmp(x->string, "rigid_result") || !strcmp(x->string, "rigid_scene"))
            return false;
        for (const cJSON *y = x->next; y; y = y->next) {
            if (strcmp(x->string, y->string))
                continue;
            bool global = item == scene->summary;
            if ((!global && item != object_meta) || !repeatable(x->string, global))
                return false;
            if (global && !strcmp(x->string, "active_object3d_count")) {
                /* Some exports contain the previous count before the actual count. */
                if (!cJSON_IsNumber(x) || !cJSON_IsNumber(y) || x->valuedouble < 0 ||
                    x->valuedouble != x->valueint || y->valuedouble != (double)scene->instances)
                    return false;
            } else if (!cJSON_Compare(x, y, 1) ||
                       (cJSON_IsNumber(x) && x->valuedouble != y->valuedouble))
                return false;
            ++scene->repeats;
            break;
        }
    }
    return true;
}

bool RuntimeSceneLegacyNP2Valid(const char *text) {
    size_t length = strlen(text);
    if (length > CORE_SCENE_RIGID_RESULT_JSON_BYTES || strstr(text, "\\u0000") ||
        !strstr(text, "line_drawing"))
        return false;
    const char *end = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(text, length, &end, 0);
    if (!root)
        return false;
    LegacyNP2 scene = {.objects = field(root, "objects"), .summary = metadata(root)};
    while (end < text + length && strchr(" \t\n\r", *end))
        ++end;
    bool ok = end == text + length && cJSON_IsArray(scene.objects) &&
              matches(field(root, "schema_family"), "codework_scene") &&
              matches(field(root, "schema_variant"), "scene_runtime_v1") &&
              matches(field(scene.summary, "producer"), "line_drawing") &&
              matches(field(scene.summary, "authoring_contract"), "np2");
    if (ok) {
        for (const cJSON *o = scene.objects->child; o; o = o->next)
            if (matches(field(metadata(o), "source_lane"), "objects3d"))
                ++scene.instances;
        ok = inspect(&scene, root, NULL, 0) && scene.repeats > 0;
    }
    cJSON_Delete(root);
    return ok;
}
#else
bool RuntimeSceneLegacyNP2Valid(const char *text) {
    (void)text;
    return false;
}
#endif
