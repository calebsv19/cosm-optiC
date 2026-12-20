#include "procedural/procedural_solid_material_projection.h"
#include <float.h>
#include "procedural/procedural_solid_material_runtime_program.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool finite_barycentrics(double u, double v, double w) {
    double sum = u + v + w;
    return isfinite(u) && isfinite(v) && isfinite(w) &&
           u >= -1e-9 && v >= -1e-9 && w >= -1e-9 &&
           fabs(sum - 1.0) <= 1e-7;
}

static double interpolate(double a, double b, double c,
                          double u, double v, double w) {
    return (a * u) + (b * v) + (c * w);
}

static const ProceduralSolidAuthoredMaterialV1 *find_material(
    const ProceduralSolidMaterialRuntimeProgramV1 *program,
    const char *material_id) {
    if (!program || !material_id) return NULL;
    for (size_t i = 0u; i < program->material_count; ++i) {
        if (strcmp(program->materials[i].material_id, material_id) == 0) {
            return &program->materials[i];
        }
    }
    return NULL;
}

void ProceduralSolidMaterialRuntimeProgramV1_Init(
    ProceduralSolidMaterialRuntimeProgramV1 *program) {
    if (program) memset(program, 0, sizeof(*program));
}

void ProceduralSolidMaterialRuntimeProgramV1_Free(
    ProceduralSolidMaterialRuntimeProgramV1 *program) {
    if (!program) return;
    free(program->feature_field);
    free(program->curve_field);
    free(program->corner_inputs);
    free(program->corner_vertex_indices);
    memset(program, 0, sizeof(*program));
}

bool ProceduralSolidMaterialRuntimeProgramV1_Build(
    const ProceduralSolidMaterialGraphV1 *graph,
    const ProceduralSolidAuthoredMaterialV1 *materials,
    size_t material_count,
    const CoreMeshAssetRuntimeDocument *mesh,
    const char *const *region_kinds,
    ProceduralSolidMaterialRuntimeProgramV1 *out_program,
    ProceduralSolidMaterialGraphReport *report) {
    return ProceduralSolidMaterialRuntimeProgramV1_BuildWithImportedRegion(
        graph, materials, material_count, mesh, region_kinds, NULL,
        out_program, report);
}

bool ProceduralSolidMaterialRuntimeProgramV1_BuildWithImportedRegion(
    const ProceduralSolidMaterialGraphV1 *graph,
    const ProceduralSolidAuthoredMaterialV1 *materials,
    size_t material_count,
    const CoreMeshAssetRuntimeDocument *mesh,
    const char *const *region_kinds,
    const ProceduralImportedSurfaceRegionV1 *imported_region,
    ProceduralSolidMaterialRuntimeProgramV1 *out_program,
    ProceduralSolidMaterialGraphReport *report) {
    ProceduralSolidMaterialRuntimeProgramV1 program;
    size_t input_count;
    if (!graph || !materials || material_count != graph->layer_count ||
        material_count > PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_LAYERS ||
        !mesh || !out_program ||
        !ProceduralSolidMaterialGraphV1_Validate(graph, report)) {
        return false;
    }
    ProceduralSolidMaterialRuntimeProgramV1_Init(&program);
    if (mesh->triangle_count > SIZE_MAX / 3u) {
        return false;
    }
    input_count = mesh->triangle_count * 3u;
    if (
        input_count > SIZE_MAX / sizeof(*program.corner_inputs)) {
        return false;
    }
    program.corner_inputs = calloc(input_count, sizeof(*program.corner_inputs));
    program.corner_vertex_indices = calloc(
        input_count, sizeof(*program.corner_vertex_indices));
    if ((!program.corner_inputs || !program.corner_vertex_indices) &&
        input_count > 0u) {
        ProceduralSolidMaterialRuntimeProgramV1_Free(&program);
        return false;
    }
    if (!ProceduralSolidMaterialGeometryCornerInputs_Build(
            mesh, region_kinds, program.corner_inputs, input_count, report)) {
        ProceduralSolidMaterialRuntimeProgramV1_Free(&program);
        return false;
    }
    if (imported_region) {
        if (!imported_region->vertex_weights ||
            imported_region->vertex_count != mesh->vertex_count ||
            imported_region->triangle_count != mesh->triangle_count) {
            ProceduralSolidMaterialRuntimeProgramV1_Free(&program);
            return false;
        }
        for (size_t triangle_index = 0u;
             triangle_index < mesh->triangle_count; ++triangle_index) {
            const CoreMeshAssetRuntimeTriangle *triangle =
                &mesh->triangles[triangle_index];
            const size_t indices[3] = {
                triangle->a, triangle->b, triangle->c};
            for (size_t corner = 0u; corner < 3u; ++corner) {
                program.corner_vertex_indices[
                    (triangle_index * 3u) + corner] = indices[corner];
                program.corner_inputs[
                    (triangle_index * 3u) + corner].authored_region =
                        imported_region->vertex_weights[indices[corner]];
            }
        }
    } else for (size_t triangle_index = 0u;
               triangle_index < mesh->triangle_count; ++triangle_index) {
        const CoreMeshAssetRuntimeTriangle *triangle =
            &mesh->triangles[triangle_index];
        program.corner_vertex_indices[triangle_index * 3u] = triangle->a;
        program.corner_vertex_indices[(triangle_index * 3u) + 1u] = triangle->b;
        program.corner_vertex_indices[(triangle_index * 3u) + 2u] = triangle->c;
    }
    program.graph = *graph;
    memcpy(program.materials, materials,
           material_count * sizeof(*materials));
    program.material_count = material_count;
    program.triangle_count = mesh->triangle_count;
    program.vertex_count = mesh->vertex_count;
    program.valid = true;
    ProceduralSolidMaterialRuntimeProgramV1_Free(out_program);
    *out_program = program;
    return true;
}

bool ProceduralSolidMaterialRuntimeProgramV1_AttachFeatureField(
    ProceduralSolidMaterialRuntimeProgramV1 *program,
    const ProceduralSurfaceFeatureFieldV1 *field) {
    if (!program || !program->valid || !field ||
        !ProceduralSurfaceFeatureFieldV1_Validate(field) ||
        field->grid_index_count == 0u) return false;
    if (!program->feature_field) {
        program->feature_field = malloc(sizeof(*field));
        if (!program->feature_field) return false;
    }
    *program->feature_field = *field;
    program->feature_field_valid = true;
    return true;
}

bool ProceduralSolidMaterialRuntimeProgramV1_AttachNamedSelector(
    ProceduralSolidMaterialRuntimeProgramV1 *program, const char *selector_id,
    const ProceduralImportedSurfaceRegionV1 *region) {
    size_t slot;
    if (!program || !program->valid || program->triangle_count == 0u ||
        !selector_id || !selector_id[0] ||
        strlen(selector_id) >= PROCEDURAL_SOLID_MATERIAL_GRAPH_ID_CAPACITY ||
        !region || !region->vertex_weights ||
        region->vertex_count != program->vertex_count ||
        region->triangle_count != program->triangle_count) {
        return false;
    }
    slot = program->corner_inputs[0].selector_count;
    if (slot >= PROCEDURAL_SOLID_MATERIAL_GRAPH_MAX_SELECTORS) return false;
    for (size_t existing = 0u; existing < slot; ++existing) {
        if (strcmp(program->corner_inputs[0].selector_names[existing],
                   selector_id) == 0) {
            return false;
        }
    }
    for (size_t i = 0u; i < program->triangle_count * 3u; ++i) {
        if (program->corner_vertex_indices[i] >= region->vertex_count) {
            return false;
        }
    }
    for (size_t i = 0u; i < program->triangle_count * 3u; ++i) {
        ProceduralSolidMaterialGeometryInputs *in = &program->corner_inputs[i];
        snprintf(in->selector_names[slot], sizeof(in->selector_names[slot]),
                 "%s", selector_id);
        in->selector_weights[slot] = region->vertex_weights[program->corner_vertex_indices[i]];
        in->selector_count = slot + 1u;
    }
    return true;
}

bool ProceduralSolidMaterialRuntimeProgramV1_AttachCurveField(
    ProceduralSolidMaterialRuntimeProgramV1 *program,
    const ProceduralSurfaceFeatureCurveFieldV1 *field) {
    if (!program || !program->valid || !field ||
        !ProceduralSurfaceFeatureCurveFieldV1_Validate(field) ||
        field->grid_index_count == 0u) return false;
    if (!program->curve_field) {
        program->curve_field = malloc(sizeof(*field));
        if (!program->curve_field) return false;
    }
    *program->curve_field = *field;
    program->curve_field_valid = true;
    return true;
}

bool ProceduralSolidMaterialRuntimeProgramV1_AttachWoodGrain(
    ProceduralSolidMaterialRuntimeProgramV1 *program,
    const ProceduralSurfaceWoodGrainFieldV1 *field) {
    if (!program || !program->valid ||
        !ProceduralSurfaceWoodGrainFieldV1_Validate(field)) return false;
    program->wood_grain = *field;
    program->wood_grain_valid = true;
    return true;
}

bool ProceduralSolidMaterialRuntimeProgramV1_EvaluateTriangleHit(
    const ProceduralSolidMaterialRuntimeProgramV1 *program,
    size_t triangle_index,
    double bary_u,
    double bary_v,
    double bary_w,
    ProceduralSolidMaterialRuntimeSampleV1 *out_sample,
    ProceduralSolidMaterialGraphReport *report) {
    ProceduralSolidMaterialRuntimeSampleV1 sample;
    const ProceduralSolidMaterialGeometryInputs *a;
    const ProceduralSolidMaterialGeometryInputs *b;
    const ProceduralSolidMaterialGeometryInputs *c;
#define INTERPOLATE_FIELD(field) \
    sample.geometry.field = interpolate( \
        a->field, b->field, c->field, bary_u, bary_v, bary_w)
    if (!program || !program->valid || !out_sample ||
        triangle_index >= program->triangle_count ||
        !finite_barycentrics(bary_u, bary_v, bary_w)) {
        return false;
    }
    memset(&sample, 0, sizeof(sample));
    a = &program->corner_inputs[(triangle_index * 3u) + 0u];
    b = &program->corner_inputs[(triangle_index * 3u) + 1u];
    c = &program->corner_inputs[(triangle_index * 3u) + 2u];
    INTERPOLATE_FIELD(height);
    INTERPOLATE_FIELD(slope);
    INTERPOLATE_FIELD(curvature);
    INTERPOLATE_FIELD(cavity);
    INTERPOLATE_FIELD(authored_region);
    sample.geometry.selector_count = a->selector_count;
    for (size_t i = 0u; i < sample.geometry.selector_count; ++i) {
        snprintf(sample.geometry.selector_names[i],
                 sizeof(sample.geometry.selector_names[i]), "%s",
                 a->selector_names[i]);
        sample.geometry.selector_weights[i] = interpolate(
            a->selector_weights[i], b->selector_weights[i], c->selector_weights[i],
            bary_u, bary_v, bary_w);
    }
    INTERPOLATE_FIELD(boundary_distance);
    INTERPOLATE_FIELD(region_retained);
    INTERPOLATE_FIELD(region_cut);
    INTERPOLATE_FIELD(region_blend);
    INTERPOLATE_FIELD(object_x);
    INTERPOLATE_FIELD(object_y);
    INTERPOLATE_FIELD(object_z);
    INTERPOLATE_FIELD(normal_x);
    INTERPOLATE_FIELD(normal_y);
    INTERPOLATE_FIELD(normal_z);
#undef INTERPOLATE_FIELD
    if (program->feature_field_valid) {
        ProceduralSurfaceFeatureSampleV1 feature;
        double normal_length = sqrt(sample.geometry.normal_x * sample.geometry.normal_x +
            sample.geometry.normal_y * sample.geometry.normal_y +
            sample.geometry.normal_z * sample.geometry.normal_z);
        if (!isfinite(normal_length) || normal_length <= 1e-12) return false;
        if (!ProceduralSurfaceFeatureFieldV1_Sample(program->feature_field,
                (ProceduralSurfaceFeatureVec3){sample.geometry.object_x,
                    sample.geometry.object_y, sample.geometry.object_z},
                (ProceduralSurfaceFeatureVec3){sample.geometry.normal_x / normal_length,
                    sample.geometry.normal_y / normal_length,
                    sample.geometry.normal_z / normal_length}, &feature)) return false;
        sample.geometry.feature_coverage = feature.coverage;
        sample.geometry.feature_interior = feature.interior;
        sample.geometry.feature_rim = feature.rim;
        sample.geometry.feature_id = (double)feature.feature_id;
    }
    if (program->curve_field_valid) {
        double normal_length = sqrt(sample.geometry.normal_x * sample.geometry.normal_x +
            sample.geometry.normal_y * sample.geometry.normal_y +
            sample.geometry.normal_z * sample.geometry.normal_z);
        if (!isfinite(normal_length) || normal_length <= 1e-12 ||
            !ProceduralSurfaceFeatureCurveFieldV1_Sample(program->curve_field,
                (ProceduralSurfaceFeatureVec3){sample.geometry.object_x,
                    sample.geometry.object_y, sample.geometry.object_z},
                (ProceduralSurfaceFeatureVec3){sample.geometry.normal_x / normal_length,
                    sample.geometry.normal_y / normal_length,
                    sample.geometry.normal_z / normal_length}, &sample.curve_feature))
            return false;
        if (sample.curve_feature.coverage >=
                sample.geometry.feature_coverage) {
            sample.geometry.feature_coverage =
                sample.curve_feature.coverage;
            sample.geometry.feature_interior =
                sample.curve_feature.interior;
            sample.geometry.feature_rim = sample.curve_feature.rim;
            sample.geometry.feature_id =
                (double)sample.curve_feature.curve_id;
        }
    }
    if (program->wood_grain_valid &&
        !ProceduralSurfaceWoodGrainFieldV1_Sample(&program->wood_grain,
            sample.geometry.object_x, sample.geometry.object_z,
            &sample.wood_grain)) return false;
    sample.wood_grain_valid = program->wood_grain_valid;
    if (!ProceduralSolidMaterialGraphV1_EvaluateWithReadback(
            &program->graph, &sample.geometry, program->materials,
            program->material_count, &sample.surface,
            sample.layer_weights, report)) {
        return false;
    }
    sample.layer_count = program->graph.layer_count;
    sample.primary_layer_weight =
        sample.layer_weights[sample.layer_count > 1u ? 1u : 0u];
    sample.surface.texture.enabled = false;
    for (size_t i = 0u; i < program->graph.layer_count; ++i) {
        const ProceduralSolidAuthoredMaterialV1 *material =
            find_material(program, program->graph.layers[i].material_id);
        if (!material) return false;
        if (material->surface.texture.enabled) {
            ProceduralSolidMaterialWeightedTextureV1 *weighted =
                &sample.textures[sample.texture_count++];
            weighted->texture = material->surface.texture;
            weighted->weight = sample.layer_weights[i];
            weighted->graph_layer_index = i;
        }
    }
    *out_sample = sample;
    return true;
}

static bool point_barycentric(
    double px, double py,
    const CoreMeshAssetRuntimeVertex *a,
    const CoreMeshAssetRuntimeVertex *b,
    const CoreMeshAssetRuntimeVertex *c,
    double *out_u, double *out_v, double *out_w) {
    double x0 = a->position.x;
    double y0 = a->position.y;
    double x1 = b->position.x;
    double y1 = b->position.y;
    double x2 = c->position.x;
    double y2 = c->position.y;
    double denominator =
        ((y1 - y2) * (x0 - x2)) + ((x2 - x1) * (y0 - y2));
    double u;
    double v;
    double w;
    if (fabs(denominator) <= 1e-15) return false;
    u = (((y1 - y2) * (px - x2)) +
         ((x2 - x1) * (py - y2))) / denominator;
    v = (((y2 - y0) * (px - x2)) +
         ((x0 - x2) * (py - y2))) / denominator;
    w = 1.0 - u - v;
    if (u < -1e-9 || v < -1e-9 || w < -1e-9) return false;
    *out_u = u;
    *out_v = v;
    *out_w = w;
    return true;
}

bool ProceduralSolidMaterialProjectTop(const CoreMeshAssetRuntimeDocument *mesh,
    const ProceduralSolidMaterialRuntimeProgramV1 *program,int width,int height,double *depth,double *values,
    ProceduralSolidMaterialProjectedValue sample_value,void *context,ProceduralSolidMaterialGraphReport *report) {
    if (!mesh || !program || !program->valid || !depth || !values || !sample_value ||
        width<1 || height<1 || width>4096 || height>4096 || mesh->triangle_count!=program->triangle_count ||
        mesh->contract.local_bounds.max.x<=mesh->contract.local_bounds.min.x ||
        mesh->contract.local_bounds.max.y<=mesh->contract.local_bounds.min.y) return false;
    size_t pixel_count=(size_t)width*(size_t)height;
    for (size_t i = 0u; i < pixel_count; ++i)
        depth[i] = -DBL_MAX;
    for (size_t triangle_index = 0u;
         triangle_index < mesh->triangle_count; ++triangle_index) {
        const CoreMeshAssetRuntimeTriangle *triangle =
            &mesh->triangles[triangle_index];
        const CoreMeshAssetRuntimeVertex *a = &mesh->vertices[triangle->a];
        const CoreMeshAssetRuntimeVertex *b = &mesh->vertices[triangle->b];
        const CoreMeshAssetRuntimeVertex *c = &mesh->vertices[triangle->c];
        double min_x = fmin(a->position.x,
                            fmin(b->position.x, c->position.x));
        double max_x = fmax(a->position.x,
                            fmax(b->position.x, c->position.x));
        double min_y = fmin(a->position.y,
                            fmin(b->position.y, c->position.y));
        double max_y = fmax(a->position.y,
                            fmax(b->position.y, c->position.y));
        int x0 = (int)floor(
            (min_x - mesh->contract.local_bounds.min.x) /
            (mesh->contract.local_bounds.max.x -
             mesh->contract.local_bounds.min.x) * width);
        int x1 = (int)ceil(
            (max_x - mesh->contract.local_bounds.min.x) /
            (mesh->contract.local_bounds.max.x -
             mesh->contract.local_bounds.min.x) * width);
        int y0 = (int)floor(
            (min_y - mesh->contract.local_bounds.min.y) /
            (mesh->contract.local_bounds.max.y -
             mesh->contract.local_bounds.min.y) * height);
        int y1 = (int)ceil(
            (max_y - mesh->contract.local_bounds.min.y) /
            (mesh->contract.local_bounds.max.y -
             mesh->contract.local_bounds.min.y) * height);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 >= width) x1 = width - 1;
        if (y1 >= height) y1 = height - 1;
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                double px = mesh->contract.local_bounds.min.x +
                    (((double)x + 0.5) / width) *
                    (mesh->contract.local_bounds.max.x -
                     mesh->contract.local_bounds.min.x);
                double py = mesh->contract.local_bounds.min.y +
                    (((double)y + 0.5) / height) *
                    (mesh->contract.local_bounds.max.y -
                     mesh->contract.local_bounds.min.y);
                double u;
                double v;
                double w;
                double z;
                size_t pixel;
                ProceduralSolidMaterialRuntimeSampleV1 sample;
                if (!point_barycentric(px, py, a, b, c, &u, &v, &w))
                    continue;
                z = (a->position.z * u) +
                    (b->position.z * v) +
                    (c->position.z * w);
                pixel = (size_t)(height - 1 - y) * (size_t)width +
                        (size_t)x;
                if (z <= depth[pixel]) continue;
                if (!ProceduralSolidMaterialRuntimeProgramV1_EvaluateTriangleHit(
                        program, triangle_index, u, v, w,
                        &sample, report)) {
                    return false;
                }
                depth[pixel] = z;
                values[pixel] =
                    sample_value(context, &sample);
            }
        }
    }
    return true;
}
