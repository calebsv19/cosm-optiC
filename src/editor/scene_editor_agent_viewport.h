#ifndef SCENE_EDITOR_AGENT_VIEWPORT_H
#define SCENE_EDITOR_AGENT_VIEWPORT_H
#include <stdbool.h>
#include <stddef.h>
#include <json-c/json.h>
bool SceneEditorAgentFrame(json_object *params,json_object *response,char *message,size_t size);
void SceneEditorAgentViewRead(json_object *response);
bool SceneEditorAgentViewMoving(void);
bool SceneEditorAgentViewTick(void);
void SceneEditorAgentViewCancel(void);
#endif
