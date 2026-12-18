#include "render/runtime_scene_3d_builder_internal.h"

#include "import/runtime_mesh_asset_loader_authored_material.h"
#include "import/runtime_scene_motion_bridge.h"
#include "import/runtime_rigid_result.h"
#include "runtime_mesh_review.h"

static bool runtime_scene_3d_builder_smooth_mesh_shading_enabled(void) {
    const char* mode = getenv("RAY_TRACING_MESH_SHADING_MODE");
    return !mode || !mode[0] ||
           (strcmp(mode, "flat") != 0 && strcmp(mode, "0") != 0);
}

static Vec3 runtime_scene_3d_builder_rotate_instance(Vec3 p,
                                                     const RayTracingRuntimeMeshAssetInstance* instance) {
    double cx = cos(instance->rotation_x);
    double sx = sin(instance->rotation_x);
    double cy = cos(instance->rotation_y);
    double sy = sin(instance->rotation_y);
    double cz = cos(instance->rotation_z);
    double sz = sin(instance->rotation_z);
    Vec3 q = p;
    Vec3 r = q;

    q.y = r.y * cx - r.z * sx;
    q.z = r.y * sx + r.z * cx;
    r = q;
    q.x = r.x * cy + r.z * sy;
    q.z = -r.x * sy + r.z * cy;
    r = q;
    q.x = r.x * cz - r.y * sz;
    q.y = r.x * sz + r.y * cz;
    return q;
}
static Vec3 runtime_scene_3d_builder_transform_mesh_vertex(
    const CoreMeshAssetRuntimeVertex* vertex,
    const RayTracingRuntimeMeshAssetInstance* instance,
    Vec3 pivot) {
    Vec3 p = vec3(vertex->position.x * instance->scale_x,
                  vertex->position.y * instance->scale_y,
                  vertex->position.z * instance->scale_z);
    p = vec3_sub(p, pivot);
    p = runtime_scene_3d_builder_rotate_instance(p, instance);
    p = vec3_add(p, pivot);
    return vec3_add(p,
                    vec3(instance->position_x,
                         instance->position_y,
                         instance->position_z));
}

static Vec3 runtime_scene_3d_builder_transform_mesh_normal(
    const CoreMeshAssetRuntimeVertex* vertex,
    const RayTracingRuntimeMeshAssetInstance* instance) {
    Vec3 normal;
    if (!vertex || !instance || fabs(instance->scale_x) <= 1e-18 ||
        fabs(instance->scale_y) <= 1e-18 || fabs(instance->scale_z) <= 1e-18) {
        return vec3(0.0, 0.0, 0.0);
    }
    normal = vec3(vertex->normal.x / instance->scale_x,
                  vertex->normal.y / instance->scale_y,
                  vertex->normal.z / instance->scale_z);
    normal = runtime_scene_3d_builder_rotate_instance(normal, instance);
    return vec3_normalize(normal);
}

typedef struct {
    Vec3 min;
    Vec3 max;
    Vec3 extent;
    bool valid;
} RuntimeScene3DBuilderMeshBounds;

static Vec3 runtime_scene_3d_builder_mesh_rotation_pivot(
    const CoreMeshAssetRuntimeDocument* document,
    const RayTracingRuntimeMeshAssetInstance* instance) {
    CoreObjectVec3 min = {0};
    CoreObjectVec3 max = {0};
    if (!document || !instance) {
        return vec3(0.0, 0.0, 0.0);
    }
    if (instance->rotation_pivot_policy ==
        RAY_TRACING_RUNTIME_MESH_ROTATION_PIVOT_CUSTOM) {
        return vec3(instance->rotation_pivot_x * instance->scale_x,
                    instance->rotation_pivot_y * instance->scale_y,
                    instance->rotation_pivot_z * instance->scale_z);
    }
    if (document->vertex_count == 0u || !document->vertices ||
        instance->rotation_pivot_policy !=
            RAY_TRACING_RUNTIME_MESH_ROTATION_PIVOT_BOUNDS_CENTER) {
        return vec3(0.0, 0.0, 0.0);
    }
    min = document->contract.local_bounds.min;
    max = document->contract.local_bounds.max;
    if (min.x == 0.0 && min.y == 0.0 && min.z == 0.0 &&
        max.x == 0.0 && max.y == 0.0 && max.z == 0.0) {
        min = document->vertices[0].position;
        max = document->vertices[0].position;
        for (size_t i = 1u; i < document->vertex_count; ++i) {
            const CoreObjectVec3 p = document->vertices[i].position;
            if (p.x < min.x) min.x = p.x;
            if (p.y < min.y) min.y = p.y;
            if (p.z < min.z) min.z = p.z;
            if (p.x > max.x) max.x = p.x;
            if (p.y > max.y) max.y = p.y;
            if (p.z > max.z) max.z = p.z;
        }
    }
    return vec3(((min.x + max.x) * 0.5) * instance->scale_x,
                ((min.y + max.y) * 0.5) * instance->scale_y,
                ((min.z + max.z) * 0.5) * instance->scale_z);
}


static RuntimeScene3DBuilderMeshBounds runtime_scene_3d_builder_mesh_bounds(
    const CoreMeshAssetRuntimeDocument* document,
    const RayTracingRuntimeMeshAssetInstance* instance,
    Vec3 pivot, Vec3* positions) {
    RuntimeScene3DBuilderMeshBounds bounds = {0};
    if (!document || !instance || document->vertex_count == 0u) {
        return bounds;
    }
    for (size_t i = 0; i < document->vertex_count; ++i) {
        Vec3 p =
            runtime_scene_3d_builder_transform_mesh_vertex(&document->vertices[i],
                                                          instance,
                                                          pivot);
        if (positions) positions[i] = p;
        if (i == 0u) {
            bounds.min = p;
            bounds.max = p;
        } else {
            if (p.x < bounds.min.x) bounds.min.x = p.x;
            if (p.y < bounds.min.y) bounds.min.y = p.y;
            if (p.z < bounds.min.z) bounds.min.z = p.z;
            if (p.x > bounds.max.x) bounds.max.x = p.x;
            if (p.y > bounds.max.y) bounds.max.y = p.y;
            if (p.z > bounds.max.z) bounds.max.z = p.z;
        }
    }
    bounds.extent = vec3(bounds.max.x - bounds.min.x,
                         bounds.max.y - bounds.min.y,
                         bounds.max.z - bounds.min.z);
    bounds.valid = true;
    return bounds;
}

static double runtime_scene_3d_builder_normalize_axis(double value,
                                                      double min_value,
                                                      double extent) {
    if (extent <= 1e-9) return 0.5;
    return (value - min_value) / extent;
}

static Vec3 runtime_scene_3d_builder_object_texture_coord(
    Vec3 p,
    const RuntimeScene3DBuilderMeshBounds* bounds) {
    if (!bounds || !bounds->valid) return vec3(0.5, 0.5, 0.5);
    return vec3(runtime_scene_3d_builder_normalize_axis(p.x,
                                                        bounds->min.x,
                                                        bounds->extent.x),
                runtime_scene_3d_builder_normalize_axis(p.y,
                                                        bounds->min.y,
                                                        bounds->extent.y),
                runtime_scene_3d_builder_normalize_axis(p.z,
                                                        bounds->min.z,
                                                        bounds->extent.z));
}

static RuntimeSurfaceMaterialVertex3D
runtime_scene_3d_builder_procedural_material_vertex(
    const ProceduralSurfaceMaterialSample* sample) {
    RuntimeSurfaceMaterialVertex3D value = {0};
    if (!sample) return value;
    value.colorR = sample->final_color_r;
    value.colorG = sample->final_color_g;
    value.colorB = sample->final_color_b;
    value.roughness = sample->final_roughness;
    value.snowLikelihood = sample->snow_likelihood;
    return value;
}

static int runtime_scene_3d_builder_resolve_mesh_scene_object_index(
    const RayTracingRuntimeMeshAssetInstance* instance) {
    char object_id[RUNTIME_SCENE_3D_MAX_OBJECT_ID] = {0};
    if (!instance) return -1;
    const char *material_id=instance->material_owner[0]?instance->material_owner:instance->object_id;
    if (instance->scene_object_index >= 0 &&
        runtime_scene_bridge_get_last_object_id_for_scene_index(instance->scene_object_index,
                                                                object_id,
                                                                sizeof(object_id)) &&
        strcmp(object_id, material_id) == 0) {
        return instance->scene_object_index;
    }
    for (int i = 0; i < MAX_OBJECTS; ++i) {
        if (runtime_scene_bridge_get_last_object_id_for_scene_index(i,
                                                                    object_id,
                                                                    sizeof(object_id)) &&
            strcmp(object_id, material_id) == 0) {
            return i;
        }
    }
    return instance->scene_object_index;
}

static void runtime_scene_3d_builder_apply_motion_to_mesh_instance(
    RayTracingRuntimeMeshAssetInstance* instance,
    double normalized_t) {
    RuntimeMotionTrack3DSample sample = {0};
    if (!instance || !runtime_scene_motion_bridge_sample_object(instance->object_id,
                                                                normalized_t,
                                                                &sample)) {
        return;
    }
    if (sample.has_position) {
        instance->position_x = sample.position_x;
        instance->position_y = sample.position_y;
        instance->position_z = sample.position_z;
    }
    if (sample.has_rotation) {
        instance->rotation_x = sample.pitch_radians;
        instance->rotation_y = sample.yaw_radians;
        instance->rotation_z = sample.roll_radians;
    }
}

bool runtime_scene_3d_builder_append_mesh_asset_set_for_shutter(
    RuntimeScene3D* scene,
    const RayTracingRuntimeMeshAssetSet* mesh_assets,
    bool require_ready_bvh,
    double normalized_t, const RayEvaluatedSceneSnapshot *rigid_shutter) {
    int extra_primitives = 0;
    int extra_triangles = 0;
    struct timespec total_start = {0};
    struct timespec stage_start = {0};
    (void)clock_gettime(CLOCK_MONOTONIC, &total_start);
    runtime_scene_3d_builder_timing_mutable()->mesh_append_calls += 1;
    if (!scene || !mesh_assets) {
        runtime_scene_3d_builder_set_diag("append mesh assets failed: scene or mesh set missing");
        return false;
    }
    if (mesh_assets->instance_count <= 0) return true;
    if (!RuntimeMeshBLASCache3D_PrepareAssetSet(mesh_assets)) {
        char diag[2048];
        snprintf(diag,
                 sizeof(diag),
                 "append mesh assets failed: BLAS cache prepare failed: %s",
                 RuntimeMeshBLASCache3D_LastDiagnostics());
        runtime_scene_3d_builder_set_diag(diag);
        return false;
    }

    runtime_scene_3d_builder_timing_mutable()->mesh_append_assets += mesh_assets->asset_count;
    runtime_scene_3d_builder_timing_mutable()->mesh_append_instances += mesh_assets->instance_count;
    for (int i = 0; i < mesh_assets->instance_count; ++i) {
        const RayTracingRuntimeMeshAssetInstance* instance = &ray_tracing_mesh_instances(mesh_assets)[i];
        if (instance->asset_index < 0 || instance->asset_index >= mesh_assets->asset_count) {
            runtime_scene_3d_builder_set_diag("append mesh assets failed: invalid asset index");
            return false;
        }
        extra_primitives += 1;
        extra_triangles += (int)mesh_assets->assets[instance->asset_index].document.triangle_count;
    }
    runtime_scene_3d_builder_timing_mutable()->mesh_append_triangles_expected += extra_triangles;
    (void)clock_gettime(CLOCK_MONOTONIC, &stage_start);
    if (!runtime_scene_3d_builder_reserve_primitives(scene,
                                                     scene->primitiveCount + extra_primitives)) {
        runtime_scene_3d_builder_timing_mutable()->mesh_append_reserve_ms +=
            runtime_scene_3d_builder_elapsed_ms_since(&stage_start);
        runtime_scene_3d_builder_set_diag("append mesh assets failed: primitive reserve failed");
        return false;
    }
    if (!runtime_scene_3d_builder_reserve_triangles(
            scene,
            scene->triangleMesh.triangleCount + extra_triangles)) {
        runtime_scene_3d_builder_timing_mutable()->mesh_append_reserve_ms +=
            runtime_scene_3d_builder_elapsed_ms_since(&stage_start);
        runtime_scene_3d_builder_set_diag("append mesh assets failed: triangle reserve failed");
        return false;
    }
    runtime_scene_3d_builder_timing_mutable()->mesh_append_reserve_ms +=
        runtime_scene_3d_builder_elapsed_ms_since(&stage_start);

    (void)clock_gettime(CLOCK_MONOTONIC, &stage_start);
    for (int i = 0; i < mesh_assets->instance_count; ++i) {
        RayTracingRuntimeMeshAssetInstance sampled_instance = ray_tracing_mesh_instances(mesh_assets)[i];
        const RayTracingRuntimeMeshAssetInstance* instance = &sampled_instance;
        const RayTracingRuntimeMeshAsset* asset = &mesh_assets->assets[instance->asset_index];
        const CoreMeshAssetRuntimeDocument* document = &asset->document;
        RuntimePrimitive3D* primitive = &scene->primitives[scene->primitiveCount];
        int primitive_index = scene->primitiveCount;
        int appended_triangle_count = 0;

        runtime_scene_3d_builder_apply_motion_to_mesh_instance(&sampled_instance,
                                                               normalized_t);
        bool rigid_ok = rigid_shutter
            ? RuntimeRigidResultInstanceForShutter(&sampled_instance, rigid_shutter)
            : RuntimeRigidResultInstanceAtT(&sampled_instance, normalized_t);
        if (!rigid_ok) {
            runtime_scene_3d_builder_set_diag("rigid result requires an exact covered tick");
            return false;
        }
        const int scene_object_index =
            runtime_scene_3d_builder_resolve_mesh_scene_object_index(instance);
        const Vec3 pivot = runtime_scene_3d_builder_mesh_rotation_pivot(document, instance);
        /* Bounds already visit every vertex at the sampled pose. Retain that
         * result only for this placement. Large meshes or allocation failure
         * use the original per-corner transform with identical arithmetic. */
        const size_t scratch_limit = 8u * 1024u * 1024u;
        Vec3* positions = document->vertex_count <= scratch_limit / sizeof(Vec3)
            ? malloc(document->vertex_count * sizeof(Vec3)) : NULL;
        const RuntimeScene3DBuilderMeshBounds bounds =
            runtime_scene_3d_builder_mesh_bounds(document, instance, pivot, positions);
        const bool smooth = document->vertex_normal_count == document->vertex_count &&
            runtime_scene_3d_builder_smooth_mesh_shading_enabled();

        memset(primitive, 0, sizeof(*primitive));
        primitive->kind = RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH;
        primitive->source.kind = RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH;
        primitive->source.sceneObjectIndex = scene_object_index;
        primitive->source.materialInstancePlusOne=instance->material_owner[0]?i+1:0;
        primitive->source.directLightSampleGroupPlusOne = instance->direct_light_sample_group_plus_one;
        primitive->shape.meshTransform.position = vec3(instance->position_x,instance->position_y,instance->position_z);
        primitive->shape.meshTransform.rotation = vec3(instance->rotation_x,instance->rotation_y,instance->rotation_z);
        primitive->shape.meshTransform.scale = vec3(instance->scale_x,instance->scale_y,instance->scale_z);
        primitive->shape.meshTransform.pivotScaled = pivot;
        primitive->shape.meshTransform.valid = true;
        snprintf(primitive->source.objectId,
                 sizeof(primitive->source.objectId),
                 "%s",
                 instance->object_id);

        for (size_t j = 0; j < document->triangle_count; ++j) {
            const CoreMeshAssetRuntimeTriangle* src = &document->triangles[j];
            Vec3 p0 = positions ? positions[src->a] :
                runtime_scene_3d_builder_transform_mesh_vertex(&document->vertices[src->a], instance, pivot);
            Vec3 p1 = positions ? positions[src->b] :
                runtime_scene_3d_builder_transform_mesh_vertex(&document->vertices[src->b], instance, pivot);
            Vec3 p2 = positions ? positions[src->c] :
                runtime_scene_3d_builder_transform_mesh_vertex(&document->vertices[src->c], instance, pivot);
            Vec3 tex0 = runtime_scene_3d_builder_object_texture_coord(p0, &bounds);
            Vec3 tex1 = runtime_scene_3d_builder_object_texture_coord(p1, &bounds);
            Vec3 tex2 = runtime_scene_3d_builder_object_texture_coord(p2, &bounds);
            Vec3 expected_normal = vec3_cross(vec3_sub(p1, p0), vec3_sub(p2, p0));
            double normal_len = vec3_length(expected_normal);
            if (normal_len <= 1e-18) continue;
            expected_normal = vec3_scale(expected_normal, 1.0 / normal_len);
            if (!runtime_scene_3d_builder_append_triangle_internal(scene,
                                                                   primitive_index,
                                                                   scene_object_index,
                                                                   p0,
                                                                   p1,
                                                                   p2,
                                                                   expected_normal,
                                                                   (int)j,
                                                                   false,
                                                                   bounds.valid,
                                                                   tex0,
                                                                   tex1,
                                                                   tex2)) {
                runtime_scene_3d_builder_set_diag("append mesh assets failed: triangle append failed");
                free(positions);
                RuntimeScene3D_Reset(scene);
                return false;
            }
            /* Odd reflections reverse winding, but the source solid's outside
             * stays outside. Preserve corner order and barycentric attributes. */
            if (instance->scale_x * instance->scale_y * instance->scale_z < 0.0) {
                RuntimeTriangle3D *dst = &scene->triangleMesh.triangles[scene->triangleMesh.triangleCount - 1];
                dst->normal = vec3_scale(dst->normal, -1.0);
            }
            if (smooth) {
                RuntimeTriangle3D* appended =
                    &scene->triangleMesh.triangles[scene->triangleMesh.triangleCount - 1];
                appended->vertexNormal0 = runtime_scene_3d_builder_transform_mesh_normal(
                    &document->vertices[src->a], instance);
                appended->vertexNormal1 = runtime_scene_3d_builder_transform_mesh_normal(
                    &document->vertices[src->b], instance);
                appended->vertexNormal2 = runtime_scene_3d_builder_transform_mesh_normal(
                    &document->vertices[src->c], instance);
                appended->hasVertexNormals =
                    vec3_length(appended->vertexNormal0) > 1e-9 &&
                    vec3_length(appended->vertexNormal1) > 1e-9 &&
                    vec3_length(appended->vertexNormal2) > 1e-9;
            }
            if(document->surface_corner_count==document->triangle_count*3 && document->surface_corners) {
                RuntimeTriangle3D *dst=&scene->triangleMesh.triangles[scene->triangleMesh.triangleCount-1];
                dst->surfaceCorners = RuntimeTriangleMesh3D_AllocateCorners(&scene->triangleMesh);
                if (!dst->surfaceCorners) {
                    runtime_scene_3d_builder_set_diag("mesh surface corner allocation failed");
                    free(positions);
                    RuntimeScene3D_Reset(scene);
                    return false;
                }
                dst->hasSurfaceUV=true;memcpy(dst->uvSetId,document->uv_set_id,sizeof(dst->uvSetId));
                Vec3 normals[3];
                for(int k=0;k<3;++k) {
                    CoreMeshAssetSurfaceCorner c=document->surface_corners[j*3+k];
                    CoreMeshAssetRuntimeVertex v={0};v.normal=c.normal;
                    Vec3 n=runtime_scene_3d_builder_transform_mesh_normal(&v,instance);
                    Vec3 t=runtime_scene_3d_builder_rotate_instance(vec3(c.tangent.x*instance->scale_x,c.tangent.y*instance->scale_y,c.tangent.z*instance->scale_z),instance);
                    t=vec3_normalize(vec3_sub(t,vec3_scale(n,vec3_dot(n,t))));
                    c.normal=(CoreObjectVec3){n.x,n.y,n.z};c.tangent=(CoreObjectVec3){t.x,t.y,t.z};
                    if(instance->scale_x*instance->scale_y*instance->scale_z<0) c.handedness=-c.handedness;
                    dst->surfaceCorners[k]=c;normals[k]=n;
                }
                dst->hasVertexNormals=true;dst->vertexNormal0=normals[0];dst->vertexNormal1=normals[1];dst->vertexNormal2=normals[2];
            }
            if (asset->procedural_surface_valid &&
                asset->procedural_material.valid &&
                asset->procedural_material.vertex_count ==
                    document->vertex_count) {
                RuntimeTriangle3D* appended =
                    &scene->triangleMesh
                         .triangles[scene->triangleMesh.triangleCount - 1];
                appended->hasProceduralSurfaceMaterial = true;
                appended->proceduralMaterial0 =
                    runtime_scene_3d_builder_procedural_material_vertex(
                        &asset->procedural_material.vertex_samples[src->a]);
                appended->proceduralMaterial1 =
                    runtime_scene_3d_builder_procedural_material_vertex(
                        &asset->procedural_material.vertex_samples[src->b]);
                appended->proceduralMaterial2 =
                    runtime_scene_3d_builder_procedural_material_vertex(
                        &asset->procedural_material.vertex_samples[src->c]);
            }
            if (asset->procedural_solid_material_valid) {
                RuntimeTriangle3D* appended =
                    &scene->triangleMesh
                         .triangles[scene->triangleMesh.triangleCount - 1];
                ProceduralSolidMaterialPreset material =
                    PROCEDURAL_SOLID_MATERIAL_DEFAULT;
                if (!ProceduralSolidMaterialBindingV1_Resolve(
                        &asset->procedural_solid_material_binding,
                        src->surface_group_id, &material, NULL)) {
                    runtime_scene_3d_builder_set_diag(
                        "append mesh assets failed: solid material region "
                        "resolution failed");
                    free(positions);
                    RuntimeScene3D_Reset(scene);
                    return false;
                }
                appended->hasRegionMaterial = true;
                appended->regionMaterialId = (int)material;
            }
            if (asset->procedural_solid_authored_material_valid) {
                RuntimeTriangle3D* appended =
                    &scene->triangleMesh
                         .triangles[scene->triangleMesh.triangleCount - 1];
                if (asset->procedural_solid_material_graph_valid &&
                    j <
                        asset->procedural_solid_composed_triangle_material_count) {
                    appended->hasRegionAuthoredMaterial = true;
                    appended->regionAuthoredMaterial =
                        asset->procedural_solid_composed_triangle_materials[
                            j];
                    if (asset->procedural_solid_material_runtime_program.valid) {
                        appended->proceduralSolidMaterialRuntimeProgram =
                            &asset->
                                procedural_solid_material_runtime_program;
                    }
                } else {
                    const ProceduralSolidAuthoredMaterialV1* authored =
                        runtime_mesh_asset_resolve_procedural_solid_authored_material(
                            asset, src->surface_group_id);
                    if (authored) {
                        appended->hasRegionAuthoredMaterial = true;
                        appended->regionAuthoredMaterial = authored->surface;
                    }
                }
            }
            appended_triangle_count += 1;
        }
        free(positions);
        runtime_scene_3d_builder_timing_mutable()->mesh_append_triangles_appended +=
            appended_triangle_count;
        if (appended_triangle_count <= 0) continue;
        if (!review_mesh_normals(scene->triangleMesh.triangles +
                                  (scene->triangleMesh.triangleCount - appended_triangle_count),
                                  appended_triangle_count, document)) {
            runtime_scene_3d_builder_set_diag("Cannot allocate mesh normal adjacency");
            RuntimeScene3D_Reset(scene);
            return false;
        }
        scene->primitiveCount += 1;
    }
    runtime_scene_3d_builder_timing_mutable()->mesh_append_expand_ms +=
        runtime_scene_3d_builder_elapsed_ms_since(&stage_start);
    scene->scope.triangleMeshEnabled = true;
    if (require_ready_bvh) {
        if (!runtime_scene_3d_builder_rebuild_prepared_accel(scene, mesh_assets) ||
            !runtime_scene_3d_builder_rebuild_bvh(scene)) {
            RuntimeScene3D_Reset(scene);
            return false;
        }
    }
    runtime_scene_3d_builder_timing_mutable()->mesh_append_total_ms +=
        runtime_scene_3d_builder_elapsed_ms_since(&total_start);
    return true;
}

bool runtime_scene_3d_builder_append_mesh_asset_set_at_t(
    RuntimeScene3D *scene, const RayTracingRuntimeMeshAssetSet *assets,
    bool require_ready_bvh, double normalized_t) {
    return runtime_scene_3d_builder_append_mesh_asset_set_for_shutter(
        scene, assets, require_ready_bvh, normalized_t, NULL);
}

bool runtime_scene_3d_builder_append_mesh_asset_set(
    RuntimeScene3D* scene,
    const RayTracingRuntimeMeshAssetSet* mesh_assets,
    bool require_ready_bvh) {
    return runtime_scene_3d_builder_append_mesh_asset_set_at_t(scene,
                                                              mesh_assets,
                                                              require_ready_bvh,
                                                              0.0);
}

bool RuntimeScene3DBuilder_AppendMeshAssetSet(
    RuntimeScene3D* scene,
    const RayTracingRuntimeMeshAssetSet* mesh_assets) {
    return runtime_scene_3d_builder_append_mesh_asset_set(scene, mesh_assets, true);
}
