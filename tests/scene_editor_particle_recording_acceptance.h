#include "app/ray_tracing_sha256.h"
#include "editor/scene_editor_sequence.h"
#include "import/particle_recording.h"

static void assert_recorded_sample(int step) {
  TimelineSample at;
  RayEvaluatedSceneServiceResult result;
  assert(SceneEditorTimelineCurrentSample(&at));
  assert(RayEvaluatedSceneCaptureSample(at, &result) &&
         result.snapshot.has_sequence);
  json_object *sample = ParticleRecordingSample(
      ParticleRecordingActive(), result.snapshot.sequence.simulation_time);
  assert(sample &&
         json_object_get_int(json_object_object_get(sample, "step")) == step);
  printf("presentation frame %lld, %s\n", (long long)at.absolute_frame,
         json_object_to_json_string(sample));
  json_object_put(sample);
}
static void particle_recording_acceptance(SceneEditor *editor,
                                          const char *index) {
  if (!index) {
    assert_recorded_sample(100);
    if (getenv("OPTIC_PARTICLE_RENDER_PROOF")) {
      SceneEditorRenderOptions o = SceneEditorRenderOptionsGet();
      o.integrator = RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
      o.frame = 30;
      o.width = 449;
      o.height = 257;
      o.temporal_frames = 1;
      o.deposition = EDITOR_SPECTRAL_SURFACE_VOLUME;
      char why[512];
      assert(SceneEditorRenderStart("particle-reference", &o,
                                    SceneEditorDocumentRevision(), why,
                                    sizeof(why)));
      while (SceneEditorRenderActive()) {
        SceneEditorRenderPoll();
        SDL_Delay(5);
      }
      json_object *job = SceneEditorRenderJobRead("particle-reference", true,
                                                  why, sizeof(why));
      assert(job && json_object_get_boolean(
                        json_object_object_get(job, "artifact_integrity")));
      assert(json_object_to_file("native-render.json", job) == 0);
      const char *reference = getenv("OPTIC_PARTICLE_REFERENCE_BMP");
      if (reference) {
        char expected[65];
        assert(ray_tracing_sha256_file(reference, expected));
        assert(!strcmp(expected, json_object_get_string(json_object_object_get(
                                     job, "image_sha256"))));
      }
      json_object_put(job);
    }
    return;
  }
  SceneEditorAgentControlPoll();
  lifecycle_ui(editor, 5, index);
  choose_menu(editor, -1, SCENE_WORKSPACE_RENDER);
  assert(SceneEditorGetPaneHost()->timeline_visible);
  assert_recorded_sample(0);
  assert(SceneEditorRenderOptionsGet().integrator ==
         RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL);
  const int frames[] = {90, 0, 30, 31, 90, 30};
  const int steps[] = {300, 0, 100, 100, 300, 100};
  for (unsigned i = 0; i < sizeof(frames) / sizeof(frames[0]); ++i) {
    assert(SceneEditorTimelineSeek(frames[i]));
    assert_recorded_sample(steps[i]);
  }
  unsigned long long revision = SceneEditorDocumentRevision();
  SDL_Rect ruler;
  assert(SceneEditorTimelineControl("ruler", &ruler));
  /* Select the source row, step both ways, then click a physical sample mark.
   */
  click(editor, (SDL_Rect){ruler.x - 80, ruler.y + ruler.h + 5, 2, 2});
  SceneEditorPaneLayout panes;
  assert(SceneEditorGetPaneLayout(&panes));
  click(editor,
        (SDL_Rect){panes.timeline_rect.x + 95, ruler.y + ruler.h + 32, 2, 2});
  assert_recorded_sample(110);
  click(editor,
        (SDL_Rect){panes.timeline_rect.x + 40, ruler.y + ruler.h + 32, 2, 2});
  assert_recorded_sample(100);
  click(editor,
        (SDL_Rect){SceneEditorTimelineFrameX(60), ruler.y + ruler.h + 7, 2, 2});
  assert_recorded_sample(200);
  click(editor,
        (SDL_Rect){SceneEditorTimelineFrameX(30), ruler.y + ruler.h + 7, 2, 2});
  assert_recorded_sample(100);
  assert(SceneEditorDocumentRevision() == revision &&
         !SceneEditorDocumentIsDirty());
  assert(SceneEditorTimelineSeekSample((TimelineSample){31, 1, 7}));
  assert_recorded_sample(100);
  char why[512];
  json_object *command =
      json_tokener_parse("{\"id\":\"play\",\"kind\":\"hold\"}");
  assert(SceneEditorSequenceCommand("segment_mode", command, revision, why,
                                    sizeof(why)));
  json_object_put(command);
  assert(SceneEditorTimelineSeek(60));
  assert_recorded_sample(0);
  assert(SceneEditorDocumentUndo(why, sizeof(why)));
  assert_recorded_sample(200);
  assert(SceneEditorTimelineSeek(30));
  capture(editor, "recording-track.ppm");
  assert(SceneEditorChromeActionsSaveAuthoring());
  FILE *f = fopen("saved-recording-path.txt", "w");
  assert(f);
  fprintf(f, "%s\n", SceneEditorDocumentPath());
  fclose(f);
}

/* Two-strike regression. The compiled desktop scene loader and editor render
 * service use the same portable recording as the headless comparison. */
static json_object *cloud_visible(SceneEditor *editor, int step);
static void cloud_ui_click(SceneEditor *editor, int x, int y);
static void floor_recording_acceptance(SceneEditor *editor) {
  assert(json_object_object_get(ParticleRecordingActive(),"floor_motion_v1"));
  if (getenv("OPTIC_FLOOR_REOPEN")) {
    assert_recorded_sample(41000);
    return;
  }
  const unsigned ms[] = {130, 41, 32, 101, 90, 41, 200};
  for (size_t i=0;i<sizeof(ms)/sizeof(ms[0]);i++) {
    TimelineSample t={(int64_t)(ms[i]/5),ms[i]%5,5};
    assert(SceneEditorTimelineSeekSample(t));
    assert_recorded_sample(ms[i]*1000);
  }
  choose_menu(editor,-1,SCENE_WORKSPACE_RENDER);
  assert(SceneEditorTimelineSeekSample((TimelineSample){8,1,5}));
  json_object *obs=cloud_visible(editor,41000);
  json_object *mass=json_object_object_get(obs,"mass");
  assert(json_object_get_double(json_object_object_get(mass,"airborne_kg"))>1.32e-7);
  json_object *button=json_object_object_get(obs,"floor_button_center");
  assert(button);
  cloud_ui_click(editor,json_object_get_int(json_object_array_get_idx(button,0)),
                         json_object_get_int(json_object_array_get_idx(button,1)));
  json_object_put(obs);
  obs=cloud_visible(editor,41000);
  assert(json_object_get_boolean(json_object_object_get(obs,"floor_load_visible")));
  assert(json_object_to_file("floor-inspection.json",obs)==0);
  json_object_put(obs);
  capture(editor,"floor-editor.ppm");
  assert(SceneEditorTimelineSeek(18));
  char why[512];
  SceneEditorRenderOptions o=SceneEditorRenderOptionsGet();
  o.integrator=RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
  o.width=401; o.height=181; o.temporal_frames=1; o.frame=18;
  assert(SceneEditorRenderStart("floor-between-strikes",&o,SceneEditorDocumentRevision(),why,sizeof(why)));
  while(SceneEditorRenderActive()) {SceneEditorRenderPoll();SDL_Delay(5);}
  json_object *job=SceneEditorRenderJobRead("floor-between-strikes",true,why,sizeof(why));
  assert(job && json_object_get_boolean(json_object_object_get(job,"artifact_integrity")));
  assert(json_object_to_file("floor-desktop.json",job)==0);
  json_object_put(job);
  assert(SceneEditorTimelineSeekSample((TimelineSample){8,1,5}));
  assert(SceneEditorChromeActionsSaveAuthoring());
  FILE *saved=fopen("floor-reopen-path.txt","w");
  assert(saved);
  fprintf(saved,"%s\n",SceneEditorDocumentPath());
  fclose(saved);
}
