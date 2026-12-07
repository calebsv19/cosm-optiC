#include "procedural/procedural_solid_material_graph.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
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

static bool stable_id(const char *text, size_t capacity) {
    size_t n;
    if (!text || !text[0] || (n = strlen(text)) >= capacity) return false;
    for (size_t i = 0u; i < n; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (!(isalnum(c) || c == '_' || c == '-' || c == '.')) return false;
    }
    return true;
}

static double clamp01(double value) {
    if (value < 0.0) return 0.0;
    if (value > 1.0) return 1.0;
    return value;
}

static const ProceduralSolidMaterialNodeDefinition node_definitions[] = {
    [PROCEDURAL_SOLID_MATERIAL_NODE_CONSTANT] = {"constant", 0u, {"value"}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_HEIGHT] = {"height", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_SLOPE] = {"slope", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_CURVATURE] = {"curvature", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_CAVITY] = {"cavity", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_AUTHORED_REGION] = {"authored_region", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_REGION] = {"region", 0u, {"region_kind"}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_BOUNDARY_DISTANCE] = {"boundary_distance", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_VALUE_NOISE] = {"value_noise", 0u, {"scale", "offset", "seed"}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_NOISE] = {"noise", 0u, {"scale", "offset", "seed"}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_ADD] = {"add", 2u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_MULTIPLY] = {"multiply", 2u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_INVERT] = {"invert", 1u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP] = {"smoothstep", 1u, {"minimum", "maximum"}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_BANDS] = {"bands", 0u, {"scale", "offset"}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_COVERAGE] = {"feature_coverage", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_INTERIOR] = {"feature_interior", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_RIM] = {"feature_rim", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_ID] = {"feature_id", 0u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_CLAMP] = {"clamp", 1u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_SUBTRACT] = {"subtract", 2u, {NULL}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_REMAP] = {"remap", 1u, {"minimum", "maximum"}},
    [PROCEDURAL_SOLID_MATERIAL_NODE_NAMED_SELECTOR] = {"named_selector", 0u, {"region_kind"}},
};

size_t ProceduralSolidMaterialNodeKind_Count(void) {
    return sizeof(node_definitions) / sizeof(node_definitions[0]);
}

const ProceduralSolidMaterialNodeDefinition *ProceduralSolidMaterialNodeKind_Definition(
    ProceduralSolidMaterialNodeKind kind) {
    if ((unsigned)kind >= ProceduralSolidMaterialNodeKind_Count()) return NULL;
    return &node_definitions[kind];
}

const char *ProceduralSolidMaterialNodeKind_Name(ProceduralSolidMaterialNodeKind kind) {
    const ProceduralSolidMaterialNodeDefinition *definition =
        ProceduralSolidMaterialNodeKind_Definition(kind);
    return definition ? definition->name : "invalid";
}

bool ProceduralSolidMaterialNodeKind_FromName(
    const char *name, ProceduralSolidMaterialNodeKind *out_kind) {
    if (!name || !out_kind) return false;
    for (size_t i = 0; i < ProceduralSolidMaterialNodeKind_Count(); ++i) {
        if (strcmp(name, ProceduralSolidMaterialNodeKind_Name(
                             (ProceduralSolidMaterialNodeKind)i)) == 0) {
            *out_kind = (ProceduralSolidMaterialNodeKind)i;
            return true;
        }
    }
    return false;
}

void ProceduralSolidMaterialGraphV1_Init(
    ProceduralSolidMaterialGraphV1 *graph) {
    if (!graph) return;
    memset(graph, 0, sizeof(*graph));
    graph->schema_version = PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA_VERSION;
}

static ProceduralSolidMaterialNodeV1 *append_node(
    ProceduralSolidMaterialGraphV1 *graph, const char *id,
    ProceduralSolidMaterialNodeKind kind, const char *a, const char *b) {
    ProceduralSolidMaterialNodeV1 *node;
    if (!graph || graph->node_count >= PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES)
        return NULL;
    node = &graph->nodes[graph->node_count++];
    memset(node, 0, sizeof(*node));
    snprintf(node->node_id, sizeof(node->node_id), "%s", id);
    node->kind = kind;
    snprintf(node->input_a, sizeof(node->input_a), "%s", a ? a : "");
    snprintf(node->input_b, sizeof(node->input_b), "%s", b ? b : "");
    node->maximum = 1.0;
    node->scale = 1.0;
    node->seed = 1;
    return node;
}

static void append_layer(
    ProceduralSolidMaterialGraphV1 *graph, const char *material_id,
    const char *weight_node_id) {
    ProceduralSolidMaterialLayerV1 *layer =
        &graph->layers[graph->layer_count++];
    snprintf(layer->material_id, sizeof(layer->material_id), "%s",
             material_id);
    snprintf(layer->weight_node_id, sizeof(layer->weight_node_id), "%s",
             weight_node_id);
}

bool ProceduralSolidMaterialGraphV1_FromTemplate(
    const char *template_id, const char *graph_id,
    const char *authored_binding_id, const char *authored_binding_digest,
    ProceduralSolidMaterialGraphV1 *out_graph,
    ProceduralSolidMaterialGraphReport *report) {
    ProceduralSolidMaterialGraphV1 graph;
    ProceduralSolidMaterialNodeV1 *node;
    if (!template_id || !graph_id || !authored_binding_id ||
        !authored_binding_digest || !out_graph) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_ARGUMENT,
                   "template", "template and binding identity are required");
        return false;
    }
    ProceduralSolidMaterialGraphV1_Init(&graph);
    snprintf(graph.graph_id, sizeof(graph.graph_id), "%s", graph_id);
    snprintf(graph.authored_binding_id, sizeof(graph.authored_binding_id),
             "%s", authored_binding_id);
    snprintf(graph.authored_binding_digest_sha256,
             sizeof(graph.authored_binding_digest_sha256), "%s",
             authored_binding_digest);
    node = append_node(&graph, "base", PROCEDURAL_SOLID_MATERIAL_NODE_CONSTANT,
                       NULL, NULL);
    if (node) node->value = 1.0;
    append_layer(&graph, "base_material", "base");
    if (strcmp(template_id, "snow_accumulation") == 0) {
        append_node(&graph, "height", PROCEDURAL_SOLID_MATERIAL_NODE_HEIGHT,
                    NULL, NULL);
        append_node(&graph, "slope", PROCEDURAL_SOLID_MATERIAL_NODE_SLOPE,
                    NULL, NULL);
        node = append_node(&graph, "snowline",
                           PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP,
                           "height", NULL);
        node->minimum = 0.52; node->maximum = 0.72;
        append_node(&graph, "snow_mask",
                    PROCEDURAL_SOLID_MATERIAL_NODE_MULTIPLY,
                    "snowline", "slope");
        append_layer(&graph, "snow_material", "snow_mask");
    } else if (strcmp(template_id, "concrete_pores") == 0) {
        node = append_node(&graph, "pore_noise",
                           PROCEDURAL_SOLID_MATERIAL_NODE_NOISE, NULL, NULL);
        node->scale = 28.0; node->seed = 104729;
        node = append_node(&graph, "pore_threshold",
                           PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP,
                           "pore_noise", NULL);
        node->minimum = 0.78; node->maximum = 0.91;
        append_node(&graph, "cavity",
                    PROCEDURAL_SOLID_MATERIAL_NODE_CAVITY, NULL, NULL);
        node = append_node(&graph, "cavity_bias",
                           PROCEDURAL_SOLID_MATERIAL_NODE_ADD,
                           "pore_threshold", "cavity");
        (void)node;
        append_layer(&graph, "pore_material", "cavity_bias");
    } else if (strcmp(template_id, "sediment") == 0) {
        append_node(&graph, "cavity",
                    PROCEDURAL_SOLID_MATERIAL_NODE_CAVITY, NULL, NULL);
        append_node(&graph, "height",
                    PROCEDURAL_SOLID_MATERIAL_NODE_HEIGHT, NULL, NULL);
        append_node(&graph, "low",
                    PROCEDURAL_SOLID_MATERIAL_NODE_INVERT, "height", NULL);
        append_node(&graph, "settle_raw",
                    PROCEDURAL_SOLID_MATERIAL_NODE_ADD,
                    "cavity", "low");
        node = append_node(&graph, "settle",
                           PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP,
                           "settle_raw", NULL);
        node->minimum = 0.45; node->maximum = 0.75;
        append_layer(&graph, "sediment_material", "settle");
    } else if (strcmp(template_id, "dune_bands") == 0) {
        node = append_node(&graph, "bands",
                           PROCEDURAL_SOLID_MATERIAL_NODE_BANDS, NULL, NULL);
        node->scale = 8.0; node->offset = 0.0;
        append_node(&graph, "slope",
                    PROCEDURAL_SOLID_MATERIAL_NODE_SLOPE, NULL, NULL);
        append_node(&graph, "dune_mask",
                    PROCEDURAL_SOLID_MATERIAL_NODE_MULTIPLY,
                    "bands", "slope");
        append_layer(&graph, "dune_band_material", "dune_mask");
    } else if (strcmp(template_id, "mineral_rock") == 0) {
        node = append_node(&graph, "strata", PROCEDURAL_SOLID_MATERIAL_NODE_BANDS, NULL, NULL);
        node->scale = 2.5;
        node = append_node(&graph, "vein_width", PROCEDURAL_SOLID_MATERIAL_NODE_CONSTANT, NULL, NULL);
        node->value = 0.08;
        append_node(&graph, "vein_edge", PROCEDURAL_SOLID_MATERIAL_NODE_SUBTRACT, "vein_width", "strata");
        node = append_node(&graph, "veins", PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP, "vein_edge", NULL);
        node->maximum = 0.04;
        node = append_node(&graph, "pocket_noise", PROCEDURAL_SOLID_MATERIAL_NODE_VALUE_NOISE, NULL, NULL);
        node->scale = 4;
        node->seed = 73;
        node = append_node(&graph, "inclusion_density", PROCEDURAL_SOLID_MATERIAL_NODE_CONSTANT, NULL, NULL);
        node->value = 0.25;
        append_node(&graph, "pocket_edge", PROCEDURAL_SOLID_MATERIAL_NODE_SUBTRACT, "inclusion_density", "pocket_noise");
        node = append_node(&graph, "pockets", PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP, "pocket_edge", NULL);
        node->maximum = 0.05;
        node = append_node(&graph, "speckle_scale", PROCEDURAL_SOLID_MATERIAL_NODE_VALUE_NOISE, NULL, NULL);
        node->scale = 31;
        node->seed = 439;
        node = append_node(&graph, "speckles", PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP, "speckle_scale", NULL);
        node->minimum = 0.76;
        node->maximum = 0.98;
        append_layer(&graph, "vein_material", "veins");
        append_layer(&graph, "inclusion_material", "pockets");
        append_layer(&graph, "speckle_material", "speckles");
    } else if (strcmp(template_id, "layered_rock") == 0) {
        node = append_node(&graph, "strata",
                           PROCEDURAL_SOLID_MATERIAL_NODE_BANDS, NULL, NULL);
        node->scale = 12.0; node->offset = 0.12;
        append_layer(&graph, "strata_material", "strata");
    } else {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                   "template_id", "unsupported material graph template");
        return false;
    }
    if (!ProceduralSolidMaterialGraphV1_Validate(&graph, report)) return false;
    *out_graph = graph;
    return true;
}

static int find_node(
    const ProceduralSolidMaterialGraphV1 *graph, const char *node_id) {
    if (!graph || !node_id || !node_id[0]) return -1;
    for (size_t i = 0u; i < graph->node_count; ++i) {
        if (strcmp(graph->nodes[i].node_id, node_id) == 0) return (int)i;
    }
    return -1;
}

static bool visit_node(
    const ProceduralSolidMaterialGraphV1 *graph, int index,
    unsigned char *state) {
    const ProceduralSolidMaterialNodeV1 *node;
    int input;
    if (state[index] == 1u) return false;
    if (state[index] == 2u) return true;
    state[index] = 1u;
    node = &graph->nodes[index];
    if (node_definitions[node->kind].input_count >= 1u) {
        input = find_node(graph, node->input_a);
        if (input < 0 || !visit_node(graph, input, state)) return false;
    }
    if (node_definitions[node->kind].input_count == 2u) {
        input = find_node(graph, node->input_b);
        if (input < 0 || !visit_node(graph, input, state)) return false;
    }
    state[index] = 2u;
    return true;
}

static bool has_parameter(const ProceduralSolidMaterialNodeDefinition *definition,
                          const char *parameter) {
    for (size_t i = 0; definition->parameters[i]; ++i)
        if (strcmp(definition->parameters[i], parameter) == 0) return true;
    return false;
}

static bool valid_control(const ProceduralSolidMaterialGraphV1 *graph, size_t index) {
    const ProceduralSolidMaterialControl *control = &graph->controls[index];
    if (!stable_id(control->id, sizeof(control->id)) || !control->label[0] ||
        !isfinite(control->minimum) || !isfinite(control->maximum) ||
        !isfinite(control->default_value) || control->minimum >= control->maximum ||
        control->default_value < control->minimum || control->default_value > control->maximum)
        return false;
    for (size_t i = 0; i < index; ++i) {
        const ProceduralSolidMaterialControl *other = &graph->controls[i];
        if (!strcmp(other->id, control->id) || (!strcmp(other->node_id, control->node_id) &&
            !strcmp(other->parameter, control->parameter))) return false;
    }
    int slot = find_node(graph, control->node_id);
    if (slot < 0) return false;
    const ProceduralSolidMaterialNodeV1 *node = &graph->nodes[slot];
    const char *param = control->parameter;
    if (!has_parameter(&node_definitions[node->kind], param)) return false;
    double current;
    if (!strcmp(param, "value")) current = node->value;
    else if (!strcmp(param, "minimum")) current = node->minimum;
    else if (!strcmp(param, "maximum")) current = node->maximum;
    else if (!strcmp(param, "scale")) current = node->scale;
    else if (!strcmp(param, "offset")) current = node->offset;
    else return false;
    return current >= control->minimum && current <= control->maximum;
}

bool ProceduralSolidMaterialGraphV1_Validate(
    const ProceduralSolidMaterialGraphV1 *graph,
    ProceduralSolidMaterialGraphReport *report) {
    unsigned char state[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES] = {0};
    report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_OK, "", "ok");
    if (!graph ||
        graph->schema_version != PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA_VERSION ||
        !stable_id(graph->graph_id, sizeof(graph->graph_id)) ||
        (graph->surface_mapping_ref[0] && !stable_id(graph->surface_mapping_ref,sizeof(graph->surface_mapping_ref))) ||
        !stable_id(graph->authored_binding_id,
                   sizeof(graph->authored_binding_id)) ||
        strlen(graph->authored_binding_digest_sha256) != 64u ||
        graph->control_count > PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_CONTROLS ||
        graph->node_count == 0u ||
        graph->node_count > PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES ||
        graph->layer_count == 0u ||
        graph->layer_count > PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_LAYERS) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_SCHEMA,
                   "graph", "graph identity or bounded counts are invalid");
        return false;
    }
    for (size_t i = 0u; i < graph->node_count; ++i) {
        const ProceduralSolidMaterialNodeV1 *node = &graph->nodes[i];
        if (!stable_id(node->node_id, sizeof(node->node_id)) ||
            find_node(graph, node->node_id) != (int)i ||
            !ProceduralSolidMaterialNodeKind_Definition(node->kind) ||
            !isfinite(node->value) || !isfinite(node->minimum) ||
            !isfinite(node->maximum) || !isfinite(node->scale) ||
            !isfinite(node->offset) ||
            ((node->kind == PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP ||
              node->kind == PROCEDURAL_SOLID_MATERIAL_NODE_REMAP) &&
             node->minimum >= node->maximum) ||
            (node->kind == PROCEDURAL_SOLID_MATERIAL_NODE_REGION &&
             strcmp(node->region_kind, "retained") != 0 &&
             strcmp(node->region_kind, "cut") != 0 &&
             strcmp(node->region_kind, "blend") != 0)) {
            report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                       "nodes", "node identity, kind, or parameter is invalid");
            return false;
        }
    }
    for (size_t i = 0u; i < graph->node_count; ++i) {
        if (!visit_node(graph, (int)i, state)) {
            report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_CYCLE,
                       "nodes", "node inputs are missing or cyclic");
            return false;
        }
    }
    for (size_t i = 0u; i < graph->layer_count; ++i) {
        const ProceduralSolidMaterialLayerV1 *layer = &graph->layers[i];
        if (!stable_id(layer->material_id, sizeof(layer->material_id)) ||
            (graph->surface_mapping_ref[0] && strlen(layer->material_id) >= 32u) ||
            find_node(graph, layer->weight_node_id) < 0) {
            report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_MATERIAL,
                       "layers", "layer material or weight node is invalid");
            return false;
        }
    }
    for (size_t i = 0; i < graph->control_count; ++i) {
        if (!valid_control(graph, i)) {
            report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE, "controls",
                       "invalid scalar control identity, target, range or value");
            return false;
        }
    }
    return true;
}

static bool check_base_digest(const ProceduralSolidMaterialGraphV1 *base,
                              const char *expected, ProceduralSolidMaterialGraphReport *report) {
    char digest[PROCEDURAL_SOLID_MATERIAL_GRAPH_DIGEST_CAPACITY];
    if (!expected || !ProceduralSolidMaterialGraphV1_Digest(base, digest, report))
        return false;
    if (strcmp(expected, digest) == 0) return true;
    report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_STALE_BASE,
               "expected_base_digest", "material graph changed");
    return false;
}

static bool valid_region(ProceduralSolidMaterialNodeKind kind, const char *region) {
    if (!region || !*region || strlen(region) >= PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY)
        return false;
    return kind == PROCEDURAL_SOLID_MATERIAL_NODE_NAMED_SELECTOR ||
           !strcmp(region, "retained") || !strcmp(region, "cut") || !strcmp(region, "blend");
}

bool ProceduralSolidMaterialGraphV1_AddNode(
    const ProceduralSolidMaterialGraphV1 *base, const char *expected_base_digest,
    const char *node_id, ProceduralSolidMaterialNodeKind kind,
    const char *input_a, const char *input_b, const char *region_kind,
    ProceduralSolidMaterialGraphV1 *out_graph, ProceduralSolidMaterialGraphReport *report) {
    const ProceduralSolidMaterialNodeDefinition *definition =
        ProceduralSolidMaterialNodeKind_Definition(kind);
    if (!base || !out_graph || !check_base_digest(base, expected_base_digest, report))
        return false;
    if (!definition || !stable_id(node_id, PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY) ||
        find_node(base, node_id) >= 0 || base->node_count >= PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE, "node",
                   "expected a supported kind, free capacity and a unique stable node id");
        return false;
    }
    const char *inputs[] = {input_a, input_b};
    for (unsigned i = 0; i < 2; ++i) {
        if (i < definition->input_count ? find_node(base, inputs[i]) < 0 : inputs[i] != NULL) {
            report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                       i == 0 ? "input_a" : "input_b",
                       "supply an existing source for each declared input only");
            return false;
        }
    }
    if (has_parameter(definition, "region_kind") ? !valid_region(kind, region_kind) : region_kind != NULL) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                   "region_kind", "region or selector name does not match node kind");
        return false;
    }
    ProceduralSolidMaterialGraphV1 graph = *base;
    ProceduralSolidMaterialNodeV1 *node = append_node(&graph, node_id, kind, input_a, input_b);
    if (region_kind) snprintf(node->region_kind, sizeof(node->region_kind), "%s", region_kind);
    if (!ProceduralSolidMaterialGraphV1_Validate(&graph, report)) return false;
    *out_graph = graph;
    return true;
}

static bool parse_double(const char *text, double *out) {
    char *end = NULL;
    double value;
    errno = 0;
    value = text ? strtod(text, &end) : 0.0;
    if (!text || errno || end == text || *end || !isfinite(value)) return false;
    *out = value;
    return true;
}

bool ProceduralSolidMaterialGraphV1_SetControl(
    const ProceduralSolidMaterialGraphV1 *base, const char *expected_digest,
    const char *control_id, const char *value, ProceduralSolidMaterialGraphV1 *out,
    ProceduralSolidMaterialGraphReport *report) {
    if (base && control_id && base->control_count <= PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_CONTROLS) {
        for (size_t i = 0; i < base->control_count; ++i) {
            const ProceduralSolidMaterialControl *control = &base->controls[i];
            if (!strcmp(control->id, control_id))
                return ProceduralSolidMaterialGraphV1_SetParameter(base, expected_digest,
                    control->node_id, control->parameter, value, out, report);
        }
    }
    report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE, "control_id", "unknown graph control");
    return false;
}

bool ProceduralSolidMaterialGraphV1_SetParameter(
    const ProceduralSolidMaterialGraphV1 *base,
    const char *expected_base_digest, const char *node_id,
    const char *parameter_id, const char *value,
    ProceduralSolidMaterialGraphV1 *out_graph,
    ProceduralSolidMaterialGraphReport *report) {
    ProceduralSolidMaterialGraphV1 graph;
    double number;
    int index;
    if (!base || !expected_base_digest || !node_id || !parameter_id ||
        !value || !out_graph ||
        !check_base_digest(base, expected_base_digest, report))
        return false;
    graph = *base;
    index = find_node(&graph, node_id);
    if (index < 0 || !has_parameter(&node_definitions[graph.nodes[index].kind], parameter_id)) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                   "parameter_id", "node does not expose this parameter");
        return false;
    }
    if (strcmp(parameter_id, "region_kind") == 0) {
        if (!valid_region(graph.nodes[index].kind, value)) {
            report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                       "region_kind", "invalid region or selector name");
            return false;
        }
        snprintf(graph.nodes[index].region_kind, sizeof(graph.nodes[index].region_kind), "%s", value);
    } else if (!parse_double(value, &number)) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                   "parameter", "node or numeric parameter is invalid");
        return false;
    } else if (strcmp(parameter_id, "seed") == 0) {
        if (number < INT_MIN || number > INT_MAX || trunc(number) != number) {
            report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                       "seed", "seed must be a representable integer");
            return false;
        }
        graph.nodes[index].seed = (int)number;
    } else if (strcmp(parameter_id, "value") == 0) graph.nodes[index].value = number;
    else if (strcmp(parameter_id, "minimum") == 0)
        graph.nodes[index].minimum = number;
    else if (strcmp(parameter_id, "maximum") == 0)
        graph.nodes[index].maximum = number;
    else if (strcmp(parameter_id, "scale") == 0)
        graph.nodes[index].scale = number;
    else if (strcmp(parameter_id, "offset") == 0)
        graph.nodes[index].offset = number;
    else {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                   "parameter_id", "unsupported typed node parameter");
        return false;
    }
    if (!ProceduralSolidMaterialGraphV1_Validate(&graph, report)) return false;
    *out_graph = graph;
    return true;
}

bool ProceduralSolidMaterialGraphV1_Connect(
    const ProceduralSolidMaterialGraphV1 *base,
    const char *expected_base_digest, const char *node_id,
    const char *input_id, const char *source_node_id,
    ProceduralSolidMaterialGraphV1 *out_graph,
    ProceduralSolidMaterialGraphReport *report) {
    ProceduralSolidMaterialGraphV1 graph;
    int index;
    if (!base || !expected_base_digest || !node_id || !input_id ||
        !source_node_id || !out_graph ||
        !check_base_digest(base, expected_base_digest, report))
        return false;
    graph = *base;
    index = find_node(&graph, node_id);
    if (index < 0 || find_node(&graph, source_node_id) < 0) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                   "node", "connection endpoints must exist");
        return false;
    }
    unsigned inputs = node_definitions[graph.nodes[index].kind].input_count;
    if (inputs >= 1u && strcmp(input_id, "a") == 0)
        snprintf(graph.nodes[index].input_a,
                 sizeof(graph.nodes[index].input_a), "%s", source_node_id);
    else if (inputs == 2u && strcmp(input_id, "b") == 0)
        snprintf(graph.nodes[index].input_b,
                 sizeof(graph.nodes[index].input_b), "%s", source_node_id);
    else {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                   "input", "node does not expose this input");
        return false;
    }
    if (!ProceduralSolidMaterialGraphV1_Validate(&graph, report)) return false;
    *out_graph = graph;
    return true;
}

bool ProceduralSolidMaterialGraphV1_SetLayerWeight(
    const ProceduralSolidMaterialGraphV1 *base, const char *expected_base_digest,
    const char *material_id, const char *source_node_id,
    ProceduralSolidMaterialGraphV1 *out_graph, ProceduralSolidMaterialGraphReport *report) {
    if (!base || !out_graph || !check_base_digest(base, expected_base_digest, report))
        return false;
    int source = find_node(base, source_node_id);
    if (!material_id || source < 0) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
                   "source", "expected an existing node and a target material layer");
        return false;
    }
    size_t index = base->layer_count;
    for (size_t i = 0; i < base->layer_count; ++i) {
        if (strcmp(base->layers[i].material_id, material_id) != 0) continue;
        if (index != base->layer_count) {
            report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_MATERIAL,
                       "material_id", "ambiguous material layer");
            return false;
        }
        index = i;
    }
    if (index == base->layer_count) {
        report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_MATERIAL,
                   "material_id", "select an existing material layer");
        return false;
    }
    *out_graph = *base;
    snprintf(out_graph->layers[index].weight_node_id,
             sizeof(out_graph->layers[index].weight_node_id), "%s", base->nodes[source].node_id);
    return true;
}

static double hash_noise(double x, double y, double z, int seed) {
    double n = sin(x * 12.9898 + y * 78.233 + z * 37.719 +
                   (double)seed * 0.12345) * 43758.5453;
    return n - floor(n);
}

/* Interpolate deterministic lattice samples so frequency controls feature size. */
static double value_noise(double x, double y, double z, int seed) {
    double ix=floor(x), iy=floor(y), iz=floor(z);
    double fx=x-ix, fy=y-iy, fz=z-iz;
    fx=fx*fx*(3-2*fx);
    fy=fy*fy*(3-2*fy);
    fz=fz*fz*(3-2*fz);
    double result=0;
    for(int k=0;k<2;++k)
        for(int j=0;j<2;++j)
            for(int i=0;i<2;++i)
                result+=hash_noise(ix+i,iy+j,iz+k,seed)*(i?fx:1-fx)*(j?fy:1-fy)*(k?fz:1-fz);
    return result;
}

static bool eval_node(
    const ProceduralSolidMaterialGraphV1 *graph, int index,
    const ProceduralSolidMaterialGeometryInputs *in,
    double *values, unsigned char *done) {
    const ProceduralSolidMaterialNodeV1 *node = &graph->nodes[index];
    double a = 0.0, b = 0.0, t;
    int ai = find_node(graph, node->input_a);
    int bi = find_node(graph, node->input_b);
    if (done[index]) return true;
    if (node_definitions[node->kind].input_count >= 1u &&
        (ai < 0 || !eval_node(graph, ai, in, values, done))) return false;
    if (node_definitions[node->kind].input_count == 2u &&
        (bi < 0 || !eval_node(graph, bi, in, values, done))) return false;
    if (ai >= 0) a = values[ai];
    if (bi >= 0) b = values[bi];
    switch (node->kind) {
        case PROCEDURAL_SOLID_MATERIAL_NODE_CONSTANT: t = node->value; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_HEIGHT: t = in->height; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_SLOPE: t = in->slope; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_CURVATURE: t = in->curvature; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_CAVITY: t = in->cavity; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_AUTHORED_REGION:
            t = in->authored_region; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_NAMED_SELECTOR:
            t = 0.0;
            for (size_t i = 0u; i < in->selector_count; ++i)
                if (strcmp(in->selector_names[i], node->region_kind) == 0) {
                    t = in->selector_weights[i]; break;
                }
            break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_BOUNDARY_DISTANCE:
            t = in->boundary_distance; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_REGION:
            t = strcmp(node->region_kind, "cut") == 0 ? in->region_cut :
                strcmp(node->region_kind, "blend") == 0 ? in->region_blend :
                in->region_retained;
            break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_VALUE_NOISE:
            t = value_noise(in->object_x * node->scale + node->offset,
                            in->object_y * node->scale, in->object_z * node->scale, node->seed);
            break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_NOISE:
            t = hash_noise(in->object_x * node->scale + node->offset,
                           in->object_y * node->scale,
                           in->object_z * node->scale, node->seed);
            break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_ADD: t = a + b; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_MULTIPLY: t = a * b; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_INVERT: t = 1.0 - a; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP:
            t = clamp01((a - node->minimum) /
                        (node->maximum - node->minimum));
            t = t * t * (3.0 - 2.0 * t);
            break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_BANDS:
            t = 0.5 + 0.5 * sin((in->object_z * node->scale +
                                 in->object_x * 0.35 * node->scale +
                                 node->offset) * 6.283185307179586);
            break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_COVERAGE: t = in->feature_coverage; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_INTERIOR: t = in->feature_interior; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_RIM: t = in->feature_rim; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_ID: t = in->feature_id; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_CLAMP: t = clamp01(a); break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_SUBTRACT: t = a - b; break;
        case PROCEDURAL_SOLID_MATERIAL_NODE_REMAP:
            t = clamp01((a - node->minimum) / (node->maximum - node->minimum));
            break;
    }
    values[index] = clamp01(t);
    done[index] = 1u;
    return true;
}

double ProceduralSolidMaterialPreparedNodeValue(const ProceduralSolidMaterialGraphV1 *graph,
    size_t node,const ProceduralSolidMaterialGeometryInputs *geometry) {
    double values[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES] = {0};
    unsigned char done[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES] = {0};
    if (!graph || !geometry || node>=graph->node_count || !eval_node(graph,(int)node,geometry,values,done)) return 0;
    return values[node];
}

bool ProceduralSolidMaterialGraphV1_SampleSlice(const ProceduralSolidMaterialGraphV1 *graph,
    size_t node, unsigned char *pixels, unsigned width, unsigned height) {
    if (!pixels || !width || !height || !ProceduralSolidMaterialGraphV1_Validate(graph, NULL) ||
        node >= graph->node_count) return false;
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            double z = 1.0 - (y + 0.5) / height;
            ProceduralSolidMaterialGeometryInputs inputs = {
                .object_x = (x + 0.5) / width, .object_z = z, .height = z, .slope = 1, .normal_z = 1
            };
            pixels[(size_t)y * width + x] = (unsigned char)lround(255.0 * ProceduralSolidMaterialPreparedNodeValue(graph,node,&inputs));
        }
    }
    return true;
}

static void blend_surface(
    ProceduralSolidAuthoredMaterialSurfaceV1 *dst,
    const ProceduralSolidAuthoredMaterialSurfaceV1 *src, double w) {
#define BLEND(field) dst->field += (src->field - dst->field) * w
    BLEND(base_color_r); BLEND(base_color_g); BLEND(base_color_b);
    BLEND(roughness); BLEND(metallic); BLEND(reflectivity); BLEND(specular);
    BLEND(emission_color_r); BLEND(emission_color_g); BLEND(emission_color_b);
    BLEND(emission_strength); BLEND(transparency); BLEND(ior);
#undef BLEND
}

bool ProceduralSolidMaterialGraphV1_EvaluateWithReadback(
    const ProceduralSolidMaterialGraphV1 *graph,
    const ProceduralSolidMaterialGeometryInputs *inputs,
    const ProceduralSolidAuthoredMaterialV1 *materials,
    size_t material_count,
    ProceduralSolidAuthoredMaterialSurfaceV1 *out_surface,
    double out_layer_weights[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_LAYERS],
    ProceduralSolidMaterialGraphReport *report) {
    double values[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES] = {0};
    unsigned char done[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES] = {0};
    bool initialized = false;
    if (!inputs || !materials || !out_surface ||
        !ProceduralSolidMaterialGraphV1_Validate(graph, report)) return false;
    for (size_t layer = 0u; layer < graph->layer_count; ++layer) {
        const ProceduralSolidAuthoredMaterialV1 *material = NULL;
        int node = find_node(graph, graph->layers[layer].weight_node_id);
        for (size_t i = 0u; i < material_count; ++i) {
            if (strcmp(materials[i].material_id,
                       graph->layers[layer].material_id) == 0) {
                material = &materials[i];
                break;
            }
        }
        if (!material || node < 0 ||
            !eval_node(graph, node, inputs, values, done)) {
            report_set(report, PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_MATERIAL,
                       "layers", "layer material could not be resolved");
            return false;
        }
        if (out_layer_weights) out_layer_weights[layer] = values[node];
        if (!initialized) {
            *out_surface = material->surface;
            initialized = true;
        } else {
            blend_surface(out_surface, &material->surface, values[node]);
        }
    }
    return initialized;
}

bool ProceduralSolidMaterialGraphV1_Evaluate(
    const ProceduralSolidMaterialGraphV1 *graph,
    const ProceduralSolidMaterialGeometryInputs *inputs,
    const ProceduralSolidAuthoredMaterialV1 *materials,
    size_t material_count,
    ProceduralSolidAuthoredMaterialSurfaceV1 *out_surface,
    ProceduralSolidMaterialGraphReport *report) {
    return ProceduralSolidMaterialGraphV1_EvaluateWithReadback(
        graph, inputs, materials, material_count, out_surface, NULL, report);
}
