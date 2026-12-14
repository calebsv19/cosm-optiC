#include "render/runtime_weather_field.h"
#include "render/runtime_opaque_response_3d.h"
#include "runtime_surface_neighborhood.inc"
/* Procedural sources use the evaluator's typed scalar inputs. Image
 * compositions have their own resource binding and never enter this path. */
static bool surface_field_eval(SurfaceNeighborhood *area, const CoreSurfaceGraph *program,
                               const CoreSurfaceGraphQuery *q, CoreSurfaceGraphResult *result) {
    CoreSurfaceGraphInputs inputs;
    bool bound = false;
    for (size_t i = 0; i < program->count; ++i) {
        const CoreSurfaceGraphNode *n = &program->nodes[i];
        if (n->kind != CORE_SG_IMAGE_SCALAR) continue;
        double anchored[3];
        const double *location=q->position[1];
        if (area->rest_origin && !n->world_space && n->value[0]==FIELD_WEATHER) {
            for (int a=0;a<3;++a) anchored[a]=q->position[0][a]+area->rest_origin[a];
            location=anchored;
        }
        double value = n->value[0] == FIELD_WEATHER ?
                       optic_weather(location,n->scale_m,n->sharpness,n->value[1],n->value[2],n->seed) :
                       n->value[0] == FIELD_UP ? q->normal[1][2] :
                       n->value[0] >= FIELD_CAVITY ? neighborhood_sample(area,(int)n->value[0],n->value[1]) :
                       (q->position[1][2] - n->value[1]) / (n->value[2] - n->value[1]);
        inputs.nodes[i] = (CoreSurfaceGraphInput){
            .kind = CORE_SG_IMAGE_SCALAR, .valid = true, .value = {fmin(1, fmax(0, value))}};
        bound = true;
    }
    return core_surface_graph_evaluate_with_inputs(program, q, bound ? &inputs : NULL, result);
}

/* Only multiplicative factors are safe early exits. A remap or a mix
 * between the field and the output can turn a zero back into coverage. */
static void layer_gates(GraphLayer *layer,const CoreSurfaceGraph *g,int mask) {
    bool needed[CORE_SURFACE_GRAPH_MAX_NODES] = {false};
    needed[mask]=true;
    for (size_t j=g->count; j>0; --j) {
        int i=g->order[j-1];
        if (!needed[i]) continue;
        const CoreSurfaceGraphNode *n=&g->nodes[i];
        if (n->kind==CORE_SG_MULTIPLY)
            needed[n->inputs[0]]=needed[n->inputs[1]]=true;
        if ((n->kind==CORE_SG_SCALAR || n->kind==CORE_SG_MASK_SHAPE) && n->value[0]==0)
            layer->disabled=true;
        if (n->kind==CORE_SG_IMAGE_SCALAR && n->value[0]==FIELD_UP) layer->needs_up=true;
    }
}

static bool layer_prepare(SurfaceGraph *s, json_object *nodes, json_object *outputs) {
    for (int i = 0; i < 2; ++i) {
        GraphLayer *layer = &s->detail.layers[i];
        const char *const *keys = &layer_keys[i * LAYER_PORTS];
        int mask = graph_reference(nodes, field(outputs, keys[LAYER_COVERAGE]));
        if (mask < 0) continue;
        int pigment = graph_reference(nodes, field(outputs, keys[LAYER_COLOR]));
        int finish = graph_reference(nodes, field(outputs, keys[LAYER_ROUGHNESS]));
        int reflection = graph_reference(nodes, field(outputs, keys[LAYER_REFLECTION]));
        int f0 = graph_reference(nodes, field(outputs, keys[LAYER_F0]));
        layer->dielectric = f0 >= 0;
        if (layer->dielectric) reflection = f0;
        layer->active = true;
        layer_gates(layer,&s->program,mask);
        if (layer->disabled) continue;
        layer->pigment = pigment >= 0;
        layer->finish = finish >= 0;
        layer->reflection = reflection < 0 ? -1 : s->program.nodes[reflection].value[0];
        if (!detail_project(&layer->cover, &s->program, mask, pigment) ||
            (layer->finish && !detail_project(&layer->rough, &s->program, finish, -1)))
            return false;
    }
    return true;
}

static double layer_mix(double base, double over, double t) {
    return t >= 1 ? over : base + t * (over - base);
}

static void layer_finish(RuntimeMaterialPayload3D *out, const GraphLayer *layer,
                         const CoreSurfaceGraphResult *sample, double roughness, double t) {
    MaterialBSDF *b = &out->bsdf;
    if (layer->pigment) {
        out->baseColorR = b->baseColorR = layer_mix(out->baseColorR, sample->color[0], t);
        out->baseColorG = b->baseColorG = layer_mix(out->baseColorG, sample->color[1], t);
        out->baseColorB = b->baseColorB = layer_mix(out->baseColorB, sample->color[2], t);
        b->albedo = .2126*b->baseColorR + .7152*b->baseColorG + .0722*b->baseColorB;
    }
    if (layer->finish) {
        double a = b->roughness, r = roughness;
        /* Weight the GGX width by the reflected portion. Otherwise a
         * faint matte deposit broadens the full substrate highlight. */
        double base = out->hasAuthoredDielectricF0 ? out->authoredDielectricF0 : b->specWeight;
        double over = layer->reflection < 0 ? base : layer->reflection;
        double energy = layer_mix(base, over, t);
        double fraction = energy > 0 ? t * over / energy : t;
        b->roughness = sqrt(layer_mix(a*a, r*r, fmin(1, fraction)));
    }
    if (layer->reflection >= 0) {
        if (out->hasAuthoredDielectricF0) {
            out->authoredDielectricF0 = layer_mix(out->authoredDielectricF0, layer->reflection, t);
        } else {
            b->specWeight = layer_mix(b->specWeight, layer->reflection, t);
            b->reflectivity = layer_mix(b->reflectivity, layer->reflection, t);
            b->diffuseWeight = layer_mix(b->diffuseWeight, 1 - layer->reflection, t);
            b->weightSum = b->specWeight + b->diffuseWeight;
            b->model = b->specWeight > 0 ? MATERIAL_BSDF_GGX : MATERIAL_BSDF_LAMBERT;
        }
    }
}

static bool layer_apply(SurfaceNeighborhood *area, const GraphDetail *detail, const CoreSurfaceGraphQuery *q,
                        RuntimeMaterialPayload3D *out) {
    out->finishCount = 0;
    CoreSurfaceGraphResult saved[OPTIC_MAX_FINISHES-1], widths[OPTIC_MAX_FINISHES-1];
    int count = detail->stacked ? OPTIC_MAX_FINISHES-1 : 2;
    for (int i = 0; i < count; ++i) {
        int slot=detail->alias[i] ? detail->alias[i]-1 : i;
        const GraphLayer *layer = &detail->layers[slot];
        if (!layer->active || layer->disabled || (layer->needs_up && q->normal[1][2]<=0)) continue;
        CoreSurfaceGraphResult sample;
        if (slot!=i) sample=saved[slot];
        else {
            if (!surface_field_eval(area, &layer->cover, q, &sample)) return false;
            if (detail->stacked) saved[i]=sample;
        }
        double t = sample.roughness;
        /* Use instance order even when identical finish programs share a slot.
         * Interpolate realized travel first, then classify the hit. */
        if (area->coat_depths && area->coat_depths[i]>0)
            t = area->cut < area->coat_depths[i] ? 1 : 0;
        if (!(t > 0)) continue;
        out->layerCoverage += (1 - out->layerCoverage) * t;
        CoreSurfaceGraphResult finish = {0};
        if (slot!=i) finish=widths[slot];
        else {
            if (layer->finish && !surface_field_eval(area, &layer->rough, q, &finish)) return false;
            if (detail->stacked) widths[i]=finish;
        }
        /* Store the visible area of each opaque component. For disconnected
         * channels the new finish inherits the underlying effective value. */
        if (out->finishCount == 0 && t < 1 &&
            RuntimeOpaqueResponse3D_Resolve(out,NULL,&out->finishes[0])) {
            out->finishCount = 1;
            out->finishArea[0] = 1;
            out->finishSlot[0] = 0;
        }
        if (t >= 1) out->finishCount = 0;
        RuntimeMaterialPayload3D pure = *out;
        if (layer->dielectric) pure.hasAuthoredDielectricF0 = true;
        layer_finish(&pure,layer,&sample,finish.roughness,1);
        if (RuntimeOpaqueResponse3D_Resolve(&pure,NULL,&out->finishes[out->finishCount])) {
            for (int k=0; k<out->finishCount; ++k) out->finishArea[k] *= 1-t;
            out->finishSlot[out->finishCount] = (unsigned char)(slot+1);
            out->finishArea[out->finishCount++] = t;
        }
        if (layer->dielectric && t >= 1) out->hasAuthoredDielectricF0 = true;
        layer_finish(out,layer,&sample,finish.roughness,t);
    }
    return true;
}
