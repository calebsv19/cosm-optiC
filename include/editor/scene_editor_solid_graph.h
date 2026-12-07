#ifndef SCENE_EDITOR_SOLID_GRAPH_H
#define SCENE_EDITOR_SOLID_GRAPH_H

#include <json-c/json.h>
#include <stdbool.h>
#include <stddef.h>

bool SceneEditorSolidGraphAttached(int index);
json_object *SceneEditorSolidGraphRead(int index, char *message, size_t size);
bool SceneEditorSolidGraphEdit(int index, unsigned long long revision, const char *digest,
    const char *scope, json_object *operation, char *message, size_t size);
#endif
