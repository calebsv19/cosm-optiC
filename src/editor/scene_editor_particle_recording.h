#ifndef SCENE_EDITOR_PARTICLE_RECORDING_H
#define SCENE_EDITOR_PARTICLE_RECORDING_H
#include "app/scene_timeline_session.h"
#include "scene_editor_timeline_view.h"
#include <json-c/json.h>
bool SceneEditorParticleImport(const char *index, char *scene, size_t capacity,
                               char *message, size_t size);
void SceneEditorParticleTrackLayout(TimelineLayout *layout);
void SceneEditorParticleTrackDraw(SDL_Renderer *renderer,
                                  const TimelineLayout *layout,
                                  const TimelineView *view,
                                  TimelineSample sample);
bool SceneEditorParticleTrackClick(const TimelineLayout *layout,
                                   const TimelineView *view, int x, int y,
                                   TimelineSample sample);
void SceneEditorParticleTrackReset(void);
void SceneEditorParticleStoreCursor(json_object *root);
TimelineSample SceneEditorParticleSavedCursor(json_object *root);
#endif
