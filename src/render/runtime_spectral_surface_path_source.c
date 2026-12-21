#include "runtime_spectral_surface_path_internal.h"
#include "render/runtime_incident_light_3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool prepare_mesh_faces(SpectralThermalPlane *surface, const RuntimeScene3D *scene,
                               int primitive, const char *id, char *diag, size_t size) {
    const RuntimeTriangleMesh3D *mesh=&scene->triangleMesh;
    int count=0;
    for (int i=0;i<mesh->triangleCount;++i)
        if (RUNTIME_FACE_AT(mesh,i)->primitiveIndex==primitive) ++count;
    if (count) surface->faces=calloc((size_t)count,sizeof(*surface->faces));
    if (!surface->faces) {
        snprintf(diag,size,"surface_emission_v1: %s has no available triangle sampling table",id);
        return false;
    }
    for (int i=0;i<mesh->triangleCount;++i) {
        const RuntimeTriangle3D *t=RUNTIME_FACE_AT(mesh,i);
        if (t->primitiveIndex!=primitive) continue;
        double area=.5*vec3_length(vec3_cross(vec3_sub(t->p1,t->p0),vec3_sub(t->p2,t->p0)));
        if (area==0) continue;
        surface->area_m2+=area;
        surface->faces[surface->face_count++]=(SpectralEmitterFace){i,surface->area_m2};
    }
    if (!(surface->area_m2>0) || !isfinite(surface->area_m2)) {
        snprintf(diag,size,"surface_emission_v1: %s needs positive finite world-space area",id);
        return false;
    }
    return true;
}

static bool prepare_thermal_plane(RuntimeSpectralSurfacePath *state, int index, char *diag, size_t size) {
    const RuntimeSpectralSurfacePathConfig *p = &state->profile->surface_path;
    const RuntimeSpectralSurfaceEmission *emission = &p->emission[index];
    SpectralThermalPlane *thermal = &state->thermal_planes[index];
    thermal->primitive = -1;
    for (int i = 0; i < state->scene->primitiveCount; ++i) {
        const RuntimePrimitive3D *primitive = &state->scene->primitives[i];
        if (strcmp(primitive->source.objectId, emission->object_id)) continue;
        if (thermal->primitive < 0 && primitive->kind==RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH &&
            !p->growth[index].width && !state->bindings[i].glass) {
            if (!prepare_mesh_faces(thermal,state->scene,i,emission->object_id,diag,size)) return false;
            thermal->primitive=i;
            continue;
        }
        if (thermal->primitive >= 0 || primitive->kind != RUNTIME_PRIMITIVE_3D_KIND_PLANE) {
            snprintf(diag, size, "surface_emission_v1: object %s must identify one opaque plane or uniform emitting triangle mesh", emission->object_id);
            return false;
        }
        RuntimePlane3D plane = primitive->shape.plane;
        double basis_area = vec3_length(vec3_cross(plane.axisU, plane.axisV));
        if (!(plane.width >= .0001 && plane.width <= 100 &&
              plane.height >= .0001 && plane.height <= 100 &&
              isfinite(basis_area) && fabs(basis_area - 1) <= 1e-8)) {
            snprintf(diag, size, "surface_emission_v1: object %s needs a finite rectangular plane", emission->object_id);
            return false;
        }
        thermal->primitive = i;
        thermal->plane = plane;
        thermal->area_m2 = plane.width * plane.height * basis_area;
    }
    if (thermal->primitive >= 0) return spectral_growth_prepare(thermal, &p->growth[index], emission, diag, size);
    snprintf(diag, size, "surface_emission_v1: object %s was not found", emission->object_id);
    return false;
}

int spectral_thermal_plane_index(const RuntimeSpectralSurfacePath *state, int primitive) {
    for (int i = 0; i < state->profile->surface_path.thermal_plane_count; ++i)
        if (state->thermal_planes[i].primitive == primitive) return i;
    return -1;
}

bool spectral_path_prepare_sources(RuntimeSpectralSurfacePath *state, char *diag, size_t size) {
    const RuntimeSpectralSurfacePathConfig *profile = &state->profile->surface_path;
    const RuntimeSpectralEmber *ember = &profile->ember;
    const char *volume_id = profile->thermal_volume.id;
    const bool thermal = profile->thermal_plane_count || ember->id[0] || volume_id[0];
    const RuntimeScene3D *scene = state->scene;
    if (state->profile->surface_path.native_sources) {
        for (int i = 0; i < scene->lightSet.lightCount; ++i) {
            const RuntimeLightSource3D *light = &scene->lightSet.lights[i];
            // Sample the actual emitting triangles once, excluding registry proxies.
            if (state->native_transport && light->origin == RUNTIME_LIGHT_SOURCE_3D_ORIGIN_MATERIAL_EMITTER)
                continue;
            /* Opt-in thermal scenes use only the sources the author supplied. */
            if (!light->enabled || (thermal &&
                light->origin == RUNTIME_LIGHT_SOURCE_3D_ORIGIN_COMPAT_SCENE_LIGHT)) continue;
            bool used = false;
            for (int j = 0; j < profile->thermal_plane_count; ++j)
                used |= !strcmp(light->id, profile->emission[j].object_id);
            if (used || (ember->id[0] && !strcmp(light->id, ember->id)) ||
                (volume_id[0] && !strcmp(light->id, volume_id))) {
                snprintf(diag, size, "V3 thermal source ID %s is already used by a light", light->id);
                return false;
            }
            state->native_source_indices[state->source_count++] = i;
        }
    }
    state->ember_emits = ember->airborne && ember->emissivity > 0;
    if (ember->id[0] || volume_id[0]) {
        for (int i = 0; i < scene->primitiveCount; ++i) {
            const char *id = scene->primitives[i].source.objectId;
            if ((ember->id[0] && !strcmp(id, ember->id)) || (volume_id[0] && !strcmp(id, volume_id))) {
                snprintf(diag, size, "V3 thermal source ID %s is already used by a scene object", id);
                return false;
            }
        }
    }
    for (int i = 0; i < profile->thermal_plane_count; ++i) {
        if (!prepare_thermal_plane(state, i, diag, size)) return false;
        state->emitting_plane_count += state->thermal_planes[i].emits;
    }
    return true;
}

double spectral_path_thermal_pdf(const RuntimeSpectralSurfacePath *state, int index,
                                 Vec3 normal, Vec3 direction, double distance) {
    const SpectralThermalPlane *thermal = &state->thermal_planes[index];
    double cosine = -vec3_dot(normal, direction);
    if (state->profile->surface_path.emission[index].two_sided) cosine=fabs(cosine);
    if (!thermal->emits || !(cosine > 0) || !(distance > 1e-7)) return 0;
    const double area_pdf = 1 / thermal->area_m2;
    const double selection_pdf = 1.0 / (!state->profile->surface_path.native_sources + state->source_count + state->emitting_plane_count + state->ember_emits);
    return selection_pdf * area_pdf * distance * distance / cosine;
}

static SourceSample sample_thermal(const RuntimeSpectralSurfacePath *state, int index, Vec3 at,
                                   double nm, PathRandom *rng) {
    const RuntimePlane3D *plane = &state->thermal_planes[index].plane;
    SourceSample sample = {.source_index=index, .thermal=true,
        .selection_pdf=1.0 / (!state->profile->surface_path.native_sources + state->source_count + state->emitting_plane_count + state->ember_emits), .stratum_pdf=1};
    double u = spectral_path_random(rng), v = spectral_path_random(rng);
    const SpectralThermalPlane *surface=&state->thermal_planes[index];
    Vec3 target, normal=plane->normal;
    if (surface->face_count) {
        double pick=spectral_path_random(rng)*surface->area_m2;
        int lo=0,hi=surface->face_count-1;
        while (lo<hi) {
            int mid=lo+(hi-lo)/2;
            if (pick<surface->faces[mid].cumulative_area) hi=mid;
            else lo=mid+1;
        }
        const RuntimeTriangle3D *t=RUNTIME_FACE_AT(&state->scene->triangleMesh,surface->faces[lo].triangleIndex);
        Vec3 e1=vec3_sub(t->p1,t->p0),e2=vec3_sub(t->p2,t->p0);
        double r=sqrt(u);
        target=vec3_add(t->p0,vec3_add(vec3_scale(e1,r*(1-v)),vec3_scale(e2,r*v)));
        normal=vec3_normalize(vec3_cross(e1,e2));
    } else target = vec3_add(plane->origin,
        vec3_add(vec3_scale(plane->axisU, (u - .5) * plane->width),
                 vec3_scale(plane->axisV, (v - .5) * plane->height)));
    Vec3 to_target = vec3_sub(target, at);
    sample.distance = vec3_length(to_target);
    if (!(sample.distance > 1e-7)) return sample;
    sample.direction = vec3_scale(to_target, 1 / sample.distance);
    sample.pdf = spectral_path_thermal_pdf(state, index, normal, sample.direction, sample.distance);
    sample.weight = spectral_path_thermal_radiance(state, index, target, nm);
    sample.valid = sample.pdf > 0 && sample.weight > 0;
    return sample;
}

const char *spectral_path_source_id(const RuntimeSpectralSurfacePath *state, const SourceSample *source) {
    if (source->ember) return state->profile->surface_path.ember.id;
    if (source->thermal) return state->profile->surface_path.emission[source->source_index].object_id;
    if (source->source_index >= 0) return state->scene->lightSet.lights[source->source_index].id;
    if (state->profile->surface_path.native_sources && (state->profile->surface_path.thermal_plane_count ||
        state->profile->surface_path.ember.id[0] || state->profile->surface_path.thermal_volume.id[0]))
        return "";
    return state->profile->surface_path.sky ? "sky" : "area";
}

Vec3 spectral_path_direction(Vec3 axis,double cosine,double phi) {
    Vec3 guide=fabs(axis.z)<.9 ? vec3(0,0,1) : vec3(0,1,0);
    Vec3 u=vec3_normalize(vec3_cross(guide,axis)),v=vec3_cross(axis,u);
    double sine=sqrt(fmax(0,1-cosine*cosine));
    return vec3_add(vec3_scale(axis,cosine),vec3_add(vec3_scale(u,sine*cos(phi)),vec3_scale(v,sine*sin(phi))));
}
double spectral_path_source_intersection(const RuntimeSpectralSurfacePath *context, Ray3D ray) {
    const RuntimeSpectralSurfacePathConfig *p = &context->profile->surface_path;
    if (p->native_sources) return INFINITY;
    double nd = vec3_dot(ray.direction, p->normal);
    if (p->sky || fabs(nd) < 1e-12) return INFINITY;
    double t = vec3_dot(vec3_sub(p->origin, ray.origin), p->normal) / nd;
    if (t <= 1e-7) return INFINITY;
    Vec3 offset = vec3_sub(vec3_add(ray.origin, vec3_scale(ray.direction, t)), p->origin);
    if (fabs(vec3_dot(offset, p->axis_u)) > p->width * .5 ||
        fabs(vec3_dot(offset, p->axis_v)) > p->height * .5) return INFINITY;
    return t;
}

/* Overlap is additive. Both camera hits and next-event estimation query
 * this same angular field. The summed density is gain / integrated gain. */
double spectral_studio_gain(const RuntimeSpectralSurfacePathConfig *p, Vec3 direction) {
    double gain=0;
    for (int i=0;i<p->disk_count;++i)
        if (p->disks[i].cosine<=-1 || vec3_dot(direction,p->disks[i].axis)>=p->disks[i].cosine)
            gain+=p->disks[i].gain;
    return gain;
}

double spectral_path_source_pdf(const RuntimeSpectralSurfacePath *context, Ray3D ray, double distance) {
    const RuntimeSpectralSurfacePathConfig *p = &context->profile->surface_path;
    if (p->native_sources) return 0;
    if (p->disk_count) return spectral_studio_gain(p,ray.direction)/p->disk_mass;
    if (p->sky) {
        double limit = cos(p->sky_angle * M_PI / 180);
        return vec3_dot(ray.direction, p->sky_axis) >= limit ? 1 / (2 * M_PI * (1 - limit)) : 0;
    }
    double cosine = -vec3_dot(p->normal, ray.direction);
    if (!(cosine > 0) || !isfinite(distance)) return 0;
    return distance * distance / (cosine * p->width * p->height * (1 + context->emitting_plane_count));
}

SourceSample spectral_path_sample_source(const RuntimeSpectralSurfacePath *context, Vec3 at, double nm, PathRandom *rng) {
    const RuntimeSpectralSurfacePathConfig *p = &context->profile->surface_path;
    SourceSample s = {.weight=1, .source_index=-1,.selection_pdf=1,.stratum_pdf=1};
    if (p->native_sources) {
        int choices = context->source_count + context->emitting_plane_count + context->ember_emits;
        if (!choices) return s;
        int index = (int)(spectral_path_random(rng) * choices);
        if (index >= context->source_count) {
            index -= context->source_count;
            for (int i = 0; i < p->thermal_plane_count; ++i)
                if (context->thermal_planes[i].emits && index-- == 0)
                    return sample_thermal(context, i, at, nm, rng);
            return spectral_ember_sample(context, at, nm, rng);
        }
        index = context->native_source_indices[index];
        const RuntimeLightSource3D *source = &context->scene->lightSet.lights[index];
        int count = RuntimeIncidentLight3D_SampleCount(source);
        s.source_index = index;
        s.selection_pdf = 1.0 / choices;
        if (!count) return s;
        s.stratum_pdf=1./count;
        int stratum = (int)(spectral_path_random(rng) * count);
        RuntimeNative3DSamplingContext sampling = {.sampleSequence=(uint32_t)(spectral_path_random(rng)*4294967295.)};
        RuntimeIncidentLight3DSample sample;
        if (!RuntimeIncidentLight3D_Sample(source, at, stratum, &sampling, &sample)) return s;
        /* Native incident sampling already includes source geometry/radiometry.
         * This adapter is the only RGB -> spectral boundary. The uniform
         * wavelength proposal is compensated by the common film sampler. */
        double gain=fmax(sample.rgb_weight.x,fmax(sample.rgb_weight.y,sample.rgb_weight.z));
        s.direction=sample.direction; s.distance=sample.distance; s.pdf=1; s.delta=true;
        s.source_index=index;
        s.weight=gain>0 ? choices*gain*
            RuntimeSpectral_RGBBasis(vec3_scale(sample.rgb_weight,1/gain),nm)/context->native_normalization : 0;
        s.valid=s.weight>0;
        return s;
    }
    if (context->emitting_plane_count && spectral_path_random(rng) >= .5)
        return sample_thermal(context, 0, at, nm, rng);
    double u = spectral_path_random(rng), v = spectral_path_random(rng);
    if (p->disk_count) {
        /* Invert the mixture CDF and reuse its conditional residual for
         * uniform solid-angle sampling, preserving the two-draw schedule. */
        double mass=u*p->disk_mass;
        int i=0;
        while (i+1<p->disk_count && mass>=p->disks[i].mass)
            mass-=p->disks[i++].mass;
        double local=fmin(1,mass/p->disks[i].mass);
        s.direction=spectral_path_direction(p->disks[i].axis,
            1-local*(1-p->disks[i].cosine),2*M_PI*v);
        s.distance=INFINITY;
        s.weight=spectral_studio_gain(p,s.direction);
    } else if (p->sky) {
        double cosine = 1 - u * (1 - cos(p->sky_angle * M_PI / 180));
        s.direction = spectral_path_direction(p->sky_axis, cosine, 2 * M_PI * v);
        s.distance = INFINITY;
    } else {
        Vec3 target = vec3_add(p->origin,
            vec3_add(vec3_scale(p->axis_u, (u - .5) * p->width),
                     vec3_scale(p->axis_v, (v - .5) * p->height)));
        Vec3 delta = vec3_sub(target, at);
        s.distance = vec3_length(delta);
        if (s.distance < 1e-7) return s;
        s.direction = vec3_scale(delta, 1 / s.distance);
    }
    s.pdf = spectral_path_source_pdf(context, RuntimeRay3D_Make(at, s.direction), s.distance);
    s.valid = s.pdf > 0;
    return s;
}
