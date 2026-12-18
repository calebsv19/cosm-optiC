#ifndef SCENE_EDITOR_FOCUS_PREVIEW_H
#define SCENE_EDITOR_FOCUS_PREVIEW_H

#include "editor/scene_editor_render_control.h"

bool SceneEditorLiveLensOpen(const SceneEditorRenderOptions *, RuntimeSpectralCameraLens);
bool SceneEditorLiveLensSliderEvent(const SDL_Event *);
bool SceneEditorLiveLensBusy(void);
bool SceneEditorLiveLensActive(void);
bool SceneEditorFocusPreviewOpen(const SceneEditorRenderOptions *draft, bool pick,
                                 char *diagnostic, size_t diagnostic_size);
bool SceneEditorFocusPreviewIsOpen(void);
void SceneEditorFocusPreviewClose(void);
bool SceneEditorFocusPreviewControl(const char *name, SDL_Rect *out);
void SceneEditorFocusPreviewDraw(SDL_Renderer *renderer, SDL_Rect panel);
bool SceneEditorFocusPreviewEvent(SDL_Event *event, SceneEditorRenderOptions *draft,
                                  RuntimeSpectralCameraLens starter);

#endif
