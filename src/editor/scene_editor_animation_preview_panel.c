#include "import/particle_recording.h"
#include "scene_editor_cloud_view.h"
#include "scene_editor_animation_preview.h"
#include "editor/scene_editor_document.h"
#include "editor/scene_editor_shutter.h"
#include "editor/scene_editor_shared_fields.h"
#include "editor/scene_editor_shared_text.h"
#include "editor/scene_editor_shared_ui.h"
#include "editor/scene_editor_timeline.h"
#include "scene_editor_timeline_commands.h"
#include "animation/timeline_clock.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TOGGLE, IN, OUT, STEP, SET_IN, SET_OUT, PIN, AMBIENT, PLAN, START, CANCEL,
       OPEN, ACCEPT, DISCARD, OPTICS, OPTICAL_SCOPE, OPTICAL_MODE, OPTICAL_QUALITY,
       OPTICAL_DURATION, OPTICAL_ALIGNMENT, TRANSITION, FINAL_CHECK, STORED_RESULT, KEEP_RESULT,
       PRUNE_RESULT, CONTROLS, PIN_CAPACITY = 32 };
static const char *const controls[] = {"preview_toggle", "preview_in", "preview_out", "preview_step",
    "preview_set_in", "preview_set_out", "preview_pin", "preview_ambient", "preview_plan",
    "preview_start", "preview_cancel", "preview_open", "preview_accept", "preview_discard",
    "preview_optics", "preview_optical_scope", "preview_optical_mode", "preview_optical_quality",
    "preview_optical_duration", "preview_optical_alignment", "preview_transition", "preview_final_check",
    "preview_stored_result", "preview_keep_result", "preview_prune_result"};

static struct {
    bool open, initialized, ambient, optics, transition, single, fine;
    unsigned mode, alignment;
    int focus;
    int64_t span[3], pins[PIN_CAPACITY];
    size_t count, stored_index;
    SDL_Rect box, buttons[CONTROLS];
    char input[24], duration[24], duration_label[56], fields[3][48];
    char summary[128], detail[128], feedback[512], status[512], row_labels[96], storage_label[56];
} ui = {.focus = -1};

static json_object *get(json_object *o, const char *key) { return json_object_object_get(o, key); }
static const char *word(json_object *o, const char *key) {
    const char *text = json_object_get_string(get(o, key));
    return text ? text : "";
}
static bool hit(SDL_Rect r, int x, int y) { return SDL_PointInRect(&(SDL_Point){x, y}, &r); }

bool SceneEditorPreviewPanelDraft(void) { return ui.focus >= 0; }
bool SceneEditorPreviewPanelOpen(void) { return ui.open; }

void SceneEditorPreviewPanelReleaseFocus(void) {
    if (ui.focus < 0) return;
    ui.focus = -1;
    scene_editor_shared_field_end(ui.input);
    SDL_StopTextInput();
}

void SceneEditorPreviewPanelClose(void) {
    SceneEditorPreviewPanelReleaseFocus();
    memset(&ui, 0, sizeof(ui));
    ui.focus = -1;
}

bool SceneEditorPreviewPanelControl(const char *name, SDL_Rect *out) {
    for (int i = 0; i < CONTROLS; ++i) {
        if (!strcmp(name, controls[i]) && ui.buttons[i].w > 0) {
            *out = ui.buttons[i];
            return true;
        }
    }
    return false;
}

static void initialize_span(void) {
    if (ui.initialized) return;
    const TimelineDocument *doc = SceneEditorTimelineDocumentView(NULL);
    if (doc) {
        ui.span[0] = doc->range.start_frame < 0 ? 0 : doc->range.start_frame;
        if (TimelineRangeEndFrame(doc->range, &ui.span[1]) != TIMELINE_STATUS_OK)
            ui.span[1] = ui.span[0];
    }
    ui.span[2] = 3;
    ui.initialized = true;
}

static void set_from_playhead(int control) {
    TimelineSample sample;
    if (!SceneEditorTimelineCurrentSample(&sample) || sample.absolute_frame < 0) {
        snprintf(ui.feedback, sizeof(ui.feedback), "Select a nonnegative authored frame.");
        return;
    }
    if (control != PIN) ui.span[control - SET_IN] = sample.absolute_frame;
    else {
        size_t i = 0;
        while (i < ui.count && ui.pins[i] != sample.absolute_frame) i++;
        if (i < ui.count) ui.pins[i] = ui.pins[--ui.count];
        else if (ui.count < PIN_CAPACITY) ui.pins[ui.count++] = sample.absolute_frame;
        else snprintf(ui.feedback, sizeof(ui.feedback), "Remove an event pin before adding another.");
    }
}

static json_object *settings(void) {
    json_object *params = json_object_new_object(), *pins = json_object_new_array();
    json_object_object_add(params, "first", json_object_new_int64(ui.span[0]));
    json_object_object_add(params, "last", json_object_new_int64(ui.span[1]));
    json_object_object_add(params, "step", json_object_new_int64(ui.span[2]));
    json_object_object_add(params, "width", json_object_new_int(256));
    json_object_object_add(params, "height", json_object_new_int(144));
    json_object_object_add(params, "ambient", ui.ambient ? json_object_new_double(.65) : NULL);
    for (size_t i = 0; i < ui.count; ++i) json_object_array_add(pins, json_object_new_int64(ui.pins[i]));
    json_object_object_add(params, "pins", pins);
    return params;
}

static bool matches(json_object *plan) {
    if (!plan ||
        json_object_get_int64(get(plan, "first")) != ui.span[0] ||
        json_object_get_int64(get(plan, "last")) != ui.span[1] ||
        json_object_get_int64(get(plan, "step")) != ui.span[2] ||
        json_object_get_int(get(plan, "width")) != 256 ||
        json_object_get_int(get(plan, "height")) != 144 ||
        (ui.ambient ? json_object_get_double(get(plan, "ambient")) != .65 : get(plan, "ambient") != NULL))
        return false;
    json_object *pins = get(plan, "pins");
    if (json_object_array_length(pins) != ui.count) return false;
    for (size_t i = 0; i < ui.count; ++i) {
        size_t j = 0;
        while (j < ui.count && json_object_get_int64(json_object_array_get_idx(pins, j)) != ui.pins[i])
            j++;
        if (j == ui.count) return false;
    }
    return true;
}

static const char *storage_kind(void) {
    return ui.optics ? (ui.transition ? "transition" : "optics") : "motion";
}

static json_object *storage_review(json_object *reply) {
    return get(reply, ui.optics ? (ui.transition ? "transition_review" : "optical_review") : "review");
}

static json_object *selected_result(json_object *review, size_t *count) {
    json_object *jobs = get(get(review, "inventory"), "jobs");
    json_object *selected = NULL, *first = NULL;
    *count = 0;
    if (!json_object_is_type(jobs, json_type_array)) return NULL;
    for (size_t i = 0; i < json_object_array_length(jobs); ++i) {
        json_object *row = json_object_array_get_idx(jobs, i);
        const char *slot = word(row, "slot");
        if (strcmp(slot, "accepted") && strcmp(slot, "archived")) continue;
        if (!first) first = row;
        if ((*count)++ == ui.stored_index) selected = row;
    }
    return selected ? selected : first;
}

static bool prune_confirmed(json_object *reply, json_object *row) {
    json_object *plan = get(reply, "result");
    return row && !strcmp(word(reply, "action"), "storage") &&
        json_object_get_boolean(get(plan, "prune_plan")) && json_object_get_boolean(get(plan, "can_prune")) &&
        !strcmp(word(plan, "job_id"), word(row, "job_id")) && json_object_get_boolean(get(row, "can_prune"));
}

static void storage_action(int control) {
    json_object *reply = SceneEditorPreviewRead();
    size_t count;
    json_object *row = selected_result(storage_review(reply), &count);
    if (row && control == STORED_RESULT) ui.stored_index = (ui.stored_index + 1) % count;
    else if (row) {
        const char *operation = control == KEEP_RESULT ?
            (json_object_get_boolean(get(row, "kept")) ? "unkeep" : "keep") :
            (prune_confirmed(reply, row) ? "prune" : "prune-plan");
        json_object *params = json_object_new_object();
        json_object_object_add(params, "kind", json_object_new_string(storage_kind()));
        json_object_object_add(params, "operation", json_object_new_string(operation));
        json_object_object_add(params, "job_id", json_object_new_string(word(row, "job_id")));
        SceneEditorPreviewCommand("storage", params, ui.feedback, sizeof(ui.feedback));
        json_object_put(params);
    }
    json_object_put(reply);
}

static const char *open_job(json_object *review, json_object *candidate, json_object *accepted) {
    size_t count;
    json_object *row = selected_result(review, &count);
    if (!strcmp(word(row, "slot"), "archived")) return word(row, "job_id");
    return word(candidate ? candidate : accepted, "job_id");
}

static void do_action(int control) {
    json_object *reply = SceneEditorPreviewRead();
    json_object *plan = get(reply, "plan"), *review = get(reply, "review");
    json_object *candidate = get(review, "candidate"), *accepted = get(review, "accepted");
    json_object *params = control == PLAN ? settings() : json_object_new_object();
    const char *action = NULL;
    if (control == PLAN) action = "plan";
    else if (control == START && matches(plan)) {
        action = "start";
        json_object_object_add(params, "plan_id", json_object_new_string(word(plan, "plan_id")));
    } else if (control == CANCEL) {
        action = "cancel";
        json_object_object_add(params, "operation_id", json_object_get(get(reply, "operation_id")));
    } else if (control == OPEN || control == ACCEPT || control == DISCARD) {
        action = control == OPEN ? "open" : control == ACCEPT ? "accept" : "discard";
        const char *job = control == OPEN ? open_job(review, candidate, accepted) : word(candidate, "job_id");
        json_object_object_add(params, "job_id", json_object_new_string(job));
    }
    if (action) SceneEditorPreviewCommand(action, params, ui.feedback, sizeof(ui.feedback));
    json_object_put(params);
    json_object_put(reply);
}

static const char *const optical_modes[] = {"both", "off", "physical"};
static const char *const optical_alignments[] = {"saved", "center", "open"};

static int64_t marked_playhead(json_object *plan) {
    TimelineSample sample;
    if (!SceneEditorTimelineCurrentSample(&sample)) return -1;
    json_object *pins = get(plan, "pins");
    if (!json_object_is_type(pins, json_type_array)) return -1;
    for (size_t i = 0; i < json_object_array_length(pins); ++i) {
        if (json_object_get_int64(json_object_array_get_idx(pins, i)) == sample.absolute_frame)
            return sample.absolute_frame;
    }
    return -1;
}

static void optical_action(int control) {
    json_object *reply = SceneEditorPreviewRead();
    json_object *plan = get(reply, "plan");
    json_object *review = get(reply, ui.transition ? "transition_review" : "optical_review");
    json_object *candidate = get(review, "candidate"), *accepted = get(review, "accepted");
    json_object *params = json_object_new_object();
    const char *action = NULL;
    if (control == START) {
        int64_t frame = marked_playhead(plan);
        if (!matches(plan) || ui.count == 0 || ((ui.single || ui.transition) && frame < 0)) {
            snprintf(ui.feedback, sizeof(ui.feedback), "Plan a range with pins, then select a marked frame.");
        } else {
            action = ui.transition ? "transition_start" : "optics_start";
            json_object *options = json_object_new_object();
            json_object_object_add(params, "plan_id", json_object_new_string(word(plan, "plan_id")));
            json_object_object_add(params, "options", options);
            if (ui.transition) json_object_object_add(options, "mark", json_object_new_int64(frame));
            else json_object_object_add(options, "frame", json_object_new_int64(ui.single ? frame : -1));
            json_object_object_add(options, "mode", json_object_new_string(optical_modes[ui.mode]));
            json_object_object_add(options, "quality", json_object_new_string(ui.fine ? "fine" : "quick"));
            json_object_object_add(options, "duration", json_object_new_string(ui.duration));
            json_object_object_add(options, "alignment", json_object_new_string(optical_alignments[ui.alignment]));
        }
    } else if (control == FINAL_CHECK) {
        SceneEditorShutter shutter;
        if (!SceneEditorShutterRead(&shutter)) shutter = SceneEditorShutterDefaults();
        const char *mode = ui.mode ? optical_modes[ui.mode] :
            shutter.mode == EDITOR_SHUTTER_PHYSICAL ? "physical" :
            shutter.mode == EDITOR_SHUTTER_HELD_WORLD ? "held_world" : "off";
        json_object *options = json_object_new_object();
        json_object_object_add(params, "options", options);
        json_object_object_add(options, "mode", json_object_new_string(mode));
        if (*ui.duration)
            json_object_object_add(options, "duration", json_object_new_string(ui.duration));
        if (ui.alignment)
            json_object_object_add(options, "alignment", json_object_new_string(optical_alignments[ui.alignment]));
        action = "final_check";
    } else if (control == CANCEL) {
        action = "cancel";
        json_object_object_add(params, "operation_id", json_object_get(get(reply, "operation_id")));
    } else if (control == OPEN || control == ACCEPT || control == DISCARD) {
        if (ui.transition)
            action = control == OPEN ? "transition_open" : control == ACCEPT ? "transition_accept" : "transition_discard";
        else action = control == OPEN ? "optics_open" : control == ACCEPT ? "optics_accept" : "optics_discard";
        const char *job = control == OPEN ? open_job(review, candidate, accepted) : word(candidate, "job_id");
        json_object_object_add(params, "job_id", json_object_new_string(job));
    }
    if (action) SceneEditorPreviewCommand(action, params, ui.feedback, sizeof(ui.feedback));
    json_object_put(params);
    json_object_put(reply);
}

static void toggle_optics(void) {
    ui.optics = !ui.optics;
    ui.stored_index = 0;
    if (ui.optics) SceneEditorPreviewCommand(ui.transition ? "transition_refresh" : "optics_refresh",
                                              NULL, ui.feedback, sizeof(ui.feedback));
}

static bool input(SDL_Event *event) {
    if (ui.focus < 0) return false;
    if (scene_editor_shared_field_event(ui.input, sizeof(ui.input), event)) return true;
    if (event->type == SDL_TEXTINPUT) {
        if (strspn(event->text.text, ui.focus == 3 ? "0123456789/" : "0123456789") == strlen(event->text.text) &&
            strlen(ui.input) + strlen(event->text.text) < sizeof(ui.input))
            strcat(ui.input, event->text.text);
        return true;
    }
    if (event->type != SDL_KEYDOWN) return false;
    if (event->key.keysym.sym == SDLK_RETURN || event->key.keysym.sym == SDLK_KP_ENTER) {
        if (ui.focus == 3) snprintf(ui.duration, sizeof(ui.duration), "%s", ui.input);
        else {
            char *end;
            long long value = strtoll(ui.input, &end, 10);
            if (*ui.input && !*end && value >= (ui.focus == 2) && value <= 1000000000)
                ui.span[ui.focus] = value;
            else snprintf(ui.feedback, sizeof(ui.feedback), "Enter a valid whole frame or step.");
        }
        SceneEditorPreviewPanelReleaseFocus();
    } else if (event->key.keysym.sym == SDLK_ESCAPE) SceneEditorPreviewPanelReleaseFocus();
    else if (event->key.keysym.sym == SDLK_BACKSPACE && *ui.input) ui.input[strlen(ui.input)-1] = 0;
    return true;
}

bool SceneEditorPreviewPanelEvent(SDL_Event *event) {
    if (!event) return false;
    if (ui.open && input(event)) return true;
    if (event->type != SDL_MOUSEBUTTONDOWN || event->button.button != SDL_BUTTON_LEFT) return false;
    int x = event->button.x, y = event->button.y;
    SceneEditorPreviewPanelReleaseFocus();
    if (hit(ui.buttons[TOGGLE], x, y)) {
        ui.open = !ui.open;
        if (ui.open) {
            initialize_span();
            if (!SceneEditorPreviewBusy())
                SceneEditorPreviewCommand(ui.optics ? (ui.transition ? "transition_refresh" : "optics_refresh") :
                                          "refresh", NULL, ui.feedback, sizeof(ui.feedback));
        }
        return true;
    }
    if (!ui.open || !hit(ui.box, x, y)) return false;
    for (int i = IN; i < CONTROLS; ++i) {
        if (!hit(ui.buttons[i], x, y)) continue;
        if (SceneEditorPreviewBusy() && i != CANCEL) return true;
        ui.feedback[0] = 0;
        if (i >= STORED_RESULT) storage_action(i);
        else if (ParticleRecordingActive() && i==PIN) {
            TimelineSample t;
            if (SceneEditorCloudPin(ui.feedback,sizeof(ui.feedback)) && SceneEditorTimelineCurrentSample(&t) && !t.subframe_numerator)
                set_from_playhead(PIN);
        }
        else if (ParticleRecordingActive() && i==OPTICS) SceneEditorCloudCheck(ui.feedback,sizeof(ui.feedback));
        else if (i == OPTICS) toggle_optics();
        else if (ui.optics) {
            if (i == TRANSITION) {
                ui.transition = !ui.transition;
                ui.stored_index = 0;
                SceneEditorPreviewCommand(ui.transition ? "transition_refresh" : "optics_refresh", NULL,
                                          ui.feedback, sizeof(ui.feedback));
            } else if (i == OPTICAL_SCOPE) ui.single = !ui.single;
            else if (i == OPTICAL_MODE) ui.mode = (ui.mode + 1) % 3;
            else if (i == OPTICAL_QUALITY) ui.fine = !ui.fine;
            else if (i == OPTICAL_ALIGNMENT) ui.alignment = (ui.alignment + 1) % 3;
            else if (i == OPTICAL_DURATION) {
                ui.focus = 3;
                snprintf(ui.input, sizeof(ui.input), "%s", ui.duration);
                SDL_StartTextInput();
                scene_editor_shared_field_begin(ui.input, sizeof(ui.input), 1);
            } else optical_action(i);
        } else if (i >= IN && i <= STEP) {
            ui.focus = i - IN;
            snprintf(ui.input, sizeof(ui.input), "%" PRId64, ui.span[ui.focus]);
            SDL_StartTextInput();
            scene_editor_shared_field_begin(ui.input, sizeof(ui.input), 1);
        } else if (i >= SET_IN && i <= PIN) set_from_playhead(i);
        else if (i == AMBIENT) ui.ambient = !ui.ambient;
        else do_action(i);
        return true;
    }
    return true;
}

static double seconds(json_object *ratio) {
    int denominator = json_object_get_int(get(ratio, "denominator"));
    return denominator > 0 ? json_object_get_double(get(ratio, "numerator")) / denominator : 0;
}

static void optical_rows(json_object *result) {
    json_object *frames = get(result, "frames");
    if (!json_object_is_type(frames, json_type_array) || !json_object_array_length(frames)) {
        snprintf(ui.row_labels, sizeof(ui.row_labels), "%s", ui.single ?
                 "Seek a marked frame to render only that check." : "Plan and pin the frames you want to compare.");
        return;
    }
    size_t count = json_object_array_length(frames);
    json_object *modes = get(result, "modes");
    const char *mode = "Optical checks";
    if (json_object_is_type(modes, json_type_array)) {
        if (json_object_array_length(modes) == 2) mode = "Off | Physical";
        else if (json_object_array_length(modes) == 1)
            mode = json_object_get_string(json_object_array_get_idx(modes, 0));
    }
    int used = snprintf(ui.row_labels, sizeof(ui.row_labels), "%s  •  Frames", mode);
    for (size_t i = 0; i < count && used < (int)sizeof(ui.row_labels) - 15; ++i)
        used += snprintf(ui.row_labels + used, sizeof(ui.row_labels) - (size_t)used, " %"
                         PRId64, json_object_get_int64(json_object_array_get_idx(frames, i)));
}

static void draw_storage(SDL_Renderer *r, int cell, int y, json_object *reply) {
    json_object *review = storage_review(reply);
    size_t count;
    json_object *row = selected_result(review, &count);
    bool busy = SceneEditorPreviewBusy(), confirmed = prune_confirmed(reply, row);
    const char *slot = word(row, "slot");
    const bool kept = json_object_get_boolean(get(row, "kept"));
    const bool can_prune = json_object_get_boolean(get(row, "can_prune"));
    snprintf(ui.storage_label, sizeof(ui.storage_label), "%s %.0f KB",
             row ? (!strcmp(slot, "archived") ? "Older" : "Accepted") : "Retained",
             json_object_get_double(row ? get(row, "bytes") : get(get(review, "inventory"), "retained_bytes")) / 1000);
    const char *const labels[] = {ui.storage_label, kept ? "Release keep" : "Keep",
        confirmed ? "Confirm prune" : can_prune ? "Plan prune" : row && !kept ? "Final handoff" : "Prune"};
    const bool enabled[] = {!busy && count > 1, !busy && row, !busy && can_prune};
    for (int i = 0; i < 3; ++i) {
        const int id = STORED_RESULT + i;
        ui.buttons[id] = (SDL_Rect){ui.box.x + 6 + i * (cell + 6), ui.box.y + y, cell, 28};
        SceneEditorSharedUiPanelButton(r, 11, 100 + (unsigned)i, ui.buttons[id], labels[i], false, enabled[i]);
        if (!enabled[i]) ui.buttons[id] = (SDL_Rect){0};
    }
}

static bool describe_prune(json_object *reply) {
    if (strcmp(word(reply, "action"), "storage")) return false;
    json_object *result = get(reply, "result");
    if (get(result, "pruned"))
        snprintf(ui.status, sizeof(ui.status), "Pruned preview  •  %.1f KB removed",
                 json_object_get_double(get(result, "retired_review_bytes")) / 1000);
    else {
        size_t count;
        if (!prune_confirmed(reply, selected_result(storage_review(reply), &count))) return false;
        snprintf(ui.status, sizeof(ui.status), "Confirm to remove this preview  •  %.1f KB",
                 json_object_get_double(get(result, "bytes")) / 1000);
    }
    return true;
}

static void draw_optics(SDL_Renderer *r, int cell) {
    json_object *reply = SceneEditorPreviewRead(), *plan = get(reply, "plan");
    json_object *review = get(reply, ui.transition ? "transition_review" : "optical_review");
    json_object *progress = get(reply, "progress");
    json_object *candidate = get(review, "candidate"), *accepted = get(review, "accepted");
    bool busy = SceneEditorPreviewBusy();
    static const char *const modes[] = {"Off + Physical", "Shutter Off", "Physical"};
    static const char *const alignment[] = {"Saved align", "Center align", "Open align"};
    SceneEditorShutter shutter;
    if (!SceneEditorShutterRead(&shutter)) shutter = SceneEditorShutterDefaults();
    if (ui.focus == 3 || *ui.duration)
        snprintf(ui.duration_label, sizeof(ui.duration_label), "Time: %s", ui.focus == 3 ? ui.input : ui.duration);
    else snprintf(ui.duration_label, sizeof(ui.duration_label), "Time: %" PRIu64 "/%" PRIu64,
                  shutter.duration.numerator, shutter.duration.denominator);
    const int ids[] = {OPTICAL_SCOPE, OPTICAL_MODE, OPTICAL_QUALITY, OPTICAL_DURATION,
        OPTICAL_ALIGNMENT, OPTICS, START, CANCEL, OPEN, ACCEPT, DISCARD, TRANSITION, FINAL_CHECK};
    const char *const labels[] = {ui.transition ? "Marked playhead" : ui.single ? "At playhead" : "All marks",
        modes[ui.mode], ui.fine ? "Fine" : "Quick", ui.duration_label, alignment[ui.alignment], "Motion range",
        ui.transition ? "Render clip" : "Render stills", "Cancel", ui.transition ? "Open clip" : "Open sheet",
        "Accept", "Discard", ui.transition ? "Optical checks" : "Transition clip", "Check final plan"};
    for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i) {
        int id = ids[i];
        ui.buttons[id] = (SDL_Rect){ui.box.x + 6 + (int)(i % 3) * (cell + 6),
                                    ui.box.y + 6 + (int)(i / 3) * 32, cell, 28};
        bool enabled = !busy;
        if (id == START) enabled = enabled && matches(plan) && ui.count &&
            ((!ui.single && !ui.transition) || marked_playhead(plan) >= 0);
        else if (id == OPTICAL_SCOPE && ui.transition) enabled = false;
        else if (id == CANCEL) enabled = busy &&
            json_object_get_boolean(get(reply, ui.transition ? "transition_operation" : "optical_operation")) &&
            !strcmp(word(reply, "action"), "render") && strcmp(word(reply, "state"), "canceling");
        else if (id == ACCEPT) enabled = enabled && candidate && !SceneEditorDocumentIsDirty() &&
            !json_object_get_boolean(get(candidate, "stale"));
        else if (id == OPEN) enabled = enabled && *open_job(review, candidate, accepted);
        else if (id == DISCARD) enabled = enabled && candidate;
        SceneEditorSharedUiPanelButton(r, 11, 70 + (unsigned)id, ui.buttons[id], labels[i],
                                      id == OPTICAL_DURATION && ui.focus == 3, enabled);
        if (!enabled) ui.buttons[id] = (SDL_Rect){0};
    }
    const char *off_budget = ui.fine ? "Off 96 spp" : "Off 24 spp";
    const char *physical_budget = ui.fine ? "Physical 24 × 4" : "Physical 12 × 2";
    snprintf(ui.summary, sizeof(ui.summary), "V3  •  %s%s%s", ui.mode != 2 ? off_budget : "",
             ui.mode == 0 ? "  •  " : "", ui.mode != 1 ? physical_budget : "");
    if (ui.transition) {
        json_object *clip = candidate ? candidate : accepted;
        if (clip)
            snprintf(ui.row_labels, sizeof(ui.row_labels), "Frames %" PRId64 "–%" PRId64 "  •  %.3f s",
                     json_object_get_int64(get(clip, "first")), json_object_get_int64(get(clip, "last")),
                     seconds(get(clip, "duration_s")));
        else snprintf(ui.row_labels, sizeof(ui.row_labels), "Mark at playhead  •  Up to two frames on each side");
    } else optical_rows(candidate ? candidate : accepted);
    json_object *final = get(reply, "result");
    if (!busy && final && !strcmp(word(reply, "action"), "final_check")) {
        snprintf(ui.status, sizeof(ui.status), "Final %s  •  Frames %" PRId64 "–%" PRId64 "  •  %d shots",
                 word(get(final, "shutter"), "mode"), json_object_get_int64(get(final, "first")),
                 json_object_get_int64(get(final, "last")), (int)json_object_array_length(get(final, "shots")));
    } else if (busy && progress && strcmp(word(reply, "state"), "canceling"))
        snprintf(ui.status, sizeof(ui.status), "%s  %d/%d", word(progress, "phase"),
                 json_object_get_int(get(progress, "completed")), json_object_get_int(get(progress, "total")));
    else if (*word(reply, "diagnostic"))
        snprintf(ui.status, sizeof(ui.status), "%s", word(reply, "diagnostic"));
    else if (busy) snprintf(ui.status, sizeof(ui.status), "Preview %s…", word(reply, "state"));
    else if (*ui.feedback && !strstr(ui.feedback, " started."))
        snprintf(ui.status, sizeof(ui.status), "%s", ui.feedback);
    else if (describe_prune(reply)) { /* Uses the exact storage receipt. */ }
    else if (candidate || accepted)
        snprintf(ui.status, sizeof(ui.status), "%s  •  %.0f KB kept",
                 candidate ? "Comparison ready" : "Accepted comparison",
                 json_object_get_double(get(candidate ? candidate : accepted, "bytes")) / 1000);
    else ui.status[0] = 0;
    SDL_Color color = {225, 230, 240, 255};
    scene_editor_shared_label_at(r, ui.summary, ui.box.x+8, ui.box.y+171, color, 12);
    scene_editor_shared_label_at(r, ui.row_labels, ui.box.x+8, ui.box.y+191, color, 12);
    draw_storage(r, cell, 234, reply);
    SDL_Rect clip = ui.box, old;
    bool clipped = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &old);
    if (!clipped || SDL_IntersectRect(&old, &ui.box, &clip)) {
        SDL_RenderSetClipRect(r, &clip);
        scene_editor_shared_label_at(r, ui.status, ui.box.x+8, ui.box.y+211, color, 12);
        SDL_RenderSetClipRect(r, clipped ? &old : NULL);
    }
    json_object_put(reply);
}

void SceneEditorPreviewPanelDraw(SDL_Renderer *r, SDL_Rect viewport) {
    memset(ui.buttons, 0, sizeof(ui.buttons));
    ui.box = (SDL_Rect){0};
    if (viewport.w < 268) return;
    ui.buttons[TOGGLE] = (SDL_Rect){viewport.x + 148, viewport.y + 8, 116, 28};
    SceneEditorSharedUiPanelButton(r, 11, 1, ui.buttons[TOGGLE], "Preview range", ui.open, true);
    if (!ui.open) return;
    int width = SDL_min(viewport.w - 16, 360);
    ui.box = (SDL_Rect){viewport.x + 8, viewport.y + 42, width, ui.optics ? 270 : 266};
    SDL_SetRenderDrawColor(r, 30, 34, 43, 255);
    SDL_RenderFillRect(r, &ui.box);
    int cell = (width - 24) / 3;
    if (ui.optics) { draw_optics(r, cell); return; }
    json_object *reply = SceneEditorPreviewRead();
    json_object *plan = get(reply, "plan"), *review = get(reply, "review");
    json_object *candidate = get(review, "candidate"), *accepted = get(review, "accepted");
    bool busy = SceneEditorPreviewBusy();
    static const char *const labels[] = {"", "", "", "", "In from playhead", "Out from playhead",
        "Pin playhead", "Ambient fill", "Plan", "Start", "Cancel", "Open clip", "Accept", "Discard", "Optical checks"};
    for (int i = IN; i <= OPTICS; ++i) {
        int grid = i - IN;
        ui.buttons[i] = (SDL_Rect){ui.box.x + 6 + (grid % 3) * (cell + 6),
                                   ui.box.y + 6 + (grid / 3) * 32, cell, 28};
        const char *text = labels[i];
        if (i <= STEP) {
            const char *name = i == IN ? "In" : i == OUT ? "Out" : "Step";
            if (ui.focus == grid) snprintf(ui.fields[grid], sizeof(ui.fields[grid]), "%s: %s", name, ui.input);
            else snprintf(ui.fields[grid], sizeof(ui.fields[grid]), "%s: %" PRId64, name, ui.span[grid]);
            text = ui.fields[grid];
        }
        bool enabled = !busy && (i != START || matches(plan)) &&
            (i != ACCEPT || (candidate && !SceneEditorDocumentIsDirty() && !json_object_get_boolean(get(candidate, "stale")))) &&
            (i != DISCARD || candidate) && (i != OPEN || *open_job(review, candidate, accepted));
        if (i == CANCEL) enabled = busy && !strcmp(word(reply, "action"), "render") &&
            strcmp(word(reply, "state"), "canceling");
        SceneEditorSharedUiPanelButton(r, 11, 10 + (unsigned)i, ui.buttons[i], text,
                                      (i == AMBIENT && ui.ambient) || (i <= STEP && ui.focus == grid), enabled);
        if (!enabled) ui.buttons[i] = (SDL_Rect){0};
    }
    if (matches(plan)) {
        snprintf(ui.summary, sizeof(ui.summary), "%.3f s  •  %.3f fps  •  %d renders",
                 seconds(get(plan, "duration_s")), seconds(get(plan, "rate")),
                 json_object_get_int(get(plan, "render_count")));
        snprintf(ui.detail, sizeof(ui.detail), "256 × 144  •  Pins %zu  •  %.2f MB estimated frames",
                 ui.count, json_object_get_double(get(plan, "estimated_frame_bytes")) / 1000000.0);
    } else {
        snprintf(ui.summary, sizeof(ui.summary), "Plan the range to see its duration and cadence.");
        snprintf(ui.detail, sizeof(ui.detail), "%zu event pins  •  Direct Light", ui.count);
    }
    json_object *progress = get(reply, "progress");
    if (busy && progress && strcmp(word(reply, "state"), "canceling"))
        snprintf(ui.status, sizeof(ui.status), "Preview %s  %d/%d", word(progress, "phase"),
                 json_object_get_int(get(progress, "completed")), json_object_get_int(get(progress, "total")));
    else if (*word(reply, "diagnostic"))
        snprintf(ui.status, sizeof(ui.status), "%s", word(reply, "diagnostic"));
    else if (busy) snprintf(ui.status, sizeof(ui.status), "Preview %s…", word(reply, "state"));
    else if (*ui.feedback && (!strstr(ui.feedback, " started.")))
        snprintf(ui.status, sizeof(ui.status), "%s", ui.feedback);
    else if (describe_prune(reply)) { /* Uses the exact storage receipt. */ }
    else if (candidate || accepted)
        snprintf(ui.status, sizeof(ui.status), "%s  •  %.0f KB kept",
                 candidate ? "Candidate ready" : "Accepted clip",
                 json_object_get_double(get(candidate ? candidate : accepted, "bytes")) / 1000);
    else ui.status[0] = 0;
    SDL_Color color = {225, 230, 240, 255};
    scene_editor_shared_label_at(r, ui.summary, ui.box.x+8, ui.box.y+170, color, 12);
    scene_editor_shared_label_at(r, ui.detail, ui.box.x+8, ui.box.y+188, color, 12);
    draw_storage(r, cell, 230, reply);
    SDL_Rect clip = ui.box, old;
    bool clipped = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &old);
    if (!clipped || SDL_IntersectRect(&old, &ui.box, &clip)) {
        SDL_RenderSetClipRect(r, &clip);
        scene_editor_shared_label_at(r, ui.status, ui.box.x+8, ui.box.y+206, color, 12);
        SDL_RenderSetClipRect(r, clipped ? &old : NULL);
    }
    json_object_put(reply);
}
