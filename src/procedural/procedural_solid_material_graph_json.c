#include "procedural/procedural_solid_material_graph.h"

#include "app/ray_tracing_sha256.h"
#include "core_io.h"
#include <json-c/json.h>

#include <limits.h>
#include <stdio.h>
#include <string.h>

static void report_set(
    ProceduralSolidMaterialGraphReport *report,
    ProceduralSolidMaterialGraphStatus status,
    const char *field, const char *message) {
    if (!report) return;
    memset(report, 0, sizeof(*report));
    report->status = status;
    snprintf(report->field, sizeof(report->field), "%s", field ? field : "");
    snprintf(report->message, sizeof(report->message), "%s",
             message ? message : "");
}

json_object *ProceduralSolidMaterialGraphV1_ToJson(
    const ProceduralSolidMaterialGraphV1 *graph) {
    json_object *root = json_object_new_object();
    json_object *binding = json_object_new_object();
    json_object *nodes = json_object_new_array();
    json_object *layers = json_object_new_array();
    if (!root || !binding || !nodes || !layers) {
        if (root) json_object_put(root);
        return NULL;
    }
    json_object_object_add(root, "schema",
        json_object_new_string(PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA));
    json_object_object_add(root, "schema_version",
        json_object_new_int(PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA_VERSION));
    json_object_object_add(root, "graph_id",
        json_object_new_string(graph->graph_id));
    json_object_object_add(binding, "binding_id",
        json_object_new_string(graph->authored_binding_id));
    json_object_object_add(binding, "binding_digest_sha256",
        json_object_new_string(graph->authored_binding_digest_sha256));
    json_object_object_add(root, "authored_binding", binding);
    if(graph->surface_mapping_ref[0]) json_object_object_add(root,"surface_mapping_ref",json_object_new_string(graph->surface_mapping_ref));
    for (size_t i = 0u; i < graph->node_count; ++i) {
        const ProceduralSolidMaterialNodeV1 *node = &graph->nodes[i];
        json_object *item = json_object_new_object();
        json_object *inputs = json_object_new_object();
        json_object *params = json_object_new_object();
        json_object_object_add(item, "node_id",
            json_object_new_string(node->node_id));
        json_object_object_add(item, "kind",
            json_object_new_string(
                ProceduralSolidMaterialNodeKind_Name(node->kind)));
        if (node->input_a[0])
            json_object_object_add(inputs, "a",
                json_object_new_string(node->input_a));
        if (node->input_b[0])
            json_object_object_add(inputs, "b",
                json_object_new_string(node->input_b));
        json_object_object_add(item, "inputs", inputs);
        json_object_object_add(params, "value",
            json_object_new_double(node->value));
        json_object_object_add(params, "minimum",
            json_object_new_double(node->minimum));
        json_object_object_add(params, "maximum",
            json_object_new_double(node->maximum));
        json_object_object_add(params, "scale",
            json_object_new_double(node->scale));
        json_object_object_add(params, "offset",
            json_object_new_double(node->offset));
        json_object_object_add(params, "seed",
            json_object_new_int(node->seed));
        json_object_object_add(params, "region_kind",
            json_object_new_string(node->region_kind));
        json_object_object_add(item, "parameters", params);
        json_object_array_add(nodes, item);
    }
    json_object_object_add(root, "nodes", nodes);
    for (size_t i = 0u; i < graph->layer_count; ++i) {
        const ProceduralSolidMaterialLayerV1 *layer = &graph->layers[i];
        json_object *item = json_object_new_object();
        json_object_object_add(item, "material_id",
            json_object_new_string(layer->material_id));
        json_object_object_add(item, "material_path",
            json_object_new_string(layer->material_path));
        json_object_object_add(item, "material_digest_sha256",
            json_object_new_string(layer->material_digest_sha256));
        json_object_object_add(item, "weight_node_id",
            json_object_new_string(layer->weight_node_id));
        json_object_array_add(layers, item);
    }
    json_object_object_add(root, "layers", layers);
    if (graph->control_count) {
        json_object *controls = json_object_new_array();
        for (size_t i = 0; i < graph->control_count; ++i) {
            const ProceduralSolidMaterialControl *control = &graph->controls[i];
            json_object *item = json_object_new_object();
            json_object_object_add(item, "id", json_object_new_string(control->id));
            json_object_object_add(item, "label", json_object_new_string(control->label));
            json_object_object_add(item, "node_id", json_object_new_string(control->node_id));
            json_object_object_add(item, "parameter", json_object_new_string(control->parameter));
            json_object_object_add(item, "minimum", json_object_new_double(control->minimum));
            json_object_object_add(item, "maximum", json_object_new_double(control->maximum));
            json_object_object_add(item, "default", json_object_new_double(control->default_value));
            json_object_array_add(controls, item);
        }
        json_object_object_add(root, "controls", controls);
    }
    return root;
}

json_object *ProceduralSolidMaterialGraphV1_ControlReadback(json_object *graph_json) {
    json_object *result = json_object_new_array();
    json_object *controls = json_object_object_get(graph_json, "controls");
    json_object *nodes = json_object_object_get(graph_json, "nodes");
    if (!controls) return result;
    const char *fields[] = {"id", "label", "minimum", "maximum", "default"};
    for (size_t i = 0; i < json_object_array_length(controls); ++i) {
        json_object *control = json_object_array_get_idx(controls, i);
        const char *target = json_object_get_string(json_object_object_get(control, "node_id"));
        const char *parameter = json_object_get_string(json_object_object_get(control, "parameter"));
        for (size_t n = 0; n < json_object_array_length(nodes); ++n) {
            json_object *node = json_object_array_get_idx(nodes, n);
            if (strcmp(target, json_object_get_string(json_object_object_get(node, "node_id")))) continue;
            json_object *row = json_object_new_object();
            for (size_t k = 0; k < sizeof(fields)/sizeof(fields[0]); ++k)
                json_object_object_add(row, fields[k], json_object_get(json_object_object_get(control, fields[k])));
            json_object *params = json_object_object_get(node, "parameters");
            json_object_object_add(row, "value", json_object_get(json_object_object_get(params, parameter)));
            json_object_object_add(row, "type", json_object_new_string("number"));
            json_object_array_add(result, row);
            break;
        }
    }
    return result;
}

bool ProceduralSolidMaterialGraphV1_Digest(
    const ProceduralSolidMaterialGraphV1 *graph,
    char out_digest[PROCEDURAL_SOLID_MATERIAL_GRAPH_DIGEST_CAPACITY],
    ProceduralSolidMaterialGraphReport *report) {
    json_object *root;
    const char *text;
    bool ok;
    if (!out_digest ||
        !ProceduralSolidMaterialGraphV1_Validate(graph, report)) return false;
    root = ProceduralSolidMaterialGraphV1_ToJson(graph);
    if (!root) return false;
    text = json_object_to_json_string_ext(root, JSON_C_TO_STRING_PLAIN);
    ok = ray_tracing_sha256_bytes(text, strlen(text), out_digest);
    json_object_put(root);
    if (!ok) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_IO,
                   "digest", "unable to hash material graph");
        return false;
    }
    if (report) snprintf(report->graph_digest_sha256,
                         sizeof(report->graph_digest_sha256), "%s",
                         out_digest);
    return true;
}

bool ProceduralSolidMaterialGraphV1_SaveJsonFileAtomic(
    const char *path, const ProceduralSolidMaterialGraphV1 *graph,
    ProceduralSolidMaterialGraphReport *report) {
    char digest[PROCEDURAL_SOLID_MATERIAL_GRAPH_DIGEST_CAPACITY] = {0};
    json_object *root;
    const char *text;
    CoreResult result;
    if (!path || !ProceduralSolidMaterialGraphV1_Digest(
                     graph, digest, report)) return false;
    root = ProceduralSolidMaterialGraphV1_ToJson(graph);
    if (!root) return false;
    text = json_object_to_json_string_ext(
        root, JSON_C_TO_STRING_PRETTY | JSON_C_TO_STRING_SPACED);
    result = core_io_write_all_atomic(path, text, strlen(text));
    json_object_put(root);
    if (result.code != CORE_OK) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_IO,
                   "path", result.message);
        return false;
    }
    if (report) snprintf(report->graph_digest_sha256,
                         sizeof(report->graph_digest_sha256), "%s", digest);
    return true;
}

static bool object_get(
    json_object *object, const char *key, json_type type,
    json_object **out) {
    return object && json_object_object_get_ex(object, key, out) &&
           json_object_get_type(*out) == type;
}

static bool text_get(
    json_object *object, const char *key, char *out, size_t capacity,
    bool required) {
    json_object *value = NULL;
    const char *text;
    if (!json_object_object_get_ex(object, key, &value)) {
        if (!required) {
            out[0] = '\0';
            return true;
        }
        return false;
    }
    if (json_object_get_type(value) != json_type_string) return false;
    text = json_object_get_string(value);
    if (!text || strlen(text) != (size_t)json_object_get_string_len(value) || strlen(text) >= capacity) return false;
    snprintf(out, capacity, "%s", text);
    return true;
}

static bool number_get(
    json_object *object, const char *key, double *out) {
    json_object *value = NULL;
    if (!json_object_object_get_ex(object, key, &value) ||
        (json_object_get_type(value) != json_type_double &&
         json_object_get_type(value) != json_type_int)) return false;
    *out = json_object_get_double(value);
    return true;
}

bool ProceduralSolidMaterialGraphV1_FromJson(
    json_object *root, ProceduralSolidMaterialGraphV1 *out_graph,
    ProceduralSolidMaterialGraphReport *report) {
    ProceduralSolidMaterialGraphV1 graph;
    json_object *value = NULL, *binding = NULL;
    json_object *nodes = NULL, *layers = NULL;
    if (!out_graph) return false;
    ProceduralSolidMaterialGraphV1_Init(&graph);
    if (!root || json_object_get_type(root) != json_type_object ||
        !object_get(root, "schema", json_type_string, &value) ||
        strcmp(json_object_get_string(value),
               PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA) != 0 ||
        !object_get(root, "schema_version", json_type_int, &value) ||
        json_object_get_int(value) !=
            (int)PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA_VERSION ||
        !text_get(root, "graph_id", graph.graph_id,
                  sizeof(graph.graph_id), true) ||
        !object_get(root, "authored_binding", json_type_object, &binding) ||
        !text_get(binding, "binding_id", graph.authored_binding_id,
                  sizeof(graph.authored_binding_id), true) ||
        !text_get(binding, "binding_digest_sha256",
                  graph.authored_binding_digest_sha256,
                  sizeof(graph.authored_binding_digest_sha256), true) ||
        !object_get(root, "nodes", json_type_array, &nodes) ||
        !object_get(root, "layers", json_type_array, &layers)) goto invalid;
    if(!text_get(root,"surface_mapping_ref",graph.surface_mapping_ref,sizeof(graph.surface_mapping_ref),false)) goto invalid;
    graph.node_count = json_object_array_length(nodes);
    graph.layer_count = json_object_array_length(layers);
    if (graph.node_count > PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES ||
        graph.layer_count > PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_LAYERS)
        goto invalid;
    for (size_t i = 0u; i < graph.node_count; ++i) {
        ProceduralSolidMaterialNodeV1 *node = &graph.nodes[i];
        json_object *item = json_object_array_get_idx(nodes, i);
        json_object *inputs = NULL, *params = NULL;
        char kind[32] = {0};
        json_object *seed = NULL;
        if (!item || !text_get(item, "node_id", node->node_id,
                               sizeof(node->node_id), true) ||
            !text_get(item, "kind", kind, sizeof(kind), true) ||
            !ProceduralSolidMaterialNodeKind_FromName(kind, &node->kind) ||
            !object_get(item, "inputs", json_type_object, &inputs) ||
            !text_get(inputs, "a", node->input_a,
                      sizeof(node->input_a), false) ||
            !text_get(inputs, "b", node->input_b,
                      sizeof(node->input_b), false) ||
            !object_get(item, "parameters", json_type_object, &params) ||
            !number_get(params, "value", &node->value) ||
            !number_get(params, "minimum", &node->minimum) ||
            !number_get(params, "maximum", &node->maximum) ||
            !number_get(params, "scale", &node->scale) ||
            !number_get(params, "offset", &node->offset) ||
            !object_get(params, "seed", json_type_int, &seed) ||
            !text_get(params, "region_kind", node->region_kind,
                      sizeof(node->region_kind), false)) goto invalid;
        node->seed = json_object_get_int(seed);
    }
    for (size_t i = 0u; i < graph.layer_count; ++i) {
        ProceduralSolidMaterialLayerV1 *layer = &graph.layers[i];
        json_object *item = json_object_array_get_idx(layers, i);
        if (!item ||
            !text_get(item, "material_id", layer->material_id,
                      sizeof(layer->material_id), true) ||
            !text_get(item, "material_path", layer->material_path,
                      sizeof(layer->material_path), false) ||
            !text_get(item, "material_digest_sha256",
                      layer->material_digest_sha256,
                      sizeof(layer->material_digest_sha256), false) ||
            !text_get(item, "weight_node_id", layer->weight_node_id,
                      sizeof(layer->weight_node_id), true)) goto invalid;
    }
    json_object *controls = NULL;
    if (json_object_object_get_ex(root, "controls", &controls)) {
        if (!json_object_is_type(controls, json_type_array)) goto invalid;
        graph.control_count = json_object_array_length(controls);
        if (graph.control_count > PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_CONTROLS) goto invalid;
        for (size_t i = 0; i < graph.control_count; ++i) {
            ProceduralSolidMaterialControl *control = &graph.controls[i];
            json_object *item = json_object_array_get_idx(controls, i);
            if (!json_object_is_type(item, json_type_object) ||
                !text_get(item, "id", control->id, sizeof(control->id), true) ||
                !text_get(item, "label", control->label, sizeof(control->label), true) ||
                !text_get(item, "node_id", control->node_id, sizeof(control->node_id), true) ||
                !text_get(item, "parameter", control->parameter, sizeof(control->parameter), true) ||
                !number_get(item, "minimum", &control->minimum) ||
                !number_get(item, "maximum", &control->maximum) ||
                !number_get(item, "default", &control->default_value)) goto invalid;
        }
    }
    if (!ProceduralSolidMaterialGraphV1_Validate(&graph, report)) return false;
    *out_graph = graph;
    return true;
invalid:
    report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_JSON,
               "graph", "material graph JSON is incomplete or invalid");
    return false;
}

static bool graph_matches_digest(const ProceduralSolidMaterialGraphV1 *base, const char *expected_digest,
                                 ProceduralSolidMaterialGraphReport *report) {
    char digest[65];
    if (!ProceduralSolidMaterialGraphV1_Digest(base, digest, report)) return false;
    if (!expected_digest || strcmp(digest, expected_digest)) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_STALE_BASE,
                   "expected_base_digest", "material graph changed");
        return false;
    }
    return true;
}

/* Apply all scalar assignments to a private candidate before validating relationships
   between parameters. JSON member order must not affect the result. */
bool ProceduralSolidMaterialGraphV1_SetControls(const ProceduralSolidMaterialGraphV1 *base,
    const char *expected_digest, json_object *values, ProceduralSolidMaterialGraphV1 *out,
    ProceduralSolidMaterialGraphReport *report) {
    if (!graph_matches_digest(base, expected_digest, report)) return false;
    if (!json_object_is_type(values, json_type_object) || !json_object_object_length(values)) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE, "values", "expected named scalar values");
        return false;
    }
    json_object *root = ProceduralSolidMaterialGraphV1_ToJson(base);
    if (!root) return false;
    json_object *nodes = json_object_object_get(root, "nodes");
    size_t applied = 0;
    for (size_t i = 0; i < base->control_count; ++i) {
        const ProceduralSolidMaterialControl *control = &base->controls[i];
        json_object *value;
        if (!json_object_object_get_ex(values, control->id, &value)) continue;
        if (!json_object_is_type(value, json_type_int) && !json_object_is_type(value, json_type_double)) break;
        for (size_t n = 0; n < base->node_count; ++n) {
            if (strcmp(base->nodes[n].node_id, control->node_id)) continue;
            json_object *params = json_object_object_get(json_object_array_get_idx(nodes, n), "parameters");
            json_object_object_add(params, control->parameter, json_object_get(value));
            ++applied;
            break;
        }
    }
    bool ok = applied == (size_t)json_object_object_length(values);
    if (ok) ok = ProceduralSolidMaterialGraphV1_FromJson(root, out, report);
    else report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE, "values", "unknown control or nonnumeric value");
    json_object_put(root);
    return ok;
}

bool ProceduralSolidMaterialGraphV1_PublishControl(const ProceduralSolidMaterialGraphV1 *base,
    const char *expected_digest, json_object *definition, ProceduralSolidMaterialGraphV1 *out,
    ProceduralSolidMaterialGraphReport *report) {
    if (!graph_matches_digest(base, expected_digest, report)) return false;
    json_object *root = ProceduralSolidMaterialGraphV1_ToJson(base);
    if (!root) return false;
    json_object *controls = json_object_object_get(root, "controls");
    if (!controls) {
        controls = json_object_new_array();
        json_object_object_add(root, "controls", controls);
    }
    json_object_array_add(controls, json_object_get(definition));
    bool ok = ProceduralSolidMaterialGraphV1_FromJson(root, out, report);
    json_object_put(root);
    return ok;
}

bool ProceduralSolidMaterialGraphV1_LoadJsonFile(const char *path,
    ProceduralSolidMaterialGraphV1 *out_graph, ProceduralSolidMaterialGraphReport *report) {
    json_object *root = path ? json_object_from_file(path) : NULL;
    bool ok = ProceduralSolidMaterialGraphV1_FromJson(root, out_graph, report);
    json_object_put(root);
    return ok;
}

bool ProceduralSolidMaterialGraphV1_LoadEffective(const char *path, json_object *reference,
    ProceduralSolidMaterialGraphV1 *out, char source_digest[65],
    ProceduralSolidMaterialGraphReport *report) {
    ProceduralSolidMaterialGraphV1 source, edited;
    json_object *variant = NULL, *payload = NULL;
    char pinned[65], scope[16];
    if (!out || !source_digest || !ProceduralSolidMaterialGraphV1_LoadJsonFile(path, &source, report) ||
        !ProceduralSolidMaterialGraphV1_Digest(&source, source_digest, report)) return false;
    if (!json_object_object_get_ex(reference, "graph_override", &variant)) {
        *out = source;
        return true;
    }
    if (!text_get(variant, "source_digest", pinned, sizeof(pinned), true) ||
        strcmp(pinned, source_digest) || !text_get(variant, "scope", scope, sizeof(scope), true) ||
        (strcmp(scope, "scene_shared") && strcmp(scope, "object")) ||
        !object_get(variant, "graph", json_type_object, &payload) || !ProceduralSolidMaterialGraphV1_FromJson(payload, &edited, report) ||
        strcmp(source.graph_id, edited.graph_id) || strcmp(source.authored_binding_id, edited.authored_binding_id) ||
        strcmp(source.authored_binding_digest_sha256, edited.authored_binding_digest_sha256) ||
        strcmp(source.surface_mapping_ref, edited.surface_mapping_ref) || source.layer_count != edited.layer_count)
        goto invalid;
    for (size_t i = 0; i < source.layer_count; ++i) {
        const ProceduralSolidMaterialLayerV1 *a = &source.layers[i], *b = &edited.layers[i];
        if (strcmp(a->material_id, b->material_id) || strcmp(a->material_path, b->material_path) ||
            strcmp(a->material_digest_sha256, b->material_digest_sha256)) goto invalid;
    }
    *out = edited;
    return true;
invalid:
    report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_STALE_BASE,
               "graph_override", "Invalid scene graph override or changed source dependency");
    return false;
}

static json_object *control_descriptor(const char *id, ProceduralSolidMaterialNodeKind kind) {
    static const struct { const char *id, *label, *type, *unit; double initial, step; } controls[] = {
        {"value", "Value", "number", "scalar", 0, 0.05},
        {"minimum", "Lower edge", "number", "scalar", 0, 0.05},
        {"maximum", "Upper edge", "number", "scalar", 1, 0.05},
        {"scale", "Frequency", "number", "per object unit", 1, 1},
        {"offset", "Offset", "number", "phase", 0, 0.05},
        {"seed", "Seed", "integer", "", 1, 1},
        {"region_kind", "Region", "string", "", 0, 0},
    };
    for (size_t i = 0; i < sizeof(controls)/sizeof(controls[0]); ++i) {
        if (strcmp(id, controls[i].id)) continue;
        json_object *entry = json_object_new_object();
        bool region = !strcmp(id, "region_kind");
        json_object_object_add(entry, "id", json_object_new_string(id));
        json_object_object_add(entry, "label", json_object_new_string(
            kind == PROCEDURAL_SOLID_MATERIAL_NODE_NAMED_SELECTOR ? "Selector name" : controls[i].label));
        json_object_object_add(entry, "type", json_object_new_string(controls[i].type));
        json_object_object_add(entry, "unit", json_object_new_string(controls[i].unit));
        json_object_object_add(entry, "default", region ? NULL : json_object_new_double(controls[i].initial));
        if (!region) json_object_object_add(entry, "step", json_object_new_double(controls[i].step));
        if (!strcmp(id, "seed")) {
            json_object_object_add(entry, "minimum", json_object_new_int(INT_MIN));
            json_object_object_add(entry, "maximum", json_object_new_int(INT_MAX));
        }
        if (region && kind == PROCEDURAL_SOLID_MATERIAL_NODE_REGION)
            json_object_object_add(entry, "choices", json_tokener_parse("[\"retained\",\"cut\",\"blend\"]"));
        if (!strcmp(id, "minimum")) json_object_object_add(entry, "less_than", json_object_new_string("maximum"));
        if (!strcmp(id, "maximum")) json_object_object_add(entry, "greater_than", json_object_new_string("minimum"));
        return entry;
    }
    return NULL;
}
json_object *ProceduralSolidMaterialNodeCatalog(void) {
    json_object *catalog = json_object_new_object();
    json_object *nodes = json_object_new_array();
    json_object_object_add(catalog, "graph_schema", json_object_new_string(PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA));
    json_object_object_add(catalog, "graph_version", json_object_new_int(PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA_VERSION));
    json_object_object_add(catalog, "catalog_version", json_object_new_int(1));
    json_object_object_add(catalog, "socket_type", json_object_new_string("scalar"));
    json_object_object_add(catalog, "nodes", nodes);
    for (size_t i = 0; i < ProceduralSolidMaterialNodeKind_Count(); ++i) {
        const ProceduralSolidMaterialNodeDefinition *definition =
            ProceduralSolidMaterialNodeKind_Definition((ProceduralSolidMaterialNodeKind)i);
        json_object *item = json_object_new_object();
        json_object *inputs = json_object_new_array();
        json_object *parameters = json_object_new_array();
        json_object_object_add(item, "kind", json_object_new_string(definition->name));
        json_object_object_add(item, "inputs", inputs);
        json_object_object_add(item, "parameters", parameters);
        for (unsigned j = 0; j < definition->input_count; ++j)
            json_object_array_add(inputs, json_object_new_string(j == 0 ? "a" : "b"));
        json_object *controls = json_object_new_array();
        json_object_object_add(item, "controls", controls);
        for (size_t j = 0; definition->parameters[j]; ++j) {
            const char *id = definition->parameters[j];
            json_object_array_add(parameters, json_object_new_string(id));
            json_object_array_add(controls, control_descriptor(id, (ProceduralSolidMaterialNodeKind)i));
        }
        json_object_array_add(nodes, item);
    }
    return catalog;
}
