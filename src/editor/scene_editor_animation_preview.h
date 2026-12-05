#ifndef SCENE_EDITOR_ANIMATION_PREVIEW_H
#define SCENE_EDITOR_ANIMATION_PREVIEW_H

#include <SDL.h>
#include <json-c/json.h>
#include <stdbool.h>
#include <stddef.h>

bool SceneEditorPreviewCommand(const char *action, json_object *params, char *message, size_t size);
json_object *SceneEditorPreviewRead(void);
bool SceneEditorPreviewBusy(void);
void SceneEditorPreviewPoll(void);
void SceneEditorPreviewReset(void);

void SceneEditorPreviewPanelDraw(SDL_Renderer *renderer, SDL_Rect viewport);
bool SceneEditorPreviewPanelEvent(SDL_Event *event);
bool SceneEditorPreviewPanelControl(const char *name, SDL_Rect *out);
bool SceneEditorPreviewPanelDraft(void);
bool SceneEditorPreviewPanelOpen(void);
bool SceneEditorPreviewOpenLocalFile(const char *path);
void SceneEditorPreviewPanelClose(void);
void SceneEditorPreviewPanelReleaseFocus(void);

#endif
