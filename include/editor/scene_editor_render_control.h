#ifndef SCENE_EDITOR_RENDER_CONTROL_H
#define SCENE_EDITOR_RENDER_CONTROL_H
#include <stdbool.h>
#include <stdint.h>
#include <json-c/json.h>
#include "editor/scene_editor_pane_host.h"
#include "editor/scene_editor_shutter.h"
#include "render/runtime_spectral_camera_lens.h"
typedef enum { EDITOR_SPECTRAL_SCENE, EDITOR_SPECTRAL_DIRECT=EDITOR_SPECTRAL_SCENE, EDITOR_SPECTRAL_SURFACE, EDITOR_SPECTRAL_SURFACE_VOLUME } SceneEditorDeposition;
typedef enum { EDITOR_GATHER_SCENE, EDITOR_GATHER_ADAPTIVE, EDITOR_GATHER_FIXED } SceneEditorGather;
typedef struct SceneEditorRenderOptions {int width,height,temporal_frames,frame,integrator;uint32_t sample_sequence;SceneEditorDeposition deposition;int spectral_photons;int spectral_exposure_stops;SceneEditorGather gather;int spectral_sampling;int spectral_max_passes;int spectral_camera_samples; SceneEditorShutter shutter;
    bool override_lens, lens_preview, lens_live;
    RuntimeSpectralCameraLens lens;
    int spectral_workers;
    int spectral_wavelength; /* scene, source, observer, paired observer */
} SceneEditorRenderOptions;
/* The seed is written only at create. Older documents carry no preference. */
bool SceneEditorWriteNewRenderPreset(json_object *root, const char *label);
bool SceneEditorReadRenderPreset(json_object *root, int *integrator);
bool SceneEditorRenderOptionsValid(const SceneEditorRenderOptions* options);
SceneEditorRenderOptions SceneEditorRenderOptionsGet(void);
bool SceneEditorRenderStart(const char* request_id,const SceneEditorRenderOptions* options,unsigned long long revision,char* message,size_t size);
bool SceneEditorRenderCancel(const char* job_id,char* message,size_t size);
bool SceneEditorRenderActive(void);
void SceneEditorRenderPoll(void);
void SceneEditorRenderShutdown(void);
json_object* SceneEditorRenderRead(void);
json_object* SceneEditorRenderJobRead(const char* job_id,bool results,char* message,size_t size);
const char* SceneEditorRenderLatestId(void);
const char* SceneEditorRenderLatestFinalId(void);
bool SceneEditorRenderPickFocus(const char *job_id, int frame, int pixel_x, int pixel_y,
                                double *depth_m, char *diagnostic, size_t diagnostic_size);
bool SceneEditorRenderPanelEvent(SDL_Event* event);
void SceneEditorRenderPanelDraw(SDL_Renderer* renderer);
bool SceneEditorRenderPanelDraftActive(void);
void SceneEditorRenderPanelReleaseFocus(void);
bool SceneEditorRenderPanelResultVerified(void);
void SceneEditorRenderPanelReset(void);
bool SceneEditorRenderPanelControl(const char* name,SDL_Rect* out);
#endif
