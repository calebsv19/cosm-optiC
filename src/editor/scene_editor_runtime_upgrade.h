#ifndef OPTIC_SCENE_EDITOR_RUNTIME_UPGRADE_H
#define OPTIC_SCENE_EDITOR_RUNTIME_UPGRADE_H
#include <json-c/json.h>
#include <stdbool.h>
/* Only operates on a private, validated document. A failed candidate is discarded. */
bool SceneEditorUpgradeRuntime(json_object *root);
#endif
