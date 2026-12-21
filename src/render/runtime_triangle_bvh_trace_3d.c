#include "render/runtime_triangle_bvh_internal_3d.h"

static atomic_uint_fast64_t g_trace_calls;
static atomic_uint_fast64_t g_trace_hits;
static atomic_uint_fast64_t g_trace_misses;
static atomic_uint_fast64_t g_trace_overflows;
static atomic_uint_fast64_t g_flat_fallback_calls;
static atomic_uint_fast64_t g_overflow_fallback_calls;
static atomic_uint_fast64_t g_node_visits;
static atomic_uint_fast64_t g_leaf_visits;
static atomic_uint_fast64_t g_aabb_tests;
static atomic_uint_fast64_t g_aabb_hits;
static atomic_uint_fast64_t g_triangle_tests;
static atomic_uint_fast64_t g_triangle_hits;
static atomic_uint_fast64_t g_max_stack_depth;
static atomic_bool g_trace_stats_enabled;
static atomic_int g_traversal_stack_limit;

static bool runtime_triangle_bvh_trace_stats_enabled(void) {
    return atomic_load_explicit(&g_trace_stats_enabled, memory_order_relaxed);
}

static void runtime_triangle_bvh_counter_add(atomic_uint_fast64_t* counter,
                                             uint64_t value) {
    if (!runtime_triangle_bvh_trace_stats_enabled()) return;
    atomic_fetch_add_explicit(counter, value, memory_order_relaxed);
}

static uint64_t runtime_triangle_bvh_counter_load(const atomic_uint_fast64_t* counter) {
    return atomic_load_explicit(counter, memory_order_relaxed);
}

static void runtime_triangle_bvh_counter_store(atomic_uint_fast64_t* counter,
                                               uint64_t value) {
    atomic_store_explicit(counter, value, memory_order_relaxed);
}

static void runtime_triangle_bvh_counter_max(atomic_uint_fast64_t* counter,
                                             uint64_t value) {
    if (!runtime_triangle_bvh_trace_stats_enabled()) return;
    uint64_t current = atomic_load_explicit(counter, memory_order_relaxed);
    while (current < value &&
           !atomic_compare_exchange_weak_explicit(counter,
                                                  &current,
                                                  value,
                                                  memory_order_relaxed,
                                                  memory_order_relaxed)) {
    }
}

static int runtime_triangle_bvh_traversal_stack_limit(void) {
    int limit = atomic_load_explicit(&g_traversal_stack_limit, memory_order_relaxed);
    if (limit <= 0 || limit > RUNTIME_TRIANGLE_BVH_MAX_STACK) {
        return RUNTIME_TRIANGLE_BVH_MAX_STACK;
    }
    return limit;
}

void RuntimeTriangleBVH3D_ResetTraceStats(void) {
    atomic_store_explicit(&g_trace_stats_enabled, true, memory_order_relaxed);
    runtime_triangle_bvh_counter_store(&g_trace_calls, 0u);
    runtime_triangle_bvh_counter_store(&g_trace_hits, 0u);
    runtime_triangle_bvh_counter_store(&g_trace_misses, 0u);
    runtime_triangle_bvh_counter_store(&g_trace_overflows, 0u);
    runtime_triangle_bvh_counter_store(&g_flat_fallback_calls, 0u);
    runtime_triangle_bvh_counter_store(&g_overflow_fallback_calls, 0u);
    runtime_triangle_bvh_counter_store(&g_node_visits, 0u);
    runtime_triangle_bvh_counter_store(&g_leaf_visits, 0u);
    runtime_triangle_bvh_counter_store(&g_aabb_tests, 0u);
    runtime_triangle_bvh_counter_store(&g_aabb_hits, 0u);
    runtime_triangle_bvh_counter_store(&g_triangle_tests, 0u);
    runtime_triangle_bvh_counter_store(&g_triangle_hits, 0u);
    runtime_triangle_bvh_counter_store(&g_max_stack_depth, 0u);
}

void RuntimeTriangleBVH3D_SnapshotTraceStats(RuntimeTriangleBVH3DTraceStats* out_stats) {
    if (!out_stats) return;
    memset(out_stats, 0, sizeof(*out_stats));
    out_stats->enabled = runtime_triangle_bvh_trace_stats_enabled();
    out_stats->traceCalls = runtime_triangle_bvh_counter_load(&g_trace_calls);
    out_stats->traceHits = runtime_triangle_bvh_counter_load(&g_trace_hits);
    out_stats->traceMisses = runtime_triangle_bvh_counter_load(&g_trace_misses);
    out_stats->traceOverflows = runtime_triangle_bvh_counter_load(&g_trace_overflows);
    out_stats->flatFallbackCalls = runtime_triangle_bvh_counter_load(&g_flat_fallback_calls);
    out_stats->overflowFallbackCalls =
        runtime_triangle_bvh_counter_load(&g_overflow_fallback_calls);
    out_stats->nodeVisits = runtime_triangle_bvh_counter_load(&g_node_visits);
    out_stats->leafVisits = runtime_triangle_bvh_counter_load(&g_leaf_visits);
    out_stats->aabbTests = runtime_triangle_bvh_counter_load(&g_aabb_tests);
    out_stats->aabbHits = runtime_triangle_bvh_counter_load(&g_aabb_hits);
    out_stats->triangleTests = runtime_triangle_bvh_counter_load(&g_triangle_tests);
    out_stats->triangleHits = runtime_triangle_bvh_counter_load(&g_triangle_hits);
    out_stats->maxStackDepth = runtime_triangle_bvh_counter_load(&g_max_stack_depth);
}

void RuntimeTriangleBVH3D_DisableTraceStats(void) {
    atomic_store_explicit(&g_trace_stats_enabled, false, memory_order_relaxed);
}

void RuntimeTriangleBVH3D_RecordFlatFallback(bool due_to_overflow) {
    atomic_fetch_add_explicit(&g_flat_fallback_calls, 1u, memory_order_relaxed);
    if (due_to_overflow) {
        atomic_fetch_add_explicit(&g_overflow_fallback_calls, 1u, memory_order_relaxed);
    }
}

void RuntimeTriangleBVH3D_SetTraversalStackLimitForTests(int max_stack_depth) {
    atomic_store_explicit(&g_traversal_stack_limit, max_stack_depth, memory_order_relaxed);
}

/* A zero reciprocal marks a parallel slab, including signed zero. Bounds already include their conservative margin. */
static inline double slab_inverse(double d) {
    return fabs(d) <= 1e-12 ? 0.0 : 1.0 / d;
}

#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
/* The two lanes follow sibling bounds in near-order traversal. Keep the
 * scalar parallel-slab test for zero and near-zero direction components. */
static inline unsigned intersect_siblings(const Ray3D *ray,const double inv[3],
    const RuntimeTriangleBVH3DNode *a,const RuntimeTriangleBVH3DNode *b,
    double low,double high,double *left,double *right) {
    double margin=1e-9*fmax(1.0,fmax(fabs(low),fabs(high)));
    float64x2_t enter=vdupq_n_f64(low-margin),exit=vdupq_n_f64(high+margin);
    const double origin[]={ray->origin.x,ray->origin.y,ray->origin.z};
    const float64x2_t lo[]={{a->min.x,b->min.x},{a->min.y,b->min.y},{a->min.z,b->min.z}};
    const float64x2_t hi[]={{a->max.x,b->max.x},{a->max.y,b->max.y},{a->max.z,b->max.z}};
    uint64x2_t valid=vdupq_n_u64(UINT64_MAX);
    for (int k=0;k<3;k++) {
        float64x2_t o=vdupq_n_f64(origin[k]);
        if (inv[k]==0) {
            valid=vandq_u64(valid,vandq_u64(vcleq_f64(lo[k],o),vcleq_f64(o,hi[k])));
            continue;
        }
        float64x2_t x=vmulq_n_f64(vsubq_f64(lo[k],o),inv[k]);
        float64x2_t y=vmulq_n_f64(vsubq_f64(hi[k],o),inv[k]);
        /* The two lanes share a direction sign. */
        enter=vmaxq_f64(enter,inv[k]<0 ? y:x);
        exit=vminq_f64(exit,inv[k]<0 ? x:y);
    }
    valid=vandq_u64(valid,vcleq_f64(enter,exit));
    *left=vgetq_lane_f64(enter,0);
    *right=vgetq_lane_f64(enter,1);
    unsigned mask=(vgetq_lane_u64(valid,0)&1u)|(vgetq_lane_u64(valid,1)&2u);
    runtime_triangle_bvh_counter_add(&g_aabb_tests,2u);
    runtime_triangle_bvh_counter_add(&g_aabb_hits,(mask&1u)+(mask>>1));
    return mask;
}
#endif

static bool runtime_triangle_bvh_intersect_aabb(const Ray3D* ray,
                                                const double inverse[3],
                                                Vec3 min,
                                                Vec3 max,
                                                double t_min,
                                                double t_max,
                                                double* out_t_enter) {
    double interval_epsilon =
        1e-9 * fmax(1.0, fmax(fabs(t_min), fabs(t_max)));
    double enter = t_min - interval_epsilon;
    double exit = t_max + interval_epsilon;
    const double origins[3] = {ray->origin.x, ray->origin.y, ray->origin.z};
    const double mins[3] = {min.x, min.y, min.z};
    const double maxs[3] = {max.x, max.y, max.z};

    runtime_triangle_bvh_counter_add(&g_aabb_tests, 1u);
    for (int axis = 0; axis < 3; ++axis) {
        double padded_min = mins[axis], padded_max = maxs[axis];
        if (inverse[axis] == 0.0) {
            if (origins[axis] < padded_min || origins[axis] > padded_max) {
                return false;
            }
            continue;
        }
        double inv_dir = inverse[axis];
        double t0 = (padded_min - origins[axis]) * inv_dir;
        double t1 = (padded_max - origins[axis]) * inv_dir;
        if (t0 > t1) {
            double tmp = t0;
            t0 = t1;
            t1 = tmp;
        }
        if (t0 > enter) enter = t0;
        if (t1 < exit) exit = t1;
        if (enter > exit) return false;
    }

    if (out_t_enter) *out_t_enter = enter;
    runtime_triangle_bvh_counter_add(&g_aabb_hits, 1u);
    return true;
}

static bool runtime_triangle_bvh_hit_better(const BVHCandidate* candidate,
                                            const BVHCandidate* best,
                                            bool found) {
    if (!candidate) return false;
    if (!found || !best) return true;
    /* Opposing boundaries of one solid are ordered crossings, even when
     * closer than the display-oriented identity tie tolerance. Skipping the
     * nearer exit can turn the next face into an impossible second entry. */
    if (candidate->primitiveIndex == best->primitiveIndex &&
        candidate->boundaryEntering != best->boundaryEntering &&
        candidate->t != best->t) return candidate->t < best->t;
    if (candidate->t < best->t - 1e-9) return true;
    if (fabs(candidate->t - best->t) <= 1e-9 &&
        candidate->triangleIndex > best->triangleIndex) {
        return true;
    }
    return false;
}

RuntimeTriangleBVH3DTraceResult RuntimeTriangleBVH3D_Candidate(
    const RuntimeTriangleMesh3D* mesh,
    const RuntimeIndexedBLAS3D *indexed,
    const Ray3D* ray,
    double t_min,
    double t_max,
    BVHCandidate* out_hit, BVHAcceptHit accept, void *context) {
    int stack[RUNTIME_TRIANGLE_BVH_MAX_STACK];
    double tested_enter[RUNTIME_TRIANGLE_BVH_MAX_STACK];
    int stack_count = 0;
    int stack_limit = runtime_triangle_bvh_traversal_stack_limit();
    BVHCandidate best_hit;
    bool found = false;
    const RuntimeTriangleBVH3D *bvh = indexed ? indexed->bvh :
        (RuntimeTriangleMesh3D_HasReadyBVH(mesh) ? mesh->bvh : NULL);
    if (!bvh || !ray || !out_hit) {
        return RUNTIME_TRIANGLE_BVH_3D_TRACE_MISS;
    }

    runtime_triangle_bvh_counter_add(&g_trace_calls, 1u);
    const double inverse[3] = {slab_inverse(ray->direction.x),
                               slab_inverse(ray->direction.y),
                               slab_inverse(ray->direction.z)};

    tested_enter[stack_count] = NAN; /* Root has no parent test. */
    stack[stack_count++] = 0;
    runtime_triangle_bvh_counter_max(&g_max_stack_depth, (uint64_t)stack_count);
    while (stack_count > 0) {
        int node_index = stack[--stack_count];
        double entry = tested_enter[stack_count];
        double current_limit = found ? fmin(t_max, best_hit.t + 1e-9) : t_max;
        const RuntimeTriangleBVH3DNode* node = NULL;
        double node_enter = 0.0;
        if (node_index < 0 || node_index >= bvh->nodeCount) continue;
        node = &bvh->nodes[node_index];
        runtime_triangle_bvh_counter_add(&g_node_visits, 1u);
        /* Sibling tests already bounded all three slabs. A smaller upper
         * limit can only remove candidates. Keep the conservative margin
         * and tie policy. Only the root lacks a parent entry. */
        if (entry > current_limit + 1e-9*fmax(1.0,fmax(fabs(t_min),fabs(current_limit)))) continue;
        if (node_index == 0 && !runtime_triangle_bvh_intersect_aabb(ray, inverse,
                                                 node->min,
                                                 node->max,
                                                 t_min,
                                                 found ? fmin(t_max, best_hit.t + 1e-9) : t_max,
                                                 &node_enter)) {
            continue;
        }

        if (node->count > 0) {
            runtime_triangle_bvh_counter_add(&g_leaf_visits, 1u);
            for (int i = 0; i < node->count; ++i) {
                int triangle_index = bvh->indices[node->start + i];
                BVHCandidate hit;
                runtime_triangle_bvh_counter_add(&g_triangle_tests, 1u);
                RuntimeTriangle3D geometry;
                const RuntimeTriangle3D *triangle;
                if (indexed) {
                    /* Same candidate kernel and tie policy. Shading attributes
                     * are never read until the authoritative world remap. */
                    const RuntimeIndexedFace3D *face = &indexed->faces[triangle_index];
                    geometry.p0 = indexed->positions[face->a];
                    geometry.p1 = indexed->positions[face->b];
                    geometry.p2 = indexed->positions[face->c];
                    geometry.localTriangleIndex = face->localIndex;
                    geometry.primitiveIndex = -1;
                    triangle = &geometry;
                } else {
                    triangle = &mesh->triangles[triangle_index];
                }
                if (!RuntimeRay3D_TriangleCandidate(ray,
                                                    triangle,
                                                    triangle_index,
                                                    t_min,
                                                    found ? fmin(t_max, best_hit.t + 1e-9) : t_max,
                                                    indexed != NULL, &hit)) {
                    continue;
                }
                runtime_triangle_bvh_counter_add(&g_triangle_hits, 1u);
                if (accept && accept(&hit,context)) {
                    *out_hit=hit;
                    runtime_triangle_bvh_counter_add(&g_trace_hits,1u);
                    return RUNTIME_TRIANGLE_BVH_3D_TRACE_HIT;
                }
                if (runtime_triangle_bvh_hit_better(&hit, &best_hit, found)) {
                    best_hit = hit;
                    found = true;
                }
            }
            continue;
        }

        if (node->left >= 0 && node->right >= 0) {
            double left_enter = 0.0;
            double right_enter = 0.0;
#if defined(__aarch64__) && defined(__ARM_NEON)
            unsigned mask=intersect_siblings(ray,inverse,&bvh->nodes[node->left],
                &bvh->nodes[node->right],t_min,current_limit,&left_enter,&right_enter);
            bool hit_left=(mask&1u)!=0,hit_right=(mask&2u)!=0;
#else
            bool hit_left = runtime_triangle_bvh_intersect_aabb(
                ray, inverse,
                bvh->nodes[node->left].min,
                bvh->nodes[node->left].max,
                t_min,
                found ? fmin(t_max, best_hit.t + 1e-9) : t_max,
                &left_enter);
            bool hit_right = runtime_triangle_bvh_intersect_aabb(
                ray, inverse,
                bvh->nodes[node->right].min,
                bvh->nodes[node->right].max,
                t_min,
                found ? fmin(t_max, best_hit.t + 1e-9) : t_max,
                &right_enter);
#endif
            if (hit_left && hit_right) {
                int near_node = left_enter <= right_enter ? node->left : node->right;
                int far_node = left_enter <= right_enter ? node->right : node->left;
                if (stack_count + 2 > stack_limit) {
                    atomic_fetch_add_explicit(&g_trace_overflows, 1u, memory_order_relaxed);

                    return RUNTIME_TRIANGLE_BVH_3D_TRACE_OVERFLOW;
                }
                tested_enter[stack_count] = left_enter <= right_enter ? right_enter : left_enter;
                stack[stack_count++] = far_node;
                tested_enter[stack_count] = left_enter <= right_enter ? left_enter : right_enter;
                stack[stack_count++] = near_node;
                runtime_triangle_bvh_counter_max(&g_max_stack_depth, (uint64_t)stack_count);
            } else if (hit_left) {
                if (stack_count + 1 > stack_limit) {
                    atomic_fetch_add_explicit(&g_trace_overflows, 1u, memory_order_relaxed);

                    return RUNTIME_TRIANGLE_BVH_3D_TRACE_OVERFLOW;
                }
                tested_enter[stack_count] = left_enter;
                stack[stack_count++] = node->left;
                runtime_triangle_bvh_counter_max(&g_max_stack_depth, (uint64_t)stack_count);
            } else if (hit_right) {
                if (stack_count + 1 > stack_limit) {
                    atomic_fetch_add_explicit(&g_trace_overflows, 1u, memory_order_relaxed);

                    return RUNTIME_TRIANGLE_BVH_3D_TRACE_OVERFLOW;
                }
                tested_enter[stack_count] = right_enter;
                stack[stack_count++] = node->right;
                runtime_triangle_bvh_counter_max(&g_max_stack_depth, (uint64_t)stack_count);
            }
        }
    }

    if (!found) {

        runtime_triangle_bvh_counter_add(&g_trace_misses, 1u);
        return RUNTIME_TRIANGLE_BVH_3D_TRACE_MISS;
    }
    *out_hit = best_hit;
    runtime_triangle_bvh_counter_add(&g_trace_hits, 1u);
    return RUNTIME_TRIANGLE_BVH_3D_TRACE_HIT;
}

RuntimeTriangleBVH3DTraceResult RuntimeTriangleBVH3D_TraceFirstHitStatus(
    const RuntimeTriangleMesh3D *mesh,const Ray3D *ray,double t_min,double t_max,HitInfo3D *out) {
    if (!out) return RUNTIME_TRIANGLE_BVH_3D_TRACE_MISS;
    BVHCandidate winner;
    RuntimeTriangleBVH3DTraceResult status=RuntimeTriangleBVH3D_Candidate(mesh,NULL,ray,t_min,t_max,&winner,NULL,NULL);
    if (status==RUNTIME_TRIANGLE_BVH_3D_TRACE_HIT)
        RuntimeRay3D_ResolveCandidate(ray,&mesh->triangles[winner.triangleIndex],&winner,out);
    else HitInfo3D_Reset(out);
    return status;
}

bool RuntimeTriangleBVH3D_TraceFirstHit(const RuntimeTriangleMesh3D* mesh,
                                        const Ray3D* ray,
                                        double t_min,
                                        double t_max,
                                        HitInfo3D* out_hit) {
    return RuntimeTriangleBVH3D_TraceFirstHitStatus(mesh, ray, t_min, t_max, out_hit) ==
           RUNTIME_TRIANGLE_BVH_3D_TRACE_HIT;
}
