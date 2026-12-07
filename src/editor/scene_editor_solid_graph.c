#include "editor/scene_editor_solid_graph.h"
#include "scene_editor_document_internal.h"
#include "scene_editor_document_transaction.h"
#include "procedural/procedural_solid_material_graph.h"
#include "core_scene.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *field(json_object *object, const char *key) {
    json_object *value = json_object_object_get(object, key);
    if (!json_object_is_type(value, json_type_string)) return NULL;
    const char *s = json_object_get_string(value);
    return strlen(s) == (size_t)json_object_get_string_len(value) ? s : NULL;
}

static json_object *reference(json_object *object) {
    return json_object_object_get(object, "procedural_solid_material_ref");
}

bool SceneEditorSolidGraphAttached(int index) {
    return field(reference(document_object_for_scene_index(index, NULL, 0)), "graph_path") != NULL;
}

static bool graph_path(json_object *ref, char out[PATH_MAX]) {
    char directory[PATH_MAX], joined[PATH_MAX];
    const char *path = field(ref, "graph_path");
    if (!path || !path[0]) return false;
    if (path[0] == '/') return realpath(path, out) != NULL;
    return core_scene_dirname(SceneEditorDocumentPath(), directory, sizeof(directory)).code == CORE_OK &&
        core_scene_resolve_path(directory, path, joined, sizeof(joined)).code == CORE_OK &&
        realpath(joined, out) != NULL;
}

static bool local(json_object *ref) {
    const char *scope = field(json_object_object_get(ref, "graph_override"), "scope");
    return scope && !strcmp(scope, "object");
}

json_object *SceneEditorSolidGraphRead(int index, char *message, size_t size) {
    json_object *ref = reference(document_object_for_scene_index(index, message, size));
    ProceduralSolidMaterialGraphV1 graph;
    ProceduralSolidMaterialGraphReport report = {0};
    char path[PATH_MAX], source[65], digest[65];
    if (!graph_path(ref, path) || !ProceduralSolidMaterialGraphV1_LoadEffective(path, ref, &graph, source, &report) ||
        !ProceduralSolidMaterialGraphV1_Digest(&graph, digest, &report)) {
        snprintf(message, size, "%s", report.message[0] ? report.message : "Solid graph source unavailable");
        return NULL;
    }
    json_object *result = json_object_new_object();
    json_object *document = ProceduralSolidMaterialGraphV1_ToJson(&graph);
    json_object_object_add(result, "graph", document);
    json_object_object_add(result, "controls", ProceduralSolidMaterialGraphV1_ControlReadback(document));
    json_object_object_add(result, "graph_path", json_object_get(json_object_object_get(ref, "graph_path")));
    json_object_object_add(result, "graph_digest", json_object_new_string(digest));
    json_object_object_add(result, "source_digest", json_object_new_string(source));
    json_object_object_add(result, "scope", json_object_new_string(local(ref) ? "object" : "scene_shared"));
    return result;
}

static bool apply_operation(const ProceduralSolidMaterialGraphV1 *graph, const char *digest,
    json_object *op, ProceduralSolidMaterialGraphV1 *edited, ProceduralSolidMaterialGraphReport *report) {
    if (!json_object_is_type(op, json_type_object)) return false;
    const char *kind = field(op, "op"), *id = field(op, "node_id");
    int count = json_object_object_length(op);
    if (!kind) return false;
    if (!strcmp(kind, "set_controls") && count == 2)
        return ProceduralSolidMaterialGraphV1_SetControls(graph, digest,
            json_object_object_get(op, "values"), edited, report);
    if (!strcmp(kind, "publish_control") && count == 2)
        return ProceduralSolidMaterialGraphV1_PublishControl(graph, digest,
            json_object_object_get(op, "definition"), edited, report);
    if (!strcmp(kind, "set_control") && count == 3)
        return ProceduralSolidMaterialGraphV1_SetControl(graph, digest, field(op, "control_id"),
            field(op, "value"), edited, report);
    if (!strcmp(kind, "set_parameter") && count == 4)
        return ProceduralSolidMaterialGraphV1_SetParameter(graph, digest, id, field(op, "parameter"),
            field(op, "value"), edited, report);
    if (!strcmp(kind, "connect") && count == 4)
        return ProceduralSolidMaterialGraphV1_Connect(graph, digest, id, field(op, "input"),
            field(op, "source"), edited, report);
    if (!strcmp(kind, "set_layer_weight") && count == 3)
        return ProceduralSolidMaterialGraphV1_SetLayerWeight(graph, digest, field(op, "material_id"),
            field(op, "source"), edited, report);
    if (!strcmp(kind, "add_node")) {
        ProceduralSolidMaterialNodeKind type;
        const char *a = field(op, "a"), *b = field(op, "b"), *region = field(op, "region_kind");
        return count == 3 + !!a + !!b + !!region &&
            ProceduralSolidMaterialNodeKind_FromName(field(op, "kind"), &type) &&
            ProceduralSolidMaterialGraphV1_AddNode(graph, digest, id, type, a, b, region, edited, report);
    }
    return false;
}

bool SceneEditorSolidGraphEdit(int index, unsigned long long revision, const char *digest,
    const char *scope, json_object *op, char *message, size_t size) {
    if (revision != SceneEditorDocumentRevision() || !scope || !digest ||
        (strcmp(scope, "object") && strcmp(scope, "scene_shared"))) {
        snprintf(message, size, "Expected a current revision, graph digest and explicit edit scope.");
        return false;
    }
    if (!SceneEditorDocumentObjectEditable(index, message, size)) return false;
    json_object *selected = reference(document_object_for_scene_index(index, message, size));
    bool shared = !strcmp(scope, "scene_shared");
    if (shared && local(selected)) {
        snprintf(message, size, "This object has its own graph. Select a shared instance for a shared edit.");
        return false;
    }
    char path[PATH_MAX], source[65];
    ProceduralSolidMaterialGraphReport report = {0};
    ProceduralSolidMaterialGraphV1 graph, edited;
    if (!graph_path(selected, path) || !ProceduralSolidMaterialGraphV1_LoadEffective(path, selected, &graph, source, &report) ||
        !apply_operation(&graph, digest, op, &edited, &report)) {
        snprintf(message, size, "%s", report.message[0] ? report.message : "Invalid graph source or operation.");
        return false;
    }
    json_object *objects = json_object_object_get(SceneEditorDocumentRetainedRoot(), "objects");
    json_object *targets = json_object_new_array();
    for (size_t i = 0; i < json_object_array_length(objects); ++i) {
        json_object *obj = json_object_array_get_idx(objects, i), *ref = reference(obj);
        if (ref != selected) {
            char other[PATH_MAX], other_source[65], other_digest[65];
            if (!shared || !ref || local(ref) || !graph_path(ref, other) || strcmp(path, other)) continue;
            SceneEditorDocumentObjectInfo info;
            if (!SceneEditorDocumentObjectById(field(obj, "object_id"), &info) || info.locked ||
                !ProceduralSolidMaterialGraphV1_LoadEffective(other, ref, &graph, other_source, &report) ||
                !ProceduralSolidMaterialGraphV1_Digest(&graph, other_digest, &report) || strcmp(digest, other_digest)) {
                json_object_put(targets);
                snprintf(message, size, "A shared instance is locked or its graph differs. Refresh or edit one object.");
                return false;
            }
        }
        json_object_array_add(targets, json_object_get(ref));
    }
    if (!document_begin_command(message, size)) {
        json_object_put(targets);
        return false;
    }
    json_object *variant = json_object_new_object();
    json_object_object_add(variant, "source_digest", json_object_new_string(source));
    json_object_object_add(variant, "scope", json_object_new_string(scope));
    json_object_object_add(variant, "graph", ProceduralSolidMaterialGraphV1_ToJson(&edited));
    for (size_t i = 0; i < json_object_array_length(targets); ++i)
        json_object_object_add(json_object_array_get_idx(targets, i), "graph_override", json_object_get(variant));
    json_object_put(variant);
    json_object_put(targets);
    return document_finish_command(message, size);
}
