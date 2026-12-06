#include "scene_editor_particle_recording.h"
#include "animation/sequence_time.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_timeline.h"
#include "editor/scene_editor_typography.h"
#include "import/particle_recording.h"
#include "import/sequence_clock_json.h"
#include "scene_editor_document_transaction.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool expanded;
static SDL_Rect track;
static json_object *get(json_object *o, const char *k) {
  return json_object_object_get(o, k);
}
static int64_t number(json_object *o, const char *k) {
  return json_object_get_int64(get(o, k));
}
void SceneEditorParticleTrackReset(void) {
  expanded = false;
  track = (SDL_Rect){0};
}
void SceneEditorParticleTrackLayout(TimelineLayout *l) {
  track = (SDL_Rect){0};
  if (!ParticleRecordingActive() || l->body.h < 24)
    return;
  track = l->body;
  track.h = expanded && l->body.h >= 75 ? 70 : 23;
  SDL_Rect *parts[] = {&l->body, &l->grid, &l->gutter};
  for (int i = 0; i < 3; ++i) {
    parts[i]->y += track.h;
    parts[i]->h -= track.h;
  }
}
TimelineSample SceneEditorParticleSavedCursor(json_object *root) {
  json_object *b = ParticleRecordingBinding(root);
  return (TimelineSample){
      number(b, "selected_frame"), (uint32_t)number(b, "cursor_numerator"),
      get(b, "cursor_denominator") ? (uint32_t)number(b, "cursor_denominator")
                                   : 1};
}
void SceneEditorParticleStoreCursor(json_object *root) {
  json_object *binding = ParticleRecordingBinding(root);
  TimelineSample sample;
  if (!binding || !SceneEditorTimelineCurrentSample(&sample))
    return;
  json_object_object_add(binding, "selected_frame",
                         json_object_new_int64(sample.absolute_frame));
  json_object_object_add(binding, "cursor_numerator",
                         json_object_new_int64(sample.subframe_numerator));
  json_object_object_add(binding, "cursor_denominator",
                         json_object_new_int64(sample.subframe_denominator));
}
static bool clock_at(SequenceClock *clock) {
  json_object *root = document_authoring_root();
  json_object *a =
      get(get(get(root, "extensions"), "ray_tracing"), "authoring");
  return SequenceClockFromJson(get(a, "sequence"), clock);
}
/* Each mark belongs to the Play/Hold segment where its source time is reached.
 */
static bool mark(const SequenceClock *clock, const SequenceSegment *seg,
                 SequenceTime time, TimelineSample *result) {
  SequenceTime distance, frames;
  if (SequenceTimeSubtract(time, seg->source_start, &distance) != SEQUENCE_OK)
    return false;
  if (seg->kind == SEQUENCE_HOLD) {
    if (distance.numerator)
      return false;
    frames = (SequenceTime){0, 1};
  } else if (SequenceTimeMultiply(
                 distance,
                 (SequenceTime){seg->speed.denominator, seg->speed.numerator},
                 &frames) != SEQUENCE_OK ||
             SequenceTimeMultiply(
                 frames,
                 (SequenceTime){clock->rate.frames_per_second_numerator,
                                clock->rate.frames_per_second_denominator},
                 &frames) != SEQUENCE_OK)
    return false;
  uint64_t whole = frames.numerator / frames.denominator;
  if (whole >= seg->frame_count || frames.denominator > UINT32_MAX)
    return false;
  *result = (TimelineSample){clock->range.start_frame +
                                 (int64_t)(seg->start_frame + whole),
                             (uint32_t)(frames.numerator % frames.denominator),
                             (uint32_t)frames.denominator};
  return true;
}
static double position(TimelineSample s) {
  return s.absolute_frame +
         (double)s.subframe_numerator / s.subframe_denominator;
}
static bool marks(SDL_Renderer *r, const TimelineLayout *l,
                  const TimelineView *v, const SequenceClock *clock,
                  double cursor, int x, int direction, TimelineSample *choice) {
  json_object *b = ParticleRecordingActive(), *rows = get(b, "frames"),
              *dt = get(b, "step_seconds");
  double best = HUGE_VAL;
  for (size_t j = 0; j < clock->segment_count; ++j)
    for (size_t i = 0; i < json_object_array_length(rows); ++i) {
      int64_t step = number(json_object_array_get_idx(rows, i), "step");
      SequenceTime time;
      TimelineSample sample;
      if (SequenceTimeMultiply((SequenceTime){step, 1},
                               (SequenceTime){number(dt, "numerator"),
                                              number(dt, "denominator")},
                               &time) != SEQUENCE_OK ||
          !mark(clock, &clock->segments[j], time, &sample))
        continue;
      double f = position(sample);
      int at = TimelineViewX(v, l->grid, f);
      if (r) {
        if (at >= l->ruler.x && at < l->panel.x + l->panel.w)
          SDL_RenderDrawLine(r, at, track.y + 5, at, track.y + 18);
      } else {
        double distance = direction ? (f - cursor) * direction : abs(at - x);
        if ((!direction || distance > 0) && distance < best) {
          best = distance;
          *choice = sample;
        }
      }
    }
  return isfinite(best);
}
void SceneEditorParticleTrackDraw(SDL_Renderer *r, const TimelineLayout *l,
                                  const TimelineView *v,
                                  TimelineSample sample) {
  SequenceClock clock;
  SequenceEvaluation e;
  if (!track.h || !clock_at(&clock) ||
      SequenceClockEvaluateHeldSample(&clock, sample, &e) != SEQUENCE_OK)
    return;
  json_object *b = ParticleRecordingActive(), *rows = get(b, "frames"),
              *dt = get(b, "step_seconds");
  int i = ParticleRecordingIndex(b, e.simulation_time);
  if (i < 0)
    return;
  SDL_SetRenderDrawColor(r, 30, 42, 48, 255);
  SDL_RenderFillRect(r, &track);
  SDL_Color ink = {215, 229, 239, 255};
  SceneEditorLabelLeft(
      r, (SDL_Rect){track.x + 6, track.y, l->gutter.w - 6, 22},
      expanded ? "- ParticleSim recording" : "+ ParticleSim recording", ink);
  SDL_SetRenderDrawColor(r, 102, 200, 225, 255);
  marks(r, l, v, &clock, 0, 0, 0, NULL);
  if (track.h < 60)
    return;
  static char state[512], material[512];
  int64_t step = number(json_object_array_get_idx(rows, i), "step");
  double sec =
      (double)step * number(dt, "numerator") / number(dt, "denominator");
  const char *name = json_object_get_string(get(b, "material"));
  snprintf(state, sizeof(state),
           "Shot %.3f s   |   Recorded %.3f s   |   Sample %d/%zu   |   Native "
           "step %lld",
           (double)e.presentation_time.numerator /
               e.presentation_time.denominator,
           sec, i + 1, json_object_array_length(rows), (long long)step);
  if (get(b, "step_ticks")) {
    size_t end = strlen(state);
    snprintf(state + end, sizeof(state) - end, "   |   ParticleSim tick %lld",
             (long long)step * number(b, "step_ticks"));
  }
  json_object *bounds = get(b, "bounds_m");
  double extent[2][3];
  for (size_t side = 0; side < 2; ++side) {
    json_object *point = json_object_array_get_idx(bounds, side);
    for (size_t axis = 0; axis < 3; ++axis)
      extent[side][axis] =
          json_object_get_double(json_object_array_get_idx(point, axis));
  }
  snprintf(material, sizeof(material),
           "%s   |   %lld probes   |   %.0f represented   |   Bounds (m) "
           "[%.4g, %.4g, %.4g] to [%.4g, %.4g, %.4g]",
           name, (long long)number(b, "probe_count"),
           json_object_get_double(get(b, "represented_count")), extent[0][0],
           extent[0][1], extent[0][2], extent[1][0], extent[1][1],
           extent[1][2]);
  if (get(b,"floor_motion_v1")) {
    snprintf(state,sizeof(state),"Shot %.3f s   |   Recorded %.6f s   |   Sample %d/%zu",
      (double)e.presentation_time.numerator/e.presentation_time.denominator,sec,i+1,json_object_array_length(rows));
    snprintf(material,sizeof(material),"Recorded floor coating and airborne grains   |   Open the cloud view for mass and surface loading");
  }
  int left = track.x + 154;
  SceneEditorLabelLeft(r, (SDL_Rect){track.x + 5, track.y + 24, 72, 22},
                       "< Previous", ink);
  SceneEditorLabelLeft(r, (SDL_Rect){track.x + 83, track.y + 24, 65, 22},
                       "Next >", ink);
  SceneEditorLabelLeft(r, (SDL_Rect){left, track.y + 24, track.w - 156, 22},
                       state, ink);
  SceneEditorLabelLeft(r,
                       (SDL_Rect){track.x + 6, track.y + 46, track.w - 12, 22},
                       material, ink);
}
bool SceneEditorParticleTrackClick(const TimelineLayout *l,
                                   const TimelineView *v, int x, int y,
                                   TimelineSample current) {
  if (!track.h || x < track.x || x >= track.x + track.w || y < track.y ||
      y >= track.y + track.h)
    return false;
  if (y < track.y + 23 && x < l->ruler.x) {
    expanded = !expanded;
    return true;
  }
  int direction = 0;
  if (y >= track.y + 23) {
    if (y >= track.y + 46 || x >= track.x + 152)
      return true;
    direction = x < track.x + 80 ? -1 : 1;
  }
  TimelineSample chosen;
  SequenceClock clock;
  if (clock_at(&clock) &&
      marks(NULL, l, v, &clock, position(current), x, direction, &chosen)) {
    SceneEditorTimelinePause();
    SceneEditorTimelineSeekSample(chosen);
  }
  return true;
}
