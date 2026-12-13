#ifndef CORE_SCENE_PLACEMENT_JSON_H
#define CORE_SCENE_PLACEMENT_JSON_H
struct cJSON;
/* Optional cJSON adapter. Null diagnostic means the complete catalog is valid. */
const char *core_scene_placement_check(const struct cJSON *catalog);
#endif
