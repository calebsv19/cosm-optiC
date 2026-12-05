#pragma once
#include "animation/evaluated_scene_snapshot.h"
#include <SDL.h>
#include <json-c/json.h>
bool SceneEditorCloudOwnsViewport(SDL_Rect area);
bool SceneEditorCloudDraw(SDL_Renderer *renderer, SDL_Rect viewport);
bool SceneEditorCloudEvent(const SDL_Event *event);
void SceneEditorCloudShutdown(void);
bool SceneEditorCloudPin(char *message, size_t size);
bool SceneEditorCloudCheck(char *message, size_t size);
bool SceneEditorCloudRender(const char *id, TimelineSample sample,
                            unsigned long long revision, char *message,
                            size_t size);
json_object *
SceneEditorCloudObservation(const RayEvaluatedSceneSnapshot *snapshot);

json_object *SceneEditorCloudRead(void);
