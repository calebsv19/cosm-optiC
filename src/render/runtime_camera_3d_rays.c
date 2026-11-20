#include <fisics/extensions.h>

#include "render/runtime_camera_3d_rays.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const double kRuntimeCameraProjectorDefaultFovYDegrees = 55.0;
static const double kRuntimeCameraProjectorMinimumZoom = 0.01;

bool RuntimeCameraProjector3D_Build(const RuntimeCamera3D* camera,
                                    int viewport_width,
                                    int viewport_height,
                                    RuntimeCameraProjector3D* out_projector) {
    RuntimeCameraProjector3D projector = {0};
    Vec3 world_up = vec3(0.0, 0.0, 1.0);
    double yaw = 0.0;
    double pitch = 0.0;
    double aspect = 1.0;
    double zoom = 1.0;
    FISICS_DIM(length) FISICS_UNIT(meter) double near_plane = 0.1;
    FISICS_DIM(length) FISICS_UNIT(meter) double near_plane_epsilon = 1e-6;

    if (!camera || !out_projector) return false;
    if (viewport_width <= 0 || viewport_height <= 0) return false;

    yaw = camera->rotation;
    pitch = camera->lookPitch;
    aspect = (double)viewport_width / (double)viewport_height;
    zoom = camera->zoom;
    if (zoom < kRuntimeCameraProjectorMinimumZoom) {
        zoom = 1.0;
    }

    projector.viewportWidth = viewport_width;
    projector.viewportHeight = viewport_height;
    projector.origin = camera->position;
    projector.forward = vec3(sin(yaw) * cos(pitch),
                             -cos(yaw) * cos(pitch),
                             sin(pitch));
    if(camera->hasOrientationFrame) {projector.forward=camera->orientationForward;world_up=camera->orientationUp;}
    projector.forward = vec3_normalize(projector.forward);
    projector.right = vec3_cross(world_up, projector.forward);
    if (vec3_length(projector.right) <= 1e-9) {
        projector.right = vec3(cos(yaw), sin(yaw), 0.0);
    }
    projector.right = vec3_normalize(projector.right);
    projector.up = vec3_normalize(vec3_cross(projector.forward, projector.right));
    near_plane = camera->nearPlane;
    if (!(near_plane > near_plane_epsilon)) {
        near_plane = 0.1;
    }
    projector.nearPlane = near_plane;
    projector.tanHalfFovY =
        tan(((isfinite(camera->fovYDegrees)&&camera->fovYDegrees>=1&&camera->fovYDegrees<179?camera->fovYDegrees:kRuntimeCameraProjectorDefaultFovYDegrees) * M_PI / 180.0) * 0.5) / zoom;
    projector.tanHalfFovX = projector.tanHalfFovY * aspect;

    if (!(projector.tanHalfFovY > 1e-6) || !(projector.tanHalfFovX > 1e-6)) {
        return false;
    }

    *out_projector = projector;
    return true;
}

Ray3D RuntimeCameraProjector3D_MakePrimaryRay(const RuntimeCameraProjector3D* projector,
                                              double pixel_x,
                                              double pixel_y) {
    double ndc_x = 0.0;
    double ndc_y = 0.0;
    Vec3 direction = vec3(0.0, -1.0, 0.0);
    if (!projector || projector->viewportWidth <= 0 || projector->viewportHeight <= 0) {
        return RuntimeRay3D_Make(vec3(0.0, 0.0, 0.0), direction);
    }

    ndc_x = (((pixel_x + 0.5) / (double)projector->viewportWidth) * 2.0) - 1.0;
    ndc_y = 1.0 - (((pixel_y + 0.5) / (double)projector->viewportHeight) * 2.0);
    direction =
        vec3_add(projector->forward,
                 vec3_add(vec3_scale(projector->right, ndc_x * projector->tanHalfFovX),
                          vec3_scale(projector->up, ndc_y * projector->tanHalfFovY)));
    Ray3D ray=RuntimeRay3D_Make(projector->origin,direction);
    ray.hasDifferentials=true;
    ray.hasDifferentialOrigins=true;ray.originDx=ray.originDy=ray.origin;
    ray.directionDx=vec3_normalize(vec3_add(direction,vec3_scale(projector->right,2*projector->tanHalfFovX/projector->viewportWidth)));
    ray.directionDy=vec3_normalize(vec3_sub(direction,vec3_scale(projector->up,2*projector->tanHalfFovY/projector->viewportHeight)));
    return ray;
}

static Vec3 thin_lens_direction(Vec3 direction, Vec3 forward, Vec3 aperture_offset,
                               FISICS_DIM(length) FISICS_UNIT(meter) double focus_distance_m) {
    FISICS_DIM(length) FISICS_UNIT(meter) double focus_ray_distance_m =
        focus_distance_m / vec3_dot(direction, forward);
    return vec3_sub(vec3_scale(direction, focus_ray_distance_m), aperture_offset);
}

Ray3D RuntimeCameraProjector3D_ApplyThinLens(const RuntimeCameraProjector3D* projector,
                                            Ray3D pinhole,
                                            FISICS_DIM(length) FISICS_UNIT(meter) double focus_distance_m,
                                            FISICS_DIM(length) FISICS_UNIT(meter) double aperture_diameter_m,
                                            double aperture_radius_sample,
                                            double aperture_angle_sample) {
    FISICS_DIM(length) FISICS_UNIT(meter) double radius_m =
        0.5 * aperture_diameter_m * sqrt(aperture_radius_sample);
    const double angle = 2.0 * M_PI * aperture_angle_sample;
    const Vec3 offset = vec3_add(vec3_scale(projector->right, radius_m * cos(angle)),
                                 vec3_scale(projector->up, radius_m * sin(angle)));
    Ray3D ray = RuntimeRay3D_Make(vec3_add(pinhole.origin, offset),
        thin_lens_direction(pinhole.direction, projector->forward, offset, focus_distance_m));
    if (pinhole.hasDifferentials) {
        ray.hasDifferentials = true;
        ray.hasDifferentialOrigins = true;
        ray.originDx = ray.originDy = ray.origin;
        ray.directionDx = vec3_normalize(thin_lens_direction(
            pinhole.directionDx, projector->forward, offset, focus_distance_m));
        ray.directionDy = vec3_normalize(thin_lens_direction(
            pinhole.directionDy, projector->forward, offset, focus_distance_m));
    }
    return ray;
}

bool RuntimeCameraProjector3D_ProjectPoint(const RuntimeCameraProjector3D* projector,
                                           Vec3 world_point,
                                           double* out_screen_x,
                                           double* out_screen_y,
                                           FISICS_DIM(length) FISICS_UNIT(meter) double* out_camera_depth,
                                           bool* out_inside_viewport) {
    Vec3 offset = vec3(0.0, 0.0, 0.0);
    FISICS_DIM(length) FISICS_UNIT(meter) double camera_x = 0.0;
    FISICS_DIM(length) FISICS_UNIT(meter) double camera_y = 0.0;
    FISICS_DIM(length) FISICS_UNIT(meter) double camera_z = 0.0;
    double ndc_x = 0.0;
    double ndc_y = 0.0;
    FISICS_DIM(length) FISICS_UNIT(meter) double near_plane = 0.0;

    if (out_screen_x) *out_screen_x = 0.0;
    if (out_screen_y) *out_screen_y = 0.0;
    if (out_camera_depth) *out_camera_depth = 0.0;
    if (out_inside_viewport) *out_inside_viewport = false;
    if (!projector || projector->viewportWidth <= 0 || projector->viewportHeight <= 0) return false;

    offset = vec3_sub(world_point, projector->origin);
    camera_x = vec3_dot(offset, projector->right);
    camera_y = vec3_dot(offset, projector->up);
    camera_z = vec3_dot(offset, projector->forward);
    near_plane = projector->nearPlane;
    if (out_camera_depth) {
        *out_camera_depth = camera_z;
    }
    if (camera_z <= near_plane) {
        return false;
    }

    ndc_x = camera_x / (camera_z * projector->tanHalfFovX);
    ndc_y = camera_y / (camera_z * projector->tanHalfFovY);

    if (out_screen_x) {
        *out_screen_x = (ndc_x + 1.0) * 0.5 * (double)projector->viewportWidth;
    }
    if (out_screen_y) {
        *out_screen_y = (1.0 - (ndc_y + 1.0) * 0.5) * (double)projector->viewportHeight;
    }
    if (out_inside_viewport) {
        *out_inside_viewport = (ndc_x >= -1.0 && ndc_x <= 1.0 &&
                                ndc_y >= -1.0 && ndc_y <= 1.0);
    }
    return true;
}
