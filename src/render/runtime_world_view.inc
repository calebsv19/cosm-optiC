/* Shared by ordinary expansion and deferred reads. */
static void mesh_attributes(RuntimeTriangle3D *dst, const CoreMeshAssetRuntimeDocument *document,
                            const RayTracingRuntimeMeshAssetInstance *instance, bool smooth,
                            size_t j, CoreMeshAssetSurfaceCorner *corners) {
    const CoreMeshAssetRuntimeTriangle *src = &document->triangles[j];
    /* Odd reflections reverse winding, but the source solid's outside
     * stays outside. Preserve corner order and barycentric attributes. */
    if (instance->scale_x * instance->scale_y * instance->scale_z < 0.0) {
        dst->normal = vec3_scale(dst->normal, -1.0);
    }
    if (smooth) {
        dst->vertexNormal0 = runtime_scene_3d_builder_transform_mesh_normal(
            &document->vertices[src->a], instance);
        dst->vertexNormal1 = runtime_scene_3d_builder_transform_mesh_normal(
            &document->vertices[src->b], instance);
        dst->vertexNormal2 = runtime_scene_3d_builder_transform_mesh_normal(
            &document->vertices[src->c], instance);
        dst->hasVertexNormals =
            vec3_length(dst->vertexNormal0) > 1e-9 &&
            vec3_length(dst->vertexNormal1) > 1e-9 &&
            vec3_length(dst->vertexNormal2) > 1e-9;
    }
    if(document->surface_corner_count==document->triangle_count*3 && document->surface_corners) {
        dst->surfaceCorners = corners;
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
}

/* The ordinary CLI holds the immutable loader set until its frame is freed.
 * A placement owns sampled positions and copies the complete evaluated pose. */
typedef struct {
    const CoreMeshAssetRuntimeDocument *doc;
    RayTracingRuntimeMeshAssetInstance instance;
    RuntimeScene3DBuilderMeshBounds bounds;
    Vec3 pivot;
    Vec3 *positions;
    int object;
    bool smooth;
} WorldPlacement;

typedef struct { int primitive, local; } WorldFace;
typedef struct {
    RuntimeWorldView3D view;
    WorldPlacement *placements;
    WorldFace *faces;
    int count;
} WorldFaces;

static Vec3 world_position(const WorldPlacement *p, size_t vertex) {
    return p->positions ? p->positions[vertex] :
        runtime_scene_3d_builder_transform_mesh_vertex(&p->doc->vertices[vertex],
                                                       &p->instance, p->pivot);
}

static void world_read(const RuntimeWorldView3D *view, int index, RuntimeFaceScratch3D *scratch, bool attributes) {
    const WorldFaces *world = (const WorldFaces *)view;
    WorldFace id = world->faces[index];
    const WorldPlacement *p = &world->placements[id.primitive];
    const CoreMeshAssetRuntimeTriangle *src = &p->doc->triangles[id.local];
    RuntimeTriangle3D *t = &scratch->triangle;
    *t = (RuntimeTriangle3D){0};
    t->p0 = world_position(p,src->a);
    t->p1 = world_position(p,src->b);
    t->p2 = world_position(p,src->c);
    t->primitiveIndex = id.primitive;
    t->sceneObjectIndex = p->object;
    t->localTriangleIndex = id.local;
    if (!attributes) return;
    t->normal = vec3_normalize(vec3_cross(vec3_sub(t->p1,t->p0),vec3_sub(t->p2,t->p0)));
    t->hasObjectTextureCoords = p->bounds.valid;
    t->objectTexture0 = runtime_scene_3d_builder_object_texture_coord(t->p0,&p->bounds);
    t->objectTexture1 = runtime_scene_3d_builder_object_texture_coord(t->p1,&p->bounds);
    t->objectTexture2 = runtime_scene_3d_builder_object_texture_coord(t->p2,&p->bounds);
    mesh_attributes(t,p->doc,&p->instance,p->smooth,id.local,scratch->corners);
}

static void world_release(RuntimeWorldView3D *view) {
    WorldFaces *world = (WorldFaces *)view;
    if (world->placements)
        for (int i = 0; i < world->count; ++i) free(world->placements[i].positions);
    free(world->placements);
    free(world->faces);
    free(world);
}

static WorldFaces *world_begin(int count, int faces) {
    WorldFaces *world = calloc(1,sizeof(*world));
    if (!world) return NULL;
    world->view = (RuntimeWorldView3D){world_read,world_release};
    world->count = count;
    world->placements = calloc((size_t)count,sizeof(*world->placements));
    world->faces = calloc((size_t)faces,sizeof(*world->faces));
    if (world->placements && world->faces) return world;
    world_release(&world->view);
    return NULL;
}

static bool world_eligible(const RuntimeScene3D *scene, const RayTracingRuntimeMeshAssetSet *assets) {
    if (!RuntimeMeshBLASCache3D_IndexedRequested() ||
        scene->primitiveCount || scene->triangleMesh.triangleCount || scene->triangleMesh.world ||
        animSettings.reviewNormals3D || runtime_scene_3d_builder_should_build_flattened_bvh() ||
        getenv("RAY_TRACING_NATIVE3D_DISABLE_DEFAULT_TLAS_BVH_SKIP")) return false;
    const RayTracingRuntimeCurveAssetSet *curves = ray_tracing_runtime_curve_assets_last();
    if (curves && curves->instance_count) return false;
    for (int i = 0; i < assets->asset_count; ++i) {
        const RayTracingRuntimeMeshAsset *a = &assets->assets[i];
        if (a->procedural_surface_valid || a->procedural_solid_material_valid ||
            a->procedural_solid_authored_material_valid) return false;
    }
    return true;
}
