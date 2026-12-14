/* One hit-local cache. No retained pointers to scene geometry or mutable
 * cross-thread state. A flat swatch has open sky and no nearby obstacles. */
typedef struct {
    double radius;
    bool ring_valid, sky_valid, near_valid;
    double cavity, convex, curvature, sky, proximity;
} ProbeResults;
typedef struct {
    const HitInfo3D *hit;
    const double *rest_origin;
    const double *coat_depths;
    double cut;
    double scale;
    unsigned count;
    ProbeResults cache[4];
} SurfaceNeighborhood;

/* Keep separate radii even when layer, finish and relief projections visit
 * them in different orders. A miss just recomputes, never interpolates. */
static ProbeResults *probe_results(SurfaceNeighborhood *h, double radius) {
    unsigned capacity = sizeof(h->cache)/sizeof(h->cache[0]);
    for (unsigned i=0; i<h->count; ++i)
        if (h->cache[i].radius == radius) return &h->cache[i];
    unsigned slot = h->count < capacity ? h->count++ : capacity-1;
    h->cache[slot] = (ProbeResults){.radius=radius};
    return &h->cache[slot];
}

static bool neighborhood_trace(const SurfaceNeighborhood *h, Vec3 p, Vec3 dir,
                               double length, HitInfo3D *sample) {
    Ray3D ray = RuntimeRay3D_Make(p, dir);
    return RuntimeRay3D_TraceSceneFirstHit(h->hit->probeScene, &ray,
                                           length * 1e-5, length, sample);
}

static double neighborhood_sample(SurfaceNeighborhood *h, int field_id, double meters) {
    if (!h->hit->probeScene) return field_id == FIELD_SKY ? 1 : 0;
    double r = meters * h->scale;
    ProbeResults *result = probe_results(h,r);
    Vec3 n = h->hit->hasUnperturbedShadingNormal ? h->hit->unperturbedShadingNormal :
                                                  h->hit->shadingNormal;
    Vec3 p = h->hit->position;
    HitInfo3D sample;
    if (field_id == FIELD_SKY) {
        if (!result->sky_valid) {
            result->sky_valid = true;
            Vec3 origin = vec3_add(p, vec3_scale(h->hit->geometricNormal, r * 1e-5));
            result->sky = neighborhood_trace(h, origin, vec3(0,0,1), r, &sample) ? 0 : 1;
        }
        return result->sky;
    }
    if (field_id == FIELD_PROXIMITY) {
        if (!result->near_valid) {
            result->near_valid = true;
            result->proximity = neighborhood_trace(h, p, n, r, &sample) ? 1 - sample.t/r : 0;
        }
        return result->proximity;
    }
    if (!result->ring_valid) {
        result->ring_valid = true;
        result->cavity = result->convex = result->curvature = 0;
        Vec3 u = RuntimeMaterialPayload3D_DetailTangent(n), v = vec3_cross(n,u);
        /* Signed departure from the tangent plane at a physical radius.
         * Opposing probes cancel tilt. Misses count as unsupported edges. */
        double signed_height = 0;
        for (int i=0; i<8; ++i) {
            double a = i * (M_PI/4);
            Vec3 tangent = vec3_add(vec3_scale(u,cos(a)),vec3_scale(v,sin(a)));
            Vec3 origin = vec3_add(p,vec3_scale(vec3_add(n,tangent),r));
            double height = -1;
            if (neighborhood_trace(h,origin,vec3_scale(n,-1),2*r,&sample) &&
                sample.sceneObjectIndex == h->hit->sceneObjectIndex)
                height = 1 - sample.t/r;
            signed_height += height/8;
            result->curvature += fabs(height)/8;
        }
        result->cavity = fmax(0,signed_height);
        result->convex = fmax(0,-signed_height);
    }
    return field_id == FIELD_CAVITY ? result->cavity :
           field_id == FIELD_CONVEX ? result->convex : result->curvature;
}
