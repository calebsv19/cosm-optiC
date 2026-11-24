#include "runtime_spectral_surface_path_internal.h"

typedef struct {
    double origin, direction, lower, step;
    int count, plane, increment;
    double next;
} ThermalAxis;

static void next_crossing(ThermalAxis *axis, double current) {
    axis->next=INFINITY;
    if (!axis->increment) return;
    while (axis->plane>0 && axis->plane<axis->count) {
        double coordinate=axis->lower+axis->plane*axis->step;
        double t=(coordinate-axis->origin)/axis->direction;
        axis->plane+=axis->increment;
        if (t>current) {
            axis->next=t;
            return;
        }
    }
}

static bool clip_axis(const ThermalAxis *axis, double upper, double *enter, double *exit) {
    double local=axis->origin-axis->lower;
    if (!axis->increment) return local>=0 && axis->origin<upper;
    double a=-local/axis->direction,b=(upper-axis->origin)/axis->direction;
    *enter=fmax(*enter,fmin(a,b));
    *exit=fmin(*exit,fmax(a,b));
    return *enter<*exit;
}

static int cell_index(const ThermalAxis *axis, double t) {
    double coordinate=fma(t,axis->direction,axis->origin-axis->lower)/axis->step;
    return (int)fmin(axis->count-1,fmax(0,floor(coordinate)));
}

SpectralThermalSegment spectral_thermal_segment(const RuntimeSpectralThermalVolume *volume,
    Ray3D ray, double distance, double nm, bool emission, double optical_depth) {
    SpectralThermalSegment result={.transmittance=1,.collision_t=INFINITY};
    if (!volume->id[0] || !(distance>0)) return result;
    double o[]={ray.origin.x,ray.origin.y,ray.origin.z};
    double d[]={ray.direction.x,ray.direction.y,ray.direction.z};
    double lower[]={volume->lower.x,volume->lower.y,volume->lower.z};
    double upper[]={volume->upper.x,volume->upper.y,volume->upper.z};
    ThermalAxis axes[3];
    double enter=0,exit=distance;
    for (int i=0;i<3;++i) {
        int count=volume->dimensions[i];
        int direction=(d[i]>0)-(d[i]<0);
        axes[i]=(ThermalAxis){.origin=o[i],.direction=d[i],.lower=lower[i],
            .step=(upper[i]-lower[i])/count,.count=count,.plane=direction>0?1:count-1,
            .increment=direction};
        if (!clip_axis(&axes[i],upper[i],&enter,&exit)) return result;
    }
    for (int i=0;i<3;++i) next_crossing(&axes[i],enter);
    while (enter<exit) {
        double stop=fmin(exit,fmin(axes[0].next,fmin(axes[1].next,axes[2].next)));
        double length=stop-enter, midpoint=enter+length*.5;
        int x=cell_index(&axes[0],midpoint),y=cell_index(&axes[1],midpoint),z=cell_index(&axes[2],midpoint);
        const RuntimeSpectralThermalCell *cell=&volume->cells[(z*axes[1].count+y)*axes[0].count+x];
        double extinction=(double)cell->absorption_per_m+cell->scattering_per_m;
        double tau=extinction*length;
        if (optical_depth<tau) {
            result.collision_t=enter+optical_depth/extinction;
            result.absorption_per_m=cell->absorption_per_m;
            result.scattering_per_m=cell->scattering_per_m;
            optical_depth=INFINITY;
        } else {
            optical_depth-=tau;
        }
        if (emission && cell->emission_per_m>0) {
            double integrated=extinction>0 ? -expm1(-tau)/extinction : length;
            result.radiance+=result.transmittance*integrated*cell->emission_per_m*
                RuntimeSpectral_PlanckRadiancePerNm(nm,cell->temperature_k);
        }
        result.transmittance*=exp(-tau);
        enter=stop;
        for (int i=0;i<3;++i)
            if (axes[i].next<=enter) next_crossing(&axes[i],enter);
    }
    return result;
}

void spectral_thermal_prepare_light(RuntimeSpectralSurfacePath *state) {
    const RuntimeSpectralThermalVolume *grid=&state->profile->surface_path.thermal_volume;
    if (!grid->emitting_cells) return;
    int nx=grid->dimensions[0],ny=grid->dimensions[1],nz=grid->dimensions[2];
    int lower[3]={nx,ny,nz}, upper[3]={0,0,0};
    for (int z=0;z<nz;++z) for (int y=0;y<ny;++y) for (int x=0;x<nx;++x) {
        if (grid->cells[(z*ny+y)*nx+x].emission_per_m<=0) continue;
        int ijk[]={x,y,z};
        for (int axis=0;axis<3;++axis) {
            if (ijk[axis]<lower[axis]) lower[axis]=ijk[axis];
            if (ijk[axis]+1>upper[axis]) upper[axis]=ijk[axis]+1;
        }
    }
    Vec3 extent=vec3_sub(grid->upper,grid->lower);
    Vec3 cell=vec3(extent.x/nx,extent.y/ny,extent.z/nz);
    Vec3 lo=vec3(lower[0]*cell.x,lower[1]*cell.y,lower[2]*cell.z);
    Vec3 hi=vec3(upper[0]*cell.x,upper[1]*cell.y,upper[2]*cell.z);
    state->thermal_light_center=vec3_add(grid->lower,vec3_scale(vec3_add(lo,hi),.5));
    state->thermal_light_radius=.5*vec3_length(vec3_sub(hi,lo));
}

/* Stable for a small angular cap as well as a full sphere. */
static Vec3 cap_direction(Vec3 axis, double one_minus_cosine, double phi) {
    Vec3 guide=fabs(axis.z)<.9 ? vec3(0,0,1) : vec3(0,1,0);
    Vec3 u=vec3_normalize(vec3_cross(guide,axis)),v=vec3_cross(axis,u);
    double sine=sqrt(one_minus_cosine*(2-one_minus_cosine));
    return vec3_add(vec3_scale(axis,1-one_minus_cosine),
        vec3_scale(vec3_add(vec3_scale(u,cos(phi)),vec3_scale(v,sin(phi))),sine));
}

SpectralThermalLight spectral_thermal_sample_light(const RuntimeSpectralSurfacePath *state,
    Vec3 at, double nm, PathRandom *rng) {
    SpectralThermalLight sample={0};
    const RuntimeSpectralThermalVolume *grid=&state->profile->surface_path.thermal_volume;
    if (!grid->emitting_cells) return sample;

    /* An enclosing sphere covers every luminous cell. Directions missing the
     * grid are retained zero samples, so the proposal stays normalized. */
    Vec3 toward=vec3_sub(state->thermal_light_center,at);
    double d2=vec3_dot(toward,toward),r2=state->thermal_light_radius*state->thermal_light_radius;
    double cap=2;
    Vec3 axis=vec3(0,0,1);
    if (d2>r2) {
        double ratio=r2/d2;
        cap=ratio/(1+sqrt(1-ratio));
        axis=vec3_scale(toward,1/sqrt(d2));
    }
    double u=spectral_path_random(rng),v=spectral_path_random(rng);
    Ray3D ray=RuntimeRay3D_Make(at,cap_direction(axis,u*cap,2*M_PI*v));
    sample.direction=ray.direction;
    sample.pdf=1/(2*M_PI*cap);

    const double minimum=1e-7;
    HitInfo3D hit;
    double limit=RUNTIME_RAY_3D_UNBOUNDED_SCENE_DISTANCE;
    if (RuntimeRay3D_TraceSceneFirstHit(state->scene,&ray,minimum,limit,&hit)) {
        limit=hit.t;
        sample.occluder=state->scene->primitives[hit.primitiveIndex].source.objectId;
    }
    double ember=spectral_ember_intersection(state,ray,minimum);
    if (ember<limit) {
        limit=ember;
        sample.occluder=state->profile->surface_path.ember.id;
    }
    sample.radiance=spectral_thermal_segment(grid,ray,limit,nm,true,INFINITY).radiance;
    return sample;
}
