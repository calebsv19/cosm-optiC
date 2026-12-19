/* Host boundary: retained JSON -> validated shared program -> immutable
 * per-object frame. */
#include "render/runtime_surface_graph.h"
typedef struct {
    CoreSurfaceGraph cover, rough;
    bool active, pigment, finish, dielectric, disabled, needs_up;
    double reflection;
} GraphLayer;
enum { FIELD_UP = 1, FIELD_ELEVATION, FIELD_CAVITY, FIELD_CONVEX, FIELD_CURVATURE, FIELD_SKY, FIELD_PROXIMITY, FIELD_WEATHER };
enum { LAYER_COVERAGE, LAYER_COLOR, LAYER_ROUGHNESS, LAYER_REFLECTION, LAYER_F0, LAYER_PORTS };
static const char *const layer_keys[2 * LAYER_PORTS] = {OPTIC_LAYER_OUTPUTS};
static int layer_port(const char *key) {
    for (int i = 0; key && i < 2 * LAYER_PORTS; ++i)
        if (!strcmp(layer_keys[i], key)) return i % LAYER_PORTS;
    return -1;
}
bool RuntimeSurfaceGraphLayerOutput(const char *key) { return layer_port(key) >= 0; }
typedef struct {
    CoreSurfaceGraph height_graph, center_graph;
    double scale, step, limit, strength;
    bool height, mask, normal;
    bool assigned;
} FinishDetail;
typedef struct {
    GraphLayer layers[OPTIC_MAX_FINISHES-1];
    unsigned char alias[OPTIC_MAX_FINISHES-1];
    FinishDetail common, slot[OPTIC_MAX_FINISHES];
    bool independent, stacked;
} GraphDetail;
enum { DETAIL_HEIGHT, DETAIL_COVERAGE, DETAIL_NORMAL, DETAIL_SCALE, DETAIL_STEP,
       DETAIL_LIMIT, DETAIL_STRENGTH, DETAIL_COUNT };
static const char *const detail_keys[4*DETAIL_COUNT] = {OPTIC_DETAIL_OUTPUTS, OPTIC_FINISH_DETAILS};
static int detail_index(const char *key) {
    for (int i = 0; key && i < 4*DETAIL_COUNT; ++i)
        if (!strcmp(key, detail_keys[i])) return i % DETAIL_COUNT;
    return -1;
}
bool RuntimeSurfaceGraphDetailOutput(const char *key) { return detail_index(key) >= 0; }
#include "runtime_rest_surface.inc"
typedef struct {
    RestSurface rest;
    bool active, composition, mesh;
    bool region_active[6];
    union {
        CoreSurfaceGraph regions[6];
        GraphDetail detail;
    };
    CoreSurfaceGraph program;
    RuntimeMaterialPayload3D base;
    Vec3 gradient[3], axes[3];
    double offset[3], lengths[3], world_scale;
} SurfaceGraph;
static SurfaceGraph surface_graphs[MAX_OBJECTS];
static const char *sg_kinds[] = {
    "scalar",   "color", "coordinate",  "noise3d",      "triplanar_checker",
    "multiply", "mix",   "image_color", "image_scalar", "roughness_mix"};
#define GRAPH_STRING_INNER(n) #n
#define GRAPH_STRING(n) GRAPH_STRING_INNER(n)
const char *RuntimeSurfaceGraphCapabilities(void) {
    return "{\"version\":1,\"capability\":\"optic.surface_graph_v1\",\"max_"
           "nodes\":" GRAPH_STRING(CORE_SURFACE_GRAPH_MAX_NODES) ","
           "\"nodes\":[\"scalar\",\"color\",\"coordinate\",\"noise3d\","
           "\"triplanar_checker\","
           "\"multiply\",\"mix\"],"
           "\"spaces\":[\"object_rest\",\"world\"],\"outputs\":[\"base_color\","
           "\"roughness\",\"dielectric_f0\"],"
           "\"physical_weather\":{\"mode\":\"offline_bake\",\"controls\":[\"buildup_m\",\"pit_m\"],\"settings\":\"refinement\"},\"finish_stack\":{\"version\":4,\"capability\":\"optic.finish_stack_v1\",\"max_instances\":4},\"node_groups\":{\"instances\":\"expanded\",\"controls\":\"named_nodes\"},\"surface_layers\":{\"order\":[\"layer\",\"top\"],"
           "\"fields\":[\"surface_up\",\"surface_elevation\",\"surface_cavity\",\"surface_convexity\",\"surface_curvature\",\"sky_visibility\",\"surface_proximity\",\"weather_field\"],"
           "\"outputs\":[\"layer_coverage\",\"layer_color\",\"layer_roughness\",\"layer_reflection\",\"layer_dielectric_f0\","
           "\"top_coverage\",\"top_color\",\"top_roughness\",\"top_reflection\",\"top_dielectric_f0\"]},"
           "\"procedural_detail\":{\"finish_prefixes\":[\"base_\",\"layer_\",\"top_\"],\"scalar\":[\"height\",\"detail_coverage\"],"
           "\"color\":[\"detail_normal\"],\"constant_scalar\":[\"height_m\","
           "\"step_m\",\"max_slope\",\"detail_strength\"]},"
           "\"color_space\":\"linear\",\"combinations\":\"exclusive_source\","
           "\"filter\":\"box_checker_noise_fade\",\"secondary_footprint\":"
           "\"source_mean\",\"mask_shaping\":{\"version\":3,\"capability\":\"optic.surface_mask_ramp_v1\",\"additional_nodes\":[\"mask_shape\",\"color_ramp\"]},\"opaque_finish_mix\":{\"version\":2,\"capability\":\"optic.opaque_finish_mix_v1\",\"additional_nodes\":[\"roughness_mix\"]},\"composition\":{\"version\":2,\"capability\":\"optic.surface_"
           "composition_v1\","
           "\"nodes\":[\"scalar\",\"color\",\"coordinate\",\"noise3d\",\"triplanar_checker\","
           "\"multiply\",\"mix\",\"image_color\",\"image_scalar\",\"roughness_mix\",\"growth_band\",\"radial_ray\",\"yarn_crossing\",\"grain_pore\",\"stock_contact\",\"tool_trace\",\"wicking\"],"
           "\"image_resources\":[\"base_color\",\"roughness\",\"height\",\"base_color_alpha\"],"
           "\"mapping\":\"single_object_surface_mapping\",\"color_alpha\":\"straight_linear_"
           "explicit_alpha\","
           "\"roughness_mix\":\"rms_material_mixture\",\"regions\":[\"front\",\"back\",\"left\","
           "\"right\",\"top\",\"bottom\"]}}";
}
static int graph_reference(json_object *nodes, json_object *reference) {
    if (!json_object_is_type(reference, json_type_string))
        return -1;
    for (size_t i = 0; i < json_object_array_length(nodes); ++i)
        if (token(json_object_array_get_idx(nodes, i), "id", json_object_get_string(reference)))
            return (int)i;
    return -1;
}
/* Diagnostics stay host-owned: the shared compiler has no JSON or retained IDs.
 */
static bool graph_has_field(json_object *object, const char *key) {
    json_object *value = NULL;
    return json_object_object_get_ex(object, key, &value);
}
static bool graph_error(RuntimeSurfaceGraphDiagnostic *d, const char *node, const char *property,
                        const char *code, const char *message) {
    if (d) {
        snprintf(d->node_id, sizeof(d->node_id), "%s", node ? node : "");
        snprintf(d->property, sizeof(d->property), "%s", property ? property : "");
        snprintf(d->code, sizeof(d->code), "%s", code);
        snprintf(d->message, sizeof(d->message), "%s", message);
    }
    return false;
}
static void graph_format_error(const RuntimeSurfaceGraphDiagnostic *d, char *text, size_t size) {
    if (!text || !size)
        return;
    if (!d->code[0]) {
        text[0] = 0;
        return;
    }
    snprintf(text, size, "surface_graph: code=%s object=%s node=%s property=%s: %s", d->code,
             d->object_id[0] ? d->object_id : "-", d->node_id[0] ? d->node_id : "-", d->property,
             d->message);
}
static const char *graph_node_id(json_object *nodes, int index) {
    json_object *id = field(json_object_array_get_idx(nodes, (size_t)index), "id");
    return json_object_is_type(id, json_type_string) ? json_object_get_string(id) : NULL;
}
static int graph_node_type(CoreSurfaceGraphKind kind) {
    return kind == CORE_SG_COORDINATE
               ? 2
               : (kind == CORE_SG_COLOR_RAMP || kind == CORE_SG_COLOR || kind == CORE_SG_MIX || kind == CORE_SG_IMAGE_COLOR ? 1
                                                                                              : 0);
}
static int graph_node_arity(CoreSurfaceGraphKind kind) {
    return (kind == CORE_SG_COLOR_RAMP || kind == CORE_SG_MIX || kind == CORE_SG_ROUGHNESS_MIX) ? 3
           : kind == CORE_SG_MULTIPLY
               ? 2
               : (kind == CORE_SG_MASK_SHAPE || kind == CORE_SG_NOISE3D || kind == CORE_SG_TRIPLANAR ? 1 : 0);
}
/* Identify the retained edge closing a cycle. Shared prepare still owns
 * executable order. */
static bool graph_check_cycle(const CoreSurfaceGraph *g, json_object *nodes, int index,
                              unsigned char *state, RuntimeSurfaceGraphDiagnostic *d) {
    if (state[index] == 2)
        return true;
    state[index] = 1;
    for (int port = 0; port < graph_node_arity(g->nodes[index].kind); ++port) {
        int target = g->nodes[index].inputs[port];
        char property[32];
        snprintf(property, sizeof(property), "inputs[%d]", port);
        if (state[target] == 1)
            return graph_error(d, graph_node_id(nodes, index), property, "cycle",
                               "Connect this input to a node that does not depend on this node.");
        if (!graph_check_cycle(g, nodes, target, state, d))
            return false;
    }
    state[index] = 2;
    return true;
}
static bool graph_regions(json_object *source, json_object *object, const char *id,
                          const CoreSurfaceGraph *base, CoreSurfaceGraph programs[6],
                          bool active[6], RuntimeSurfaceGraphDiagnostic *d);
#include "runtime_surface_groups.inc"
static bool stack_compile(json_object *,SurfaceGraph *,RuntimeSurfaceGraphDiagnostic *);
bool RuntimeSurfaceGraphParseDetailed(json_object *source, const char *object_id,
                                      CoreSurfaceGraph *out,
                                      RuntimeSurfaceGraphDiagnostic *diagnostic) {
    RuntimeSurfaceGraphDiagnostic local = {0};
    RuntimeSurfaceGraphDiagnostic *d = diagnostic ? diagnostic : &local;
    memset(d, 0, sizeof(*d));
    snprintf(d->object_id, sizeof(d->object_id), "%s", object_id ? object_id : "");
    if (out)
        memset(out, 0, sizeof(*out));
    CoreSurfaceGraph g = {0};
    g.roughness_output = -1;
    if (!json_object_is_type(source, json_type_object))
        return graph_error(d, NULL, "surface_graph", "invalid_type", "Provide a graph object.");
    bool composition = token(source, "required_capability", "optic.surface_composition_v1");
    bool stacked = token(source,"required_capability","optic.finish_stack_v1");
    if (!stacked && (graph_has_field(source,"definitions") || graph_has_field(source,"instances")))
        return graph_error(d,NULL,"instances","unsupported_feature","Use a finish stack for instances.");
    bool shaped = stacked || token(source, "required_capability", "optic.surface_mask_ramp_v1");
    bool opaque = shaped || token(source, "required_capability", "optic.opaque_finish_mix_v1");
    if (!composition && !opaque && !token(source, "required_capability", "optic.surface_graph_v1"))
        return graph_error(d, NULL, "required_capability", "unsupported_capability",
                           "Choose a supported procedural, opaque finish or image composition graph.");
    if (!json_object_is_type(field(source, "version"), json_type_int) ||
        json_object_get_int(field(source, "version")) != (stacked ? 4 : shaped ? 3 : composition || opaque ? 2 : 1))
        return graph_error(d, NULL, "version", "unsupported_version",
                           "Use the version declared by the surface capability.");
    if (!composition && graph_has_field(source, "regions"))
        return graph_error(d, NULL, "regions", "unsupported_feature",
                           "Regions require surface composition version 2.");
    if (!token(source, "color_space", "linear"))
        return graph_error(d, NULL, "color_space", "unsupported_encoding",
                           "Declare linear graph colors.");
    if (graph_has_field(source, "required_features"))
        return graph_error(d, NULL, "required_features", "unsupported_feature",
                           "This renderer cannot execute additional required graph features.");
    json_object *nodes = field(source, "nodes"), *outputs = field(source, "outputs");
    if (!json_object_is_type(nodes, json_type_array))
        return graph_error(d, NULL, "nodes", "invalid_type", "Provide an array of graph nodes.");
    g.count = json_object_array_length(nodes);
    if (!g.count || g.count > CORE_SURFACE_GRAPH_MAX_NODES)
        return graph_error(d, NULL, "nodes", "node_limit", "Provide between 1 and " GRAPH_STRING(CORE_SURFACE_GRAPH_MAX_NODES) " nodes.");
    if (!json_object_is_type(outputs, json_type_object))
        return graph_error(d, NULL, "outputs", "invalid_type", "Provide named graph outputs.");
    if (graph_has_field(source,"refinement")) {
        json_object *settings=field(source,"refinement");
        double lo,hi,tol,budget,levels,value;
        const char *cut_keys[]={"cut_depth_m","cut_width_m","cut_offset_m","cut_angle_deg"};
        for (int k=0;k<4;++k)
            if (graph_has_field(settings,cut_keys[k]) &&
                (!number(field(settings,cut_keys[k]),&value) || (k<2 && value<0) || (k==0 && value>1)))
                return graph_error(d,NULL,cut_keys[k],"parameter_range","Use finite cut settings, nonnegative width and depth from 0 to 1 m.");
        if (!shaped || !json_object_is_type(settings,json_type_object) ||
            !number(field(settings,"min_edge_m"),&lo) || lo<=0 ||
            !number(field(settings,"max_edge_m"),&hi) || hi<lo ||
            !number(field(settings,"tolerance_m"),&tol) || tol<=0 ||
            !number(field(settings,"triangle_budget"),&budget) || floor(budget)!=budget ||
            budget<4 || budget>1000000 ||
            !number(field(settings,"max_levels"),&levels) || floor(levels)!=levels ||
            levels<0 || levels>10 ||
            (graph_has_field(settings,"expose_layers") &&
             !json_object_is_type(field(settings,"expose_layers"),json_type_boolean)) ||
            (graph_has_field(settings,"track_stock") &&
             !json_object_is_type(field(settings,"track_stock"),json_type_boolean)) ||
            (graph_has_field(settings,"separate_sheets") &&
             !json_object_is_type(field(settings,"separate_sheets"),json_type_boolean)))
            return graph_error(d,NULL,"refinement","parameter_range",
                "Use positive ordered edge lengths and tolerance, 4-1000000 triangles and 0-10 levels.");
    }
    for (size_t i = 0; i < g.count; ++i) {
        json_object *node = json_object_array_get_idx(nodes, i), *id = field(node, "id"),
                    *inputs = field(node, "inputs");
        const char *name = graph_node_id(nodes, (int)i);
        char property[48];
        snprintf(property, sizeof(property), "nodes[%zu].id", i);
        if (!json_object_is_type(id, json_type_string) || !name[0] || strlen(name) >= 64)
            return graph_error(d, NULL, property, "invalid_node_id",
                               "Use a unique node ID of 1 to 63 bytes.");
        for (size_t j = 0; j < i; ++j)
            if (token(json_object_array_get_idx(nodes, j), "id", name))
                return graph_error(d, name, "id", "duplicate_node_id",
                                   "Give this node a unique ID and update its references.");
        CoreSurfaceGraphNode *n = &g.nodes[i];
        n->kind = (CoreSurfaceGraphKind)-1;
        for (int k = 0; k < (composition ? 10 : 7); ++k)
            if (token(node, "kind", sg_kinds[k]))
                n->kind = (CoreSurfaceGraphKind)k;
        int structural=composition?structure_kind(json_object_get_string(field(node,"kind"))):0;
        if(structural){
            /* Share the evaluator's scalar input socket. The adapter provides the
             * value directly, without allocating a height image. */
            n->kind=CORE_SG_IMAGE_SCALAR;
            n->resource=CORE_SG_RESOURCE_HEIGHT;
        }
        if (opaque && token(node, "kind", "roughness_mix"))
            n->kind = CORE_SG_ROUGHNESS_MIX;
        if (shaped && token(node,"kind","mask_shape")) n->kind=CORE_SG_MASK_SHAPE;
        if (shaped && token(node,"kind","color_ramp")) n->kind=CORE_SG_COLOR_RAMP;
        if (shaped && token(node,"kind","weather_field")) {
            double seed;
            const char *physical[]={"buildup_m","pit_m"};
            for (int j=0;j<2;++j) {
                double depth;
                if (graph_has_field(node,physical[j]) &&
                    (!number(field(node,physical[j]),&depth) || depth<0 || depth>1))
                    return graph_error(d,name,physical[j],"parameter_range",
                        "Use a nonnegative bake distance up to one meter.");
            }
            n->kind=CORE_SG_IMAGE_SCALAR;
            n->resource=CORE_SG_RESOURCE_HEIGHT;
            n->value[0]=FIELD_WEATHER;
            if (field(node,"space") && !token(node,"space","world") && !token(node,"space","rest"))
                return graph_error(d,name,"space","unsupported_space","Use rest or world.");
            n->world_space=token(node,"space","world");
            if (!number(field(node,"scale_m"),&n->scale_m) || n->scale_m<1e-6 || n->scale_m>1e6 ||
                !number(field(node,"age"),&n->value[1]) || n->value[1]<0 || n->value[1]>1 ||
                !number(field(node,"erosion"),&n->value[2]) || n->value[2]<0 || n->value[2]>1 ||
                !number(field(node,"streak"),&n->sharpness) || n->sharpness<0 || n->sharpness>1 ||
                !number(field(node,"seed"),&seed) || seed<0 || seed>UINT32_MAX || floor(seed)!=seed)
                return graph_error(d,name,"weather_field","parameter_range",
                    "Use age, erosion and streak in [0,1], scale_m in [1e-6,1e6] and a uint32 seed.");
            n->seed=(uint32_t)seed;
        }
        bool up = token(node, "kind", "surface_up");
        bool elevation = token(node, "kind", "surface_elevation");
        static const char *const probes[] = {"surface_cavity", "surface_convexity",
            "surface_curvature", "sky_visibility", "surface_proximity"};
        int probe = 0;
        for (size_t k=0; k<sizeof(probes)/sizeof(probes[0]); ++k)
            if (token(node,"kind",probes[k])) probe = FIELD_CAVITY + (int)k;
        if (!composition && (up || elevation || probe)) {
            /* Host scalar slot, supplied per query and never sampled as an image. */
            n->kind = CORE_SG_IMAGE_SCALAR;
            n->resource = CORE_SG_RESOURCE_HEIGHT;
            n->value[0] = up ? FIELD_UP : elevation ? FIELD_ELEVATION : probe;
            if (probe && (!number(field(node,"radius_m"), &n->value[1]) ||
                          n->value[1] < 1e-6 || n->value[1] > 1e6))
                return graph_error(d,name,"radius_m","parameter_range",
                                   "Provide a positive probe radius in meters (1e-6 to 1e6).");
            if (elevation && (!number(field(node,"low_m"), &n->value[1]) ||
                              !number(field(node,"high_m"), &n->value[2]) ||
                              fabs(n->value[1]) > 1e6 || fabs(n->value[2]) > 1e6 ||
                              n->value[2] - n->value[1] < 1e-6))
                return graph_error(d,name,"high_m","parameter_range",
                                   "Provide increasing low_m and high_m world elevations.");
        }
        if ((int)n->kind < 0)
            return graph_error(d, name, "kind", "unsupported_node",
                               "Choose a node kind listed by --surface-capabilities.");
        if (graph_has_field(node, "required_features"))
            return graph_error(d, name, "required_features", "unsupported_feature",
                               "This renderer cannot execute additional required node features.");
        if (composition && !structural && (n->kind == CORE_SG_IMAGE_COLOR || n->kind == CORE_SG_IMAGE_SCALAR)) {
            if (graph_has_field(node, "mapping") || graph_has_field(node, "space") ||
                graph_has_field(node, "coordinates"))
                return graph_error(d, name, "mapping", "unsupported_mapping",
                                   "Image nodes use the shared object surface mapping.");
            if (n->kind == CORE_SG_IMAGE_COLOR && token(node, "resource", "base_color"))
                n->resource = CORE_SG_RESOURCE_BASE_COLOR;
            else if (n->kind == CORE_SG_IMAGE_SCALAR && token(node, "resource", "roughness"))
                n->resource = CORE_SG_RESOURCE_ROUGHNESS;
            else if (n->kind == CORE_SG_IMAGE_SCALAR && token(node, "resource", "height"))
                n->resource = CORE_SG_RESOURCE_HEIGHT;
            else if (n->kind == CORE_SG_IMAGE_SCALAR && token(node, "resource", "base_color_alpha"))
                n->resource = CORE_SG_RESOURCE_BASE_COLOR_ALPHA;
            else
                return graph_error(d, name, "resource", "unsupported_resource",
                                   "Choose base_color for color, or roughness, height, "
                                   "base_color_alpha for scalar.");
        }
        int arity = graph_node_arity(n->kind);
        if ((arity || inputs) && (!json_object_is_type(inputs, json_type_array) ||
                                  json_object_array_length(inputs) != (size_t)arity))
            return graph_error(d, name, "inputs", "input_count",
                               "Provide the declared number of ordered inputs for this node kind.");
        for (int port = 0; port < arity; ++port) {
            n->inputs[port] =
                graph_reference(nodes, json_object_array_get_idx(inputs, (size_t)port));
            if (n->inputs[port] < 0) {
                snprintf(property, sizeof(property), "inputs[%d]", port);
                return graph_error(d, name, property, "missing_reference",
                                   "Connect this input to an existing node ID.");
            }
        }
        if (n->kind == CORE_SG_SCALAR || n->kind == CORE_SG_COLOR) {
            if ((n->kind == CORE_SG_SCALAR && !number(field(node, "value"), &n->value[0])) ||
                (n->kind == CORE_SG_COLOR && !vector(node, "value", n->value, 3)))
                return graph_error(d, name, "value", "invalid_type",
                                   "Provide finite scalar or three-component color values.");
            for (int component = 0; component < (n->kind == CORE_SG_COLOR ? 3 : 1); ++component)
                if (n->value[component] < 0 || n->value[component] > 1) {
                    snprintf(property, sizeof(property), "value[%d]", component);
                    return graph_error(d, name, n->kind == CORE_SG_SCALAR ? "value" : property,
                                       "parameter_range", "Use a value between 0 and 1.");
                }
        }
        if (n->kind == CORE_SG_COORDINATE) {
            if (!token(node, "space", "object_rest") && !token(node, "space", "world"))
                return graph_error(d, name, "space", "unsupported_space",
                                   "Choose object_rest or world coordinates.");
            n->world_space = token(node, "space", "world");
            if (!number(field(node, "scale_m"), &n->scale_m) || n->scale_m < 1e-6 ||
                n->scale_m > 1e6)
                return graph_error(d, name, "scale_m", "parameter_range",
                                   "Use a finite scale from 1e-6 to 1e6 meters.");
            if (!vector(node, "offset", n->value, 3))
                return graph_error(d, name, "offset", "invalid_type",
                                   "Provide three finite dimensionless offsets.");
            for (int component = 0; component < 3; ++component)
                if (fabs(n->value[component]) > 1e6) {
                    snprintf(property, sizeof(property), "offset[%d]", component);
                    return graph_error(d, name, property, "parameter_range",
                                       "Use an offset between -1e6 and 1e6.");
                }
        }
        if (n->kind == CORE_SG_MASK_SHAPE || n->kind == CORE_SG_COLOR_RAMP) {
            bool ramp = n->kind == CORE_SG_COLOR_RAMP;
            const char *fields[] = {ramp ? "start" : "coverage", ramp ? "end" : "softness"};
            for (int j=0;j<2;j++)
                if (!number(field(node,fields[j]), &n->value[j]) || n->value[j]<0 || n->value[j]>1)
                    return graph_error(d,name,fields[j],"parameter_range","Use a finite value from 0 to 1.");
            if (ramp && n->value[0]>=n->value[1])
                return graph_error(d,name,"end","parameter_range","End must exceed start.");
        }
        if (n->kind == CORE_SG_NOISE3D) {
            double seed = 0;
            if (!number(field(node, "seed"), &seed) || seed < 0 || seed > 4294967295.0 ||
                floor(seed) != seed)
                return graph_error(d, name, "seed", "parameter_range",
                                   "Use an integer seed from 0 to 4294967295.");
            n->seed = (uint32_t)seed;
        }
        if (n->kind == CORE_SG_TRIPLANAR && (!number(field(node, "sharpness"), &n->sharpness) ||
                                             n->sharpness < 1 || n->sharpness > 16))
            return graph_error(d, name, "sharpness", "parameter_range",
                               "Use finite projection sharpness from 1 to 16.");
    }
    /* Check input types after all declared node kinds are known. */
    for (size_t i = 0; i < g.count; ++i) {
        const CoreSurfaceGraphNode *n = &g.nodes[i];
        for (int port = 0; port < graph_node_arity(n->kind); ++port) {
            int expected = (n->kind == CORE_SG_MIX || n->kind == CORE_SG_COLOR_RAMP) ? (port < 2 ? 1 : 0)
                           : (n->kind == CORE_SG_MASK_SHAPE || n->kind == CORE_SG_MULTIPLY || n->kind == CORE_SG_ROUGHNESS_MIX) ? 0
                                                                                               : 2;
            if (graph_node_type(g.nodes[n->inputs[port]].kind) != expected) {
                char property[32];
                snprintf(property, sizeof(property), "inputs[%d]", port);
                return graph_error(d, graph_node_id(nodes, (int)i), property, "input_type",
                                   expected == 0   ? "Connect a scalar-output node."
                                   : expected == 1 ? "Connect a color-output node."
                                                   : "Connect a coordinate-output node.");
            }
        }
    }
    g.color_output = graph_reference(nodes, field(outputs, "base_color"));
    if (g.color_output < 0)
        return graph_error(d, NULL, "outputs.base_color", "missing_reference",
                           "Reference an existing color-output node.");
    if (graph_node_type(g.nodes[g.color_output].kind) != 1)
        return graph_error(d, graph_node_id(nodes, g.color_output), "outputs.base_color",
                           "output_type", "Reference a color-output node.");
    if (field(outputs, "roughness")) {
        g.roughness_output = graph_reference(nodes, field(outputs, "roughness"));
        if (g.roughness_output < 0)
            return graph_error(d, NULL, "outputs.roughness", "missing_reference",
                               "Reference an existing scalar-output node.");
        if (graph_node_type(g.nodes[g.roughness_output].kind) != 0)
            return graph_error(d, graph_node_id(nodes, g.roughness_output), "outputs.roughness",
                               "output_type", "Reference a scalar-output node.");
    }
    json_object_object_foreach(outputs, key, value) {
        int layer = layer_port(key);
        if (layer >= 0) {
            char property[96];
            snprintf(property, sizeof(property), "outputs.%s", key);
            int ref = graph_reference(nodes, value);
            if (composition)
                return graph_error(d,NULL,property,"unsupported_output","Use a procedural surface graph for layers.");
            if (ref < 0)
                return graph_error(d,NULL,property,"missing_reference","Choose an existing layer node.");
            if (layer == LAYER_F0 && field(outputs, !strncmp(key,"top_",4) ?
                                          "top_reflection" : "layer_reflection"))
                return graph_error(d,NULL,property,"conflicting_finish",
                                   "Choose either dielectric F0 or inherited reflection.");
            if (graph_node_type(g.nodes[ref].kind) != (layer == LAYER_COLOR) ||
                (layer >= LAYER_REFLECTION && g.nodes[ref].kind != CORE_SG_SCALAR))
                return graph_error(d,graph_node_id(nodes,ref),property,"output_type",
                    layer == LAYER_COLOR ? "Connect a color field." :
                    layer >= LAYER_REFLECTION ? "Connect a constant scalar." : "Connect a scalar field.");
            continue;
        }
        int port = detail_index(key);
        if (port >= 0) {
            char property[96];
            snprintf(property, sizeof(property), "outputs.%s", key);
            int ref = graph_reference(nodes, value);
            if (composition)
                return graph_error(d, NULL, property, "unsupported_output",
                                   "Use mapped height and normal channels on image compositions.");
            if (ref < 0)
                return graph_error(d, NULL, property, "missing_reference", "Choose an existing detail node.");
            const CoreSurfaceGraphNode *node = &g.nodes[ref];
            if (graph_node_type(node->kind) != (port == DETAIL_NORMAL) ||
                (port >= DETAIL_SCALE && node->kind != CORE_SG_SCALAR))
                return graph_error(d, graph_node_id(nodes, ref), property, "output_type",
                    port == DETAIL_NORMAL ? "Connect an encoded tangent normal color." :
                    port >= DETAIL_SCALE ? "Connect a constant scalar." : "Connect a scalar field.");
            if (port == DETAIL_STEP && node->value[0] < 1e-8)
                return graph_error(d, graph_node_id(nodes, ref), property, "parameter_range",
                                   "Use a positive difference step of at least 1e-8 meters.");
            continue;
        }
        if (!strcmp(key, "dielectric_f0")) {
            int ref = graph_reference(nodes, value);
            double f0;
            if (ref < 0 || g.nodes[ref].kind != CORE_SG_SCALAR ||
                !number(field(json_object_array_get_idx(nodes, ref), "value"), &f0) ||
                f0 < 0 || f0 > 1)
                return graph_error(d, NULL, "outputs.dielectric_f0", "invalid_dielectric_f0",
                                   "Connect a constant scalar between zero and one.");
            continue;
        }
        if (strcmp(key, "base_color") && strcmp(key, "roughness")) {
            char property[96];
            snprintf(property, sizeof(property), "outputs.%s", key);
            return graph_error(d, NULL, property, "unsupported_output",
                               "Choose a supported color, finish or procedural detail output.");
        }
    }
    unsigned char state[CORE_SURFACE_GRAPH_MAX_NODES] = {0};
    for (size_t i = 0; i < g.count; ++i)
        if (!graph_check_cycle(&g, nodes, (int)i, state, d))
            return false;
    if (graph_has_field(source,"node_groups") &&
        !graph_groups_valid(field(source,"node_groups"),nodes))
        return graph_error(d,NULL,"node_groups","invalid_group",
                           "Use unique group names, disjoint members and controls owned by each group.");
    char shared_diagnostic[160] = {0};
    if (!core_surface_graph_prepare(&g, shared_diagnostic, sizeof(shared_diagnostic)))
        return graph_error(d, NULL, "surface_graph", "compiler_rejected", shared_diagnostic);
    if (composition) {
        CoreSurfaceGraph regions[6];
        bool active[6] = {false};
        if (!graph_regions(source, NULL, object_id, &g, regions, active, d))
            return false;
    }
    if (stacked && !stack_compile(source,NULL,d)) return false;
    if (out)
        *out = g;
    memset(d, 0, sizeof(*d));
    return true;
}
bool RuntimeSurfaceGraphParse(json_object *source, CoreSurfaceGraph *out, char *diagnostic,
                              size_t size) {
    RuntimeSurfaceGraphDiagnostic detail;
    bool ok = RuntimeSurfaceGraphParseDetailed(source, NULL, out, &detail);
    graph_format_error(&detail, diagnostic, size);
    return ok;
}
/* Region outputs override each channel independently; node program remains shared in meaning. */
static bool graph_regions(json_object *source, json_object *object, const char *id,
                          const CoreSurfaceGraph *base, CoreSurfaceGraph programs[6],
                          bool active[6], RuntimeSurfaceGraphDiagnostic *d) {
    json_object *regions = field(source, "regions"), *nodes = field(source, "nodes");
    if (!regions)
        return true;
    if (!json_object_is_type(regions, json_type_array) || json_object_array_length(regions) > 6)
        return graph_error(d, NULL, "regions", "region_limit",
                           "Provide at most six primitive face overrides.");
    if (token(object, "object_type", "mesh_asset_instance"))
        return graph_error(d, NULL, "regions", "unsupported_geometry",
                           "Face-role overrides require a plane or prism.");
    for (size_t i = 0; i < json_object_array_length(regions); ++i) {
        json_object *region = json_object_array_get_idx(regions, i),
                    *outputs = field(region, "outputs");
        int face = region_face(region);
        if (face < 0 || (token(object, "object_type", "plane_primitive") && face != 0) ||
            active[face])
            return graph_error(d, NULL, "regions.face_role", "invalid_region",
                               "Use a unique supported primitive face role (plane: front only).");
        if (!json_object_is_type(outputs, json_type_object) || !json_object_object_length(outputs))
            return graph_error(d, NULL, "regions.outputs", "invalid_type",
                               "Provide at least one named output override.");
        programs[face] = *base;
        json_object_object_foreach(outputs, key, value) {
            int expected = !strcmp(key, "base_color") ? 1 : !strcmp(key, "roughness") ? 0 : -1;
            int reference = graph_reference(nodes, value);
            if (expected < 0 || reference < 0 ||
                graph_node_type(base->nodes[reference].kind) != expected) {
                char property[96];
                snprintf(property, sizeof(property), "regions[%zu].outputs.%s", i, key);
                return graph_error(
                    d, reference >= 0 ? graph_node_id(nodes, reference) : NULL, property,
                    "invalid_region_output",
                    "Reference an existing node with the output's color or scalar type.");
            }
            if (expected == 1)
                programs[face].color_output = reference;
            else
                programs[face].roughness_output = reference;
        }
        if (!core_surface_graph_prepare(&programs[face], NULL, 0))
            return graph_error(d, NULL, "regions.outputs", "compiler_rejected",
                               "Invalid region graph outputs.");
        active[face] = true;
    }
    (void)id;
    return true;
}
static bool graph_validate_scene(json_object *root, char *diagnostic, size_t size) {
    json_object *rows = field(field(field(field(root, "extensions"), "ray_tracing"), "authoring"),
                              "object_materials"),
                *objects = field(root, "objects");
    for (size_t i = 0;
         json_object_is_type(rows, json_type_array) && i < json_object_array_length(rows); ++i) {
        json_object *row = json_object_array_get_idx(rows, i), *source = NULL;
        if (!json_object_object_get_ex(row, "surface_graph", &source))
            continue;
        RuntimeSurfaceGraphDiagnostic d = {0};
        CoreSurfaceGraph g;
        json_object *identity = field(row, "object_id");
        const char *id = json_object_is_type(identity, json_type_string)
                             ? json_object_get_string(identity)
                             : NULL;
        snprintf(d.object_id, sizeof(d.object_id), "%s", id ? id : "");
        if (!id || !id[0]) {
            graph_error(&d, NULL, "object_id", "invalid_object_id",
                        "Name the scene object receiving this graph.");
            goto failed;
        }
        if (!RuntimeSurfaceGraphParseDetailed(source, id, &g, &d))
            goto failed;
        /* Successful graph parsing clears diagnostics; restore the enclosing
         * identity. */
        snprintf(d.object_id, sizeof(d.object_id), "%s", id);
        int matches = 0, row_matches = 0;
        json_object *object = NULL;
        for (size_t j = 0; j < json_object_array_length(rows); ++j)
            if (token(json_object_array_get_idx(rows, j), "object_id", id))
                ++row_matches;
        for (size_t j = 0;
             json_object_is_type(objects, json_type_array) && j < json_object_array_length(objects);
             ++j) {
            json_object *candidate = json_object_array_get_idx(objects, j);
            if (token(candidate, "object_id", id)) {
                object = candidate;
                ++matches;
            }
        }
        if (matches != 1 || row_matches != 1) {
            graph_error(&d, NULL, "object_id",
                        matches == 0 ? "missing_object" : "duplicate_object_id",
                        "Provide exactly one matching scene object and one material row.");
            goto failed;
        }
        if (!token(object, "object_type", "mesh_asset_instance") &&
            !token(object, "object_type", "plane_primitive") &&
            !token(object, "object_type", "rect_prism_primitive")) {
            graph_error(&d, NULL, "object_type", "unsupported_geometry",
                        "Use a mesh instance, plane or rectangular prism.");
            goto failed;
        }
        double dims[3];
        if (!token(object, "object_type", "mesh_asset_instance") &&
            (!dimensions(object, dims) || !frame_supported(object))) {
            graph_error(&d, NULL, "primitive", "unsupported_frame",
                        "Use valid primitive dimensions and an orthonormal frame.");
            goto failed;
        }
        bool composition = token(source, "required_capability", "optic.surface_composition_v1");
        CoreSurfaceGraph region_programs[6];
        bool region_active[6] = {false};
        if (!graph_regions(source, object, id, &g, region_programs, region_active, &d))
            goto failed;
        json_object *ray = field(field(object, "extensions"), "ray_tracing");
        if (composition) {
            if (!field(ray, "surface_mapping") || !field(ray, "surface_sampling")) {
                graph_error(&d, NULL, "surface_sampling", "missing_mapping",
                            "Composition requires surface_mapping and surface_sampling.");
                goto failed;
            }
            json_object *channels = field(field(ray, "surface_sampling"), "channels");
            const char *resources[] = {"base_color", "roughness", "height", "base_color"};
            for (size_t n = 0; n < g.count; ++n)
                if (g.nodes[n].kind == CORE_SG_IMAGE_COLOR ||
                    g.nodes[n].kind == CORE_SG_IMAGE_SCALAR)
                    if (!structure_kind(json_object_get_string(field(json_object_array_get_idx(field(source,"nodes"),n),"kind"))) &&
                        !field(channels, resources[g.nodes[n].resource])) {
                        graph_error(
                            &d, graph_node_id(field(source, "nodes"), (int)n), "resource",
                            "missing_resource",
                            "Declare this image channel in object surface_sampling.channels.");
                        goto failed;
                    }
        }
        const char *object_conflicts[] = {"surface_mapping", "surface_sampling",
                                          "procedural_solid_material_ref"};
        for (size_t c = 0; c < sizeof(object_conflicts) / sizeof(*object_conflicts); ++c)
            if ((!composition || c == 2) && field(c == 2 ? object : ray, object_conflicts[c])) {
                graph_error(&d, NULL, object_conflicts[c], "mixed_source",
                            "Keep one supported material source; replace this "
                            "conflicting declaration explicitly.");
                goto failed;
            }
        json_object *transform = field(object, "transform");
        const char *components[] = {"scale", "position", "rotation"};
        for (int c = 0; c < 3; ++c)
            for (int axis = 0; axis < 3; ++axis) {
                char key[] = {"xyz"[axis], 0};
                json_object *value = field(field(transform, components[c]), key);
                double number_value = 0;
                if (value &&
                    (!number(value, &number_value) || fabs(number_value) > (c == 1 ? 1e9 : 1e6) ||
                     (c == 0 && fabs(number_value) < 1e-6))) {
                    char property[64];
                    snprintf(property, sizeof(property), "transform.%s.%s", components[c], key);
                    graph_error(&d, NULL, property, "transform_range",
                                "Use a finite supported transform; scale magnitudes must "
                                "be 1e-6 to 1e6.");
                    goto failed;
                }
            }
        if (field(transform, "pivot_policy") &&
            !token(transform, "pivot_policy", "authored_origin")) {
            graph_error(&d, NULL, "transform.pivot_policy", "unsupported_pivot",
                        "Use authored_origin for graph coordinates.");
            goto failed;
        }
        const char *conflicts[] = {"material_graph",           "materialGraph",
                                   "material_texture_stack",   "materialTextureStack",
                                   "surface_material_binding", "authored_texture",
                                   "procedural_texture",       "texture_id"};
        for (size_t c = 0; c < sizeof(conflicts) / sizeof(*conflicts); ++c)
            if (field(row, conflicts[c])) {
                graph_error(&d, NULL, conflicts[c], "mixed_source",
                            "Keep one supported material source; replace this "
                            "conflicting declaration explicitly.");
                goto failed;
            }
        double scale = 0;
        if (!number(field(root, "world_scale"), &scale) || scale < 1e-6 || scale > 1e6) {
            graph_error(&d, NULL, "world_scale", "parameter_range",
                        "Use a finite world scale from 1e-6 to 1e6.");
            goto failed;
        }
        continue;
    failed:
        graph_format_error(&d, diagnostic, size);
        return false;
    }
    return true;
}
#include "runtime_graph_detail.inc"
#include "runtime_finish_stack.inc"
static bool graph_prepare_scene(json_object *root, double world_scale,
                                SurfaceGraph *surface_graphs) {
    memset(surface_graphs, 0, sizeof(*surface_graphs) * MAX_OBJECTS);
    RuntimeSceneBridge3DPrimitiveSeedState seeds = {0};
    runtime_scene_bridge_get_last_3d_primitive_seed_state(&seeds);
    json_object *objects = field(root, "objects");
    for (int index = 0; index < sceneSettings.objectCount; ++index) {
        char id[64] = {0};
        runtime_scene_bridge_get_last_object_id_for_scene_index(index, id, sizeof(id));
        json_object *row = material_row(root, id), *source = field(row, "surface_graph");
        if (!source)
            continue;
        SurfaceGraph *s = &surface_graphs[index];
        if (!RuntimeSurfaceGraphParse(source, &s->program, NULL, 0) ||
            !RuntimeMaterialPayload3D_ResolveFromSceneObjectIndex(index, &s->base))
            goto failed;
        json_object *nodes = field(source, "nodes");
        int ref = graph_reference(nodes, field(field(source, "outputs"), "dielectric_f0"));
        s->base.hasAuthoredDielectricF0 = ref >= 0;
        if (ref >= 0)
            s->base.authoredDielectricF0 = json_object_get_double(field(json_object_array_get_idx(nodes, ref), "value"));
        json_object *o = NULL;
        for (size_t j = 0; j < json_object_array_length(objects); ++j)
            if (token(json_object_array_get_idx(objects, j), "object_id", id))
                o = json_object_array_get_idx(objects, j);
        if (!rest_prepare(&s->rest,o,id)) goto failed;
        s->mesh = token(o, "object_type", "mesh_asset_instance");
        s->composition = token(source, "required_capability", "optic.surface_composition_v1");
        if (!s->composition && (!layer_prepare(s, nodes, field(source, "outputs")) ||
                                !detail_prepare(s, nodes, field(source, "outputs"))))
            goto failed;
        if (token(source,"required_capability","optic.finish_stack_v1") &&
            !stack_compile(source,s,NULL)) goto failed;
        if (!s->composition && (s->detail.stacked || s->detail.layers[0].active || s->detail.layers[1].active)) {
            /* Layer and relief dependencies have already been copied. */
            CoreSurfaceGraph base;
            if (!detail_project(&base, &s->program, s->program.roughness_output,
                                s->program.color_output)) goto failed;
            s->program = base;
        }
        RuntimeSurfaceGraphDiagnostic region_diagnostic = {0};
        if (!graph_regions(source, o, id, &s->program, s->regions, s->region_active,
                           &region_diagnostic))
            goto failed;
        double angles[3] = {0}, scale[3] = {1, 1, 1}, pos[3] = {0};
        json_object *t = field(o, "transform");
        for (int a = 0; a < 3; ++a) {
            char key[] = {"xyz"[a], 0};
            number(field(field(t, "rotation"), key), &angles[a]);
            angles[a] *= .01745329251994329577;
            number(field(field(t, "scale"), key), &scale[a]);
            number(field(field(t, "position"), key), &pos[a]);
        }
        for (int a = 0; a < 3; ++a) {
            double x = a == 0, y = a == 1, z = a == 2, v;
            v = y * cos(angles[0]) - z * sin(angles[0]);
            z = y * sin(angles[0]) + z * cos(angles[0]);
            y = v;
            v = x * cos(angles[1]) + z * sin(angles[1]);
            z = -x * sin(angles[1]) + z * cos(angles[1]);
            x = v;
            v = x * cos(angles[2]) - y * sin(angles[2]);
            y = x * sin(angles[2]) + y * cos(angles[2]);
            x = v;
            s->axes[a] = vec3(x, y, z);
            s->lengths[a] = scale[a] * world_scale;
        }
        Vec3 origin = vec3(pos[0] * world_scale, pos[1] * world_scale, pos[2] * world_scale);
        for (int j = 0; j < seeds.primitive_count; ++j)
            if (seeds.primitives[j].scene_object_index == index) {
                const RuntimeSceneBridgePrimitiveSeed *p = &seeds.primitives[j];
                double dims[3];
                if (!dimensions(o, dims))
                    goto failed;
                origin = vec3(p->origin_x, p->origin_y, p->origin_z);
                s->axes[0] = vec3(p->axis_u_x, p->axis_u_y, p->axis_u_z);
                s->axes[1] = vec3(p->axis_v_x, p->axis_v_y, p->axis_v_z);
                s->axes[2] = vec3(p->normal_x, p->normal_y, p->normal_z);
                s->lengths[0] = p->width / dims[0];
                s->lengths[1] = p->height / dims[1];
                s->lengths[2] = p->depth > 1e-12 ? p->depth / dims[2] : world_scale;
            }
        for (int a = 0; a < 3; ++a) {
            if (fabs(s->lengths[a]) < 1e-12)
                goto failed;
            s->gradient[a] = vec3_scale(s->axes[a], 1 / s->lengths[a]);
            s->offset[a] = -vec3_dot(origin, s->gradient[a]);
        }
        s->world_scale = world_scale;
        s->active = true;
    }
    return true;
failed:
    /* Caller owns all partial allocations. */
    return false;
}
bool RuntimeSurfaceGraphActive(int index) {
    return animSettings.sceneSource == SCENE_SOURCE_RUNTIME_SCENE && index >= 0 &&
           index < MAX_OBJECTS && surface_graphs[index].active;
}
bool RuntimeSurfaceGraphDielectricF0(int index, double *f0) {
    if (!RuntimeSurfaceGraphActive(index) || !surface_graphs[index].base.hasAuthoredDielectricF0)
        return false;
    if (f0) *f0 = surface_graphs[index].base.authoredDielectricF0;
    return true;
}
bool RuntimeSurfaceGraphCompositionActive(int index) {
    return RuntimeSurfaceGraphActive(index) && surface_graphs[index].composition;
}
bool RuntimeSurfaceGraphResolve(const HitInfo3D *hit, RuntimeMaterialPayload3D *out) {
    return graph_resolve_cut(hit,out,NULL,0);
}
static bool graph_resolve_cut(const HitInfo3D *hit,RuntimeMaterialPayload3D *out,
                              const double *depths,double cut) {
    if (!hit || !out || !RuntimeSurfaceGraphActive(hit->sceneObjectIndex))
        return false;
    const SurfaceGraph *s = &surface_graphs[hit->sceneObjectIndex];
    CoreSurfaceGraphQuery q = {0};
    double p[] = {hit->position.x, hit->position.y, hit->position.z};
    Vec3 normal =
        hit->hasUnperturbedShadingNormal ? hit->unperturbedShadingNormal : hit->shadingNormal;
    double n[] = {normal.x, normal.y, normal.z},
           dx[] = {hit->pixelDpDx.x, hit->pixelDpDx.y, hit->pixelDpDx.z},
           dy[] = {hit->pixelDpDy.x, hit->pixelDpDy.y, hit->pixelDpDy.z};
    Vec3 gradients[3];
    const RayTracingRuntimeMeshAssetInstance *placed=NULL;
    if(hit->source.materialInstancePlusOne>0) {
        const RayTracingRuntimeMeshAssetSet *assets=ray_tracing_runtime_mesh_assets_last();
        int i=hit->source.materialInstancePlusOne-1;
        if(!assets || i>=assets->instance_count)return false;
        placed=&ray_tracing_mesh_instances(assets)[i];
    }
    for (int a = 0; a < 3; ++a) {
        q.position[1][a] = p[a] / s->world_scale;
        q.normal[1][a] = n[a];
        Vec3 gradient=s->gradient[a];
        double offset=s->offset[a];
        if(placed) {
            const double *g=placed->material_gradient[a];
            gradient=vec3(g[0],g[1],g[2]);
            offset=placed->material_offset[a];
        }
        gradients[a] = gradient;
        q.position[0][a] = vec3_dot(hit->position,gradient)+offset;
        q.normal[0][a] = placed?vec3_dot(normal,gradient)*placed->material_length_squared[a]:
                                 vec3_dot(normal,s->axes[a])*s->lengths[a];
        if (hit->hasPixelFootprint) {
            q.dx[1][a] = dx[a] / s->world_scale;
            q.dy[1][a] = dy[a] / s->world_scale;
            q.dx[0][a] = vec3_dot(hit->pixelDpDx,gradient);
            q.dy[0][a] = vec3_dot(hit->pixelDpDy,gradient);
        }
    }
    double length = hypot(hypot(q.normal[0][0], q.normal[0][1]), q.normal[0][2]);
    if (length > 0)
        for (int a = 0; a < 3; ++a)
            q.normal[0][a] /= length;
    q.unbounded = hit->footprintUnbounded;
    CoreSurfaceGraphResult result;
    const CoreSurfaceGraph *program = &s->program;
    bool has_regions = false;
    for (int i = 0; i < 6; ++i)
        has_regions |= s->region_active[i];
    if (has_regions) {
        int face;
        double u, v;
        if (!RuntimeSurfaceMaterialPrimitiveIsland(hit->sceneObjectIndex, hit->position,
                                                   hit->geometricNormal, &face, &u, &v))
            return false;
        if (face >= 0 && face < 6 && s->region_active[face])
            program = &s->regions[face];
    }
    CoreSurfaceGraphInputs inputs;
    SurfaceNeighborhood neighborhood = {.hit=hit, .scale=s->world_scale,.coat_depths=depths,.cut=cut};
    if (s->rest.vertices && hit->localTriangleIndex>=0 &&
        fabs(hit->baryU+hit->baryV+hit->baryW-1)<1e-6) {
        if (!rest_resolve(&s->rest,hit,placed,q.position[0],&neighborhood.cut)) return false;
        neighborhood.rest_origin=s->rest.origin;
        if (s->rest.cut) neighborhood.coat_depths=s->rest.threshold;
    }
    double moments[2]={0};
    SamplingCoordinatesPrepared prepared_sampling;
    if (s->composition && (!sampling_prepare_coordinates(hit,&prepared_sampling) ||
        !sampling_graph_inputs_prepared(hit,program,&inputs,&prepared_sampling,moments,&q)))
        return false;
    if (!(s->composition ? core_surface_graph_evaluate_with_inputs(program, &q, &inputs, &result)
                          : surface_field_eval(&neighborhood, program, &q, &result)))
        return false;
    *out = s->base;
    out->baseColorR = out->bsdf.baseColorR = result.color[0];
    out->baseColorG = out->bsdf.baseColorG = result.color[1];
    out->baseColorB = out->bsdf.baseColorB = result.color[2];
    if (result.has_roughness)
        out->bsdf.roughness = result.roughness;
    if (s->composition) {
        if (!sampling_apply_response_prepared(hit,out,&prepared_sampling)) return false;
        int index=hit->sceneObjectIndex;
        if (sampling[index].score.count) {
            SamplingCoordinatesPrepared *p=&prepared_sampling;
            Vec3 dx=vec3_add(vec3_scale(p->du,p->dx[0]),vec3_scale(p->dv,p->dx[1]));
            Vec3 dy=vec3_add(vec3_scale(p->du,p->dy[0]),vec3_scale(p->dv,p->dy[1]));
            score_apply(&sampling[index].score,&bindings[index],hit,dx,dy,out);
        }
        const FibreFinish *grain=&sampling[index].grain;
        double support=1;
        if (!grain->inherit) {
            fibre_apply(grain,&q,gradients,hit,out);
        } else {
            double exposed=0;
            if (!finish_support(&sampling[index],&prepared_sampling,hit,&support,&exposed)) return false;
            /* Area coverage, separate from coat support. Outside the UV rect
             * both weights vanish. Only a connected F0 overrides specular response. */
            if(sampling[index].interior && exposed>0){
                const SurfaceSampling *sample=&sampling[index];
                const double *c=sample->cut_surface;
                double evaluated[4];
                if(sample->cut_program){
                    CoreSurfaceGraphResult inner;
                    if(!core_surface_graph_evaluate(sample->cut_program,&q,&inner))return false;
                    for(int k=0;k<3;k++)evaluated[k]=inner.color[k];
                    evaluated[3]=inner.has_roughness?inner.roughness:out->bsdf.roughness;
                    c=evaluated;
                    if(sample->cut_f0>=0){
                        double eta=out->opticalIor>1?out->opticalIor:1.5;
                        double ref=(eta-1)/(eta+1);
                        double base=out->hasAuthoredDielectricF0?out->authoredDielectricF0:ref*ref;
                        out->authoredDielectricF0=base+exposed*(sample->cut_f0-base);
                        out->hasAuthoredDielectricF0=true;
                    }
                }
                double r=out->bsdf.roughness,keep=1-exposed;
                out->baseColorR=out->bsdf.baseColorR=keep*out->baseColorR+exposed*c[0];
                out->baseColorG=out->bsdf.baseColorG=keep*out->baseColorG+exposed*c[1];
                out->baseColorB=out->bsdf.baseColorB=keep*out->baseColorB+exposed*c[2];
                out->bsdf.roughness=sqrt(keep*r*r+exposed*c[3]*c[3]);
            }
            double weight=grain->gain*support;
            if (weight>0 && (grain->contrast>0 || grain->slope>0 || grain->seal>0)) {
                FibreFinish local=*grain;
                local.slope*=weight;
                local.contrast*=weight;
                local.seal*=weight;
                fibre_apply(&local,&q,gradients,hit,out);
            }
        }
        if (support>0 && sampling[index].history.count) {
            double r=out->bsdf.roughness,red=out->baseColorR,green=out->baseColorG,blue=out->baseColorB;
            history_apply(&sampling[index].history,&bindings[index],hit,grain->coat.coverage,out);
            if (support<1) {
                out->baseColorR=out->bsdf.baseColorR=red+support*(out->baseColorR-red);
                out->baseColorG=out->bsdf.baseColorG=green+support*(out->baseColorG-green);
                out->baseColorB=out->bsdf.baseColorB=blue+support*(out->baseColorB-blue);
                double worn=out->bsdf.roughness;
                out->bsdf.roughness=sqrt((1-support)*r*r+support*worn*worn);
            }
        }
        machining_apply(&sampling[index].machining,&bindings[index],hit,moments,out);
        return true;
    }
    out->layerCoverage = 0;
    return layer_apply(&neighborhood, &s->detail, &q, out) && detail_apply(&neighborhood, s, hit, normal, gradients, &q, out);
}

/* Primitive swatches use the front face. For meshes a one-metre object-rest
 * patch and a unit UV tile provide stable sampling independent of tessellation. */
bool RuntimeSurfaceGraphSampleSwatch(int index, double u, double v, RuntimeMaterialSurfaceEval *out) {
    if (!out || !RuntimeSurfaceGraphActive(index)) return false;
    const SurfaceGraph *s = &surface_graphs[index];
    if (!s->mesh) return RuntimeSurfaceMaterialSamplePrimitive(index, 0, u, v, out);
    HitInfo3D hit;
    HitInfo3D_Reset(&hit);
    hit.sceneObjectIndex = index;
    hit.normal = hit.shadingNormal = hit.geometricNormal = s->axes[2];
    double local[3] = {u-.5, v-.5, 0};
    hit.position = vec3(0,0,0);
    for (int a=0; a<3; ++a)
        hit.position = vec3_add(hit.position, vec3_scale(s->axes[a], (local[a]-s->offset[a])*s->lengths[a]));
    if (bindings[index].active && bindings[index].map.version == 3) {
        hit.hasSurfaceUV = true;
        hit.surfaceUV[0] = u;
        hit.surfaceUV[1] = v;
        snprintf(hit.uvSetId, sizeof(hit.uvSetId), "%s", bindings[index].map.uv_set_id);
    }
    RuntimeMaterialPayload3D payload;
    if (!RuntimeSurfaceGraphResolve(&hit, &payload)) return false;
    RuntimeMaterialPayload3D_ToPreviewSample(&payload, true, out);
    return true;
}
