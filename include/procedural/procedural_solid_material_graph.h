#ifndef PROCEDURAL_SOLID_MATERIAL_GRAPH_H
#define PROCEDURAL_SOLID_MATERIAL_GRAPH_H

#include "core_mesh_asset.h"
#include "procedural/procedural_solid_authored_material.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA \
    "ray_tracing.procedural_solid_material_composition_graph"
#define PROCEDURAL_SOLID_MATERIAL_GRAPH_SCHEMA_VERSION 1u
#define PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES 64u
#define PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_LAYERS 8u
#define PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_SELECTORS 8u
#define PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY 64u
#define PROCEDURAL_SOLID_MATERIAL_GRAPH_PATH_CAPACITY 512u
#define PROCEDURAL_SOLID_MATERIAL_GRAPH_DIGEST_CAPACITY 65u

typedef enum ProceduralSolidMaterialNodeKind {
    PROCEDURAL_SOLID_MATERIAL_NODE_CONSTANT = 0,
    PROCEDURAL_SOLID_MATERIAL_NODE_HEIGHT,
    PROCEDURAL_SOLID_MATERIAL_NODE_SLOPE,
    PROCEDURAL_SOLID_MATERIAL_NODE_CURVATURE,
    PROCEDURAL_SOLID_MATERIAL_NODE_CAVITY,
    PROCEDURAL_SOLID_MATERIAL_NODE_AUTHORED_REGION,
    PROCEDURAL_SOLID_MATERIAL_NODE_REGION,
    PROCEDURAL_SOLID_MATERIAL_NODE_BOUNDARY_DISTANCE,
    PROCEDURAL_SOLID_MATERIAL_NODE_NOISE,
    PROCEDURAL_SOLID_MATERIAL_NODE_ADD,
    PROCEDURAL_SOLID_MATERIAL_NODE_MULTIPLY,
    PROCEDURAL_SOLID_MATERIAL_NODE_INVERT,
    PROCEDURAL_SOLID_MATERIAL_NODE_SMOOTHSTEP,
    PROCEDURAL_SOLID_MATERIAL_NODE_BANDS,
    PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_COVERAGE,
    PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_INTERIOR,
    PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_RIM,
    PROCEDURAL_SOLID_MATERIAL_NODE_FEATURE_ID,
    PROCEDURAL_SOLID_MATERIAL_NODE_CLAMP,
    PROCEDURAL_SOLID_MATERIAL_NODE_SUBTRACT,
    PROCEDURAL_SOLID_MATERIAL_NODE_REMAP,
    PROCEDURAL_SOLID_MATERIAL_NODE_NAMED_SELECTOR,
    PROCEDURAL_SOLID_MATERIAL_NODE_VALUE_NOISE
} ProceduralSolidMaterialNodeKind;

/* Inputs are required scalar sockets a, then b. Parameter names are the
   active controls on this kind, terminated by NULL. Storage is immutable. */
typedef struct ProceduralSolidMaterialNodeDefinition {
    const char *name;
    unsigned input_count;
    const char *parameters[4];
} ProceduralSolidMaterialNodeDefinition;

size_t ProceduralSolidMaterialNodeKind_Count(void);
const ProceduralSolidMaterialNodeDefinition *ProceduralSolidMaterialNodeKind_Definition(
    ProceduralSolidMaterialNodeKind kind);

typedef struct ProceduralSolidMaterialNodeV1 {
    char node_id[PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY];
    ProceduralSolidMaterialNodeKind kind;
    char input_a[PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY];
    char input_b[PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY];
    char region_kind[PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY];
    double value;
    double minimum;
    double maximum;
    double scale;
    double offset;
    int seed;
} ProceduralSolidMaterialNodeV1;

typedef struct ProceduralSolidMaterialLayerV1 {
    char material_id[PROCEDURAL_SOLID_AUTHORED_MATERIAL_ID_CAPACITY];
    char material_path[PROCEDURAL_SOLID_MATERIAL_GRAPH_PATH_CAPACITY];
    char material_digest_sha256[
        PROCEDURAL_SOLID_AUTHORED_MATERIAL_DIGEST_CAPACITY];
    char weight_node_id[PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY];
} ProceduralSolidMaterialLayerV1;

#define PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_CONTROLS 16u
typedef struct ProceduralSolidMaterialControl {
    char id[64];
    char label[96];
    char node_id[64];
    char parameter[16];
    double minimum, maximum, default_value;
} ProceduralSolidMaterialControl;

typedef struct ProceduralSolidMaterialGraphV1 {
    uint32_t schema_version;
    char graph_id[PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY];
    /* Optional M3 reference resolved by the owning scene material binding. */
    char surface_mapping_ref[PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY];
    char authored_binding_id[PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY];
    char authored_binding_digest_sha256[
        PROCEDURAL_SOLID_MATERIAL_GRAPH_DIGEST_CAPACITY];
    size_t node_count;
    ProceduralSolidMaterialNodeV1
        nodes[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_NODES];
    size_t layer_count;
    ProceduralSolidMaterialLayerV1
        layers[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_LAYERS];
    size_t control_count;
    ProceduralSolidMaterialControl controls[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_CONTROLS];
} ProceduralSolidMaterialGraphV1;

typedef struct ProceduralSolidMaterialGeometryInputs {
    double height;
    double slope;
    double curvature;
    double cavity;
    double authored_region;
    double boundary_distance;
    double region_retained;
    double region_cut;
    double region_blend;
    double object_x;
    double object_y;
    double object_z;
    double normal_x;
    double normal_y;
    double normal_z;
    /* PSG-24A feature-field channels are sampled by the runtime adapter. */
    double feature_coverage;
    double feature_interior;
    double feature_rim;
    double feature_id;
    size_t selector_count;
    char selector_names[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_SELECTORS]
        [PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY];
    double selector_weights[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_SELECTORS];
} ProceduralSolidMaterialGeometryInputs;

typedef enum ProceduralSolidMaterialGraphStatus {
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_OK = 0,
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_ARGUMENT,
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_IO,
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_JSON,
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_SCHEMA,
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_IDENTITY,
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_NODE,
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_CYCLE,
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_MATERIAL,
    PROCEDURAL_SOLID_MATERIAL_GRAPH_STATUS_STALE_BASE
} ProceduralSolidMaterialGraphStatus;

typedef struct ProceduralSolidMaterialGraphReport {
    ProceduralSolidMaterialGraphStatus status;
    char field[96];
    char message[256];
    char graph_digest_sha256[
        PROCEDURAL_SOLID_MATERIAL_GRAPH_DIGEST_CAPACITY];
} ProceduralSolidMaterialGraphReport;

void ProceduralSolidMaterialGraphV1_Init(ProceduralSolidMaterialGraphV1 *graph);
bool ProceduralSolidMaterialGraphV1_FromTemplate(
    const char *template_id, const char *graph_id,
    const char *authored_binding_id, const char *authored_binding_digest,
    ProceduralSolidMaterialGraphV1 *out_graph,
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_Validate(
    const ProceduralSolidMaterialGraphV1 *graph,
    ProceduralSolidMaterialGraphReport *report);
struct json_object;
bool ProceduralSolidMaterialGraphV1_FromJson(struct json_object *root, ProceduralSolidMaterialGraphV1 *out_graph, ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_SetControls(const ProceduralSolidMaterialGraphV1 *base,
    const char *expected_digest, struct json_object *values, ProceduralSolidMaterialGraphV1 *out,
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_PublishControl(const ProceduralSolidMaterialGraphV1 *base,
    const char *expected_digest, struct json_object *definition, ProceduralSolidMaterialGraphV1 *out,
    ProceduralSolidMaterialGraphReport *report);
/* Public scalar values from an already validated graph document. Caller owns the array. */
struct json_object *ProceduralSolidMaterialGraphV1_ControlReadback(struct json_object *graph_json);
struct json_object *ProceduralSolidMaterialNodeCatalog(void);
struct json_object *ProceduralSolidMaterialGraphV1_ToJson(const ProceduralSolidMaterialGraphV1 *graph);
/* Load the pinned source plus its optional scene-owned variant. */
bool ProceduralSolidMaterialGraphV1_LoadEffective(const char *path, struct json_object *reference,
    ProceduralSolidMaterialGraphV1 *out_graph, char source_digest[65],
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_LoadJsonFile(
    const char *path, ProceduralSolidMaterialGraphV1 *out_graph,
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_SaveJsonFileAtomic(
    const char *path, const ProceduralSolidMaterialGraphV1 *graph,
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_Digest(
    const ProceduralSolidMaterialGraphV1 *graph,
    char out_digest[PROCEDURAL_SOLID_MATERIAL_GRAPH_DIGEST_CAPACITY],
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_AddNode(
    const ProceduralSolidMaterialGraphV1 *base, const char *expected_base_digest,
    const char *node_id, ProceduralSolidMaterialNodeKind kind,
    const char *input_a, const char *input_b, const char *region_kind,
    ProceduralSolidMaterialGraphV1 *out_graph, ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_SetLayerWeight(
    const ProceduralSolidMaterialGraphV1 *base, const char *expected_base_digest,
    const char *material_id, const char *source_node_id,
    ProceduralSolidMaterialGraphV1 *out_graph, ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_SetControl(
    const ProceduralSolidMaterialGraphV1 *base, const char *expected_digest,
    const char *control_id, const char *value, ProceduralSolidMaterialGraphV1 *out,
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_SetParameter(
    const ProceduralSolidMaterialGraphV1 *base,
    const char *expected_base_digest, const char *node_id,
    const char *parameter_id, const char *value,
    ProceduralSolidMaterialGraphV1 *out_graph,
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_Connect(
    const ProceduralSolidMaterialGraphV1 *base,
    const char *expected_base_digest, const char *node_id,
    const char *input_id, const char *source_node_id,
    ProceduralSolidMaterialGraphV1 *out_graph,
    ProceduralSolidMaterialGraphReport *report);
/* Sample the raw node on a normalized X/Z slice. Height follows Z, slope is one.
   Geometry-specific region and feature channels remain zero. */
bool ProceduralSolidMaterialGraphV1_SampleSlice(const ProceduralSolidMaterialGraphV1 *graph,
    size_t node, unsigned char *pixels, unsigned width, unsigned height);
bool ProceduralSolidMaterialGraphV1_Evaluate(
    const ProceduralSolidMaterialGraphV1 *graph,
    const ProceduralSolidMaterialGeometryInputs *inputs,
    const ProceduralSolidAuthoredMaterialV1 *materials,
    size_t material_count,
    ProceduralSolidAuthoredMaterialSurfaceV1 *out_surface,
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGraphV1_EvaluateWithReadback(
    const ProceduralSolidMaterialGraphV1 *graph,
    const ProceduralSolidMaterialGeometryInputs *inputs,
    const ProceduralSolidAuthoredMaterialV1 *materials,
    size_t material_count,
    ProceduralSolidAuthoredMaterialSurfaceV1 *out_surface,
    double out_layer_weights[PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_LAYERS],
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGeometryInputs_Build(
    const CoreMeshAssetRuntimeDocument *mesh,
    const char *const *region_kinds,
    ProceduralSolidMaterialGeometryInputs *out_inputs,
    size_t input_count,
    ProceduralSolidMaterialGraphReport *report);
bool ProceduralSolidMaterialGeometryCornerInputs_Build(
    const CoreMeshAssetRuntimeDocument *mesh,
    const char *const *region_kinds,
    ProceduralSolidMaterialGeometryInputs *out_inputs,
    size_t input_count,
    ProceduralSolidMaterialGraphReport *report);

const char *ProceduralSolidMaterialNodeKind_Name(
    ProceduralSolidMaterialNodeKind kind);
bool ProceduralSolidMaterialNodeKind_FromName(
    const char *name, ProceduralSolidMaterialNodeKind *out_kind);

#endif
