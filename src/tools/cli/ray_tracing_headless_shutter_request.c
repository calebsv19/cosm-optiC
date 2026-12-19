#include "ray_tracing_headless_shutter_request.h"
#include "ray_tracing_headless_shutter_volume.h"

#include "app/ray_tracing_request_utils.h"
#include "app/ray_tracing_sha256.h"
#include "import/runtime_camera_rig.h"
#include "import/runtime_rigid_result.h"
#include "import/runtime_scene_object_timeline.h"
#include "import/runtime_scene_timeline.h"
#include "render/runtime_spectral_scene_profile.h"
#include "animation/timeline_camera_channels.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static bool refuse(char *diag, size_t size, const char *message) {
    snprintf(diag, size, "%s", message);
    return false;
}

static json_object *read_document(const char *path, size_t limit, char sha[65]) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    char *bytes = malloc(limit + 1);
    if (!bytes) {
        fclose(file);
        return NULL;
    }
    size_t n = fread(bytes, 1, limit + 1, file);
    bool read_ok = !ferror(file) && n && n <= limit && !memchr(bytes, 0, n);
    fclose(file);

    json_tokener *tokener = read_ok ? json_tokener_new() : NULL;
    json_object *document = NULL;
    if (tokener) {
        json_tokener_set_flags(tokener, JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
        document = json_tokener_parse_ex(tokener, bytes, (int)n);
        if (json_tokener_get_error(tokener) != json_tokener_success ||
            !json_object_is_type(document, json_type_object) ||
            !ray_tracing_sha256_bytes(bytes, n, sha)) {
            json_object_put(document);
            document = NULL;
        }
        json_tokener_free(tokener);
    }
    free(bytes);
    return document;
}

static json_object *field(json_object *owner, const char *key) {
    json_object *value = NULL;
    if (owner) json_object_object_get_ex(owner, key, &value);
    return value;
}

static bool fields(json_object *object, size_t count) {
    return json_object_is_type(object, json_type_object) &&
           (size_t)json_object_object_length(object) == count;
}

static const char *word(json_object *object, const char *key) {
    json_object *value = field(object, key);
    if (!json_object_is_type(value, json_type_string)) return "";
    const char *s = json_object_get_string(value);
    return strlen(s) == (size_t)json_object_get_string_len(value) ? s : "";
}

static bool natural(json_object *object, const char *key, uint64_t limit, uint64_t *out) {
    json_object *value = field(object, key);
    if (!json_object_is_type(value, json_type_int) || json_object_get_int64(value) < 0 ||
        json_object_get_uint64(value) > limit) return false;
    *out = json_object_get_uint64(value);
    return true;
}

static bool ratio(json_object *object, const char *key, SequenceTime *out) {
    json_object *value = field(object, key);
    return fields(value, 2) && natural(value, "numerator", INT64_MAX, &out->numerator) &&
           natural(value, "denominator", INT64_MAX, &out->denominator) &&
           SequenceTimeReduce(*out, out) == SEQUENCE_OK;
}

static json_object *authoring(json_object *scene) {
    return field(field(field(scene, "extensions"), "ray_tracing"), "authoring");
}

bool ShutterStillRequest_CheckAsset(const char *path, const char *sha, size_t limit) {
    char resolved[PATH_MAX], digest[65];
    struct stat st;
    return realpath(path, resolved) && !strcmp(resolved, path) &&
           lstat(resolved, &st) == 0 && S_ISREG(st.st_mode) &&
           st.st_size > 0 && (uint64_t)st.st_size <= limit &&
           ray_tracing_sha256_file(resolved, digest) && !strcmp(digest, sha);
}

bool ShutterStillRequest_CheckGlassAsset(const ShutterStillRequest *q) {
    return !q->glass_asset_path[0] || ShutterStillRequest_CheckAsset(q->glass_asset_path, q->glass_asset_sha256, 4*1024*1024);
}

bool ShutterStillRequest_LocalPath(const ShutterStillRequest *q, const char *relative, char path[PATH_MAX]) {
    const char letters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/.";
    if (!relative[0] || relative[0]=='/' || relative[strspn(relative, letters)] ||
        strstr(relative, "..")) return false;
    char dir[PATH_MAX], base[PATH_MAX], resolved[PATH_MAX];
    RayTracingDirnameOf(q->scene_path, dir, sizeof(dir));
    return realpath(dir, base) &&
           snprintf(path, PATH_MAX, "%s/%s", base, relative) < PATH_MAX &&
           realpath(path, resolved) && !strcmp(path, resolved);
}

bool ShutterStillRequest_CheckRigidInputs(const ShutterStillRequest *q, bool authenticate) {
    if (!q->rigid) return true;
    char resolved[PATH_MAX];
    if (!realpath(q->rigid_bundle, resolved) || strcmp(resolved, q->rigid_bundle)) return false;
    for (size_t i=0; i<q->rigid_mesh_count; ++i) {
        const ShutterAsset *mesh=&q->rigid_meshes[i];
        if (!ShutterStillRequest_CheckAsset(mesh->path, mesh->sha256, 64*1024*1024)) return false;
    }
    if (!authenticate) return true;
    RuntimeRigidResult *candidate = NULL;
    bool valid = RuntimeRigidResultPrepare(q->scene, q->scene_path, &candidate, NULL, 0) &&
        candidate && RuntimeRigidResultMeshesMatch(candidate, ray_tracing_runtime_mesh_assets_last(), NULL, 0);
    RuntimeRigidResultFree(candidate);
    return valid;
}

static bool admit_rigid_mesh(ShutterStillRequest *q, json_object *obj) {
    json_object *ext = field(obj, "extensions");
    json_object *mesh = field(ext, "line_drawing");
    const char *path = word(mesh, "runtime_mesh_path");
    const char *sha = word(mesh, "runtime_mesh_sha256");
    ShutterAsset *asset = &q->rigid_meshes[q->rigid_mesh_count];
    if (!fields(ext, 1) || !fields(mesh, 2) || !field(obj, "geometry_ref") ||
        strlen(sha)!=64 || sha[strspn(sha,"0123456789abcdef")] ||
        !ShutterStillRequest_LocalPath(q, path, asset->path)) return false;
    memcpy(asset->sha256, sha, sizeof(asset->sha256));
    ++q->rigid_mesh_count;
    return true;
}

static bool admit_glass_asset(ShutterStillRequest *q, json_object *object) {
    json_object *extensions = field(object, "extensions");
    json_object *mesh = field(extensions, "line_drawing");
    json_object *geometry = field(object, "geometry_ref");
    const char *id = word(geometry, "id");
    const char *sha = word(mesh, "runtime_mesh_sha256");
    const char *path = word(mesh, "runtime_mesh_path");
    const char letters[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
    char relative[110], dir[PATH_MAX], resolved_dir[PATH_MAX];
    if (q->glass_asset_path[0] || !fields(extensions, 1) || !fields(mesh, 2) ||
        !fields(geometry, 3) || strcmp(word(geometry, "kind"), "mesh_asset") ||
        strcmp(word(geometry, "variant"), "runtime_default") ||
        !id[0] || strlen(id) > 63 || id[strspn(id, letters)] ||
        strlen(sha) != 64 || sha[strspn(sha, "0123456789abcdef")]) return false;
    snprintf(relative, sizeof(relative), "assets/mesh_assets/%s.runtime.json", id);
    RayTracingDirnameOf(q->scene_path, dir, sizeof(dir));
    if (strcmp(relative, path) || !realpath(dir, resolved_dir) ||
        snprintf(q->glass_asset_path, sizeof(q->glass_asset_path), "%s/%s",
                 resolved_dir, relative) >= (int)sizeof(q->glass_asset_path)) return false;
    memcpy(q->glass_asset_sha256, sha, sizeof(q->glass_asset_sha256));
    return ShutterStillRequest_CheckGlassAsset(q);
}

/* Native Save includes ordinary 2D/legacy UI overlays. Empty paths and
   material rows add no alternate motion or optics owner to the V3 shot. */
#include "import/particle_recording.h"

static bool admitted_authoring(json_object *author, bool particles) {
    if (!json_object_is_type(author, json_type_object) ||
        !field(author, "scene_timeline") || !field(author, "camera_rig")) return false;
    json_object_object_foreach(author, key, value) {
        if (particles && (!strcmp(key,"sequence") || !strcmp(key,"particle_recording"))) continue;
        if (!strcmp(key,"scene_timeline") || !strcmp(key,"camera_rig") || !strcmp(key,"shutter_volume"))
            continue;
        if (!strcmp(key,"environment") || !strcmp(key,"light_settings")) {
            if (!json_object_is_type(value, json_type_object)) return false;
            continue;
        }
        json_object *array = value;
        if (!strcmp(key,"camera_path") || !strcmp(key,"camera_path_depth") ||
            !strcmp(key,"light_path") || !strcmp(key,"light_path_depth")) {
            array = field(value,"points");
        } else if (strcmp(key,"object_materials")) return false;
        if (!json_object_is_type(array, json_type_array) || json_object_array_length(array)) return false;
    }
    return true;
}

static bool admitted_scene(ShutterStillRequest *q, char *diag, size_t size) {
    json_object *extensions = field(q->scene, "extensions");
    json_object *ray = field(extensions, "ray_tracing");
    json_object *author = authoring(q->scene);
    json_object *objects = field(q->scene, "objects");
    json_object *result = field(ray, "rigid_result");
    json_object *recorded_volume = field(author, "shutter_volume");
    q->rigid = result != NULL;
    if (q->rigid) {
        const char *rev = word(result, "result_revision");
        if (!field(extensions, "rigid_scene") || !RuntimeRigidResultValidateReference(q->scene, diag, size) ||
            !ShutterStillRequest_LocalPath(q, word(result, "bundle_path"), q->rigid_bundle) || strlen(rev)!=64)
            return refuse(diag, size, "shutter needs an authenticated scene-relative rigid recording");
        memcpy(q->rigid_revision, rev, sizeof(q->rigid_revision));
    }
    bool particles = ParticleRecordingBinding(q->scene) != NULL;
    if (particles && (!recorded_volume || !ParticleRecordingValidate(q->scene,q->scene_path,diag,size))) return false;
    if ((!particles && json_object_object_get_ex(author, "sequence", NULL)) ||
        json_object_object_get_ex(author, "atmosphere_attachment", NULL))
        return refuse(diag, size, "generic recorded and attached sources require a qualified shutter adapter");
    int editor_metadata = (field(ray, "editor_shutter_v1") != NULL) +
                          (field(ray, "editor_render_integrator_v1") != NULL);
    bool has_overlay_metadata = json_object_is_type(field(extensions, "overlay_merge"), json_type_object);
    if (strcmp(word(q->scene, "schema_variant"), "scene_runtime_v1") ||
        strcmp(word(q->scene, "unit_system"), "meters") ||
        !json_object_is_type(objects, json_type_array) || !json_object_array_length(objects) ||
        json_object_array_length(objects) > 32 ||
        !fields(extensions, (q->rigid ? 2 : 1) + has_overlay_metadata) || !fields(ray, (q->rigid ? 3 : 2) + editor_metadata) ||
        !admitted_authoring(author,particles) ||
        !field(ray, "spectral_transport_v1")) {
        return refuse(diag, size, "shutter needs a meter-scale authored camera rig and timeline, a saved explicit V3 profile, and no alternate legacy paths or material rows");
    }
    json_object_object_foreach(q->scene, key, value) {
        (void)value;
        if (q->rigid && (!strcmp(key,"constraints") || !strcmp(key,"hierarchy") ||
            !strcmp(key,"materials") || !strcmp(key,"space_mode_intent"))) continue;
        if (strcmp(key, "schema_family") && strcmp(key, "schema_variant") &&
            strcmp(key, "schema_version") && strcmp(key, "scene_id") &&
            strcmp(key, "space_mode_default") && strcmp(key, "unit_system") &&
            strcmp(key, "world_scale") && strcmp(key, "objects") &&
            strcmp(key, "lights") && strcmp(key, "cameras") && strcmp(key, "extensions")) {
            return refuse(diag, size, "shutter requires a bounded authored runtime scene");
        }
    }
    if (!RuntimeSpectralProfile_FromScene(q->scene, q->scene_path, false, &q->profile)) {
        return refuse(diag, size, "invalid saved V3 profile");
    }
    for (size_t i = 0; i < json_object_array_length(objects); ++i) {
        json_object *object = json_object_array_get_idx(objects, i);
        const char *kind = word(object, "object_type");
        if (q->rigid && !strcmp(kind, "mesh_asset_instance")) {
            if (!admit_rigid_mesh(q, object))
                return refuse(diag, size, "shutter needs digest-matched scene-relative rigid meshes");
            continue;
        }
        if (q->profile.glass_id[0] && !strcmp(word(object, "object_id"), q->profile.glass_id)) {
            if (strcmp(kind, "mesh_asset_instance") || !admit_glass_asset(q, object))
                return refuse(diag, size, "smooth glass needs one digest-matched scene-relative runtime mesh");
            continue;
        }
        if ((strcmp(kind, "plane_primitive") && strcmp(kind, "rect_prism_primitive")) ||
            json_object_object_get_ex(object, "extensions", NULL) ||
            json_object_object_get_ex(object, "geometry_ref", NULL)) {
            return refuse(diag, size, "shutter supports inline planes and boxes plus one pinned smooth-glass mesh");
        }
    }
    if (q->profile.surface_path.disk_count)
        return refuse(diag,size,"studio disks require sharp V3 frames");
    if (RuntimeSpectralPencil_HasElementOptics(&q->profile) || q->profile.surface_path.pupil_guide)
        return refuse(diag,size,"multiple or spectrally absorbing glasses require sharp V3 frames");
    if (q->override_lens) {
        if (recorded_volume || !q->profile.surface_path.enabled)
            return refuse(diag, size, "camera_lens override requires ordinary V3 surface transport");
        q->profile.surface_path.lens_focus_locked = true;
        q->profile.surface_path.lens_focus_distance_m = q->lens.focus_distance_m;
        q->profile.surface_path.lens_aperture_diameter_m = q->lens.aperture_diameter_m;
        q->profile.surface_path.lens_model = q->lens.model;
        q->profile.surface_path.lens_definition = q->lens.definition;
    }
    if (recorded_volume) {
        if (q->rigid || q->rigid_subtick)
            return refuse(diag,size,"recorded volume requires its own shutter scene");
        return ShutterRecordedVolume_Read(q,recorded_volume,diag,size);
    }
    RuntimeSpectralSurfacePathConfig *p = &q->profile.surface_path;
    if (!p->enabled || p->native_materials || p->native_sources || !p->material_count ||
        q->profile.map.enabled ||
        (q->rigid && (p->medium || q->profile.glass_id[0] || !q->rigid_mesh_count)) ||
        (q->profile.glass_id[0] && !q->glass_asset_path[0]) ||
        q->profile.volume.kind || !p->linear_components || p->output_component ||
        p->probe_count || p->trace_enabled || p->sample_audit_enabled) {
        return refuse(diag, size, "shutter needs explicit V3 surfaces and a full linear beauty film without attached media or diagnostic probes");
    }
    for (int i = 0; i < p->material_count; ++i) {
        if (p->materials[i].ggx) return refuse(diag, size, "shutter admits diffuse and ideal mirror surfaces with separately qualified smooth glass");
    }
    if (q->rigid_subtick && !q->rigid)
        return refuse(diag, size, "rigid_reconstruction requires an authenticated rigid result");
    if (!ShutterStillRequest_CheckRigidInputs(q, false))
        return refuse(diag, size, "shutter rigid inputs changed or unavailable");
    uint64_t launches = (uint64_t)p->caustic_passes*p->caustic_photons_per_pass*
                        q->settings.strata*q->settings.replicates;
    if (launches > UINT64_C(8388608))
        return refuse(diag, size, "aggregate shutter photon budget exceeds 8388608 launches");
    uint64_t work = (uint64_t)q->width * q->height * q->settings.strata *
                    q->settings.replicates * q->settings.spp * (uint64_t)p->max_depth;
    if (work > UINT64_C(300000000)) {
        return refuse(diag, size, "aggregate shutter work budget exceeds 300 million pixel paths times max depth");
    }
    return true;
}

static bool parse_request(json_object *root, const char *dir, ShutterStillRequest *q,
                          char *diag, size_t size) {
    json_object *lens = NULL;
    q->override_lens = json_object_object_get_ex(root, "camera_lens", &lens);
    if (!fields(root, 7 + q->override_lens) || strcmp(word(root, "schema"), "optic_v3_shutter_capture_v1"))
        return refuse(diag, size, "expected optic_v3_shutter_capture_v1 with its declared fields");
    if (q->override_lens && !RuntimeSpectralCameraLens_Parse(lens, &q->lens))
        return refuse(diag, size, "invalid camera_lens override; use off or positive focus and aperture in meters");
    json_object *capture = field(root, "capture");
    json_object *shutter = field(root, "shutter");
    json_object *sampling = field(root, "sampling");
    json_object *render = field(root, "render");
    json_object *scene = field(root, "scene");
    json_object *output = field(root, "output");
    const char *camera = word(capture, "camera_id");
    const char *mode = word(shutter, "mode");
    q->settings.held_world = !strcmp(mode, "held_world");
    bool reconstruction = json_object_object_get_ex(capture, "rigid_reconstruction", NULL);
    q->rigid_subtick = reconstruction && !strcmp(word(capture, "rigid_reconstruction"), "linear_slerp");
    if (reconstruction && (!q->rigid_subtick || q->settings.held_world))
        return refuse(diag, size, "rigid_reconstruction requires linear_slerp on a Physical capture");
    if (!fields(capture, (q->settings.held_world ? 4 : 3)+reconstruction) ||
        strcmp(word(capture, "domain"), q->settings.held_world ? "presentation" : "simulation") ||
        (q->settings.held_world &&
         !ratio(capture, "held_simulation_time_s", &q->settings.held_simulation_time))) {
        return refuse(diag, size, "physical mode takes a simulation timestamp; held_world takes presentation and held simulation timestamps");
    }
    if (!camera[0] || !RayTracingCopyString(q->camera_id, sizeof(q->camera_id), camera) ||
        !ratio(capture, "timestamp_s", &q->settings.timestamp)) {
        return refuse(diag, size, "capture needs an exact simulation timestamp or presentation timestamp and camera_id");
    }
    const char *alignment = word(shutter, "alignment");
    q->settings.centered = !strcmp(alignment, "center");
    if (!fields(shutter, 4) || (!q->settings.held_world && strcmp(mode, "physical")) ||
        strcmp(word(shutter, "response"), "normalized") ||
        (!q->settings.centered && strcmp(alignment, "open")) ||
        !ratio(shutter, "duration_s", &q->settings.duration) || !q->settings.duration.numerator) {
        return refuse(diag, size, "shutter needs physical mode or held_world, positive rational duration, center/open alignment and normalized response");
    }
    uint64_t strata, spp, replicates, seed, width, height;
    if (!fields(sampling, 4) || !natural(sampling, "time_strata", SHUTTER_MAX_STRATA, &strata) ||
        !natural(sampling, "replicates", SHUTTER_MAX_REPLICATES, &replicates) ||
        !natural(sampling, "camera_spp_per_stratum", 8192, &spp) ||
        !natural(sampling, "seed", INT_MAX, &seed) || !strata || !replicates || !spp) {
        return refuse(diag, size, "invalid shutter sampling budget or seed");
    }
    if (!fields(render, 2) || !natural(render, "width", 4096, &width) ||
        !natural(render, "height", 4096, &height) || !width || !height || width*height > 1048576) {
        return refuse(diag, size, "shutter film must have positive dimensions and at most 1048576 pixels");
    }
    q->settings.strata = (unsigned)strata;
    q->settings.replicates = (unsigned)replicates;
    q->settings.spp = (unsigned)spp;
    q->settings.seed = (unsigned)seed;
    q->width = (int)width;
    q->height = (int)height;
    const char *scene_path = word(scene, "runtime_scene_path");
    const char *output_root = word(output, "root");
    const char *scene_sha = word(scene, "sha256");
    bool pinned = json_object_object_get_ex(scene, "sha256", NULL);
    if (pinned && !ray_tracing_sha256_is_valid_hex(scene_sha))
        return refuse(diag, size, "shutter scene pin must be a SHA-256 digest");
    if (pinned) memcpy(q->expected_scene_sha256, scene_sha, sizeof(q->expected_scene_sha256));
    if (!fields(scene, pinned ? 2 : 1) || !scene_path[0] ||
        !RayTracingResolveRequestInputPath(dir, scene_path, q->scene_path, sizeof(q->scene_path)) ||
        !fields(output, 1) || !output_root[0] ||
        !RayTracingResolveRequestOutputPath(dir, output_root, q->output_root, sizeof(q->output_root))) {
        return refuse(diag, size, "shutter needs a runtime scene path and a fresh output root");
    }
    return true;
}

bool ShutterStillRequest_Read(const char *path, ShutterStillRequest *out, char *diag, size_t size) {
    char dir[PATH_MAX];
    RayTracingDirnameOf(path, dir, sizeof(dir));
    json_object *root = read_document(path, 65536, out->request_sha256);
    if (!root) return refuse(diag, size, "could not read strict shutter request JSON");
    bool ok = parse_request(root, dir, out, diag, size);
    json_object_put(root);
    if (!ok) return false;
    out->scene = read_document(out->scene_path, 4*1024*1024, out->scene_sha256);
    if (!out->scene) return refuse(diag, size, "could not read strict runtime scene JSON");
    if (out->expected_scene_sha256[0] && strcmp(out->expected_scene_sha256, out->scene_sha256))
        return refuse(diag, size, "saved shutter scene bytes changed; reopen the scene before rendering");
    return admitted_scene(out, diag, size);
}

static int compare_key(int64_t frame, TimelineSample sample) {
    if (frame < sample.absolute_frame) return -1;
    if (frame > sample.absolute_frame) return 1;
    return sample.subframe_numerator ? -1 : 0;
}

static bool tracks_cover(ShutterStillRequest *q, const ShutterExposurePlan *plan,
                         TimelineSample camera_open, TimelineSample camera_close,
                         char *diag, size_t size) {
    const TimelineDocument *document = RuntimeSceneTimelineRead();
    if (!document) return refuse(diag, size, "missing authored timeline");
    for (size_t i = 0; i < document->track_count; ++i) {
        const TimelineTrack *t = &document->tracks[i];
        if (!t->enabled) continue;
        bool camera = !strcmp(t->target_id, q->camera_id);
        if (!camera && !strncmp(t->target_id, "camera/", 7)) continue;
        const bool focus = camera && !strcmp(t->property_id, TIMELINE_CAMERA_FOCUS_PROPERTY);
        if (focus && (q->profile.surface_path.lens_focus_locked ||
                      q->profile.surface_path.lens_aperture_diameter_m <= 0)) continue;
        if (focus) q->animated_focus = true;
        if (t->source != TIMELINE_CHANNEL_SOURCE_AUTHORED ||
            (!camera && RuntimeObjectTimelineAxis(t->property_id) < 0) ||
            (camera && !focus && strcmp(t->property_id, "camera/position") &&
             strcmp(t->property_id, "camera/yaw") && strcmp(t->property_id, "camera/pitch") &&
             strcmp(t->property_id, "camera/fov_y"))) {
            return refuse(diag, size, "shutter stage 1 admits authored object position and camera pose/lens tracks");
        }
        TimelineSample open = camera ? camera_open
            : q->settings.held_world ? plan->held_sample : plan->open_sample;
        TimelineSample close = camera ? camera_close
            : q->settings.held_world ? plan->held_sample : plan->close_sample;
        if (!focus && t->key_count > 1 && (compare_key(t->keys[0].frame, open) > 0 ||
            compare_key(t->keys[t->key_count-1].frame, close) < 0)) {
            return refuse(diag, size, "shutter extends beyond an animated track's key coverage");
        }
        for (size_t k = 1; k < t->key_count; ++k) {
            if (t->keys[k-1].interpolation_to_next == TIMELINE_INTERPOLATION_STEP &&
                compare_key(t->keys[k].frame, open) > 0 && compare_key(t->keys[k].frame, close) < 0) {
                return refuse(diag, size, "shutter crosses a stepped animation key");
            }
        }
    }
    return true;
}

bool ShutterStillRequest_Plan(ShutterStillRequest *q, TimelineRate rate,
                              TimelineRange range, ShutterExposurePlan *plan,
                              CameraSequenceSample *camera, char *diag, size_t size) {
    if (q->rigid && range.start_frame != 0)
        return refuse(diag, size, "recorded shutter requires a zero-origin unretimed source timeline");
    SequenceStatus status = ShutterExposure_Resolve(&q->settings, rate, range, plan);
    if (status != SEQUENCE_OK) {
        snprintf(diag, size, "shutter interval or time address is unsupported: %s", SequenceStatusLabel(status));
        return false;
    }
    if (!ShutterRecordedVolume_Plan(q,plan,diag,size)) return false;
    if (q->rigid_subtick) {
        TimelineEvaluationContext open, close;
        if (TimelineEvaluationContextBuild(rate,range,plan->open_sample,&open)!=TIMELINE_STATUS_OK ||
            TimelineEvaluationContextBuild(rate,range,plan->close_sample,&close)!=TIMELINE_STATUS_OK ||
            !RuntimeRigidResultContactFreeInterval(&open,&close))
            return refuse(diag,size,"rigid shutter reconstruction needs a covered contact-free aperture");
    }
    json_object *rig = field(authoring(q->scene), "camera_rig");
    json_object *cameras = field(rig, "cameras");
    bool continuous = false;
    for (size_t i = 0; i < json_object_array_length(cameras); ++i) {
        json_object *entry = json_object_array_get_idx(cameras, i);
        if (!strcmp(word(entry, "id"), q->camera_id)) {
            continuous = !strcmp(word(field(entry, "clock"), "mode"), "continuous");
        }
    }
    CameraSequenceSample open, close;
    if (!continuous ||
        !RuntimeCameraRigDeclaredClock(q->scene, q->camera_id, plan->open_sample, &open) ||
        !RuntimeCameraRigDeclaredClock(q->scene, q->camera_id, plan->close_sample, &close) ||
        !open.selected || open.held_at_end || close.held_at_end) {
        return refuse(diag, size, "shutter needs a selected continuous camera with full authored clock coverage");
    }
    json_object *shots = field(rig, "shots");
    for (size_t i = 1; i < json_object_array_length(shots); ++i) {
        json_object *shot = json_object_array_get_idx(shots, i);
        int64_t frame = range.start_frame + json_object_get_int64(field(shot, "start_frame"));
        if (compare_key(frame, plan->open_sample) > 0 && compare_key(frame, plan->close_sample) < 0) {
            return refuse(diag, size, "shutter crosses a cut");
        }
    }
    if (!tracks_cover(q, plan, open.motion_sample, close.motion_sample, diag, size)) return false;
    for (unsigned i = 0; i < q->settings.strata; ++i) {
        if (!RuntimeCameraRigDeclaredClock(q->scene, q->camera_id, plan->samples[i], &camera[i]) ||
            !camera[i].selected || camera[i].held_at_end || camera[i].shot_index != open.shot_index) {
            return refuse(diag, size, "shutter camera sample is outside the selected shot");
        }
    }
    return true;
}
