#include "editor/scene_editor_shared_text.h"
#include "scene_editor_focus_preview.h"
#include "scene_editor_animation_preview.h"
#include "editor/scene_editor_shared_ui.h"
#include "editor/scene_editor_shared_fields.h"
#include "editor/scene_editor_render_control.h"
#include "editor/scene_editor_spectral_profile.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_render_authoring.h"
#include "editor/scene_editor_workspace_profile.h"
#include "editor/scene_editor_timeline.h"
#include "render/font_runtime.h"
#include "render/text_draw.h"
#include "render/ray_tracing_integrator_catalog.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static bool open,result_verified,lens_open;
static unsigned long long result_revision;
enum { LENS_FOCUS_FIELD = 7, LENS_APERTURE_FIELD, PANEL_FIELD_COUNT };
static RuntimeSpectralCameraLens last_thin_lens = {5, .030, SPECTRAL_STANDARD, {0}};
static SDL_Rect original_button, solar_button;
static SDL_Rect lens_tab, lens_back, lens_mode, lens_default, lens_apply, lens_pick, lens_preview;
static int field=-1;
static SceneEditorRenderOptions draft_options={.width=320,.height=200,.temporal_frames=1};
static SDL_Rect worker_limit,wavelength_mode;
static SDL_Rect toggle,panel,fields[PANEL_FIELD_COUNT],shutter_mode,shutter_alignment,shutter_save,shutter_rigid,mode,deposition,photons,exposure,gather,sampling,start,cancel,results_button,close_button;
static char panel_job_id[64];
static char input[48],rows[PANEL_FIELD_COUNT][96],status[512],feedback[256],result_summary[128];
bool SceneEditorRenderPanelDraftActive(void) {return field>=0 || SceneEditorPreviewPanelDraft();}
bool SceneEditorRenderPanelResultVerified(void) {
    return result_verified && result_revision == SceneEditorDocumentRevision();
}
static bool hit(SDL_Rect r,int x,int y) {return r.w>0 && x>=r.x && y>=r.y && x<r.x+r.w && y<r.y+r.h;}
void SceneEditorRenderPanelReleaseFocus(void) {
    SceneEditorPreviewPanelReleaseFocus();
    if (field < 0) return;
    field = -1;
    scene_editor_shared_field_end(input);
    SDL_StopTextInput();
}
void SceneEditorRenderPanelReset(void) {
    SceneEditorRenderPanelReleaseFocus();
    SceneEditorPreviewPanelClose();
    open = lens_open = false;
    SceneEditorFocusPreviewClose();
    last_thin_lens = (RuntimeSpectralCameraLens){5, .030, SPECTRAL_STANDARD, {0}};
    result_verified = false;
    result_summary[0] = 0;
    feedback[0] = 0;
}
bool SceneEditorRenderPanelControl(const char* name,SDL_Rect* out) {
    if(!name || !out) return false;
    if (SceneEditorFocusPreviewControl(name, out) || SceneEditorPreviewPanelControl(name, out)) return true;
    if (!strcmp(name,"lens_pick")) *out=lens_pick;
    else if (!strcmp(name,"lens_preview")) *out=lens_preview;
    else if (!strcmp(name,"panel")) *out=panel;
    else if (!strcmp(name,"lens")) *out=lens_tab;
    else if (!strcmp(name,"lens_back")) *out=lens_back;
    else if (!strcmp(name,"lens_original")) *out=original_button;
    else if (!strcmp(name,"lens_solar_iii")) *out=solar_button;
    else if (!strcmp(name,"lens_mode")) *out=lens_mode;
    else if (!strcmp(name,"lens_use_default")) *out=lens_default;
    else if (!strcmp(name,"lens_apply")) *out=lens_apply;
    else if (!strcmp(name,"workers")) *out=worker_limit;
    else if (!strcmp(name,"wavelength")) *out=wavelength_mode;
    else if (!strcmp(name,"shutter_mode")) *out=shutter_mode;
    else if (!strcmp(name,"shutter_alignment")) *out=shutter_alignment;
    else if (!strcmp(name,"shutter_save")) *out=shutter_save;
    else if (!strcmp(name,"shutter_rigid")) *out=shutter_rigid;
    else if(!strcmp(name,"toggle")) *out=toggle;else if(!strcmp(name,"start")) *out=start;else if(!strcmp(name,"cancel")) *out=cancel;else if(!strcmp(name,"results")) *out=results_button;else if(!strcmp(name,"mode")) *out=mode;else if(!strcmp(name,"photons")) *out=photons;else if(!strcmp(name,"exposure")) *out=exposure;else if(!strcmp(name,"sampling")) *out=sampling;else if(!strcmp(name,"gather")) *out=gather;else if(!strcmp(name,"deposition")) *out=deposition;else if(!strcmp(name,"close")) *out=close_button;else {
        const char* names[]={"width","height","temporal_frames","frame","shutter_duration","shutter_hold","shutter_strata","lens_focus","lens_aperture"};for(int i=0;i<PANEL_FIELD_COUNT;++i) if(!strcmp(name,names[i])) {*out=fields[i];return out->w>0;}return false;
    }return out->w>0;
}
static bool time_input(SequenceTime *result) {
    if (input[strspn(input,"0123456789/")]) return false;
    char *end, *tail;
    errno=0;
    uint64_t numerator=strtoull(input,&end,10);
    if (end==input || *end!='/') return false;
    uint64_t denominator=strtoull(end+1,&tail,10);
    return tail!=end+1 && !*tail && !errno &&
        SequenceTimeReduce((SequenceTime){numerator,denominator},result)==SEQUENCE_OK;
}

static void shutter_for_v3(void) {
    draft_options.integrator=RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL;
    draft_options.spectral_workers=draft_options.spectral_wavelength=0;
    draft_options.deposition=EDITOR_SPECTRAL_SCENE;
    draft_options.gather=EDITOR_GATHER_SCENE;
    draft_options.temporal_frames=1;
    draft_options.sample_sequence=0;
    draft_options.spectral_photons=0;
    draft_options.spectral_exposure_stops=0;
    draft_options.spectral_sampling=0;
    draft_options.spectral_max_passes=0;
    draft_options.spectral_camera_samples=0;
}

static bool lens_settings(RuntimeSpectralCameraLens *lens) {
    if (draft_options.integrator != RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL ||
        draft_options.deposition || !SceneEditorSpectralLensRead(lens)) return false;
    if (draft_options.override_lens) *lens = draft_options.lens;
    return true;
}

static bool lens_input(SceneEditorRenderOptions *options) {
    char *end;
    errno = 0;
    double number = strtod(input, &end);
    if (errno || end == input || *end || number <= 0 || !lens_settings(&options->lens))
        return false;
    if (field == LENS_FOCUS_FIELD) options->lens.focus_distance_m = number;
    else options->lens.aperture_diameter_m = number * .001;
    options->override_lens = true;
    return RuntimeSpectralCameraLens_Valid(options->lens);
}

static bool lens_click(int x, int y) {
    if (hit(lens_back, x, y)) {
        SceneEditorRenderPanelReleaseFocus();
        lens_open = false;
    } else if (hit(lens_tab, x, y)) {
        SceneEditorRenderPanelReleaseFocus();
        RuntimeSpectralCameraLens lens;
        lens_open = lens_settings(&lens);
        if (lens_open && !lens.model && lens.aperture_diameter_m > 0) last_thin_lens = lens;
    } else if (hit(original_button,x,y) || hit(solar_button,x,y)) {
        RuntimeSpectralCameraLens lens;
        if (!lens_settings(&lens)) return true;
        if (!lens.model && lens.aperture_diameter_m>0) last_thin_lens=lens;
        if (lens.focus_distance_m<.30) lens.focus_distance_m=5;
        if (lens.aperture_diameter_m<.004 || lens.aperture_diameter_m>.028) lens.aperture_diameter_m=.028;
        lens.definition = (SpectralPrescription){0};
        lens.model=hit(original_button,x,y)?SPECTRAL_ORIGINAL:SPECTRAL_SOLAR_III;
        draft_options.lens=lens;
        draft_options.override_lens=true;
        SceneEditorRenderPanelReleaseFocus();
    } else if (hit(lens_mode, x, y)) {
        RuntimeSpectralCameraLens lens;
        if (!lens_settings(&lens)) return true;
        if (lens.aperture_diameter_m > 0) {
            if (!lens.model) last_thin_lens = lens;
            draft_options.lens = (RuntimeSpectralCameraLens){0};
        } else draft_options.lens = last_thin_lens;
        draft_options.override_lens = true;
        SceneEditorRenderPanelReleaseFocus();
    } else if (hit(lens_pick, x, y) || hit(lens_preview, x, y)) {
        SceneEditorRenderPanelReleaseFocus();
        feedback[0] = 0;
        RuntimeSpectralCameraLens effective;
        if (hit(lens_preview,x,y) && lens_settings(&effective) && effective.model) {
            if(!SceneEditorLiveLensOpen(&draft_options,effective))
                snprintf(feedback,sizeof(feedback),"Check the modeled lens settings.");
            return true;
        }
        SceneEditorFocusPreviewOpen(&draft_options, hit(lens_pick, x, y), feedback, sizeof(feedback));
        return true;
    } else if (hit(lens_default, x, y)) {
        draft_options.override_lens = false;
        SceneEditorRenderPanelReleaseFocus();
    } else if (hit(lens_apply, x, y)) {
        SceneEditorRenderPanelReleaseFocus();
        if (draft_options.override_lens &&
            SceneEditorSpectralLensSet(draft_options.lens, SceneEditorDocumentRevision(),
                                       feedback, sizeof(feedback))) {
            draft_options.override_lens = false;
            snprintf(feedback, sizeof(feedback), "Lens defaults applied. Save scene to persist.");
        }
        return true;
    } else return false;
    feedback[0] = 0;
    return true;
}

static void read_final_result(void) {
    const char *id = SceneEditorRenderLatestFinalId();
    json_object *job = SceneEditorRenderJobRead(id, true, feedback, sizeof(feedback));
    result_summary[0] = 0;
    result_verified = false;
    if (!job) return;
    feedback[0] = 0;
    result_verified = json_object_get_boolean(json_object_object_get(job, "artifact_integrity"));
    result_revision = json_object_get_uint64(json_object_object_get(job, "scene_revision"));
    if (result_verified) {
        json_object *settings = json_object_object_get(job, "settings");
        snprintf(result_summary, sizeof(result_summary), "Verified BMP %dx%d | SHA %.12s",
                 json_object_get_int(json_object_object_get(settings, "width")),
                 json_object_get_int(json_object_object_get(settings, "height")),
                 json_object_get_string(json_object_object_get(job, "image_sha256")));
    } else {
        snprintf(result_summary, sizeof(result_summary), "No verified final image.");
    }
    json_object_put(job);
}

bool SceneEditorRenderPanelEvent(SDL_Event* e) {
    if(!e) return false;
    if(SceneEditorLiveLensActive())return SceneEditorFocusPreviewEvent(e,&draft_options,last_thin_lens);
    if (e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_LEFT) {
        SDL_Rect button;
        if (SceneEditorPreviewPanelControl("preview_toggle", &button) && hit(button, e->button.x, e->button.y)) {
            SceneEditorRenderPanelReleaseFocus();
            SceneEditorFocusPreviewClose();
            open = lens_open = false;
        }
    }
    if (SceneEditorPreviewPanelEvent(e)) return true;
    if (open && lens_open && SceneEditorFocusPreviewEvent(e, &draft_options, last_thin_lens))
        return true;
    if((field>=0) && scene_editor_shared_field_event(input,sizeof(input),e))return true;
    if(field>=0 && e->type==SDL_TEXTINPUT) {if(strlen(input)+strlen(e->text.text)<sizeof(input)) strcat(input,e->text.text);return true;}
    if(e->type==SDL_KEYDOWN && field>=0) {
        if(e->key.keysym.sym==SDLK_ESCAPE) {SceneEditorRenderPanelReleaseFocus();return true;}
        if(e->key.keysym.sym==SDLK_BACKSPACE) {size_t n=strlen(input);if(n) input[n-1]=0;return true;}
        if(e->key.keysym.sym==SDLK_RETURN) {
            SceneEditorRenderOptions copy=draft_options;
            bool valid=false;
            if (field >= LENS_FOCUS_FIELD) {
                valid = lens_input(&copy);
            } else if (field==4 || field==5) {
                valid=time_input(field==4 ? &copy.shutter.duration : &copy.shutter.hold);
            } else {
                char *end;
                errno=0;
                long value=strtol(input,&end,10);
                valid=!errno && end!=input && !*end && value>=0 && value<=1000000000;
                if (valid) {
                    int *values[]={&copy.width,&copy.height,copy.deposition ? &copy.spectral_max_passes :
                        copy.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL ?
                        &copy.spectral_camera_samples : &copy.temporal_frames,&copy.frame};
                    if (field==6) copy.shutter.strata=(unsigned)value;
                    else if (field==2 && copy.shutter.mode!=EDITOR_SHUTTER_OFF) copy.shutter.spp=(unsigned)value;
                    else *values[field]=(int)value;
                }
            }
            if (valid && SceneEditorRenderOptionsValid(&copy)) {
                draft_options=copy;
                feedback[0]=0;
                SceneEditorRenderPanelReleaseFocus();
            } else if (field >= LENS_FOCUS_FIELD) {
                snprintf(feedback, sizeof(feedback), copy.lens.model ? "Focus ≥ 0.30 m, iris 4–28 mm" : "Enter a positive focus or aperture in range.");
            } else snprintf(feedback,sizeof(feedback),"Invalid render setting. Enter seconds as N/D.");
            return true;
        }return true;
    }
    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_ESCAPE && open) {
        if (e->key.repeat) return true;
        if (SceneEditorRenderActive())
            SceneEditorRenderCancel(SceneEditorRenderLatestId(), feedback, sizeof(feedback));
        else if (lens_open)
            lens_open = false;
        else
            open = false;
        return true;
    }
    if(e->type!=SDL_MOUSEBUTTONDOWN || e->button.button!=SDL_BUTTON_LEFT) return false;
    int x=e->button.x,y=e->button.y;
    if (field >= 0 && !hit(fields[field], x, y)) SceneEditorRenderPanelReleaseFocus();
    if(hit(toggle,x,y)) {SceneEditorPreviewPanelClose();SceneEditorRenderPanelReleaseFocus();SceneEditorFocusPreviewClose();lens_open=false;open=!open;if(open) {draft_options=SceneEditorRenderOptionsGet();if(draft_options.shutter.mode!=EDITOR_SHUTTER_OFF)shutter_for_v3();TimelineSample sample;if(SceneEditorTimelineCurrentSample(&sample)) draft_options.frame=(int)sample.absolute_frame;}return true;}
    if(!open) return false;
    if(hit(close_button,x,y)) {SceneEditorRenderPanelReleaseFocus();SceneEditorFocusPreviewClose();open=lens_open=false;return true;}
    if(hit(cancel,x,y)) {SceneEditorRenderPanelReleaseFocus();SceneEditorRenderCancel(SceneEditorRenderLatestId(),feedback,sizeof(feedback));return true;}
    if(!SceneEditorRenderActive()) {
        if(lens_click(x,y)) return true;
        if(hit(results_button,x,y)) {
            read_final_result();
            return true;
        }
        for(int i=0;i<PANEL_FIELD_COUNT;++i) if(hit(fields[i],x,y)) {field=i;input[0]=0;do{scene_editor_shared_field_begin(input,sizeof(input),0);SDL_StartTextInput();}while(0);return true;}
        if (hit(worker_limit,x,y)) {
            SceneEditorRenderPanelReleaseFocus();
            int n=draft_options.spectral_workers;
            draft_options.spectral_workers=n==0?2:n==2?4:n==4?8:0;
            return true;
        }
        if (hit(wavelength_mode,x,y)) {
            SceneEditorRenderPanelReleaseFocus();
            draft_options.spectral_wavelength=(draft_options.spectral_wavelength+1)%4;
            return true;
        }
        if (hit(shutter_mode,x,y)) {
            SceneEditorRenderPanelReleaseFocus();
            draft_options.shutter.mode=(SceneEditorShutterMode)((draft_options.shutter.mode+1)%3);
            if (draft_options.shutter.mode!=EDITOR_SHUTTER_PHYSICAL) draft_options.shutter.reconstruct=false;
            if (draft_options.shutter.mode!=EDITOR_SHUTTER_OFF) shutter_for_v3();
            return true;
        }
        if (hit(shutter_alignment,x,y)) {
            draft_options.shutter.open_aligned=!draft_options.shutter.open_aligned;
            return true;
        }
        if (hit(shutter_rigid,x,y)) {
            draft_options.shutter.reconstruct=!draft_options.shutter.reconstruct;
            return true;
        }
        if (hit(shutter_save,x,y)) {
            SceneEditorRenderPanelReleaseFocus();
            if (SceneEditorShutterSet(&draft_options.shutter,feedback,sizeof(feedback)))
                snprintf(feedback,sizeof(feedback),"Shutter defaults updated. Save scene to persist.");
            return true;
        }
        if(hit(mode,x,y)) {SceneEditorRenderPanelReleaseFocus();draft_options.spectral_workers=draft_options.spectral_wavelength=0;draft_options.override_lens=false;draft_options.shutter.mode=EDITOR_SHUTTER_OFF;draft_options.shutter.reconstruct=false;draft_options.integrator=draft_options.integrator==0?RAY_TRACING_3D_INTEGRATOR_DISNEY_V2:
            draft_options.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V2?RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL:0;
            draft_options.spectral_camera_samples=0;draft_options.spectral_photons=draft_options.spectral_exposure_stops=0;draft_options.spectral_sampling=draft_options.spectral_max_passes=0;draft_options.deposition=EDITOR_SPECTRAL_DIRECT;draft_options.gather=EDITOR_GATHER_SCENE;if(draft_options.integrator!=RAY_TRACING_3D_INTEGRATOR_DISNEY_V2) draft_options.temporal_frames=1;return true;}
        if(hit(deposition,x,y)) {SceneEditorRenderPanelReleaseFocus();draft_options.override_lens=false;draft_options.deposition=(draft_options.deposition+1)%3;
            draft_options.spectral_workers=draft_options.spectral_wavelength=draft_options.spectral_camera_samples=0;
            if(!draft_options.deposition) {draft_options.spectral_camera_samples=0;draft_options.spectral_photons=draft_options.spectral_exposure_stops=0;draft_options.spectral_sampling=draft_options.spectral_max_passes=0;draft_options.gather=EDITOR_GATHER_SCENE;}
            return true;}
        if(hit(sampling,x,y)) {draft_options.spectral_sampling=(draft_options.spectral_sampling+1)%3;return true;}
        if(hit(gather,x,y)) {draft_options.gather=(SceneEditorGather)((draft_options.gather+1)%3);return true;}
        if(hit(photons,x,y)) {
            switch(draft_options.spectral_photons) {
                case 0: draft_options.spectral_photons=16384;break;
                case 16384: draft_options.spectral_photons=65536;break;
                case 65536: draft_options.spectral_photons=262144;break;
                default: draft_options.spectral_photons=0;break;
            }
            return true;
        }
        if(hit(exposure,x,y)) {
            draft_options.spectral_exposure_stops=draft_options.spectral_exposure_stops==2 ? -1 : draft_options.spectral_exposure_stops+1;
            return true;
        }
        if(hit(start,x,y)) {SceneEditorRenderPanelReleaseFocus();feedback[0]=0;char id[64];struct timespec ts;clock_gettime(CLOCK_REALTIME,&ts);snprintf(id,sizeof(id),"ui-%d-%lld-%ld",getpid(),(long long)ts.tv_sec,ts.tv_nsec);SceneEditorRenderStart(id,&draft_options,SceneEditorDocumentRevision(),feedback,sizeof(feedback));return true;}
    }
    if(hit(panel,x,y)) return true;return false;
}
static void label(SDL_Renderer* r,const char* text,int x,int y) {scene_editor_shared_label_at(r,text,x,y,(SDL_Color){225,230,240,255},12);}
static void draw_lens_settings(SDL_Renderer *renderer, RuntimeSpectralCameraLens lens, bool editable) {
    const bool thin = lens.aperture_diameter_m > 0;
    lens_back = (SDL_Rect){panel.x+8, panel.y+8, 170, 24};
    lens_mode = (SDL_Rect){panel.x+184, panel.y+8, 166, 24};
    SceneEditorSharedUiPanelButton(renderer, 6, 420, lens_back, "< Render settings", false, editable);
    SceneEditorSharedUiPanelButton(renderer, 6, 421, lens_mode,
                                   lens.model == SPECTRAL_PRESCRIPTION ? "Disable custom" : lens.model ? "Turn lens off" : thin ? "Lens: Thin lens" : "Lens: Off", false, editable);
    original_button=(SDL_Rect){panel.x+8,panel.y+35,170,24};
    solar_button=(SDL_Rect){panel.x+184,panel.y+35,166,24};
    SceneEditorSharedUiPanelButton(renderer,6,429,original_button,"Original 135 mm",lens.model==SPECTRAL_ORIGINAL,editable);
    SceneEditorSharedUiPanelButton(renderer,6,430,solar_button,"Solar III 135 mm",lens.model==SPECTRAL_SOLAR_III,editable);
    if (thin) {
        fields[LENS_FOCUS_FIELD] = (SDL_Rect){panel.x+8, panel.y+62, 170, 24};
        fields[LENS_APERTURE_FIELD] = (SDL_Rect){panel.x+184, panel.y+62, 166, 24};
        const char *names[] = {"Focus (m)", "Aperture (mm)"};
        const double values[] = {lens.focus_distance_m, lens.aperture_diameter_m * 1000};
        for (int i = 0; i < 2; ++i) {
            const int index = LENS_FOCUS_FIELD + i;
            if (field == index) snprintf(rows[index], sizeof(rows[index]), "%s: %s_", names[i], input);
            else snprintf(rows[index], sizeof(rows[index]), "%s: %.7g", names[i], values[i]);
            SceneEditorSharedUiPanelButton(renderer, 6, 422+i, fields[index], rows[index],
                                           field == index, editable);
        }
    }
    lens_default = (SDL_Rect){panel.x+8, panel.y+89, 170, 24};
    lens_apply = (SDL_Rect){panel.x+184, panel.y+89, 166, 24};
    SceneEditorSharedUiPanelButton(renderer, 6, 424, lens_default, "Use saved lens", false,
                                   editable && draft_options.override_lens);
    SceneEditorSharedUiPanelButton(renderer, 6, 425, lens_apply, "Apply lens defaults", false,
                                   editable && draft_options.override_lens);
    lens_pick = (SDL_Rect){panel.x+8, panel.y+116, 170, 24};
    lens_preview = (SDL_Rect){panel.x+184, panel.y+116, 166, 24};
    SceneEditorSharedUiPanelButton(renderer, 6, 427, lens_pick, "Pick Focus", false, editable);
    SceneEditorSharedUiPanelButton(renderer, 6, 428, lens_preview, lens.model ? "Live View" : "Quick Preview", false, editable);
}

static void draw_render_settings(SDL_Renderer *r, bool shutter, bool held,
                                 bool lens_available, bool editable) {
    int values[]={draft_options.width,draft_options.height,shutter?(int)draft_options.shutter.spp:draft_options.deposition?draft_options.spectral_max_passes:draft_options.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL?draft_options.spectral_camera_samples:draft_options.temporal_frames,draft_options.frame};const char* names[]={"Width","Height",shutter?"SPP per stratum":draft_options.deposition?"Max passes (0=auto)":draft_options.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL?"Samples (0=scene)":"Passes","Frame"};
    for(int i=0;i<4;++i) {fields[i]=(SDL_Rect){panel.x+8,panel.y+8+i*32,170,28};if(field==i) snprintf(rows[i],sizeof(rows[i]),"%s: %s_",names[i],input);else snprintf(rows[i],sizeof(rows[i]),"%s: %d",names[i],values[i]);SceneEditorSharedUiPanelButton(r,6,256+(i),fields[i],rows[i],field==i,!SceneEditorRenderActive());}
    mode=(SDL_Rect){panel.x+184,panel.y+8,lens_available ? 104 : 166,28};SceneEditorSharedUiPanelButton(r,6,384,mode,draft_options.integrator==0?"Direct Light":draft_options.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V2?"Disney V2":lens_available?"V3 Spectral":"Disney V3 Spectral",false,editable);
    if (lens_available) {
        lens_tab = (SDL_Rect){panel.x+294, panel.y+8, 56, 28};
        SceneEditorSharedUiPanelButton(r, 6, 426, lens_tab, "Lens >", false, editable);
    }
    if (!shutter && draft_options.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL) {
        if (!draft_options.deposition) {
            worker_limit=(SDL_Rect){panel.x+8,panel.y+136,170,28};
            wavelength_mode=(SDL_Rect){panel.x+184,panel.y+136,166,28};
            char workers[32];
            snprintf(workers,sizeof(workers),"Worker cap %d",draft_options.spectral_workers?draft_options.spectral_workers:1);
            const char *choices[]={"Spectrum Scene","Spectrum Source","Spectrum Observer","Spectrum Paired"};
            SceneEditorSharedUiPanelButton(r,6,429,worker_limit,workers,false,editable);
            SceneEditorSharedUiPanelButton(r,6,430,wavelength_mode,choices[draft_options.spectral_wavelength],false,editable);
        }
        deposition=(SDL_Rect){panel.x+184,panel.y+40,166,28};
        const char *modes[]={"Scene transport","Surface photons","Surface + volume"};
        SceneEditorSharedUiPanelButton(r,6,385,deposition,modes[draft_options.deposition],false,!SceneEditorRenderActive());
    }
    if(draft_options.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL && draft_options.deposition) {
        sampling=(SDL_Rect){panel.x+184,panel.y+168,166,28};
        const char *samplers[]={"Sampling: Scene","Sampling: Converge","Sampling: Single"};
        SceneEditorSharedUiPanelButton(r,6,389,sampling,samplers[draft_options.spectral_sampling],false,!SceneEditorRenderActive());
        gather=(SDL_Rect){panel.x+184,panel.y+136,166,28};
        const char *gathers[]={"Gather: Scene","Gather: Adaptive","Gather: Fixed"};
        SceneEditorSharedUiPanelButton(r,6,388,gather,gathers[draft_options.gather],false,!SceneEditorRenderActive());
        photons=(SDL_Rect){panel.x+184,panel.y+72,166,28};
        exposure=(SDL_Rect){panel.x+184,panel.y+104,166,28};
        char count[48]="Photons: scene", ev[48];
        if(draft_options.spectral_photons) snprintf(count,sizeof(count),"Photons: %d",draft_options.spectral_photons);
        snprintf(ev,sizeof(ev),"Exposure: %+d EV",draft_options.spectral_exposure_stops);
        SceneEditorSharedUiPanelButton(r,6,386,photons,count,false,!SceneEditorRenderActive());
        SceneEditorSharedUiPanelButton(r,6,387,exposure,ev,false,!SceneEditorRenderActive());
    }
    shutter_mode=(SDL_Rect){panel.x+184,panel.y+(shutter ? 40 : 72),166,28};
    if (!shutter && draft_options.deposition) shutter_mode=(SDL_Rect){panel.x+8,panel.y+136,170,28};
    const char *shutter_modes[]={"Shutter Off","Shutter Physical","Shutter Held World"};
    SceneEditorSharedUiPanelButton(r,6,400,shutter_mode,shutter_modes[draft_options.shutter.mode],false,editable);
    shutter_save=(SDL_Rect){panel.x+184,panel.y+104,166,28};
    if (!shutter && draft_options.deposition) shutter_save=(SDL_Rect){panel.x+8,panel.y+168,170,28};
    SceneEditorSharedUiPanelButton(r,6,401,shutter_save,"Apply shutter defaults",false,editable);
    if (shutter) {
        shutter_alignment=(SDL_Rect){panel.x+184,panel.y+72,166,28};
        SceneEditorSharedUiPanelButton(r,6,402,shutter_alignment,
            draft_options.shutter.open_aligned?"Align Open":"Align Center",false,editable);
        fields[4]=(SDL_Rect){panel.x+8,panel.y+136,170,28};
        fields[6]=(SDL_Rect){panel.x+8,panel.y+168,170,28};
        if (held) fields[5]=(SDL_Rect){panel.x+184,panel.y+136,166,28};
        else {
            shutter_rigid=(SDL_Rect){panel.x+184,panel.y+136,166,28};
            SceneEditorSharedUiPanelButton(r,6,403,shutter_rigid,
                draft_options.shutter.reconstruct?"Rigid Subtick":"Rigid Exact",false,editable);
        }
        if(field==4) snprintf(rows[4],sizeof(rows[4]),"Duration %s_",input);
        else snprintf(rows[4],sizeof(rows[4]),"Duration %" PRIu64 "/%" PRIu64 " s",
                      draft_options.shutter.duration.numerator,draft_options.shutter.duration.denominator);
        if(field==5) snprintf(rows[5],sizeof(rows[5]),"Hold %s_",input);
        else snprintf(rows[5],sizeof(rows[5]),"Hold %" PRIu64 "/%" PRIu64 " s",
                      draft_options.shutter.hold.numerator,draft_options.shutter.hold.denominator);
        if(field==6) snprintf(rows[6],sizeof(rows[6]),"Strata %s_",input);
        else snprintf(rows[6],sizeof(rows[6]),"Strata %u",draft_options.shutter.strata);
        for(int j=4;j<7;++j) if(fields[j].w)
            SceneEditorSharedUiPanelButton(r,6,404+j,fields[j],rows[j],field==j,editable);
    }
}

void SceneEditorRenderPanelDraw(SDL_Renderer* r) {
    memset(fields,0,sizeof(fields));
    original_button=solar_button=lens_pick=lens_preview=lens_tab=lens_back=lens_mode=lens_default=lens_apply=(SDL_Rect){0};
    worker_limit=wavelength_mode=shutter_mode=shutter_alignment=shutter_save=shutter_rigid=sampling=gather=exposure=photons=deposition=mode=start=cancel=results_button=close_button=toggle=panel=(SDL_Rect){0};SceneEditorPaneLayout layout;
    if (!r || !SceneEditorGetPaneLayout(&layout)) return;
    const bool render_workspace = SceneEditorWorkspaceProfileGet() == SCENE_WORKSPACE_RENDER;
    SceneEditorPreviewPanelDraw(r, render_workspace ? layout.viewport_rect : (SDL_Rect){0});
    if (!render_workspace && SceneEditorLiveLensActive())SceneEditorFocusPreviewClose();
    if (!render_workspace && !SceneEditorRenderActive()) return;
    const char* current=SceneEditorRenderLatestFinalId();
    if(strcmp(current,panel_job_id)) {snprintf(panel_job_id,sizeof(panel_job_id),"%s",current);SceneEditorRenderPanelReleaseFocus();SceneEditorFocusPreviewClose();lens_open=false;draft_options=SceneEditorRenderOptionsGet();if(draft_options.shutter.mode!=EDITOR_SHUTTER_OFF)shutter_for_v3();result_summary[0]=0;result_verified=false;if(SceneEditorRenderActive()) open=true;}
    toggle=(SDL_Rect){layout.viewport_rect.x+8,layout.viewport_rect.y+8,132,28};SceneEditorSharedUiPanelButton(r,6,128,toggle,"Render frame",open && !SceneEditorPreviewPanelOpen(),true);if(!open || (render_workspace && SceneEditorPreviewPanelOpen())) return;
    bool shutter=draft_options.shutter.mode!=EDITOR_SHUTTER_OFF;
    bool held=draft_options.shutter.mode==EDITOR_SHUTTER_HELD_WORLD;
    int extra=shutter || draft_options.deposition ? 64 :
        draft_options.integrator==RAY_TRACING_3D_INTEGRATOR_DISNEY_V3_SPECTRAL ? 32 : 0;
    RuntimeSpectralCameraLens lens;
    const bool lens_available = lens_settings(&lens);
    if (lens_open && !lens_available) {
        SceneEditorRenderPanelReleaseFocus();
        SceneEditorFocusPreviewClose();
        lens_open = false;
    }
    const int footer = lens_open ? 144 : 144 + extra;
    panel = (SDL_Rect){toggle.x, toggle.y+34, 360, lens_open ? 224 : 350+extra};
    SDL_SetRenderDrawColor(r, 30, 34, 43, 255);
    SDL_RenderFillRect(r, &panel);
    if (lens_open && SceneEditorFocusPreviewIsOpen()) {
        SceneEditorFocusPreviewDraw(r, SceneEditorLiveLensActive()?layout.viewport_rect:panel);
        return;
    }
    bool editable=!SceneEditorRenderActive();
    if (lens_open) {
        draw_lens_settings(r, lens, editable);
    } else {
        draw_render_settings(r, shutter, held, lens_available, editable);
    }
    start=(SDL_Rect){panel.x+8,panel.y+footer,80,28};cancel=(SDL_Rect){panel.x+96,panel.y+footer,80,28};results_button=(SDL_Rect){panel.x+184,panel.y+footer,80,28};close_button=(SDL_Rect){panel.x+272,panel.y+footer,78,28};SceneEditorSharedUiPanelButton(r,6,512,start,"Start",false,!SceneEditorRenderActive());SceneEditorSharedUiPanelButton(r,6,640,cancel,"Cancel",false,SceneEditorRenderActive());SceneEditorSharedUiPanelButton(r,6,768,results_button,"Results",false,!SceneEditorRenderActive() && *SceneEditorRenderLatestFinalId());SceneEditorSharedUiPanelButton(r,6,896,close_button,"Close",false,true);
    const char* id=SceneEditorRenderLatestFinalId();json_object* job=NULL;char message[256];if(*id) job=SceneEditorRenderJobRead(id,false,message,sizeof(message));
    if(job) {
        const char *prefix = json_object_get_uint64(json_object_object_get(job, "scene_revision")) ==
                             SceneEditorDocumentRevision() ? "" : "Earlier scene | ";
        json_object *state=json_object_object_get(job,"state");
        json_object *settings=json_object_object_get(job,"settings");
        json_object *job_shutter=json_object_object_get(settings,"shutter");
        if (job_shutter) {
            snprintf(status,sizeof(status),"%s%s | %d time strata",
                     prefix, json_object_get_string(state),
                     json_object_get_int(json_object_object_get(job_shutter,"time_strata")));
        } else {
            json_object *passes=json_object_object_get(job,"completed_subpasses");
            json_object *sampling_state=json_object_object_get(job,"spectral_sampling");
            json_object *sampling_status=json_object_object_get(sampling_state,"status");
            snprintf(status,sizeof(status),"%s%s | %s | passes: %d",prefix,json_object_get_string(state),
                     sampling_status?json_object_get_string(sampling_status):"render",json_object_get_int(passes));
        }
        json_object_put(job);
    } else snprintf(status,sizeof(status),"No render job.");
    const char *result_label = result_verified && !SceneEditorRenderPanelResultVerified()
        ? "Verified result from an earlier scene revision" : result_summary;
    if (lens_open) {
        label(r, draft_options.override_lens ? "This render only" : "Using saved lens default",
              panel.x+8, panel.y+176);
        if (*feedback) label(r, feedback, panel.x+8, panel.y+198);
        else if (*result_label) label(r, result_label, panel.x+8, panel.y+198);
        else label(r,status,panel.x+8,panel.y+198);
        return;
    }
    label(r,status,panel.x+8,panel.y+184+extra);label(r,id,panel.x+8,panel.y+208+extra);label(r,shutter ? "Output under job ID / capture" : "Output under job ID / frame.bmp",panel.x+8,panel.y+232+extra);label(r,shutter ? "Save scene before shutter capture." : "Edits pause during render.",panel.x+8,panel.y+256+extra);label(r,result_label,panel.x+8,panel.y+286+extra);label(r,feedback,panel.x+8,panel.y+310+extra);
}
