#include "runtime_spectral_surface_path_internal.h"
#include "app/ray_tracing_sha256.h"
#include <fcntl.h>
#include <float.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

bool RuntimeSpectralThermalVolume_ProjectCell(const RuntimeSpectralReactingOptics *optics,
    const double fields[4], bool solid, RuntimeSpectralThermalCell *cell) {
    const double a = fields[0], b = fields[1], c = fields[2], kelvin = fields[3];
    if (!isfinite(a) || !isfinite(b) || !isfinite(c) || !isfinite(kelvin) ||
        a < 0 || a > (optics->enabled ? 1e9 : 10000) ||
        b < 0 || b > (optics->enabled ? 10 : 10000) ||
        c < 0 || c > (optics->enabled ? 10 : 10000) || kelvin < 250 || kelvin > 4000)
        return false;

    if (solid) {
        if (a || b || c) return false;
        *cell = (RuntimeSpectralThermalCell){0};
        return true;
    }

    double absorption = a, scattering = b, emission = c, visible_gas = 0;
    if (optics->enabled) {
        double smoke = c * optics->smoke_mass_extinction_m2_per_kg;
        double soot = b * optics->soot_mass_absorption_m2_per_kg;
        absorption = soot + smoke * (1 - optics->smoke_single_scatter_albedo);
        scattering = smoke * optics->smoke_single_scatter_albedo;
        emission = soot + a * optics->reaction_emission_m2_per_w;
        visible_gas = a * optics->visible_gas_fraction / (4 * M_PI);
        if (absorption > 10000 || scattering > 10000 || emission > 10000) return false;
    }
    *cell = (RuntimeSpectralThermalCell){(float)absorption, (float)scattering, (float)emission,
                                        (float)kelvin, (float)visible_gas};
    return !(absorption > 0 && !cell->absorption_per_m) &&
           !(scattering > 0 && !cell->scattering_per_m) &&
           !(emission > 0 && !cell->emission_per_m) &&
           !(visible_gas > 0 && !cell->visible_gas_w_m3_sr);
}

void RuntimeSpectralThermalVolume_CountCell(RuntimeSpectralThermalVolume *volume,
    const double fields[4], const RuntimeSpectralThermalCell *cell) {
    if (!cell->temperature_k) {
        ++volume->masked_cells;
        return;
    }
    RuntimeSpectralReactingOptics *r = &volume->reacting_optics;
    if (r->enabled) {
        r->reaction_cells += fields[0] > 0;
        r->hot_soot_cells += fields[1] > 0;
        r->smoke_cells += fields[2] > 0;
        r->visible_gas_cells += cell->visible_gas_w_m3_sr > 0;
    }
    volume->scatters |= cell->scattering_per_m > 0;
    volume->emitting_cells += cell->emission_per_m > 0 || cell->visible_gas_w_m3_sr > 0;
}

_Static_assert(sizeof(float) == sizeof(uint32_t) && FLT_RADIX == 2 &&
               FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128, "thermal assets require IEEE binary32");

static uint32_t thermal_u32(const unsigned char *bytes) {
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

/* The sealed wire rows are validated before profile admission and read again
 * into frame-owned storage. Hash the exact bytes being decoded on both reads. */
bool RuntimeSpectralThermalVolume_ReadAsset(const RuntimeSpectralThermalVolume *volume,
    RuntimeSpectralThermalVolume *counts, RuntimeSpectralThermalCell *cells) {
    const size_t count = (size_t)volume->dimensions[0] * volume->dimensions[1] * volume->dimensions[2];
    const size_t row_bytes = SPECTRAL_THERMAL_VOLUME_ASSET_ROW_BYTES;
    const size_t size = count * row_bytes;
    int fd = open(volume->asset_path, O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
    if (fd < 0) return false;
    struct stat info;
    FILE *input = NULL;
    if (fstat(fd, &info) == 0 && S_ISREG(info.st_mode) && info.st_size == (off_t)size)
        input = fdopen(fd, "rb");
    if (!input) {
        close(fd);
        return false;
    }
    RayTracingSha256Context hash;
    ray_tracing_sha256_init(&hash);
    bool valid = true;
    for (size_t i = 0; valid && i < count; ++i) {
        unsigned char row[SPECTRAL_THERMAL_VOLUME_ASSET_ROW_BYTES];
        if (fread(row, 1, row_bytes, input) != row_bytes) {
            valid = false;
            break;
        }
        ray_tracing_sha256_update(&hash, row, row_bytes);
        uint32_t solid = thermal_u32(row + 16);
        double fields[4];
        for (size_t j = 0; j < 4; ++j) {
            uint32_t bits = thermal_u32(row + 4 * j);
            float value;
            memcpy(&value, &bits, sizeof(bits));
            fields[j] = value;
        }
        RuntimeSpectralThermalCell cell;
        valid = solid <= 1 && RuntimeSpectralThermalVolume_ProjectCell(
            &volume->reacting_optics, fields, solid != 0, &cell);
        if (valid && counts) RuntimeSpectralThermalVolume_CountCell(counts, fields, &cell);
        if (valid && cells) cells[i] = cell;
    }
    valid = valid && fgetc(input) == EOF && !ferror(input);
    fclose(input);
    char digest[65];
    ray_tracing_sha256_finish_hex(&hash, digest);
    return valid && !strcmp(digest, volume->asset_sha256);
}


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

typedef struct {
    double absorption, scattering, radiance;
} ThermalCoefficients;

typedef struct {
    ThermalCoefficients corners[8];
    double origin[3], velocity[3];
} ThermalStencil;

static size_t thermal_cell_address(const int dims[3], const int index[3]) {
    return ((size_t)index[2] * dims[1] + index[1]) * dims[0] + index[0];
}

/* Excluded neighbors return their weight to the owner cell. Requiring a
 * clear interpolation box in both directions makes pairwise weights
 * reciprocal, so reconstruction preserves the volume integral and cannot
 * send light or smoke through a solid cell. */
static ThermalStencil thermal_stencil(const RuntimeSpectralThermalVolume *grid,
    const RuntimeSpectralThermalCell *cells,
    const ThermalAxis axes[3], const int index[3], double midpoint, double nm, double gas_spectrum, bool emission) {
    ThermalStencil stencil;
    int direction[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        double inverse = .5 / axes[axis].step;
        stencil.origin[axis] = (axes[axis].origin - axes[axis].lower) * inverse - index[axis] - .5;
        stencil.velocity[axis] = axes[axis].direction * inverse;
        direction[axis] = fma(midpoint, stencil.velocity[axis], stencil.origin[axis]) < 0 ? -1 : 1;
        int neighbor = index[axis] + direction[axis];
        if (neighbor < 0 || neighbor >= grid->dimensions[axis]) direction[axis] = 0;
    }
    bool admitted[8];
    for (unsigned corner = 0; corner < 8; ++corner) {
        int neighbor[3];
        bool clear = true;
        for (unsigned axis = 0; axis < 3; ++axis) {
            unsigned bit = 1u << axis;
            bool crosses = (corner & bit) != 0;
            neighbor[axis] = index[axis] + (crosses ? direction[axis] : 0);
            if (crosses && direction[axis] && !admitted[corner ^ bit]) clear = false;
        }
        const RuntimeSpectralThermalCell *cell = clear ?
            &cells[thermal_cell_address(grid->dimensions, neighbor)] : NULL;
        admitted[corner] = cell && cell->temperature_k > 0;
        if (!admitted[corner]) {
            stencil.corners[corner] = corner ? stencil.corners[0] : (ThermalCoefficients){0};
            continue;
        }
        double radiance = emission && cell->emission_per_m > 0 ?
            cell->emission_per_m * RuntimeSpectral_PlanckRadiancePerNm(nm, cell->temperature_k) : 0;
        if (gas_spectrum > 0) radiance += cell->visible_gas_w_m3_sr * gas_spectrum;
        stencil.corners[corner] = (ThermalCoefficients){cell->absorption_per_m, cell->scattering_per_m, radiance};
    }
    return stencil;
}

static ThermalCoefficients thermal_at(const ThermalStencil *stencil, double t) {
    double weights[3][2];
    for (unsigned axis = 0; axis < 3; ++axis) {
        double fraction = fabs(fma(t, stencil->velocity[axis], stencil->origin[axis]));
        weights[axis][1] = fmin(.5, fraction);
        weights[axis][0] = 1 - weights[axis][1];
    }
    ThermalCoefficients value = {0};
    for (unsigned corner = 0; corner < 8; ++corner) {
        double w = weights[0][corner & 1] * weights[1][(corner >> 1) & 1] * weights[2][corner >> 2];
        const ThermalCoefficients *cell = &stencil->corners[corner];
        value.absorption += w * cell->absorption;
        value.scattering += w * cell->scattering;
        value.radiance += w * cell->radiance;
    }
    return value;
}

static ThermalCoefficients thermal_mean(const ThermalStencil *stencil, double start, double stop) {
    /* The ray stays in a single half-cell. Two-point Gauss integrates
     * each trilinear field exactly along that line. */
    double length = stop - start, middle = start + .5 * length;
    double delta = .28867513459481288 * length;
    ThermalCoefficients a = thermal_at(stencil, middle - delta);
    ThermalCoefficients b = thermal_at(stencil, middle + delta);
    return (ThermalCoefficients){.5 * (a.absorption + b.absorption),
        .5 * (a.scattering + b.scattering), .5 * (a.radiance + b.radiance)};
}

static void thermal_integrate_smooth(const ThermalStencil *stencil, double start, double stop,
    double *optical_depth, SpectralThermalSegment *result) {
    ThermalCoefficients mean = thermal_mean(stencil, start, stop);
    double extinction = mean.absorption + mean.scattering;
    double length = stop - start, tau = extinction * length;
    if (*optical_depth < tau) {
        double low = start, high = stop;
        for (unsigned step = 0; step < 24; ++step) {
            double middle = low + .5 * (high - low);
            ThermalCoefficients local = thermal_mean(stencil, start, middle);
            double depth = (local.absorption + local.scattering) * (middle - start);
            if (depth < *optical_depth) low = middle;
            else high = middle;
        }
        result->collision_t = low + .5 * (high - low);
        ThermalCoefficients collision = thermal_at(stencil, result->collision_t);
        result->absorption_per_m = collision.absorption;
        result->scattering_per_m = collision.scattering;
        *optical_depth = INFINITY;
    } else {
        *optical_depth -= tau;
    }
    /* Use interval-averaged coefficients for the attenuated source integral. */
    double integrated = extinction > 0 ? -expm1(-tau) / extinction : length;
    result->radiance += result->transmittance * integrated * mean.radiance;
    result->transmittance *= exp(-tau);
}

SpectralThermalSegment spectral_thermal_segment(const RuntimeSpectralSurfacePath *state,
    Ray3D ray, double distance, double nm, bool emission, double optical_depth) {
    const RuntimeSpectralThermalVolume *volume = &state->profile->surface_path.thermal_volume;
    const RuntimeSpectralThermalCell *cells = state->thermal_cells;
    SpectralThermalSegment result={.transmittance=1,.collision_t=INFINITY};
    if (!volume->id[0] || !(distance>0)) return result;
    double o[]={ray.origin.x,ray.origin.y,ray.origin.z};
    double d[]={ray.direction.x,ray.direction.y,ray.direction.z};
    double lower[]={volume->lower.x,volume->lower.y,volume->lower.z};
    double upper[]={volume->upper.x,volume->upper.y,volume->upper.z};
    ThermalAxis axes[3];
    int subdivision = volume->interpolate_cells ? 2 : 1;
    double enter=0,exit=distance;
    for (int i=0;i<3;++i) {
        int count=volume->dimensions[i]*subdivision;
        int direction=(d[i]>0)-(d[i]<0);
        axes[i]=(ThermalAxis){.origin=o[i],.direction=d[i],.lower=lower[i],
            .step=(upper[i]-lower[i])/count,.count=count,.plane=direction>0?1:count-1,
            .increment=direction};
        if (!clip_axis(&axes[i],upper[i],&enter,&exit)) return result;
    }
    const double gas_spectrum = emission && volume->reacting_optics.visible_gas_cells ?
        RuntimeSpectralCurve_Value(&volume->reacting_optics.visible_gas_spectrum, nm) : 0;
    for (int i=0;i<3;++i) next_crossing(&axes[i],enter);
    while (enter<exit) {
        double stop=fmin(exit,fmin(axes[0].next,fmin(axes[1].next,axes[2].next)));
        double length=stop-enter, midpoint=enter+length*.5;
        int index[3];
        for (unsigned axis = 0; axis < 3; ++axis)
            index[axis] = cell_index(&axes[axis], midpoint) / subdivision;
        const RuntimeSpectralThermalCell *cell = &cells[thermal_cell_address(volume->dimensions,index)];
        if (volume->interpolate_cells) {
            if (cell->temperature_k > 0) {
                ThermalStencil stencil = thermal_stencil(volume, cells, axes, index, midpoint, nm, gas_spectrum, emission);
                thermal_integrate_smooth(&stencil, enter, stop, &optical_depth, &result);
            }
        } else {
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
            if (emission && (cell->emission_per_m>0 || (gas_spectrum>0 && cell->visible_gas_w_m3_sr>0))) {
                double integrated=extinction>0 ? -expm1(-tau)/extinction : length;
                if (cell->emission_per_m>0)
                    result.radiance+=result.transmittance*integrated*cell->emission_per_m*
                        RuntimeSpectral_PlanckRadiancePerNm(nm,cell->temperature_k);
                if (gas_spectrum>0)
                    result.radiance+=result.transmittance*integrated*cell->visible_gas_w_m3_sr*gas_spectrum;
            }
            result.transmittance*=exp(-tau);
        }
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
        const RuntimeSpectralThermalCell *cell = &state->thermal_cells[(z*ny+y)*nx+x];
        if (cell->emission_per_m<=0 && cell->visible_gas_w_m3_sr<=0) continue;
        int ijk[]={x,y,z};
        for (int axis=0;axis<3;++axis) {
            if (ijk[axis]<lower[axis]) lower[axis]=ijk[axis];
            if (ijk[axis]+1>upper[axis]) upper[axis]=ijk[axis]+1;
        }
    }
    Vec3 extent=vec3_sub(grid->upper,grid->lower);
    Vec3 cell=vec3(extent.x/nx,extent.y/ny,extent.z/nz);
    double halo = grid->interpolate_cells ? .5 : 0;
    Vec3 lo = vec3(fmax(0,lower[0]-halo)*cell.x, fmax(0,lower[1]-halo)*cell.y,
                   fmax(0,lower[2]-halo)*cell.z);
    Vec3 hi = vec3(fmin(nx,upper[0]+halo)*cell.x, fmin(ny,upper[1]+halo)*cell.y,
                   fmin(nz,upper[2]+halo)*cell.z);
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
    sample.radiance=spectral_thermal_segment(state,ray,limit,nm,true,INFINITY).radiance;
    return sample;
}
