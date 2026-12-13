#include "core_scene_placement_json.h"
#include "cJSON.h"
#include <assert.h>
#define POSE "\"translation_m\":[0,1,2],\"rotation_deg\":[0,90,0],\"scale\":1"
int main(void) {
    const char *json = "{\"schema\":\"shared_object_v1\",\"definitions\":{\"brush\":{\"revision\":\"r1\","
        "\"parts\":{\"wood\":{\"representation\":\"mesh\",\"geometry_id\":\"a\",\"source_sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\"," POSE "}}}},\"placements\":{\"p\":{"
        "\"definition\":\"brush\",\"revision\":\"r1\",\"members\":{\"wood\":\"p_wood\"}," POSE "}}}";
    cJSON *doc = cJSON_Parse(json);
    assert(doc && !core_scene_placement_check(doc));
    cJSON *placement = cJSON_GetObjectItem(doc,"placements")->child;
    cJSON *copy = cJSON_Duplicate(placement,1);
    cJSON_AddItemToObject(cJSON_GetObjectItem(doc,"placements"),"q",copy);
    assert(core_scene_placement_check(doc));
    cJSON_DeleteItemFromObject(cJSON_GetObjectItem(doc,"placements"),"q");
    cJSON *part = cJSON_GetObjectItem(cJSON_GetObjectItem(doc,"definitions")->child,"parts")->child;
    cJSON_AddStringToObject(part,"parent","missing");
    assert(core_scene_placement_check(doc));
    cJSON_ReplaceItemInObject(part,"parent",cJSON_CreateString("wood"));
    assert(core_scene_placement_check(doc));
    cJSON_DeleteItemFromObject(part,"parent");
    cJSON_ReplaceItemInObject(placement,"revision",cJSON_CreateString("old"));
    assert(core_scene_placement_check(doc));
    cJSON_ReplaceItemInObject(placement,"revision",cJSON_CreateString("r1"));
    cJSON_AddNumberToObject(placement,"scale",1);
    assert(core_scene_placement_check(doc));
    cJSON_DeleteItemFromObject(placement,"scale");
    cJSON_SetNumberValue(cJSON_GetObjectItem(placement,"scale"),-1);
    assert(core_scene_placement_check(doc));
    cJSON_SetNumberValue(cJSON_GetObjectItem(placement,"scale"),1);
    cJSON_AddStringToObject(placement,"parent","absent");
    assert(core_scene_placement_check(doc));
    cJSON_DeleteItemFromObject(placement,"parent");
    cJSON *overrides=cJSON_AddObjectToObject(placement,"overrides");
    cJSON *wood=cJSON_AddObjectToObject(overrides,"wood");
    double rgb[3]={1,0.5,0};
    cJSON_AddItemToObject(wood,"tint",cJSON_CreateDoubleArray(rgb,3));
    assert(!core_scene_placement_check(doc));
    cJSON_AddNumberToObject(wood,"unknown",2);
    assert(core_scene_placement_check(doc));
    cJSON_DeleteItemFromObject(wood,"unknown");
    cJSON_SetNumberValue(cJSON_GetArrayItem(cJSON_GetObjectItem(wood,"tint"),1),2);
    assert(core_scene_placement_check(doc));
    cJSON_Delete(doc);
    return 0;
}
