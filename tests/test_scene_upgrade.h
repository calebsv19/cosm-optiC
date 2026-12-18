/* Included alongside the timeline fixture builders. */
#include "editor/scene_editor_document.h"
static void test_editor_runtime_upgrade(void) {
    char path[] = "/tmp/optic-scene-upgrade-XXXXXX", diagnostic[512] = {0};
    int fd = mkstemp(path);
    assert_true("upgrade_create", fd >= 0);
    if (fd < 0)
        return;
    close(fd);
    json_object *scene = runtime_scene_with_light_timeline("light/key");
    json_object_object_del(scene, "schema_version");
    json_object *light = NULL;
    json_pointer_get(scene, "/extensions/ray_tracing/authoring/light_timeline", &light);
    json_object_object_add(light, "annotation", json_object_new_string("retained"));
    assert_true("upgrade_fixture", json_object_to_file(path, scene) == 0);
    bool opened = SceneEditorDocumentOpen(path, diagnostic, sizeof(diagnostic));
    assert_true("upgrade_open", opened);
    json_object *original = json_object_from_file(path);
    assert_true("upgrade_read_only", json_object_equal(scene, original));
    json_object_put(original);
    assert_true("upgrade_save", opened && SceneEditorDocumentSave(diagnostic, sizeof(diagnostic)));
    SceneEditorDocumentClose();
    json_object *saved = json_object_from_file(path), *timeline = NULL;
    json_pointer_get(saved, "/extensions/ray_tracing/authoring/light_timeline", &timeline);
    assert_true("upgrade_schema",
                json_object_get_int(json_object_object_get(saved, "schema_version")) == 1);
    assert_true("upgrade_track", json_object_get_int(json_object_object_get(timeline, "version")) == 2 &&
                                     json_object_object_get(timeline, "tracks") &&
                                     !json_object_object_get(timeline, "progress_track"));
    assert_true("upgrade_metadata", json_object_equal(json_object_object_get(timeline, "annotation"),
                                                      json_object_object_get(light, "annotation")));
    assert_true("upgrade_reopen", SceneEditorDocumentOpen(path, diagnostic, sizeof(diagnostic)) &&
                                      SceneEditorDocumentSave(diagnostic, sizeof(diagnostic)));
    SceneEditorDocumentClose();
    json_object *again = json_object_from_file(path);
    assert_true("upgrade_idempotent", json_object_equal(saved, again));
    json_object_put(again);
    json_object_object_add(saved, "schema_version", json_object_new_int(99));
    assert_true("upgrade_refuse_future",
                json_object_to_file(path, saved) == 0 &&
                    !SceneEditorDocumentOpen(path, diagnostic, sizeof(diagnostic)));
    SceneEditorDocumentClose();
    json_object_put(saved);
    json_object_put(scene);
    unlink(path);
    char lock[256];
    snprintf(lock, sizeof(lock), "/tmp/.%s.managed.lock", strrchr(path, '/') + 1);
    unlink(lock);
}
