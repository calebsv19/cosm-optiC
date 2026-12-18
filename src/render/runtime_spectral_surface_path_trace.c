#include "runtime_spectral_native_transport.h"
#include "runtime_spectral_glass.h"
#include "runtime_spectral_surface_path_internal.h"
#include "runtime_spectral_surface_path_budget.h"
#include "render/runtime_spectral_observer.h"
#include "render/runtime_spectral_volume.h"
#include "app/ray_tracing_sha256.h"
#include "render/runtime_incident_light_3d.h"
#include "render/runtime_specular_bsdf_3d.h"
#include "render/runtime_dielectric_transport_3d.h"
#include "render/runtime_scene_accel_3d_internal.h"
#include <float.h>
#include <math.h>
#include <json-c/json.h>
#include <stdlib.h>
#include <string.h>

static double mis_weight(double a, double b) {
    if (!(a > 0)) return 0;
    double ratio = b / a;
    return 1 / (1 + ratio * ratio);
}

static bool box_interval(Vec3 lower,Vec3 upper,Ray3D ray,
                            double distance, double *lo, double *hi) {
    *lo = 0;
    *hi = distance;
    double origin[] = {ray.origin.x, ray.origin.y, ray.origin.z};
    double dir[] = {ray.direction.x, ray.direction.y, ray.direction.z};
    double low[] = {lower.x, lower.y, lower.z};
    double high[] = {upper.x, upper.y, upper.z};
    for (int i = 0; i < 3; ++i) {
        if (fabs(dir[i]) < 1e-15) {
            if (origin[i] < low[i] || origin[i] >= high[i]) return false;
        } else {
            double a = (low[i] - origin[i]) / dir[i], b = (high[i] - origin[i]) / dir[i];
            *lo = fmax(*lo, fmin(a, b));
            *hi = fmin(*hi, fmax(a, b));
        }
    }
    return *lo < *hi;
}

static double transmission(const RuntimeSpectralSurfacePath *context, Ray3D ray,
                           double distance, double sigma_t) {
    const RuntimeSpectralSurfacePathConfig *p = &context->profile->surface_path;
    if (p->thermal_volume.id[0])
        return spectral_thermal_segment(context,ray,distance,0,false,INFINITY).transmittance;
    double a, b;
    return p->medium && box_interval(p->medium_lo,p->medium_hi, ray, distance, &a, &b)
        ? exp(-sigma_t * (b - a)) : 1;
}

static double boundary_epsilon(Vec3 position) {
    double scale = fmax(1, fmax(fabs(position.x), fmax(fabs(position.y), fabs(position.z))));
    return 64 * DBL_EPSILON * scale;
}

static bool source_visible(const RuntimeSpectralSurfacePath *context, Vec3 at, const SourceSample *s,
                           double minimum, const char **blocked) {
    const RuntimeScene3D *scene=context->scene;
    *blocked=NULL;
    if (!s->valid) return false;
    HitInfo3D obstruction;
    Ray3D ray = RuntimeRay3D_Make(at, s->direction);
    double limit = isfinite(s->distance) ? s->distance - minimum
                                        : RUNTIME_RAY_3D_UNBOUNDED_SCENE_DISTANCE;
    const RuntimeSpectralSurfacePathConfig *p=&context->profile->surface_path;
    if (!p->trace_enabled && !p->ember.id[0] && !s->ember)
        return !RuntimeSceneAcceleration3D_Occluded(scene,&ray,minimum,limit);
    bool hit=RuntimeRay3D_TraceSceneFirstHit(scene, &ray, minimum, limit, &obstruction);
    if (!s->ember && spectral_ember_intersection(context, ray, minimum) <
        (hit ? obstruction.t : limit)) {
        *blocked=context->profile->surface_path.ember.id;
    } else if (hit) {
        *blocked=scene->primitives[obstruction.primitiveIndex].source.objectId;
    }
    return !*blocked;
}

static void add_signal(PathSignal *s, double value, int depth, int volume) {
    if (volume) {
        s->volume += value;
        int group=volume==1?0:volume==2?1:volume<=4?2:3;
        s->volume_order[group]+=value;
    }
    else if (depth == 0) s->direct += value;
    else s->indirect += value;
    if (!volume && depth < SPECTRAL_PATH_DEPTHS) s->depth[depth] += value;
}

static double thermal_light_contribution(const RuntimeSpectralThermalVolume *grid,
    const SpectralThermalLight *light, Vec3 position, double nm, double beta,
    double response, int depth, int volume_events, RuntimeSpectralSurfacePathReadout *stats,
    RuntimeSpectralSurfacePathReadout *trace) {
    ++stats->thermal_volume_light_samples;
    double value=beta*response*light->radiance/light->pdf;
    if (value>0) ++stats->thermal_volume_light_contributions;
    RuntimeSpectralPathEvent *e=spectral_path_event(trace,"thermal_volume_light",grid->id,
        value>0?"integrated_emission":"zero_contribution",position,light->direction,nm,beta,beta,depth,volume_events);
    if (e) {
        e->light_pdf=light->pdf;e->source_weight=light->radiance;
        e->bsdf_fcos=response;e->mis_weight=1;e->transmittance=1;e->contribution=value;
        if (light->occluder) snprintf(e->occluder_id,sizeof(e->occluder_id),"%s",light->occluder);
        snprintf(e->component,sizeof(e->component),"%s",volume_events?"volume":depth?"surface_indirect":"direct");
    }
    return value;
}

static bool glass_interface(const RuntimeSpectralGlass *profile,double nm,bool inside,
                            const HitInfo3D *hit,Vec3 direction,RuntimeDielectricTransport3D *event) {
    const RuntimeMaterialPayload3D material = {.hasGlassTransportOverride=true};
    double ior=spectral_element_index(profile,nm);
    double from=inside?ior:1,to=inside?1:ior;
    if (!RuntimeDielectricTransport3D_ResolveSmoothHit(&material,hit,direction,from,to,event)
        || event->entering==inside) return false;
    if (!event->totalInternalReflection) event->fresnel *= 1-profile->reflection_reduction;
    return true;
}

/* On the first straight camera segment an achromatic screen has no
 * wavelength-dependent throughput. Deposits already include emission,
 * spectral sampling and optical losses. Integrate their CIE moments once. */
static Vec3 screen_moment(const RuntimeSpectralSurfacePath *context,
                          const RuntimeSpectralPathReadout *query,double factor) {
    RuntimeSpectralDepositColor c={0};
    unsigned long long candidates=0;
    if (factor>0)
        for (int b=0;b<context->caustic_stats.band_count;b++)
            RuntimeSpectralSurfaceMap_Gather(context->caustic_map,context->photon_profile,
                context->scene,query,b,&candidates,NULL,NULL,&c);
    return vec3_scale(c.xyz,factor);
}

typedef enum {GLASS_ROULETTE,GLASS_SPLIT_REFLECT,GLASS_SPLIT_TRANSMIT} GlassBranch;
static bool glass_step(const RuntimeSpectralGlass *p,const HitInfo3D *hit,Vec3 normal,
    RuntimeDielectricTransport3D event,double nm,Ray3D *ray,PathRandom *rng,double *beta,bool *inside,
    int depth,int volume_events,GlassBranch branch,RuntimeSpectralSurfacePathReadout *stats,
    RuntimeSpectralSurfacePathReadout *trace) {
    double before = *beta;
    double tr = *inside ? exp(-spectral_glass_extinction(p,nm) * hit->t) : 1;
    *beta *= tr;
    bool reflected=event.totalInternalReflection || spectral_path_random(rng)<event.fresnel;
    if (branch!=GLASS_ROULETTE) {
        reflected=branch==GLASS_SPLIT_REFLECT;
        *beta*=reflected?event.fresnel:1-event.fresnel;
    }
    Vec3 next = reflected ? event.reflectionDir : event.refractionDir;
    if (reflected) {
        ++stats->glass_reflections;
        if (event.totalInternalReflection) ++stats->glass_tir;
    } else {
        ++stats->glass_transmissions;
        *inside = !*inside;
        double eta=event.etaFrom/event.etaTo;
        *beta *= eta*eta; /* Camera radiance transport across the interface. */
    }
    double epsilon = (vec3_dot(next,normal)<0 ? -1 : 1)*boundary_epsilon(hit->position);
    *ray = RuntimeRay3D_Make(vec3_add(hit->position,vec3_scale(normal,epsilon)),next);
    RuntimeSpectralPathEvent *e = spectral_path_event(trace,"dielectric",p->id,
        branch!=GLASS_ROULETTE?(reflected?"split_reflection":"split_transmission"):
        event.totalInternalReflection?"total_internal_reflection":reflected?"fresnel_reflection":"fresnel_transmission",
        hit->position,next,nm,before,*beta,depth,volume_events);
    if (e) {
        e->normal=normal;e->distance=hit->t;e->reflectance=event.fresnel;e->transmittance=tr;
        e->bsdf_pdf=reflected?event.fresnel:1-event.fresnel;
        e->continuation_weight=before>0?*beta/before:0;
    }
    return reflected;
}

typedef struct {
    int depth,previous_depth,volume_events,event;
    double previous_pdf;
    bool inside_glass,delta_tail,after_diffuse,last_nondelta_volume;
    bool skip_medium,skip_gather;
    int glass_reflections,glass_transmissions;
} PathContinuation;
typedef struct { int medium,glass; } SplitBudget;

static Vec3 primary_surface_view(int mode, const PathMaterial *m, const HitInfo3D *hit,
                                 const SourceSample *light, bool visible) {
    Vec3 smooth = hit->hasUnperturbedShadingNormal ? hit->unperturbedShadingNormal : hit->shadingNormal;
    double value = 0;
    switch (mode) {
    case VIEW_GEOMETRIC:
    case VIEW_SMOOTH:
    case VIEW_SHADING: {
        Vec3 n = mode == VIEW_GEOMETRIC ? hit->geometricNormal :
                 mode == VIEW_SMOOTH ? smooth : hit->normal;
        return vec3_scale(vec3_add(n, vec3(1,1,1)), .5);
    }
    case VIEW_BASE_COLOR: return m->base_color;
    case VIEW_ROUGHNESS: value=m->ggx.roughness; break;
    case VIEW_SPECULAR_WEIGHT: value=m->specular; break;
    case VIEW_LAYER_COVERAGE: value=m->layer_coverage; break;
    case VIEW_COVERAGE: value=m->coverage; break;
    case VIEW_HEIGHT_MM: value=fabs(m->height)*1000; break;
    case VIEW_SLOPE: value=hypot(m->slope_u,m->slope_v); break;
    case VIEW_DEVIATION: value=acos(fmin(1,fmax(-1,vec3_dot(smooth,hit->normal))))*2/M_PI; break;
    case VIEW_LIMITED: value=m->limited; break;
    case VIEW_REJECTION:
        if (!light->valid) return vec3(0,0,0);
        if (!visible) return vec3(0,0,1);
        if (vec3_dot(hit->geometricNormal,light->direction)<=0) return vec3(1,1,0);
        if (vec3_dot(smooth,light->direction)>0 && vec3_dot(hit->normal,light->direction)<=0)
            return vec3(1,0,0);
        break;
    }
    value=fmin(1,fmax(0,value));
    return vec3(value,value,value);
}

/* A sampled window direction is only a proposal. Follow the actual
 * transport (including intervening glass) with the mixture density. */
static bool sample_continuation(const RuntimeSpectralSurfacePath *context,
    const PathMaterial *material,const HitInfo3D *hit,Vec3 position,Vec3 view,
    double nm,double guide,PathRandom *rng,Vec3 *next,double *pdf,double *weight) {
    if (!guide) return spectral_path_material_sample(material,hit,view,rng,next,pdf,weight);
    double fcos,area_pdf;
    if (spectral_path_random(rng)<guide) {
        SourceSample sample=spectral_path_sample_source(context,position,nm,rng);
        if (!sample.valid) return false;
        *next=sample.direction;
        area_pdf=sample.pdf;
        fcos=spectral_path_material_eval(material,hit,view,*next,pdf);
    } else {
        if (!spectral_path_material_sample(material,hit,view,rng,next,pdf,weight)) return false;
        Ray3D projected=RuntimeRay3D_Make(position,*next);
        area_pdf=spectral_path_source_pdf(context,projected,spectral_path_source_intersection(context,projected));
        fcos=(*pdf)*(*weight);
    }
    *pdf=(1-guide)*(*pdf)+guide*area_pdf;
    *weight=*pdf>0 ? fcos/(*pdf) : 0;
    return *pdf>0 && isfinite(*weight);
}

static PathSignal trace_path(const RuntimeSpectralSurfacePath *context, Ray3D ray, double nm,
    RuntimeSpectralMeasure measure,PathContinuation state,double initial_beta,SplitBudget *budget,
    PathRandom *rng, RuntimeSpectralSurfacePathReadout *stats, RuntimeSpectralSurfacePathReadout *trace) {
    const RuntimeSpectralSurfacePathConfig *p=&context->profile->surface_path;
    const RuntimeScene3D *scene=context->scene;
    PathSignal signal={0};
    double beta=initial_beta,previous_pdf=state.previous_pdf;
    int native_interior = -1;
    int depth=state.depth,previous_depth=state.previous_depth,volume_events=state.volume_events;
    bool inside_glass=state.inside_glass,delta_tail=state.delta_tail,after_diffuse=state.after_diffuse,last_nondelta_volume=state.last_nondelta_volume;
    /* Only the single-object route admits recursive splits. */
    const RuntimeSpectralGlass *interior=inside_glass ? context->bindings[context->glass_primitive].glass : NULL;
    const int reserve=spectral_glass_reserve(context->profile);
    int gr=state.glass_reflections,gt=state.glass_transmissions;
    double sigma_a=p->medium ? RuntimeSpectralCurve_Value(&p->sigma_a,nm) : 0;
    double sigma_s=p->medium ? RuntimeSpectralCurve_Value(&p->sigma_s,nm) : 0;
    double sigma_t=sigma_a+sigma_s;
    double phase_g=p->thermal_volume.id[0] ? p->thermal_volume.g : p->g;
    ++stats->paths;
    for (int event=state.event;event<32;++event) {
        bool skip_medium=state.skip_medium && event==state.event;
        bool skip_gather=state.skip_gather && event==state.event;
        spectral_path_random_event(rng,(unsigned)event);
        HitInfo3D hit;
        /* A volume collision is not a surface hit. An exterior collision
         * can be arbitrarily close to the lens, and must see its first face. */
        /* Opaque hardware can approach a dielectric arbitrarily closely.
         * Apply the same world-space offset and t_min to opaque and delta
         * continuations so a nearby entry face remains in the ray interval. */
        bool near_boundary=delta_tail || context->glass_primitive>=0;
        double minimum=near_boundary ? boundary_epsilon(ray.origin) : 1e-7;
        SpectralPrimary *primary=event==0 ? rng->primary : NULL;
        bool found;
        if (primary && rng->reuse_primary) {
            found=primary->found;
            if (found) hit=primary->hit;
        } else {
            found=RuntimeRay3D_TraceSceneFirstHit(scene,&ray,minimum,RUNTIME_RAY_3D_UNBOUNDED_SCENE_DISTANCE,&hit);
            if (primary) {
                primary->resolved=false;
                primary->found=found;
                if (found) primary->hit=hit;
            }
        }
        double source_t=spectral_path_source_intersection(context,ray);
        double distance=found ? hit.t : INFINITY;
        double ember_t=spectral_ember_intersection(context,ray,minimum);
        bool ember_first=ember_t < fmin(distance,source_t);
        bool light_first=source_t<distance;
        distance=fmin(ember_t,fmin(distance,source_t));
        bool scatter=false;
        Vec3 position=ray.origin;
        /* Integrate the mapped specular-to-medium source along this camera
         * segment. The analog walk below samples different paths that continue
         * through a real medium collision. Both stop at the next boundary. */
        if (!skip_gather && !inside_glass && context->volume_caustics && sigma_s>0) {
            double response;
            if (!RuntimeSpectralSurfaceMap_AreaVolumeResponse(context->caustic_map,context->photon_profile,
                                                            ray,distance,nm,measure,&response)) {
                signal.failed=true;return signal;
            }
            double value=beta*response;
            signal.volume+=value;
            signal.volume_caustic+=value;
            if (value>0) {
                RuntimeSpectralPathEvent *e=spectral_path_event(trace,"photon_volume_gather","","specular_to_fog",
                    ray.origin,ray.direction,nm,beta,beta,depth,volume_events);
                if(e) {e->contribution=value;snprintf(e->component,sizeof(e->component),"volume_caustic");}
            }
        }
        if (!skip_medium && !inside_glass && p->medium && sigma_t>0) {
            double a,b;
            if (box_interval(p->medium_lo,p->medium_hi,ray,distance,&a,&b)) {
                if (sigma_s==0) {
                    double before=beta,tr=exp(-sigma_a*(b-a));
                    beta*=tr;
                    RuntimeSpectralPathEvent *e=spectral_path_event(trace,"transmission","","beer_lambert",ray.origin,ray.direction,nm,before,beta,depth,volume_events);
                    if(e) {e->distance=b-a;e->transmittance=tr;e->absorption_per_m=sigma_a;}
                } else if (budget->medium>0 && (sigma_s/sigma_t)*(-expm1(-sigma_t*(b-a)))>0) {
                    --budget->medium;
                    SpectralMediumSplit split=spectral_medium_split(sigma_a,sigma_s,b-a,spectral_path_random(rng));
                    RuntimeSpectralPathEvent *e=spectral_path_event(trace,"medium_split","","ballistic_and_scattered",ray.origin,ray.direction,nm,beta,beta*split.scattered,depth,volume_events);
                    if(e) {e->distance=b-a;e->transmittance=split.ballistic;e->continuation_weight=split.scattered;e->bsdf_pdf=split.conditional_pdf;e->absorption_per_m=sigma_a;e->scattering_per_m=sigma_s;}
                    if(split.ballistic>0) {
                        PathRandom child=*rng;spectral_path_random_fork(&child,UINT64_C(0x8ebc6af09c88c6e3));
                        PathContinuation next={depth,previous_depth,volume_events,event,previous_pdf,inside_glass,delta_tail,after_diffuse,last_nondelta_volume,true,true,gr,gt};
                        ++stats->medium_splits;
                        PathSignal ballistic=trace_path(context,ray,nm,measure,next,beta*split.ballistic,budget,&child,stats,trace);
                        spectral_path_signal_accumulate(&signal,&ballistic);
                        if(signal.failed)return signal;
                    }
                    beta*=split.scattered;
                    position=vec3_add(ray.origin,vec3_scale(ray.direction,a+split.distance));
                    scatter=true;++volume_events;++stats->volume_events;
                } else {
                    double flight=-log(fmax(1e-15,1-spectral_path_random(rng)))/sigma_t;
                    if(flight<b-a) {
                        position=vec3_add(ray.origin,vec3_scale(ray.direction,a+flight));
                        if(spectral_path_random(rng)>=sigma_s/sigma_t) {
                            ++stats->absorbed;++stats->medium_absorbed;
                            spectral_path_event(trace,"terminated","","medium_absorption",position,ray.direction,nm,beta,0,depth,volume_events);
                            return signal;
                        }
                        scatter=true;++volume_events;++stats->volume_events;
                    }
                }
            }
        }
        if (p->thermal_volume.id[0]) {
            const RuntimeSpectralThermalVolume *volume=&p->thermal_volume;
            /* Camera and delta edges own directly viewed volume emission.
             * Non-delta edges are reserved for explicit angular light sampling. */
            double flight=volume->scatters ? -log1p(-spectral_path_random(rng)) : INFINITY;
            SpectralThermalSegment segment=spectral_thermal_segment(context,ray,distance,nm,
                event==0 || delta_tail,flight);
            if (segment.radiance>0) {
                double value=beta*segment.radiance;
                ++stats->thermal_volume_segments;
                spectral_nonscattered_add(&signal,value,previous_depth,volume_events,after_diffuse,gr,gt);
                add_signal(&signal,value,previous_depth,volume_events);
                RuntimeSpectralPathEvent *e=spectral_path_event(trace,"thermal_volume_segment",volume->id,
                    "integrated_emission",ray.origin,ray.direction,nm,beta,beta,depth,volume_events);
                if (e) {e->transmittance=segment.transmittance;e->contribution=value;}
            }
            if (!volume->scatters) {
                beta*=segment.transmittance;
            } else if (isfinite(segment.collision_t)) {
                position=vec3_add(ray.origin,vec3_scale(ray.direction,segment.collision_t));
                double extinction=segment.absorption_per_m+segment.scattering_per_m;
                if (spectral_path_random(rng)>=segment.scattering_per_m/extinction) {
                    ++stats->absorbed;++stats->medium_absorbed;
                    spectral_path_event(trace,"terminated",volume->id,"medium_absorption",
                        position,ray.direction,nm,beta,0,depth,volume_events);
                    return signal;
                }
                scatter=true;++volume_events;++stats->volume_events;++stats->thermal_volume_scattering;
                sigma_a=segment.absorption_per_m;sigma_s=segment.scattering_per_m;
            }
        }
        if (!scatter && ember_first) {
            Vec3 point=vec3_add(ray.origin,vec3_scale(ray.direction,ember_t));
            double pdf=spectral_ember_pdf(context,ray.origin,ray.direction,ember_t);
            double radiance=pdf>0 ? spectral_ember_radiance(context,nm) : 0;
            double weight=event==0 || delta_tail ? 1 : mis_weight(previous_pdf,pdf);
            double value=beta*radiance*weight;
            ++stats->surface_events;
            if (radiance>0) {
                ++stats->source_hit;
                spectral_nonscattered_add(&signal,value,previous_depth,volume_events,after_diffuse,gr,gt);
                add_signal(&signal,value,previous_depth,volume_events);
            } else {
                ++stats->absorbed;
                ++stats->surface_absorbed;
            }
            RuntimeSpectralPathEvent *e=spectral_path_event(trace,"terminated",p->ember.id,
                radiance>0?"thermal_ember_hit":"ember_absorption",point,ray.direction,nm,beta,0,depth,volume_events);
            if (e) {
                e->distance=ember_t;e->bsdf_pdf=previous_pdf;e->light_pdf=pdf;
                e->mis_weight=weight;e->source_weight=radiance;e->contribution=value;
                snprintf(e->component,sizeof(e->component),"%s",previous_depth?"surface_indirect":"direct");
            }
            return signal;
        }
        const RuntimeSpectralGlass *glass=found && !light_first ? context->bindings[hit.primitiveIndex].glass : NULL;
        if (inside_glass && glass && glass!=interior) {
            signal.failure_object=glass->id;
            signal.failure_reason="overlapping dielectric interiors";
            signal.failed=true;return signal;
        }
        if (inside_glass && !found && !light_first) {
            signal.failure_object=interior->id;
            signal.failure_reason="ray escaped closed dielectric";
            signal.failed=true;return signal;
        }
        if (inside_glass && !glass) {
            beta*=exp(-spectral_glass_extinction(interior,nm)*distance);
        }
        if (!scatter && glass) {
            ++stats->surface_events;
            if (!spectral_can_continue(p->max_depth,reserve,depth,gr+gt+1)) {
                ++stats->limited;++stats->depth_limited;
                spectral_path_event(trace,"terminated",glass->id,"surface_depth_limit",
                                    hit.position,ray.direction,nm,beta,0,depth,volume_events);
                return signal;
            }
            Vec3 normal=HitInfo3D_BoundaryNormal(&hit);
            RuntimeDielectricTransport3D crossing;
            if (!glass_interface(glass,nm,inside_glass,&hit,ray.direction,&crossing)) {
                signal.failure_object=glass->id;
                signal.failure_reason=inside_glass?"expected dielectric exit":"expected dielectric entry";
                signal.failed=true;return signal;
            }
            GlassBranch branch=GLASS_ROULETTE;
            if (p->glass_split_first && event==0 && crossing.hasRefraction &&
                !crossing.totalInternalReflection && crossing.fresnel>0 && crossing.fresnel<1) {
                Ray3D reflected_ray=ray;
                PathRandom reflected_rng=*rng;
                bool reflected_inside=false;
                double reflected_beta=beta;
                glass_step(glass,&hit,normal,crossing,nm,&reflected_ray,&reflected_rng,
                           &reflected_beta,&reflected_inside,depth,volume_events,GLASS_SPLIT_REFLECT,stats,trace);
                ++stats->first_interface_splits;
                spectral_path_random_fork(&reflected_rng,UINT64_C(0xe7037ed1a0b428db));
                PathSignal reflected=trace_path(context,reflected_ray,nm,measure,(PathContinuation){.depth=1,.event=1,.delta_tail=true,.glass_reflections=1},reflected_beta,budget,
                                               &reflected_rng,stats,trace);
                reflected.volume+=signal.volume;
                reflected.volume_caustic+=signal.volume_caustic;
                for(int k=0;k<4;++k)reflected.volume_order[k]+=signal.volume_order[k];
                signal=reflected;
                if (signal.failed) return signal;
                branch=GLASS_SPLIT_TRANSMIT;
            } else if (budget->glass>0 &&
                       /* Reserve the exit split for camera-to-glass visibility.
                        * Diffuse/scattered paths retain ordinary Fresnel sampling;
                        * their map ownership and estimator weights do not change. */
                       (!p->glass_split_camera_exit || (inside_glass && !after_diffuse && volume_events==0)) &&
                       crossing.hasRefraction &&
                       !crossing.totalInternalReflection && crossing.fresnel>0 && crossing.fresnel<1) {
                --budget->glass;
                Ray3D reflected_ray=ray;PathRandom child=*rng;
                bool reflected_inside=inside_glass;double reflected_beta=beta;
                glass_step(glass,&hit,normal,crossing,nm,&reflected_ray,&child,&reflected_beta,
                    &reflected_inside,depth,volume_events,GLASS_SPLIT_REFLECT,stats,trace);
                spectral_path_random_fork(&child,UINT64_C(0x589965cc75374cc3)^((uint64_t)event<<32));
                PathContinuation next={depth+1,depth,volume_events,event+1,previous_pdf,reflected_inside,true,after_diffuse,last_nondelta_volume,false,false,gr+1,gt};
                ++stats->internal_interface_splits;
                PathSignal reflected=trace_path(context,reflected_ray,nm,measure,next,reflected_beta,budget,&child,stats,trace);
                spectral_path_signal_accumulate(&signal,&reflected);
                if(signal.failed)return signal;
                branch=GLASS_SPLIT_TRANSMIT;
            }
            bool reflected=glass_step(glass,&hit,normal,crossing,nm,&ray,rng,&beta,&inside_glass,
                       depth,volume_events,branch,stats,trace);
            interior=inside_glass ? glass : NULL;
            if(reflected)++gr;else ++gt;
            previous_depth=depth++;
            delta_tail=true;
        } else if(scatter) {
            SpectralVolumeProposal proposal=spectral_volume_proposal(context,position,volume_events);
            SourceSample light=proposal.active ? spectral_volume_sample_light(context,position,&proposal,rng) :
                spectral_path_sample_source(context,position,nm,rng);
            const char *blocked=NULL;
            double shadow_minimum=context->glass_primitive>=0 ? boundary_epsilon(position) : 1e-7;
            bool visible=source_visible(context,position,&light,shadow_minimum,&blocked);
            const char *light_id=spectral_path_source_id(context,&light);
            RuntimeSpectralPathEvent *e=spectral_path_event(trace,"light_sample",light_id,visible?"visible":light.valid?"occluded":"zero_source",position,light.direction,nm,beta,beta,depth,volume_events);
            if(e) {
                e->integrated_light=light.delta;e->distant_source=!isfinite(light.distance);
                e->distance=isfinite(light.distance)?light.distance:0;e->selection_pdf=light.selection_pdf;e->stratum_pdf=light.stratum_pdf;
                if(blocked)snprintf(e->occluder_id,sizeof(e->occluder_id),"%s",blocked);
            }
            double nee_value=0;
            if(visible) {
                double f=spectral_volume_phase(phase_g,vec3_dot(ray.direction,light.direction));
                double q=spectral_volume_direction_pdf(phase_g,ray.direction,light.direction,&proposal);
                double tr=transmission(context,RuntimeRay3D_Make(position,light.direction),light.distance,sigma_t);
                double weight=light.delta ? 1 : mis_weight(light.pdf,q);
                double value=beta*tr*f/light.pdf*weight*light.weight;
                nee_value=value;
                add_signal(&signal,value,depth,volume_events);
                if(e) {e->bsdf_fcos=f;e->bsdf_pdf=q;e->light_pdf=light.pdf;e->mis_weight=weight;e->contribution=value;e->source_weight=light.weight;e->transmittance=tr;snprintf(e->component,sizeof(e->component),"%s",volume_events?"volume":depth?"surface_indirect":"direct");}
            }
            spectral_volume_diagnostic(p,stats,position,volume_events,proposal.rectangle?2:proposal.active?1:0,visible?2:light.valid?1:0,nee_value);
            if (p->thermal_volume.emitting_cells) {
                SpectralThermalLight flame=spectral_thermal_sample_light(context,position,nm,rng);
                double phase=spectral_volume_phase(phase_g,vec3_dot(ray.direction,flame.direction));
                double value=thermal_light_contribution(&p->thermal_volume,&flame,position,nm,beta,
                    phase,depth,volume_events,stats,trace);
                add_signal(&signal,value,depth,volume_events);
            }
            double u=spectral_path_random(rng),v=spectral_path_random(rng);
            double before=beta,f;
            Vec3 next=spectral_volume_sample_direction(phase_g,ray.direction,&proposal,u,v,&previous_pdf,&f);
            if(proposal.active)beta*=f/previous_pdf;
            previous_depth=depth;
            e=spectral_path_event(trace,"volume","",proposal.active?(proposal.rectangle?"rectangle_mis_scatter":proposal.light_only?"light_only_scatter":"light_mis_scatter"):"hg_scatter",position,next,nm,before,beta,depth,volume_events);
            if(e) {e->bsdf_fcos=f;e->bsdf_pdf=previous_pdf;
                e->light_pdf=spectral_volume_light_pdf(&proposal,next);
                e->continuation_weight=proposal.active?f/previous_pdf:1;
                e->absorption_per_m=sigma_a;e->scattering_per_m=sigma_s;}
            ray=RuntimeRay3D_Make(position,next);
            delta_tail=false;
            last_nondelta_volume=true;
        } else if(light_first || !found) {
            double pdf=spectral_path_source_pdf(context,ray,source_t),value=0,weight=0;
            /* The competing light technique belongs to the last non-delta vertex.
             * Surface vertices retain their area proposal; delta chains use weight one. */
            if(last_nondelta_volume && !delta_tail) {
                SpectralVolumeProposal proposal=spectral_volume_proposal(context,ray.origin,volume_events);
                if(proposal.active)pdf=spectral_volume_light_pdf(&proposal,ray.direction);
            }
            bool owned_by_map=context->caustic_map && delta_tail &&
                (last_nondelta_volume ? context->volume_caustics : after_diffuse);
            if(((p->sky && !found)||light_first) && pdf>0) {
                if (owned_by_map) {
                    /* The last non-delta interaction is supplied by its map:
                     * either a matte surface or the first medium scatter. */
                    ++stats->replaced_source_hits;
                    if(last_nondelta_volume)++stats->replaced_volume_source_hits;
                    signal.replaced_source+=beta;
                } else {
                    weight=event==0 || delta_tail ? 1 : mis_weight(previous_pdf,pdf);
                    value=beta*weight*(context->area_spectrum ? RuntimeSpectral_Value(context->area_spectrum,nm,measure) : 1);
                    if (p->disk_count) value*=spectral_studio_gain(p,ray.direction);
                    spectral_nonscattered_add(&signal,value,previous_depth,volume_events,after_diffuse,gr,gt);
                    if(last_nondelta_volume && !delta_tail)
                        spectral_volume_diagnostic(p,stats,ray.origin,volume_events,false,3,value);
                    add_signal(&signal,value,previous_depth,volume_events);
                }
                ++stats->source_hit;
            } else ++stats->dark_escape;
            RuntimeSpectralPathEvent *e=spectral_path_event(trace,"terminated",pdf>0?(p->sky?"sky":"area"):"",pdf>0?(owned_by_map?
                "source_hit_owned_by_map":"source_hit"):"dark_escape",ray.origin,ray.direction,nm,beta,0,depth,volume_events);
            if(e) {e->bsdf_pdf=previous_pdf;e->light_pdf=pdf;e->mis_weight=weight;e->contribution=value;snprintf(e->component,sizeof(e->component),"%s",volume_events?"volume":previous_depth?"surface_indirect":"direct");}
            ++stats->escaped;return signal;
        } else {
            PathMaterial material;
            if(!spectral_path_material(context,&hit,nm,&material,primary)) {
                signal.failure_object=scene->primitives[hit.primitiveIndex].source.objectId;
                signal.failure_reason="unsupported opaque material";
                signal.failed=true;
                spectral_path_event(trace,"terminated",scene->primitives[hit.primitiveIndex].source.objectId,"unsupported_material",hit.position,ray.direction,nm,beta,0,depth,volume_events);
                return signal;
            }
            const char *id=scene->primitives[hit.primitiveIndex].source.objectId;
            Vec3 normal=HitInfo3D_BoundaryNormal(&hit),view=vec3_scale(ray.direction,-1);
            bool front=vec3_dot(normal,view)>0;
            bool exiting = native_interior == hit.primitiveIndex;
            if (exiting) beta *= exp(-material.absorption_per_m * hit.t);
            if (material.emission > 0) {
                const RuntimeEmissiveLightSet3D *set = &scene->emissiveLightSet;
                double pdf = native_emitter_pdf(set, native_emitter(set,hit.triangleIndex),ray.direction,hit.t);
                double weight = !event || delta_tail || !pdf ? 1 : mis_weight(previous_pdf,pdf);
                double value = beta * material.emission * fabs(vec3_dot(hit.normal,view)) * weight;
                spectral_nonscattered_add(&signal,value,previous_depth,volume_events,after_diffuse,gr,gt);
                add_signal(&signal,value,previous_depth,volume_events);
                if (value > 0) ++stats->native_emission_hits;
                RuntimeSpectralPathEvent *emitted = spectral_path_event(trace,"surface_emission",id,
                    "native_rgb_emission",hit.position,ray.direction,nm,beta,beta,depth,volume_events);
                if (emitted) { emitted->contribution=value; emitted->mis_weight=weight; emitted->light_pdf=pdf; }
            }
            // Choose one lobe with its physical mixture probability. A ray
            // leaving the same solid already paid the coverage on entry.
            if (material.transmission > 0 && (exiting || spectral_path_random(rng) < material.transmission)) {
                ++stats->surface_events;
                if (!spectral_can_continue(p->max_depth,reserve,depth,gr+gt+1)) {
                    ++stats->limited; ++stats->depth_limited; return signal;
                }
                bool reflected = false;
                double before = beta;
                if (!native_glass_step(&material,&hit,exiting,&ray,rng,&beta,&reflected)) {
                    ++stats->absorbed; ++stats->bsdf_rejected; return signal;
                }
                if (reflected) { ++gr; ++stats->glass_reflections; }
                else {
                    ++gt; ++stats->glass_transmissions;
                    native_interior = exiting || material.thin_walled ? -1 : hit.primitiveIndex;
                }
                spectral_path_event(trace,"dielectric",id,reflected?"native_reflection":"native_transmission",
                                    hit.position,ray.direction,nm,before,beta,depth,volume_events);
                previous_depth=depth++;
                delta_tail=true;
                continue;
            }
            int thermal = spectral_thermal_plane_index(context, hit.primitiveIndex);
            if (measure!=SPECTRAL_LINE && thermal >= 0 && context->thermal_planes[thermal].emits &&
                (front || p->emission[thermal].two_sided)) {
                double pdf=spectral_path_thermal_pdf(context,thermal,normal,ray.direction,hit.t);
                double weight=event==0 || delta_tail ? 1 : mis_weight(previous_pdf,pdf);
                double radiance=spectral_path_thermal_radiance(context,thermal,hit.position,nm);
                double value=beta*radiance*weight;
                spectral_nonscattered_add(&signal,value,previous_depth,volume_events,after_diffuse,gr,gt);
                add_signal(&signal,value,previous_depth,volume_events);
                if (radiance>0) ++stats->thermal_surface_hits;
                RuntimeSpectralPathEvent *emitted=spectral_path_event(trace,"surface_emission",id,
                    "thermal_surface_hit",hit.position,ray.direction,nm,beta,beta,depth,volume_events);
                if (emitted) {
                    emitted->bsdf_pdf=previous_pdf;emitted->light_pdf=pdf;emitted->mis_weight=weight;
                    emitted->source_weight=radiance;emitted->contribution=value;
                    snprintf(emitted->component,sizeof(emitted->component),"%s",
                             previous_depth?"surface_indirect":"direct");
                }
            }
            if(!front) {
                if(!material.two_sided) {
                    ++stats->absorbed;++stats->backface;
                    spectral_path_event(trace,"terminated",id,"one_sided_backface",hit.position,ray.direction,nm,beta,0,depth,volume_events);
                    return signal;
                }
                normal=vec3_scale(normal,-1);
            }
            /* Triangle intersection already orients both hit normals toward the ray.
             * Keep the interpolated field for the BSDF and the boundary for offsets. */
            hit.geometricNormal=normal;
            hit.normal=HitInfo3D_ShadingNormalForDirection(&hit,view);
            ++stats->surface_events;
            /* Direct MIS and continuation must agree on whether a competing
             * sample can still be drawn at this non-glass surface. */
            bool can_continue=spectral_can_continue(p->max_depth,reserve,depth,gr+gt);
            if (material.mirror) {
                if (!can_continue) {
                    ++stats->limited;++stats->depth_limited;
                    spectral_path_event(trace,"terminated",id,"surface_depth_limit",hit.position,
                                        ray.direction,nm,beta,0,depth,volume_events);
                    return signal;
                }
                Vec3 next=vec3_add(ray.direction,vec3_scale(normal,2*vec3_dot(normal,view)));
                double before=beta;
                beta*=material.rho;
                RuntimeSpectralPathEvent *e=spectral_path_event(trace,"surface",id,"mirror_reflection",
                    hit.position,next,nm,before,beta,depth,volume_events);
                if (e) {e->normal=normal;e->reflectance=material.rho;e->continuation_weight=material.rho;}
                previous_depth=depth++;
                delta_tail=true;
                ray=RuntimeRay3D_Make(hit.position,next);
                if (!(beta>0)) {++stats->absorbed;++stats->surface_absorbed;return signal;}
                continue;
            }
            int slot=context->bindings[hit.primitiveIndex].material;
            const RuntimeSpectralPathMaterial *row=slot<0 ? NULL : &p->materials[slot];
            double tau=spectral_receiver(row) ? spectral_sheet_transmission(row,nm) : 0;
            if (spectral_receiver(row)) hit.normal=normal;
            HitInfo3D peer;
            bool slab=tau>0 && row->thickness_m>0;
            if (slab && (!front || !spectral_sheet_peer(scene,hit.primitiveIndex,hit.position,
                                                       normal,row->thickness_m,&peer))) tau=0;
            /* The map stores incident power by side. Evaluate both lobes
             * deterministically before sampling the ordinary path. */
            if (context->caustic_map && material.rho+tau>0) {
                RuntimeSpectralPathReadout query = {.position=hit.position,.primitive=hit.primitiveIndex,
                                                    .receiver_triangle=hit.triangleIndex,.receiver_front=front};
                unsigned long long candidates=0;
                if (p->deposited_xyz && event==0 && row && row->ground_glass) {
                    if (context->optical_sites && slab && front && tau>0) {
                        signal.face=hit.position;signal.peer=peer.position;
                        signal.prim=hit.primitiveIndex;signal.face_tri=hit.triangleIndex;
                        signal.peer_tri=peer.triangleIndex;signal.rho=material.rho;signal.tau=tau;
                    }
                    signal.screen_xyz=screen_moment(context,&query,material.rho);
                    if (tau>0) {
                        query.receiver_front=slab || !front;
                        if (slab) {
                            query.position=peer.position;
                            query.receiver_triangle=peer.triangleIndex;
                        }
                        signal.screen_xyz=vec3_add(signal.screen_xyz,screen_moment(context,&query,tau));
                    }
                } else {
                    double response=RuntimeSpectralSurfaceMap_AreaResponse(context->caustic_map,
                        context->photon_profile,scene,&query,nm,measure,&candidates);
                    double value=beta*material.rho*response;
                    if (tau>0) {
                        query.receiver_front=slab || !front;
                        if (slab) {
                            query.position=peer.position;
                            query.receiver_triangle=peer.triangleIndex;
                        }
                        value+=beta*tau*RuntimeSpectralSurfaceMap_AreaResponse(context->caustic_map,
                            context->photon_profile,scene,&query,nm,measure,&candidates);
                    }
                    if (after_diffuse) signal.caustic_bounce+=value;
                    else signal.caustic+=value;
                    if (value>0) {
                        RuntimeSpectralPathEvent *mapped=spectral_path_event(trace,"photon_gather",id,
                            "specular_light_deposition",hit.position,ray.direction,nm,beta,beta,depth,volume_events);
                        if (mapped) {
                            mapped->reflectance=material.rho;mapped->contribution=value;
                            snprintf(mapped->component,sizeof(mapped->component),"%s",
                                     after_diffuse?"caustic_bounce":"caustic");
                        }
                    }
                }
            }
            /* Both NEE and cosine continuation condition on the same side.
             * Selection by T/(R+T) leaves a common albedo for either branch. */
            bool through=false;
            if (tau>0) {
                material.rho+=tau;
                through=spectral_path_random(rng)*material.rho<tau;
                if (through) {
                    normal=vec3_scale(normal,-1);
                    if (slab) hit.position=peer.position;
                    hit.normal=hit.geometricNormal=normal;
                }
            }
            double epsilon=context->glass_primitive>=0 ? boundary_epsilon(hit.position) : 1e-7;
            position=vec3_add(hit.position,vec3_scale(normal,epsilon));
            if (context->native_transport && scene->emissiveLightSet.candidateCount > 0) {
                double value = beta * native_emitter_sample(context,&material,&hit,position,view,nm,can_continue,rng);
                if (value > 0) ++stats->native_emitter_connections;
                add_signal(&signal,value,depth,volume_events);
            }
            /* A surface vertex retains its area/sky/native light proposal even
             * after earlier fog collisions. Its BSDF-hit MIS uses that same PDF. */
            /* Choose before light sampling, independent of shadow visibility. */
            double guide=0;
            if (p->area_continuation && event==0 && can_continue &&
                vec3_dot(p->normal,vec3_sub(position,p->origin))>1e-7) {
                Vec3 delta=vec3_sub(p->origin,position);
                double a,b;
                if (box_interval(context->guide_lo,context->guide_hi,
                        RuntimeRay3D_Make(position,vec3_normalize(delta)),vec3_length(delta),&a,&b))
                    guide=.25;
            }
            SourceSample light=spectral_path_sample_source(context,position,nm,rng);
            const char *blocked=NULL;
            bool visible=source_visible(context,position,&light,epsilon,&blocked);
            if (event==0 && p->output_component >= VIEW_BASE_COLOR)
                signal.surface_view=primary_surface_view(p->output_component,&material,&hit,&light,visible);
            const char *light_id=spectral_path_source_id(context,&light);
            RuntimeSpectralPathEvent *e=spectral_path_event(trace,"light_sample",light_id,visible?"visible":light.valid?"occluded":"zero_source",position,light.direction,nm,beta,beta,depth,volume_events);
            if(e) {
                e->normal=normal;
                e->surface_sample=material.authored;
                e->smooth_normal=hit.hasUnperturbedShadingNormal ?
                    hit.unperturbedShadingNormal : hit.shadingNormal;
                e->shading_normal=hit.normal;
                e->base_color=material.base_color;
                e->roughness=material.ggx.roughness;
                e->detail_active=material.detail_active;
                e->graph_detail=material.graph_detail;
                e->detail_limited=material.limited;
                e->detail_height=material.height;
                e->detail_coverage=material.coverage;
                e->slope_u=material.slope_u;
                e->slope_v=material.slope_v;
                e->integrated_light=light.delta;e->distant_source=!isfinite(light.distance);
                e->distance=isfinite(light.distance)?light.distance:0;e->selection_pdf=light.selection_pdf;e->stratum_pdf=light.stratum_pdf;
                if(blocked)snprintf(e->occluder_id,sizeof(e->occluder_id),"%s",blocked);
            }
            if(visible) {
                spectral_surface_pdf_audit(context,stats,position,&light,volume_events);
                double pdf=0,fcos=spectral_path_material_eval(&material,&hit,view,light.direction,&pdf);
                double tr=transmission(context,RuntimeRay3D_Make(position,light.direction),light.distance,sigma_t);
                if (guide) pdf=(1-guide)*pdf+guide*light.pdf;
                double weight=!can_continue || light.delta ? 1 : mis_weight(light.pdf,pdf);
                double radiance=1;
                if (context->area_spectrum)
                    radiance=light.thermal ? (measure!=SPECTRAL_LINE) : RuntimeSpectral_Value(context->area_spectrum,nm,measure);
                double value=beta*tr*fcos/light.pdf*weight*light.weight*radiance;
                if (event==0 && p->output_component>=VIEW_DIRECT_DIFFUSE) {
                    PathMaterial spec=material;
                    spec.diffuse=0;
                    for (int k=0; k<spec.finish_count; ++k) spec.finishes[k].diffuse=0;
                    double unused, sf=spectral_path_material_eval(&spec,&hit,view,light.direction,&unused);
                    double part=p->output_component==VIEW_DIRECT_DIFFUSE ? fmax(0,fcos-sf) : sf;
                    signal.surface_view.x=beta*tr*part/light.pdf*weight*light.weight*radiance;
                }
                spectral_nonscattered_add(&signal,value,depth,volume_events,true,gr,gt);
                add_signal(&signal,value,depth,volume_events);
                if(e) {e->reflectance=material.rho;e->bsdf_fcos=fcos;e->bsdf_pdf=pdf;e->light_pdf=light.pdf;e->mis_weight=weight;e->contribution=value;e->source_weight=light.weight;e->transmittance=tr;snprintf(e->component,sizeof(e->component),"%s",volume_events?"volume":depth?"surface_indirect":"direct");}
            }
            if (p->thermal_volume.emitting_cells) {
                SpectralThermalLight flame=spectral_thermal_sample_light(context,position,nm,rng);
                double pdf;
                double response=spectral_path_material_eval(&material,&hit,view,flame.direction,&pdf);
                double value=thermal_light_contribution(&p->thermal_volume,&flame,position,nm,beta,
                    response,depth,volume_events,stats,trace);
                spectral_nonscattered_add(&signal,value,depth,volume_events,true,gr,gt);
                add_signal(&signal,value,depth,volume_events);
            }
            if(!can_continue) {
                ++stats->limited;++stats->depth_limited;
                spectral_path_event(trace,"terminated",id,"surface_depth_limit",hit.position,ray.direction,nm,beta,0,depth,volume_events);
                return signal;
            }
            previous_depth=depth++;
            delta_tail=false;
            after_diffuse=true;
            last_nondelta_volume=false;
            Vec3 next;double pdf,weight;
            if(!sample_continuation(context,&material,&hit,position,view,nm,guide,rng,&next,&pdf,&weight)) {
                ++stats->absorbed;++stats->bsdf_rejected;
                spectral_path_event(trace,"terminated",id,"bsdf_rejected",hit.position,ray.direction,nm,beta,0,depth,volume_events);
                return signal;
            }
            double before=beta;beta*=weight;previous_pdf=pdf;
            e=spectral_path_event(trace,"surface",id,through?"diffuse_transmission":"elastic_reflection",hit.position,next,nm,before,beta,depth,volume_events);
            if(e) {e->reflectance=material.rho;e->bsdf_pdf=pdf;e->distance=hit.t;e->normal=normal;e->continuation_weight=weight;}
            ray=RuntimeRay3D_Make(position,next);
        }
        if(!(beta>0)) {
            ++stats->absorbed;++stats->surface_absorbed;
            spectral_path_event(trace,"terminated","","zero_throughput",ray.origin,ray.direction,nm,beta,0,depth,volume_events);
            return signal;
        }
        /* Keep low-weight split specular chains at their actual weights.
         * Roulette here would repeatedly boost surviving rare source hits.
         * The existing event/depth caps still bound every continuation. */
        if(event>=3 && (p->glass_split_bounded || p->glass_split_camera_exit) && delta_tail)++stats->specular_roulette_skipped;
        if(event>=3 && !((p->glass_split_bounded || p->glass_split_camera_exit) && delta_tail)) {
            double survival=spectral_path_roulette_survival(p,beta,volume_events),before=beta;
            bool survive=spectral_path_random(rng)<survival;
            if(p->fog_survival && volume_events>0) {
                ++stats->fog_roulette_events;
                if(survive)++stats->fog_roulette_survived;
            }
            RuntimeSpectralPathEvent *e=spectral_path_event(trace,"roulette","",survive?"survived":"terminated",ray.origin,ray.direction,nm,before,survive?beta/survival:0,depth,volume_events);
            if(e)e->survival=survival;
            if(!survive) {++stats->roulette;return signal;}
            beta/=survival;
        }
    }
    ++stats->limited;++stats->event_limited;
    spectral_path_event(trace,"terminated","","path_event_limit",ray.origin,ray.direction,nm,beta,0,depth,volume_events);
    return signal;
}

PathSignal spectral_path_trace(const RuntimeSpectralSurfacePath *context,Ray3D ray,double nm,
    RuntimeSpectralMeasure measure,PathRandom *rng,RuntimeSpectralSurfacePathReadout *stats,
    RuntimeSpectralSurfacePathReadout *trace) {
    const RuntimeSpectralSurfacePathConfig *p=&context->profile->surface_path;
    SplitBudget budget={p->medium_split_first?1:0,p->glass_split_bounded?3:p->glass_split_camera_exit?1:0};
    spectral_path_event(trace,"camera","","launch",ray.origin,ray.direction,nm,1,1,0,0);
    return trace_path(context,ray,nm,measure,(PathContinuation){0},1,&budget,rng,stats,trace);
}
