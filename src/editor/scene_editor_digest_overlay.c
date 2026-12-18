#include "config/config_manager.h"
#include "render/space_mode_adapter.h"
#include "editor/scene_editor_event_planner.h"
#include "editor/scene_editor_motion_paths.h"
#include "editor/scene_editor_timeline.h"
#include "editor/scene_editor_object_move_gizmo.h"
#include "editor/scene_editor_digest_overlay.h"
#include "editor/scene_editor_atmosphere_viewport.h"
#include "editor/scene_editor_light_timeline.h"
#include "editor/scene_editor_digest_overlay_internal.h"
#include "editor/scene_editor_mesh_preview_render.h"
#include "editor/scene_editor_object_move_gizmo.h"

#include <math.h>
#include <string.h>

#include "config/config_manager.h"
#include "editor/editor_mode_router.h"
#include "editor/material_editor.h"
#include "editor/scene_editor_mesh_preview_render.h"
#include "render/ray_tracing_mode_backend.h"

static bool scene_editor_digest_overlay_point_in_rect(int x, int y, const SDL_Rect* rect) {
    if (!rect) return false;
    return x >= rect->x && y >= rect->y && x < rect->x + rect->w && y < rect->y + rect->h;
}

bool SceneEditorDigestOverlayResolve(RuntimeSceneBridge3DDigestState* out_digest) {
    /* Both native and compatibility routes use the digest in 3D.
     * Building triangles to distinguish them adds no information here. */
    bool controlled=SpaceModeAdapter_ResolveMode(animSettings.spaceMode)==SPACE_MODE_3D;
    RuntimeSceneBridge3DDigestState digest = {0};
    if (!controlled) {
        if (out_digest) {
            memset(out_digest, 0, sizeof(*out_digest));
        }
        return false;
    }
    runtime_scene_bridge_get_last_3d_digest_state(&digest);
    if (out_digest) {
        *out_digest = digest;
    }
    return digest.valid;
}

static double SceneEditorResolveNiceStepFloor(double raw_step) {
    static const double buckets[] = {10.0, 5.0, 2.5, 2.0, 1.0};
    double magnitude = 1.0;
    double normalized = 0.0;
    size_t i = 0;
    if (!(raw_step > 0.0) || !isfinite(raw_step)) return 1.0;
    magnitude = pow(10.0, floor(log10(raw_step)));
    normalized = raw_step / magnitude;
    for (i = 0; i < sizeof(buckets) / sizeof(buckets[0]); ++i) {
        if (normalized >= buckets[i]) {
            return buckets[i] * magnitude;
        }
    }
    return magnitude;
}

double SceneEditorDigestOverlayQuantizeWorldValue(double value, double step) {
    if (!(step > 0.0) || !isfinite(step)) return value;
    return nearbyint(value / step) * step;
}

SceneEditorBezier3DInteractionMetrics SceneEditorDigestOverlayResolveBezierMetrics(
    const RuntimeSceneBridge3DDigestState* digest,
    const SceneEditorDigestOverlayProjector* projector) {
    SceneEditorBezier3DInteractionMetrics metrics = {1.0, 6.0, 4.0};
    double span = 0.0;
    double raw_step = 0.0;
    if (projector && projector->span_max > 0.0) {
        span = projector->span_max;
    } else if (digest && digest->has_scene_bounds) {
        double span_x = fabs(digest->bounds_max_x - digest->bounds_min_x);
        double span_y = fabs(digest->bounds_max_y - digest->bounds_min_y);
        double span_z = fabs(digest->bounds_max_z - digest->bounds_min_z);
        span = fmax(span_x, fmax(span_y, span_z));
    }
    if (!(span > 0.0) || !isfinite(span)) {
        span = 10.0;
    }
    raw_step = span / 40.0;
    metrics.snap_step = SceneEditorResolveNiceStepFloor(raw_step);
    if (metrics.snap_step < 0.01) {
        metrics.snap_step = 0.01;
    }
    metrics.gizmo_world_length = fmax(metrics.snap_step * 6.0, span * 0.125);
    if (metrics.gizmo_world_length > span * 0.25) {
        metrics.gizmo_world_length = span * 0.25;
    }
    if (metrics.gizmo_world_length < metrics.snap_step * 4.0) {
        metrics.gizmo_world_length = metrics.snap_step * 4.0;
    }
    metrics.default_handle_length = fmax(metrics.snap_step * 6.0, span * 0.12);
    if (metrics.default_handle_length > span * 0.20) {
        metrics.default_handle_length = span * 0.20;
    }
    if (metrics.default_handle_length > metrics.gizmo_world_length * 1.15) {
        metrics.default_handle_length = metrics.gizmo_world_length * 1.15;
    }
    return metrics;
}

static void SceneEditorDigestOverlayRotateCameraToWorld(const SceneEditorDigestOverlayProjector* projector,
                                                        double cam_x,
                                                        double cam_y,
                                                        double cam_z,
                                                        double* out_world_x,
                                                        double* out_world_y,
                                                        double* out_world_z) {
    double yaw_x = 0.0;
    double yaw_y = 0.0;
    double yaw_z = 0.0;
    if (!projector || !out_world_x || !out_world_y || !out_world_z) return;
    yaw_x = cam_x;
    yaw_y = cos(projector->pitch_rad) * cam_y + sin(projector->pitch_rad) * cam_z;
    yaw_z = -sin(projector->pitch_rad) * cam_y + cos(projector->pitch_rad) * cam_z;
    *out_world_x = cos(projector->yaw_rad) * yaw_x + sin(projector->yaw_rad) * yaw_y;
    *out_world_y = -sin(projector->yaw_rad) * yaw_x + cos(projector->yaw_rad) * yaw_y;
    *out_world_z = yaw_z;
}

double SceneEditorDigestOverlayResolveEditPlaneZ(const RuntimeSceneBridge3DDigestState* digest,
                                                 const SceneEditorDigestOverlayProjector* projector) {
    if (digest && digest->has_construction_plane) {
        return digest->construction_plane_offset;
    }
    if (projector) {
        return projector->center_z;
    }
    return 0.0;
}

bool SceneEditorDigestOverlayScreenRayToPlanePoint(const SceneEditorDigestOverlayProjector* projector,
                                                   int screen_x,
                                                   int screen_y,
                                                   double plane_z,
                                                   double* out_world_x,
                                                   double* out_world_y,
                                                   double* out_world_z) {
    double viewport_cx = 0.0;
    double viewport_cy = 0.0;
    double cam_plane_x = 0.0;
    double cam_plane_y = 0.0;
    double origin_rel_x = 0.0;
    double origin_rel_y = 0.0;
    double origin_rel_z = 0.0;
    double dir_rel_x = 0.0;
    double dir_rel_y = 0.0;
    double dir_rel_z = 0.0;
    double origin_x = 0.0;
    double origin_y = 0.0;
    double origin_z = 0.0;
    double dir_x = 0.0;
    double dir_y = 0.0;
    double dir_z = 0.0;
    double t = 0.0;
    if (!projector || !out_world_x || !out_world_y || !out_world_z) return false;
    if (projector->scale <= 1e-6) return false;
    viewport_cx = (double)projector->viewport.x + (double)projector->viewport.w * 0.5;
    viewport_cy = (double)projector->viewport.y + (double)projector->viewport.h * 0.5;
    cam_plane_x = ((double)screen_x - viewport_cx) / projector->scale;
    cam_plane_y = ((double)screen_y - viewport_cy) / projector->scale;
    SceneEditorDigestOverlayRotateCameraToWorld(projector,
                                                cam_plane_x,
                                                cam_plane_y,
                                                projector->distance,
                                                &origin_rel_x,
                                                &origin_rel_y,
                                                &origin_rel_z);
    SceneEditorDigestOverlayRotateCameraToWorld(projector,
                                                0.0,
                                                0.0,
                                                -1.0,
                                                &dir_rel_x,
                                                &dir_rel_y,
                                                &dir_rel_z);
    origin_x = projector->center_x + origin_rel_x;
    origin_y = projector->center_y + origin_rel_y;
    origin_z = projector->center_z + origin_rel_z;
    dir_x = dir_rel_x;
    dir_y = dir_rel_y;
    dir_z = dir_rel_z;
    if (fabs(dir_z) < 1e-6) return false;
    t = (plane_z - origin_z) / dir_z;
    if (t < 0.0) return false;
    *out_world_x = origin_x + dir_x * t;
    *out_world_y = origin_y + dir_y * t;
    *out_world_z = plane_z;
    return true;
}

bool SceneEditorDigestOverlayProjectGizmoAxisAtWorldPoint(
    const SceneEditorDigestOverlayProjector* projector,
    double base_x,
    double base_y,
    double base_z,
    SceneEditorBezier3DGizmoAxis axis,
    double world_length,
    int* out_anchor_x,
    int* out_anchor_y,
    int* out_end_x,
    int* out_end_y,
    double* out_pixels_per_unit) {
    double target_x = 0.0;
    double target_y = 0.0;
    double target_z = 0.0;
    int ax = 0;
    int ay = 0;
    int bx = 0;
    int by = 0;
    double dx = 0.0;
    double dy = 0.0;
    if (!projector) return false;
    target_x = base_x;
    target_y = base_y;
    target_z = base_z;
    switch (axis) {
        case SCENE_EDITOR_BEZIER_3D_GIZMO_AXIS_X:
            target_x += world_length;
            break;
        case SCENE_EDITOR_BEZIER_3D_GIZMO_AXIS_Y:
            target_y += world_length;
            break;
        case SCENE_EDITOR_BEZIER_3D_GIZMO_AXIS_Z:
            target_z += world_length;
            break;
        default:
            return false;
    }
    if (!SceneEditorDigestOverlayProjectPoint(projector, base_x, base_y, base_z, &ax, &ay)) return false;
    if (!SceneEditorDigestOverlayProjectPoint(projector, target_x, target_y, target_z, &bx, &by)) return false;
    dx = (double)bx - (double)ax;
    dy = (double)by - (double)ay;
    if (fabs(dx) < 1e-6 && fabs(dy) < 1e-6) return false;
    if (out_anchor_x) *out_anchor_x = ax;
    if (out_anchor_y) *out_anchor_y = ay;
    if (out_end_x) *out_end_x = bx;
    if (out_end_y) *out_end_y = by;
    if (out_pixels_per_unit) {
        *out_pixels_per_unit = sqrt(dx * dx + dy * dy) / world_length;
    }
    return true;
}

void SceneEditorDigestOverlayDrawLine3(SDL_Renderer* renderer,
                                       const SceneEditorDigestOverlayProjector* projector,
                                       double ax,
                                       double ay,
                                       double az,
                                       double bx,
                                       double by,
                                       double bz,
                                       SDL_Color color) {
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    if (!renderer || !projector) return;
    if (!SceneEditorDigestOverlayProjectPoint(projector, ax, ay, az, &x0, &y0)) return;
    if (!SceneEditorDigestOverlayProjectPoint(projector, bx, by, bz, &x1, &y1)) return;
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderDrawLine(renderer, x0, y0, x1, y1);
}

static void SceneEditorDigestOverlayDrawPathPassive3D(SDL_Renderer* renderer,
                                                      const SceneEditorDigestOverlayProjector* projector,
                                                      const Path* path,
                                                      const CameraPath3D* path3d,
                                                      SDL_Color curve_color) {
    SDL_Color start_color = {0, 200, 0, 235};
    SDL_Color end_color = {220, 40, 40, 235};
    PathTraversalEndpoints endpoints = {0};
    bool have_endpoints = false;
    int i = 0;
    if (!renderer || !projector || !path || !path3d || path->numPoints < 2) return;
    have_endpoints = PathResolveTraversalEndpoints(path, path3d, &endpoints);

    {
        Point previous = GetPositionAlongPathNormalized((Path*)path, 0.0);
        double previous_z = CameraPath3D_GetPositionZNormalized(path, path3d, 0.0);
        for (i = 1; i <= 48; ++i) {
            double t = (double)i / 48.0;
            Point current = GetPositionAlongPathNormalized((Path*)path, t);
            double current_z = CameraPath3D_GetPositionZNormalized(path, path3d, t);
            SceneEditorDigestOverlayDrawLine3(renderer,
                                              projector,
                                              previous.x,
                                              previous.y,
                                              previous_z,
                                              current.x,
                                              current.y,
                                              current_z,
                                              curve_color);
            previous = current;
            previous_z = current_z;
        }
    }

    if(SceneEditorMotionPathPanelActive()) return; /* Context curves have no edit markers. */
    for (i = 0; i < path->numPoints; ++i) {
        int px = 0;
        int py = 0;
        int radius = 0;
        SDL_Rect marker = {0, 0, 0, 0};
        SDL_Color color = curve_color;
        if (i != 0 && i != path->numPoints - 1) {
            continue;
        }
        if (!SceneEditorDigestOverlayProjectPoint(projector,
                                                  path->points[i].x,
                                                  path->points[i].y,
                                                  path3d->point_z[i],
                                                  &px,
                                                  &py)) {
            continue;
        }
        radius = 5;
        if (have_endpoints) {
            if (i == endpoints.start_point_index) {
                color = start_color;
            } else if (i == endpoints.end_point_index) {
                color = end_color;
            }
        } else {
            color = (i == 0) ? start_color : end_color;
        }
        marker = (SDL_Rect){px - radius, py - radius, radius * 2, radius * 2};
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
        SDL_RenderFillRect(renderer, &marker);
        SDL_SetRenderDrawColor(renderer, 20, 24, 32, 255);
        SDL_RenderDrawRect(renderer, &marker);
    }
}

int SceneEditorDigestOverlayRender(SDL_Renderer* renderer,
                                   const SDL_Rect* viewport,
                                   const SceneEditorDigestOverlayNavState* nav_state,
                                   int active_mode,
                                   int selected_object_index,
                                   int mouse_x,
                                   int mouse_y,
                                   const SceneEditorBezier3DGizmoState* bezier_gizmo_state,
                                   const SceneEditorCamera3DGizmoState* camera_gizmo_state) {
    RuntimeSceneBridge3DDigestState digest = {0};
    SceneEditorDigestOverlayProjector projector = {0};
    SDL_Rect previous_clip = {0, 0, 0, 0};
    SDL_bool clip_was_enabled = SDL_FALSE;
    int hover_object_index = -1;
    if (!renderer || !viewport || !nav_state || !bezier_gizmo_state || !camera_gizmo_state) return -1;
    if (!SceneEditorDigestOverlayResolve(&digest)) return -1;
    if (active_mode == EDITOR_MODE_MATERIAL) {
        bool focused_origin = MaterialEditorGetViewMode() == MATERIAL_EDITOR_VIEW_FOCUSED_ORIGIN;
        if (!SceneEditorDigestOverlayBuildObjectProjector(&digest,
                                                          viewport,
                                                          nav_state,
                                                          selected_object_index,
                                                          focused_origin,
                                                          &projector)) {
            return -1;
        }
    } else if (!SceneEditorDigestOverlayBuildProjector(&digest, viewport, nav_state, &projector)) {
        return -1;
    }

    clip_was_enabled = SDL_RenderIsClipEnabled(renderer);
    SDL_RenderGetClipRect(renderer, &previous_clip);
    SDL_RenderSetClipRect(renderer, &projector.viewport);
    if ((active_mode == EDITOR_MODE_OBJECT || (active_mode == EDITOR_MODE_MATERIAL &&
         MaterialEditorGetViewMode()==MATERIAL_EDITOR_VIEW_SCENE_PLACEMENT)) &&
        SceneEditorObjectMoveGizmoActiveAxis()==SCENE_EDITOR_BEZIER_3D_GIZMO_AXIS_NONE &&
        SceneEditorObjectMoveGizmoHoverAxis()==SCENE_EDITOR_BEZIER_3D_GIZMO_AXIS_NONE &&
        scene_editor_digest_overlay_point_in_rect(mouse_x, mouse_y, &projector.viewport)) {
        hover_object_index = SceneEditorViewportPickObject(&projector,mouse_x,mouse_y);
    }

    SceneEditorEventPlannerViewportPrepare(&projector);
    SceneEditorDigestOverlayRenderObjectLayer(renderer,
                                              &projector,
                                              &digest,
                                              active_mode,
                                              selected_object_index,
                                              hover_object_index);
    SceneEditorAtmosphereViewportDraw(renderer,&projector,&digest);
    if (active_mode == EDITOR_MODE_OBJECT) {
        SceneEditorObjectMoveGizmoRender(renderer, &projector, &digest,
                                         selected_object_index);
    }
    SceneEditorLightTimelineRenderViewportProxies(renderer,
                                                  &projector,
                                                  mouse_x,
                                                  mouse_y);
    if (active_mode == EDITOR_MODE_OBJECT || active_mode == EDITOR_MODE_MATERIAL) {
        SceneEditorDigestOverlayRenderMotionLayer(renderer,
                                                  &projector,
                                                  selected_object_index);
    }

    bool independent_path=SceneEditorMotionPathPanelActive();
    if(independent_path){
        SceneEditorDigestOverlayDrawPathPassive3D(renderer,&projector,&sceneSettings.cameraPath,&sceneSettings.cameraPath3D,(SDL_Color){140,140,160,45});
        SceneEditorDigestOverlayDrawPathPassive3D(renderer,&projector,&sceneSettings.bezierPath,&sceneSettings.bezierPath3D,(SDL_Color){130,150,155,45});
    }
    if (!independent_path && active_mode == EDITOR_MODE_CAMERA) {
        SceneEditorDigestOverlayDrawPathPassive3D(renderer,
                                                  &projector,
                                                  &sceneSettings.bezierPath,
                                                  &sceneSettings.bezierPath3D,
                                                  (SDL_Color){128, 214, 255, 72});
    } else if (!independent_path && active_mode == EDITOR_MODE_PATH) {
        SceneEditorDigestOverlayDrawPathPassive3D(renderer,
                                                  &projector,
                                                  &sceneSettings.cameraPath,
                                                  &sceneSettings.cameraPath3D,
                                                  (SDL_Color){210, 168, 255, 72});
    }

    if (!independent_path && active_mode == EDITOR_MODE_PATH) {
        SceneEditorDigestOverlayRenderBezierLayer(renderer,
                                                  &projector,
                                                  &digest,
                                                  mouse_x,
                                                  mouse_y,
                                                  bezier_gizmo_state);
    } else if (!independent_path && active_mode == EDITOR_MODE_CAMERA) {
        SceneEditorDigestOverlayRenderCameraLayer(renderer,
                                                  &projector,
                                                  &digest,
                                                  mouse_x,
                                                  mouse_y,
                                                  camera_gizmo_state);
    }

    SceneEditorTimelineRenderEvaluatedMarkers(renderer,&projector);

    SceneEditorDigestOverlayDrawLine3(renderer,
                                      &projector,
                                      projector.center_x,
                                      projector.center_y,
                                      projector.center_z,
                                      projector.center_x + projector.span_max * 0.15,
                                      projector.center_y,
                                      projector.center_z,
                                      (SDL_Color){230, 110, 110, 240});
    SceneEditorDigestOverlayDrawLine3(renderer,
                                      &projector,
                                      projector.center_x,
                                      projector.center_y,
                                      projector.center_z,
                                      projector.center_x,
                                      projector.center_y + projector.span_max * 0.15,
                                      projector.center_z,
                                      (SDL_Color){110, 220, 140, 240});
    SceneEditorDigestOverlayDrawLine3(renderer,
                                      &projector,
                                      projector.center_x,
                                      projector.center_y,
                                      projector.center_z,
                                      projector.center_x,
                                      projector.center_y,
                                      projector.center_z + projector.span_max * 0.15,
                                      (SDL_Color){120, 170, 240, 240});



    SceneEditorEventPlannerViewport(renderer,&projector);
    if (clip_was_enabled) {
        SDL_RenderSetClipRect(renderer, &previous_clip);
    } else {
        SDL_RenderSetClipRect(renderer, NULL);
    }
    return hover_object_index;
}
