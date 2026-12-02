#include "runtime_spectral_surface_path_internal.h"
#include <stdio.h>

typedef struct {
    const RuntimeSpectralGrowthNode *node;
    double weight;
} GrowthNodeSample;

static int growth_stencil(const RuntimeSpectralGrowthSurface *grid, Vec3 point,
                          GrowthNodeSample out[4]) {
    Vec3 offset = vec3_sub(point, grid->origin_m);
    double x = fmin(grid->width - 1, fmax(0, offset.x / grid->cell_size_m));
    double y = fmin(grid->height - 1, fmax(0, offset.y / grid->cell_size_m));
    if (!grid->bilinear) {
        /* Clipped dual cells include the outer half cells. */
        out[0] = (GrowthNodeSample){&grid->nodes[(int)(y + .5) * grid->width + (int)(x + .5)], 1};
        return 1;
    }
    int x0 = (int)x, y0 = (int)y;
    int x1 = x0 + (x0 < grid->width - 1), y1 = y0 + (y0 < grid->height - 1);
    double dx = x - x0, dy = y - y0;
    out[0] = (GrowthNodeSample){&grid->nodes[y0 * grid->width + x0], (1 - dx) * (1 - dy)};
    out[1] = (GrowthNodeSample){&grid->nodes[y0 * grid->width + x1], dx * (1 - dy)};
    out[2] = (GrowthNodeSample){&grid->nodes[y1 * grid->width + x0], (1 - dx) * dy};
    out[3] = (GrowthNodeSample){&grid->nodes[y1 * grid->width + x1], dx * dy};
    return 4;
}

static double growth_emitting_fraction(const RuntimeSpectralGrowthSurface *grid,
                                       const RuntimeSpectralGrowthNode *node) {
    if (!grid->material_response.enabled) return node->burn;
    return node->burn * (1 - node->ash * (1 - grid->material_response.ash_emission_scale));
}

bool spectral_growth_prepare(SpectralThermalPlane *thermal, const RuntimeSpectralGrowthSurface *grid,
                             const RuntimeSpectralSurfaceEmission *emission, char *diag, size_t size) {
    thermal->emits = emission->emissivity > 0;
    if (!grid->width) return true;

    const RuntimePlane3D *plane = &thermal->plane;
    const double width = (grid->width - 1) * grid->cell_size_m;
    const double height = (grid->height - 1) * grid->cell_size_m;
    Vec3 expected_center = vec3_add(grid->origin_m, vec3(width * .5, height * .5, 0));
    if (vec3_length(vec3_sub(plane->axisU, vec3(1, 0, 0))) > 1e-8 ||
        vec3_length(vec3_sub(plane->axisV, vec3(0, 1, 0))) > 1e-8 ||
        vec3_length(vec3_sub(plane->normal, vec3(0, 0, 1))) > 1e-8 ||
        fabs(plane->width - width) > 1e-8 || fabs(plane->height - height) > 1e-8 ||
        vec3_length(vec3_sub(plane->origin, expected_center)) > 1e-8) {
        snprintf(diag, size, "growth_surface_v1: grid does not match the world-space XY plane");
        return false;
    }
    for (int y = 0; y < grid->height; ++y) {
        double dy = (y == 0 || y == grid->height - 1) ? .5 : 1;
        for (int x = 0; x < grid->width; ++x) {
            double dx = (x == 0 || x == grid->width - 1) ? .5 : 1;
            thermal->burn_area_m2 += dx * dy * grid->cell_size_m * grid->cell_size_m *
                growth_emitting_fraction(grid, &grid->nodes[y * grid->width + x]);
        }
    }
    thermal->emits = thermal->emits && thermal->burn_area_m2 > 0;
    return true;
}

double spectral_path_thermal_radiance(const RuntimeSpectralSurfacePath *state, int index,
                                      Vec3 point, double nm) {
    const RuntimeSpectralSurfacePathConfig *p = &state->profile->surface_path;
    const RuntimeSpectralSurfaceEmission *emission = &p->emission[index];
    const RuntimeSpectralGrowthSurface *grid = &p->growth[index];
    if (!grid->width)
        return emission->emissivity * RuntimeSpectral_PlanckRadiancePerNm(nm, emission->temperature_k);

    GrowthNodeSample stencil[4];
    int count = growth_stencil(grid, point, stencil);
    double radiance = 0;
    /* Interpolate evaluated radiance. This preserves its clipped dual-area integral. */
    for (int i = 0; i < count; ++i) {
        const RuntimeSpectralGrowthNode *node = stencil[i].node;
        double fraction = stencil[i].weight * growth_emitting_fraction(grid, node);
        if (fraction > 0)
            radiance += fraction * RuntimeSpectral_PlanckRadiancePerNm(nm, node->temperature_k);
    }
    return emission->emissivity * radiance;
}

double spectral_growth_reflectance(const RuntimeSpectralGrowthSurface *grid, Vec3 point,
                                   double nm, double base, double *specular_scale) {
    const RuntimeSpectralGrowthMaterialResponse *r = &grid->material_response;
    GrowthNodeSample stencil[4];
    int count = growth_stencil(grid, point, stencil);
    double warm = 0, char_rho = 0, ash_rho = 0;
    if (r->residue_palette) {
        warm = RuntimeSpectral_RGBBasis(r->warm_rgb, nm);
        char_rho = RuntimeSpectral_RGBBasis(r->char_rgb, nm);
        ash_rho = RuntimeSpectral_RGBBasis(r->ash_rgb, nm);
    }
    double reflectance = 0;
    *specular_scale = 0;
    for (int i = 0; i < count; ++i) {
        const RuntimeSpectralGrowthNode *node = stencil[i].node;
        double weight = stencil[i].weight;
        double scale = (.55 + .45 * node->fuel) * (1 - .7 * node->char_fraction) * (1 - .2 * node->ash);
        double rho = base * scale;
        if (r->enabled) {
            double ash = node->ash;
            double char_coverage = fmin(1 - ash, node->char_fraction);
            double fuel = 1 - ash - char_coverage;
            scale = fuel * r->fuel_reflectance_scale + char_coverage * r->char_reflectance_scale +
                    ash * r->ash_reflectance_scale;
            rho = base * scale;
            if (r->residue_palette) {
                double t = fmin(1, fmax(0, (node->temperature_k - r->heating_start_k) /
                                            (r->heating_full_k - r->heating_start_k)));
                t = t * t * (3 - 2 * t);
                /* Keep the original grain in the heated fuel through a spectral tint. */
                rho = fuel * base * ((1 - t) * r->fuel_reflectance_scale + t * warm) +
                      char_coverage * char_rho + ash * ash_rho;
            }
        }
        reflectance += weight * rho;
        *specular_scale += weight * scale;
    }
    return reflectance;
}

double spectral_ember_intersection(const RuntimeSpectralSurfacePath *state, Ray3D ray, double minimum) {
    const RuntimeSpectralEmber *ember = &state->profile->surface_path.ember;
    if (!ember->airborne) return INFINITY;
    Vec3 displacement = vec3_sub(ember->center_m, ray.origin);
    double projection = vec3_dot(displacement, ray.direction);
    Vec3 perpendicular = vec3_cross(displacement, ray.direction);
    double height2 = ember->radius_m * ember->radius_m - vec3_dot(perpendicular, perpendicular);
    if (height2 < 0) return INFINITY;
    double half_chord = sqrt(height2);
    double near = projection - half_chord, far = projection + half_chord;
    if (near > minimum) return near;
    return far > minimum ? far : INFINITY;
}

double spectral_ember_radiance(const RuntimeSpectralSurfacePath *state, double nm) {
    const RuntimeSpectralEmber *ember = &state->profile->surface_path.ember;
    return ember->emissivity * RuntimeSpectral_PlanckRadiancePerNm(nm, ember->temperature_k);
}

double spectral_ember_pdf(const RuntimeSpectralSurfacePath *state, Vec3 at, Vec3 direction,
                          double distance) {
    if (!state->ember_emits || !(distance > 1e-7)) return 0;
    const RuntimeSpectralEmber *ember = &state->profile->surface_path.ember;
    Vec3 radial = vec3_add(vec3_sub(at, ember->center_m), vec3_scale(direction, distance));
    double cosine = -vec3_dot(vec3_normalize(radial), direction);
    if (!(cosine > 0)) return 0;
    double area = 4 * M_PI * ember->radius_m * ember->radius_m;
    return distance * distance /
        (cosine * area * (state->source_count + state->emitting_plane_count + state->ember_emits));
}

SourceSample spectral_ember_sample(const RuntimeSpectralSurfacePath *state, Vec3 at, double nm,
                                   PathRandom *rng) {
    const RuntimeSpectralEmber *ember = &state->profile->surface_path.ember;
    SourceSample sample = {.source_index=-1, .ember=true, .stratum_pdf=1,
        .selection_pdf=1.0 / (state->source_count + state->emitting_plane_count + state->ember_emits)};
    double z = 1 - 2 * spectral_path_random(rng);
    double phi = 2 * M_PI * spectral_path_random(rng);
    Vec3 normal = spectral_path_direction(vec3(0, 0, 1), z, phi);
    Vec3 delta = vec3_add(vec3_sub(ember->center_m, at), vec3_scale(normal, ember->radius_m));
    sample.distance = vec3_length(delta);
    if (!(sample.distance > 1e-7)) return sample;
    sample.direction = vec3_scale(delta, 1 / sample.distance);
    sample.pdf = spectral_ember_pdf(state, at, sample.direction, sample.distance);
    sample.weight = spectral_ember_radiance(state, nm);
    sample.valid = sample.pdf > 0 && sample.weight > 0;
    return sample;
}
