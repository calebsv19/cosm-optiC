#include "runtime_spectral_surface_path_internal.h"
#include <stdio.h>

static const RuntimeSpectralGrowthNode *growth_node(const RuntimeSpectralSurfacePath *state, Vec3 point) {
    const RuntimeSpectralGrowthSurface *grid = &state->profile->surface_path.growth;
    Vec3 offset = vec3_sub(point, grid->origin_m);
    /* The raster stores the constant value over each node's clipped dual cell.
     * Include the outer half-cells and resolve ties toward the next node. */
    double x = fmin(grid->width - 1, fmax(0, offset.x / grid->cell_size_m));
    double y = fmin(grid->height - 1, fmax(0, offset.y / grid->cell_size_m));
    return &grid->nodes[(int)(y + .5) * grid->width + (int)(x + .5)];
}

bool spectral_growth_prepare(RuntimeSpectralSurfacePath *state, char *diag, size_t size) {
    const RuntimeSpectralSurfacePathConfig *profile = &state->profile->surface_path;
    const RuntimeSpectralGrowthSurface *grid = &profile->growth;
    state->plane_emits = profile->emission.emissivity > 0;
    if (!grid->width) return true;

    const RuntimePlane3D *plane = &state->emission_plane;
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
            state->growth_burn_area_m2 += dx * dy * grid->cell_size_m * grid->cell_size_m *
                grid->nodes[y * grid->width + x].burn;
        }
    }
    state->plane_emits = state->plane_emits && state->growth_burn_area_m2 > 0;
    return true;
}

double spectral_path_thermal_radiance(const RuntimeSpectralSurfacePath *state, Vec3 point, double nm) {
    const RuntimeSpectralSurfacePathConfig *p = &state->profile->surface_path;
    double emissivity = p->emission.emissivity;
    double temperature = p->emission.temperature_k;
    if (p->growth.width) {
        const RuntimeSpectralGrowthNode *node = growth_node(state, point);
        emissivity *= node->burn;
        temperature = node->temperature_k;
    }
    return emissivity * RuntimeSpectral_PlanckRadiancePerNm(nm, temperature);
}

double spectral_growth_reflectance(const RuntimeSpectralSurfacePath *state, Vec3 point) {
    const RuntimeSpectralGrowthNode *node = growth_node(state, point);
    /* A declared appearance response for normalized fuel, char and ash. */
    return (.55 + .45 * node->fuel) * (1 - .7 * node->char_fraction) * (1 - .2 * node->ash);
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
        (cosine * area * (state->source_count + state->plane_emits + state->ember_emits));
}

SourceSample spectral_ember_sample(const RuntimeSpectralSurfacePath *state, Vec3 at, double nm,
                                   PathRandom *rng) {
    const RuntimeSpectralEmber *ember = &state->profile->surface_path.ember;
    SourceSample sample = {.source_index=-1, .ember=true, .stratum_pdf=1,
        .selection_pdf=1.0 / (state->source_count + state->plane_emits + state->ember_emits)};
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
