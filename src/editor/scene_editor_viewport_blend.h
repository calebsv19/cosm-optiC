#ifndef SCENE_EDITOR_VIEWPORT_BLEND_H
#define SCENE_EDITOR_VIEWPORT_BLEND_H
#include "editor/scene_editor_digest_overlay.h"
#include <math.h>

/* Use the same easing for interactive ticks and deterministic preview frames. */
static inline SceneEditorDigestOverlayNavState SceneEditorViewportBlend(
    const SceneEditorDigestOverlayNavState *current,
    const SceneEditorDigestOverlayNavState *a,const SceneEditorDigestOverlayNavState *b,double t) {
    if (t>=1) return *b;
    if (t<=0) return *a;
    t=t*t*(3-2*t);
    SceneEditorDigestOverlayNavState v=*current;
    v.target_x=a->target_x+t*(b->target_x-a->target_x);
    v.target_y=a->target_y+t*(b->target_y-a->target_y);
    v.target_z=a->target_z+t*(b->target_z-a->target_z);
    v.orbit_yaw_deg=a->orbit_yaw_deg+t*remainder(b->orbit_yaw_deg-a->orbit_yaw_deg,360);
    v.orbit_pitch_deg=a->orbit_pitch_deg+t*(b->orbit_pitch_deg-a->orbit_pitch_deg);
    v.overlay_zoom=exp((1-t)*log(a->overlay_zoom)+t*log(b->overlay_zoom));
    return v;
}
#endif
