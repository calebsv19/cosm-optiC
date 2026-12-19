#include "scene_editor_lens_stack.h"

static const struct {
    const char *name;
    double w, h;
} gates[] = {{"Scene FOV", 0, 0}, {"Full frame", 36, 24}, {"APS-C", 23.6, 15.7}, {"Micro 4/3", 17.3, 13},
             {"44 x 33", 44, 33}, {"6 x 6", 56, 56},      {"4 x 5", 120, 96}};
enum { GATE_COUNT = sizeof(gates) / sizeof(gates[0]) };

static int gate_index(const SpectralPrescription *p) {
    for (int k = 0; k < GATE_COUNT; k++)
        if (p->sensor_width_mm == gates[k].w && p->sensor_height_mm == gates[k].h)
            return k;
    return -1;
}

static void builder_draw(SDL_Renderer *r, int x, int y, const SpectralPrescription *p) {
    int k = gate_index(p);
    live_button(r, SECTION_ELEMENT, x, y, 94, section.text[0], false);
    live_button(r, BUILD_LEFT, x + 98, y, 47, "<", false);
    live_button(r, BUILD_RIGHT, x + 149, y, 47, ">", false);
    live_button(r, BUILD_POS, x, y + 27, 96, "+ Convex", false);
    live_button(r, BUILD_NEG, x + 100, y + 27, 96, "+ Concave", false);
    live_button(r, BUILD_NEW, x, y + 54, 60, "New", false);
    live_button(r, BUILD_COPY, x + 64, y + 54, 60, "Copy", false);
    live_button(r, BUILD_REMOVE, x + 128, y + 54, 68, "Remove", false);
    snprintf(section.gate[0], 64, "Sensor   %s  >", k < 0 ? "Custom" : gates[k].name);
    live_button(r, BUILD_GATE, x, y + 81, 196, section.gate[0], k != 0);
    for (int a = 0; a < 2; a++) {
        int row = y + 108 + a * 27;
        live_button(r, a ? BUILD_H_DOWN : BUILD_W_DOWN, x, row, 31, "-", false);
        live_button(r, a ? BUILD_H_UP : BUILD_W_UP, x + 165, row, 31, "+", false);
        double value = a ? p->sensor_height_mm : p->sensor_width_mm;
        snprintf(section.gate[a + 1], 64, "%s  %.5g mm", a ? "Height" : "Width", value);
        scene_editor_shared_label_at(r, value ? section.gate[a + 1] : (a ? "Height   auto" : "Width   auto"),
                                     x + 42, row + 4, (SDL_Color){208, 227, 240, 255}, 12);
    }
    scene_editor_shared_label_at(r, live.note, x, y + 160, (SDL_Color){255, 202, 102, 255}, 11);
}

static void builder_event(int id, RuntimeSpectralCameraLens l, SceneEditorRenderOptions *draft) {
    SpectralPrescription *p = &l.definition;
    int i = section.element;
    if (id == SECTION_BUILD) {
        section.build = !section.build;
        return;
    }
    if (id == BUILD_GATE) {
        int k = (gate_index(p) + 1) % GATE_COUNT;
        p->sensor_width_mm = gates[k].w;
        p->sensor_height_mm = gates[k].h;
    } else if (id >= BUILD_W_DOWN) {
        if (!p->sensor_width_mm) {
            p->sensor_width_mm = 36;
            p->sensor_height_mm = 24;
        }
        double *v = id >= BUILD_H_DOWN ? &p->sensor_height_mm : &p->sensor_width_mm;
        *v = round(*v * 10 + (id == BUILD_W_DOWN || id == BUILD_H_DOWN ? -1 : 1)) / 10;
    } else {
        StackAction op = (StackAction)(id - BUILD_NEW);
        if (!stack_edit(p, &i, op)) {
            const char *why = op == STACK_REMOVE                      ? "Keep at least one element"
                              : op == STACK_LEFT || op == STACK_RIGHT ? "End of stack"
                              : p->count == SPECTRAL_LENS_ELEMENTS    ? "Eight element limit"
                                                                      : "Surface limit";
            snprintf(live.note, sizeof(live.note), "%s", why);
            return;
        }
    }
    SpectralLensBench b;
    if (!RuntimeSpectralCameraLens_Valid(l) || !RuntimeSpectralLensMeasure(&l, &b) || !b.center.accepted) {
        snprintf(live.note, sizeof(live.note), "%s",
                 id >= BUILD_GATE ? "Sensor range 1 - 200 mm" : "No usable rear focus");
        return;
    }
    section.element = i;
    section.back = 0;
    section.field = GLASS_INDEX;
    live_change(l, draft);
    section.bench = b;
    section.measured = section.valid = true;
}
