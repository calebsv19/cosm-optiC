/* Procedural graphs and image compositions are mutually exclusive. The two
 * detail projections use the same immutable evaluator as the pigment graph.
 * Only dependencies of each requested output are evaluated at offset points. */
static int detail_copy_node(CoreSurfaceGraph *dest, const CoreSurfaceGraph *src,
                            int index, int remap[]) {
    if (remap[index] >= 0) return remap[index];
    CoreSurfaceGraphNode node = src->nodes[index];
    for (int i = 0; i < graph_node_arity(node.kind); ++i)
        node.inputs[i] = detail_copy_node(dest, src, node.inputs[i], remap);
    int slot = (int)dest->count++;
    dest->nodes[slot] = node;
    return remap[index] = slot;
}

static bool detail_project(CoreSurfaceGraph *dest, const CoreSurfaceGraph *src,
                           int scalar, int color) {
    int remap[CORE_SURFACE_GRAPH_MAX_NODES];
    for (int i = 0; i < CORE_SURFACE_GRAPH_MAX_NODES; ++i) remap[i] = -1;
    *dest = (CoreSurfaceGraph){.roughness_output = -1};
    /* The core's scalar result slot is named roughness. No finish conversion
     * or material assignment occurs in this projection. */
    if (scalar >= 0)
        dest->roughness_output = detail_copy_node(dest, src, scalar, remap);
    if (color >= 0)
        dest->color_output = detail_copy_node(dest, src, color, remap);
    else {
        /* The source always contains a color output outside a scalar DAG. */
        if (dest->count >= CORE_SURFACE_GRAPH_MAX_NODES) return false;
        dest->color_output = (int)dest->count;
        dest->nodes[dest->count++].kind = CORE_SG_COLOR;
    }
    return core_surface_graph_prepare(dest, NULL, 0);
}

#include "runtime_surface_layers.inc"

static bool finish_prepare(SurfaceGraph *s, FinishDetail *d, int offset, json_object *nodes, json_object *outputs) {
    int refs[DETAIL_COUNT];
    for (int i = 0; i < DETAIL_COUNT; ++i)
        refs[i] = graph_reference(nodes, field(outputs, detail_keys[offset+i]));
    int height = refs[DETAIL_HEIGHT], normal = refs[DETAIL_NORMAL];
    if (height < 0 && normal < 0) return true;
    d->assigned = true;
    d->scale = refs[DETAIL_SCALE] < 0 ? .0001 : s->program.nodes[refs[DETAIL_SCALE]].value[0];
    d->step = refs[DETAIL_STEP] < 0 ? .00005 : s->program.nodes[refs[DETAIL_STEP]].value[0];
    d->limit = refs[DETAIL_LIMIT] < 0 ? .25 : s->program.nodes[refs[DETAIL_LIMIT]].value[0];
    d->strength = refs[DETAIL_STRENGTH] < 0 ? 1 : s->program.nodes[refs[DETAIL_STRENGTH]].value[0];
    if (d->limit == 0 || d->strength == 0) return true;
    d->height = height >= 0 && d->scale > 0;
    d->normal = normal >= 0;
    d->mask = refs[DETAIL_COVERAGE] >= 0;
    return (!d->height || detail_project(&d->height_graph, &s->program, height, -1)) &&
           (!(d->mask || d->normal) ||
            detail_project(&d->center_graph, &s->program, refs[DETAIL_COVERAGE], normal));
}

static bool detail_prepare(SurfaceGraph *s, json_object *nodes, json_object *outputs) {
    GraphDetail *d = &s->detail;
    if (!finish_prepare(s,&d->common,0,nodes,outputs)) return false;
    for (int k=0; k<3; ++k) {
        if (!finish_prepare(s,&d->slot[k],(k+1)*DETAIL_COUNT,nodes,outputs)) return false;
        d->independent |= d->slot[k].assigned;
    }
    return true;
}

static bool finish_detail_apply(const FinishDetail *d, double coverage,
                         SurfaceNeighborhood *area, const SurfaceGraph *s, const HitInfo3D *hit, Vec3 normal,
                         const Vec3 gradients[3], const CoreSurfaceGraphQuery *q,
                         RuntimeMaterialPayload3D *out) {
    if (!d->height && !d->normal) return true;
    CoreSurfaceGraphResult center = {0};
    if ((d->mask || d->normal) && !surface_field_eval(area, &d->center_graph, q, &center))
        return false;
    out->graphDetail = true;
    out->detailCoverage = d->mask ? center.roughness :
        coverage;
    double gain = d->strength * out->detailCoverage;
    if (!(gain > 0)) return true;
    double slope[2] = {0};
    if (d->normal) {
        /* Encoded tangent normal, positive Z, neutral (.5,.5,1). */
        double z = 2 * center.color[2] - 1;
        if (z > 1e-6)
            for (int k = 0; k < 2; ++k) slope[k] = (1 - 2 * center.color[k]) / z;
    }
    if (d->height) {
        CoreSurfaceGraphResult value;
        if (!surface_field_eval(area, &d->height_graph, q, &value)) return false;
        out->microdetailHeight = value.roughness * d->scale * gain;
        Vec3 tangent = RuntimeMaterialPayload3D_DetailTangent(normal);
        Vec3 axes[] = {tangent, vec3_cross(normal, tangent)};
        for (int k = 0; k < 2; ++k) {
            Vec3 dir = axes[k];
            double axis[] = {dir.x, dir.y, dir.z}, h[2];
            double step = d->step;
            if (hit->hasPixelFootprint)
                step = fmax(step, .5 * hypot(vec3_dot(dir, hit->pixelDpDx),
                                            vec3_dot(dir, hit->pixelDpDy)) / s->world_scale);
            for (int j = 0; j < 2; ++j) {
                CoreSurfaceGraphQuery shifted = *q;
                double offset = j ? step : -step;
                for (int a = 0; a < 3; ++a) {
                    shifted.position[0][a] += offset * s->world_scale * vec3_dot(dir, gradients[a]);
                    shifted.position[1][a] += offset * axis[a];
                }
                if (!surface_field_eval(area, &d->height_graph, &shifted, &value)) return false;
                h[j] = value.roughness;
            }
            slope[k] += (h[1] - h[0]) * d->scale / (2 * step);
        }
    }
    /* Gate slope at the center. Differentiating coverage would build a wall
     * along every sharp material boundary, even for constant height. */
    double magnitude = hypot(slope[0], slope[1]);
    if (!isfinite(magnitude)) return false;
    if (magnitude == 0) return true;
    double ratio = magnitude * gain / d->limit;
    out->detailLimited = ratio > 1;
    double factor = gain / hypot(1, ratio);
    out->microdetailSlopeU = slope[0] * factor;
    out->microdetailSlopeV = slope[1] * factor;
    out->hasMicrodetailNormal = true;
    HitInfo3D basis = *hit;
    basis.shadingNormal = normal;
    return RuntimeMaterialPayload3D_ResolveShadingNormal(&basis, out);
}

/* Coverage chooses the visible finish. It must not attenuate that finish's
 * slopes a second time. Only the compatibility preview averages slopes. */
static bool detail_apply(SurfaceNeighborhood *area, const SurfaceGraph *s, const HitInfo3D *hit,
                         Vec3 normal, const Vec3 gradients[3], const CoreSurfaceGraphQuery *q,
                         RuntimeMaterialPayload3D *out) {
    const GraphDetail *d = &s->detail;
    double common = d->stacked || d->layers[0].active || d->layers[1].active ? out->layerCoverage : 1;
    if (!d->independent)
        return finish_detail_apply(&d->common,common,area,s,hit,normal,gradients,q,out);
    if (!out->finishCount) {
        const FinishDetail *base = d->slot[0].assigned ? &d->slot[0] : &d->common;
        return finish_detail_apply(base,base==&d->common ? common : 1,area,s,hit,normal,gradients,q,out);
    }
    for (int k=0; k<out->finishCount; ++k) {
        const FinishDetail *part = &d->slot[out->finishSlot[k]];
        RuntimeMaterialPayload3D local = s->base;
        if (!part->assigned) part = &d->common;
        if (!finish_detail_apply(part,part==&d->common ? common : 1,area,s,hit,normal,gradients,q,&local))
            return false;
        out->finishNormal[k] = local.hasMicrodetailNormal ? local.microdetailShadingNormal : normal;
        double a = out->finishArea[k];
        out->graphDetail |= local.graphDetail;
        out->detailLimited |= local.detailLimited;
        out->detailCoverage += a*local.detailCoverage;
        out->microdetailSlopeU += a*local.microdetailSlopeU;
        out->microdetailSlopeV += a*local.microdetailSlopeV;
        out->microdetailHeight += a*local.microdetailHeight;
    }
    if (out->microdetailSlopeU==0 && out->microdetailSlopeV==0) return true;
    out->hasMicrodetailNormal = true;
    HitInfo3D basis = *hit;
    basis.shadingNormal = normal;
    return RuntimeMaterialPayload3D_ResolveShadingNormal(&basis,out);
}
