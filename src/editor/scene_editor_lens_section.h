/* Live View construction panel. Keep all text alive through queued UI paint. */
typedef enum {
    GLASS_INDEX,
    GLASS_DISPERSION,
    AXIAL_GAP,
    AXIAL_THICKNESS,
    FACE_CLEAR,
    FACE_CURVE,
    FACE_B,
    FACE_C,
    SECTION_FIELDS
} SectionField;

static struct {
    bool mtf, mapped, plotted, map_valid, curve_valid;
    int col, row, range;
    LensChannel channel;
    bool colored;
    SpectralColorMaps colors;
    SpectralSharpnessMap map;
    SpectralLensMTF curve;
    char res_text[10][64];
    bool show_coverage, scanned, scan_valid;
    SpectralLensCoverage coverage;
    char scan_text[7][64];
    bool build;
    char gate[3][64];
    bool open, measured, valid;
    bool edge, stats, diagram_ready, diagram_valid;
    int paths, band;
    SpectralLensDiagram diagram;
    char legend[5][64];
    int element, back, origin_x;
    SectionField field;
    double scale, drag_scale;
    int centers[SPECTRAL_LENS_ELEMENTS];
    RuntimeSpectralCameraLens start, entry;
    SpectralLensBench bench;
    char text[7][64];
} section;

static void live_change(RuntimeSpectralCameraLens lens, SceneEditorRenderOptions *draft);

static RuntimeSpectralCameraLens section_copy(RuntimeSpectralCameraLens l) {
    const SpectralPrescription *preset = RuntimeSpectralLensPreset(l.model);
    if (preset) {
        l.definition = *preset;
        l.model = SPECTRAL_PRESCRIPTION;
    }
    return l;
}

#include "scene_editor_lens_builder.h"
#include "scene_editor_lens_coverage.h"
#include "scene_editor_lens_resolution.h"

static double section_value(const SpectralPrescription *p, int i, int back, SectionField f) {
    const SolarFace *s = &p->faces[2 * i + back];
    switch (f) {
    case GLASS_INDEX:
        return p->ior_546[i];
    case GLASS_DISPERSION:
        return p->dispersion_scale[i];
    case AXIAL_GAP:
        return p->faces[2 * i].z - (i ? p->faces[2 * i - 1].z : p->stop_z_mm);
    case AXIAL_THICKNESS:
        return p->faces[2 * i + 1].z - p->faces[2 * i].z;
    case FACE_CLEAR:
        return s->r;
    case FACE_CURVE:
        return s->sphere ? s->sphere : s->a;
    case FACE_B:
        return s->b;
    default:
        return s->c;
    }
}

/* The drag is relative to its initial snapshot, including after a rejected step. */
static void section_adjust(int steps, SceneEditorRenderOptions *draft) {
    int i = section.element;
    RuntimeSpectralCameraLens l = section_copy(section.start);
    SpectralPrescription *p = &l.definition;
    SolarFace *s = &p->faces[2 * i + section.back];
    double dx = steps;
    switch (section.field) {
    case GLASS_INDEX:
        p->ior_546[i] += dx * .001;
        break;
    case GLASS_DISPERSION:
        /* Keep exact zero reachable even when a multiply-add is contracted. */
        p->dispersion_scale[i] += dx / 100.;
        if (fabs(p->dispersion_scale[i]) < 1e-12)
            p->dispersion_scale[i] = 0;
        break;
    case AXIAL_GAP:
        if (!i)
            p->stop_z_mm -= dx * .05;
        else {
            p->faces[2 * i].z += dx * .05;
            p->faces[2 * i + 1].z += dx * .05;
        }
        break;
    case AXIAL_THICKNESS:
        p->faces[2 * i + 1].z += dx * .05;
        break;
    case FACE_CLEAR:
        s->r += dx * .1;
        break;
    case FACE_CURVE:
        if (s->sphere) {
            s->sphere += dx;
            if (s->sphere * section.start.definition.faces[2 * i + section.back].sphere <= 0) {
                snprintf(live.note, sizeof(live.note), "Radius cannot cross zero");
                return;
            }
        } else
            s->a += dx * .01;
        break;
    case FACE_B:
        s->b += dx * .01;
        break;
    case FACE_C:
        s->c += dx * .01;
        break;
    default:
        return;
    }
    if (SpectralPrescriptionEqual(&l.definition, &live.wanted.definition)) {
        live.note[0] = 0;
        return;
    }
    if (!RuntimeSpectralCameraLens_Valid(l)) {
        snprintf(live.note, sizeof(live.note), "Limit or surface overlap");
        return;
    }
    SpectralLensBench next;
    if (!RuntimeSpectralLensMeasure(&l, &next) || !next.center.accepted) {
        snprintf(live.note, sizeof(live.note), "No usable rear focus");
        return;
    }
    live_change(l, draft);
    section.bench = next;
    section.measured = section.valid = true;
}

static void section_metrics(SDL_Renderer *r, int x, int y);
#include "scene_editor_lens_diagram.h"

static void section_diagram(SDL_Renderer *r, SDL_Rect box, const SpectralPrescription *p, double side) {
    live.controls[SECTION_GRAPH] = box;
    SDL_SetRenderDrawColor(r, 12, 17, 24, 255);
    SDL_RenderFillRect(r, &box);
    double radius = side / 2, right = 0;
    for (int i = 0; i < 2 * p->count; i++) {
        const SolarFace *s = p->faces + i;
        radius = fmax(radius, s->r);
        for (int j = 0; j <= 100; j++) {
            double g, t = s->r * j / 100;
            right = fmax(right, s->z + SpectralFaceSag(s, t * t, &g));
        }
    }
    bool film = section.paths == 1 && section.diagram_valid;
    if (film) {
        radius = fmax(radius, p->sensor_width_mm / 2);
        right = fmax(right, section.diagram.film_z_mm);
        for (int k = 0; k < 3; k++)
            for (int j = 0; j < LENS_BENCH_RAYS; j++) {
                const LensMeridianRay *ray = &section.diagram.bands[k].rays[j];
                for (int i = 0; i < ray->count; i++)
                    radius = fmax(radius, fabs(ray->vertices[i].x));
            }
    }
    double scale = fmin((box.w - 16) / (right - p->stop_z_mm), (box.h - 10) / (2 * radius));
    section.scale = scale;
    int x = box.x + (box.w - lround((right - p->stop_z_mm) * scale)) / 2, cy = box.y + box.h / 2;
    SDL_SetRenderDrawColor(r, 73, 91, 108, 255);
    SDL_RenderDrawLine(r, box.x + 2, cy, box.x + box.w - 3, cy);
    for (int i = 0; i < p->count; i++) {
        const SolarFace *a = p->faces + 2 * i;
        int h = fmax(1, lround(fmax(a->r, a[1].r) * scale));
        section.centers[i] = x + lround(((a->z + a[1].z) / 2 - p->stop_z_mm) * scale);
        for (int j = -h; j <= h; j++) {
            int sx[2];
            for (int k = 0; k < 2; k++) {
                double g, t = fmin(a[k].r, fabs(j / scale));
                sx[k] = x + lround((a[k].z + SpectralFaceSag(a + k, t * t, &g) - p->stop_z_mm) * scale);
            }
            bool selected = i == section.element;
            if (selected)
                SDL_SetRenderDrawColor(r, 38, 120, 151, 255);
            else
                SDL_SetRenderDrawColor(r, 38, 68, 92, 255);
            SDL_RenderDrawLine(r, sx[0], cy + j, sx[1], cy + j);
            for (int k = 0; k < 2; k++) {
                if (selected && section.back == k)
                    SDL_SetRenderDrawColor(r, 255, 203, 96, 255);
                else
                    SDL_SetRenderDrawColor(r, 129, 204, 232, 255);
                SDL_RenderDrawLine(r, sx[k], cy + j, sx[k] + 1, cy + j);
            }
        }
    }
    draw_fan(r, x, cy, scale, p->stop_z_mm, right, radius);
    if (film) {
        int film_x = x + lround((section.diagram.film_z_mm - p->stop_z_mm) * scale);
        SDL_SetRenderDrawColor(r, 225, 230, 244, 255);
        int half = fmax(1, lround(p->sensor_width_mm * scale / 2));
        if (p->sensor_width_mm)
            SDL_RenderDrawLine(r, film_x, cy - half, film_x, cy + half);
        else
            SDL_RenderDrawLine(r, film_x, box.y + 3, film_x, box.y + box.h - 4);
    }
    SDL_SetRenderDrawColor(r, 221, 228, 239, 255);
    int gap = lround(side * scale / 2);
    SDL_RenderDrawLine(r, x - 2, box.y + 3, x - 2, cy - gap);
    SDL_RenderDrawLine(r, x - 2, cy + gap, x - 2, box.y + box.h - 4);
}

static void section_metrics(SDL_Renderer *r, int x, int y) {
    if (!section.measured) {
        section.valid = RuntimeSpectralLensMeasure(&live.wanted, &section.bench);
        section.measured = true;
    }
    SDL_Color ink = {201, 218, 233, 255};
    if (!section.valid) {
        scene_editor_shared_label_at(r, "No real rear focus", x, y, ink, 12);
        return;
    }
    SpectralLensBench b = section.bench;
    snprintf(section.text[3], 64, "EFL   %.2f mm", b.effective_mm);
    snprintf(section.text[4], 64, "Film z   %.2f mm", b.film_z_mm);
    for (int i = 0; i < 2; i++) {
        SpectralLensSpot spot = i ? b.edge : b.center;
        const char *field = i ? "24.7 deg" : "Center";
        if (spot.accepted)
            snprintf(section.text[5 + i], 64, "%s   %.1f um   %.1f%%", field, 1000 * spot.rms_mm,
                     100. * spot.accepted / (LENS_BENCH_GRID * LENS_BENCH_GRID));
        else
            snprintf(section.text[5 + i], 64, "%s   Blocked", field);
    }
    for (int i = 0; i < 5; i++)
        scene_editor_shared_label_at(
            r, i == 2 ? "546 nm   RMS / rays passed" : section.text[i < 2 ? 3 + i : 2 + i], x, y + 16 * i,
            i == 2 ? (SDL_Color){114, 207, 245, 255} : ink, 11);
}

static void section_draw(SDL_Renderer *r, int x, int y, int height) {
    RuntimeSpectralCameraLens l = section_copy(live.wanted);
    SpectralPrescription *p = &l.definition;
    int i = section.element;
    SolarFace *s = p->faces + 2 * i + section.back;
    if (!section.diagram_ready) {
        section.diagram_valid = RuntimeSpectralLensDiagram(&l, section.edge, &section.diagram);
        section.diagram_ready = true;
    }
    int h = fmax(66, fmin(210, height - 166));
    if (section.build) h = fmax(55, fmin(210, height - 218));
    live_button(r, SECTION_DONE, x, y, 62, "< Live", false);
    live_button(r, SECTION_BUILD, x + 66, y, 64, section.build ? "Edit" : "Build", section.build);
    live_button(r, SECTION_RESET, x + 134, y, 62, "Reset", false);
    section_diagram(r, (SDL_Rect){x, y + 27, 196, h - 18}, p, l.aperture_diameter_m * 1000);
    y += 31 + h;
    snprintf(section.text[2], 64, "%s   %.4g m / %.4g mm",
             live.wanted.model == SPECTRAL_ORIGINAL    ? "Original"
             : live.wanted.model == SPECTRAL_SOLAR_III ? "Solar III"
                                                         : "Custom",
             l.focus_distance_m, l.aperture_diameter_m * 1000);
    scene_editor_shared_label_at(r, section.text[2], x + 4, y - 24, (SDL_Color){196, 216, 236, 255}, 11);
    snprintf(section.text[0], 64, "Element %d / %d", i + 1, p->count);
    if (section.build) {
        builder_draw(r, x, y, p);
        return;
    }
    live_button(r, SECTION_ELEMENT, x, y, 113, section.text[0], false);
    live_button(r, SECTION_FACE, x + 117, y, 79, section.back ? "Back" : "Front", true);
    const char *names[] = {"Glass IOR", "Dispersion",   i ? "Air gap" : "Stop gap",
                           "Thickness", "Clear radius", s->sphere ? "Sphere radius" : "Sag A",
                           "Sag B",     "Sag C"};
    live_button(r, SECTION_PREV, x, y + 27, 31, "<", false);
    live_button(r, SECTION_FIELD, x + 35, y + 27, 126, names[section.field], false);
    live_button(r, SECTION_NEXT, x + 165, y + 27, 31, ">", false);
    live_button(r, SECTION_MINUS, x, y + 54, 31, "-", false);
    live_button(r, SECTION_PLUS, x + 165, y + 54, 31, "+", false);
    SDL_Rect bar = {x + 35, y + 54, 126, 23};
    live.controls[SECTION_VALUE] = bar;
    SDL_SetRenderDrawColor(r, 37, 62, 81, 255);
    SDL_RenderFillRect(r, &bar);
    snprintf(section.text[1], 64, "%.6g%s", section_value(p, i, section.back, section.field),
             section.field >= AXIAL_GAP ? " mm" : "");
    SDL_Color ink = {224, 231, 239, 255};
    scene_editor_shared_label_at(r, section.text[1], bar.x + 13, bar.y + 4, ink, 12);
    const char *paths[] = {"Rays", "Film", "Glass"};
    const char *bands[] = {"RGB", "450", "546", "650"};
    live_button(r, SECTION_PATHS, x, y + 81, 60, paths[section.paths], false);
    live_button(r, SECTION_FIELD_ANGLE, x + 64, y + 81, 70, section.edge ? "24.7 deg" : "Center",
                section.edge);
    live_button(r, SECTION_BAND, x + 138, y + 81, 58, bands[section.band], false);
    if (height >= 380)
        scene_editor_shared_label_at(r, "Drag glass or value to edit", x, y + 108, ink, 11);
    scene_editor_shared_label_at(r, live.note, x, y + (height >= 380 ? 124 : 106),
                                 (SDL_Color){255, 202, 102, 255}, 11);
}

static void section_event(int id, int x, int y, SceneEditorRenderOptions *draft) {
    RuntimeSpectralCameraLens lens = section_copy(live.wanted);
    const SpectralPrescription *p = &lens.definition;
    live.note[0] = 0;
    if (id >= SECTION_BUILD) {
        builder_event(id, lens, draft);
        return;
    }
    switch (id) {
    case SECTION_MTF:
        section.mtf = !section.mtf;
        section.show_coverage = section.stats = false;
        return;
    case SECTION_MAP: {
        SDL_Rect b = live.controls[SECTION_MAP];
        section.col = lround((x - b.x) * (2. * LENS_FIELD_HALF) / (b.w - 1)) - LENS_FIELD_HALF;
        section.row = lround((y - b.y) * (2. * LENS_FIELD_HALF) / (b.h - 1)) - LENS_FIELD_HALF;
        section.plotted = false;
        return;
    }
    case SECTION_LOCATION:
        if (!section.col && !section.row) section.col = LENS_FIELD_HALF;
        else if (abs(section.col) == LENS_FIELD_HALF && !section.row) section.row = -LENS_FIELD_HALF;
        else section.col = section.row = 0;
        section.plotted = false;
        return;
    case SECTION_RANGE:
        section.range = (section.range + 1) % 3;
        section.plotted = false;
        return;
    case SECTION_CHANNEL:
        section.channel = (LensChannel)((section.channel + 1) % LENS_CHANNELS);
        section.mapped = section.plotted = false;
        return;
    case SECTION_FOCUS_NM: {
        double current = SpectralFocusNm(p);
        lens.definition.focus_nm = current == 546 ? 450 : current == 450 ? 650 : 0;
        SpectralLensBench b;
        if (!RuntimeSpectralLensMeasure(&lens, &b) || !b.center.accepted) {
            snprintf(live.note, sizeof(live.note), "No usable rear focus");
            return;
        }
        live_change(lens, draft);
        return;
    }
    case SECTION_STOP:
        lens.aperture_diameter_m = lens.aperture_diameter_m > .014 ? .014 :
                                   lens.aperture_diameter_m > .008 ? .008 :
                                   lens.aperture_diameter_m > .004 ? .004 : .028;
        live_change(lens, draft);
        return;
    case SECTION_COVERAGE:
        section.mtf = false;
        section.show_coverage = !section.show_coverage;
        section.stats = false;
        return;
    case SECTION_STATS:
        section.mtf = false;
        section.show_coverage = false;
        section.stats = !section.stats;
        return;
    case SECTION_PATHS:
        section.paths = (section.paths + 1) % 3;
        return;
    case SECTION_FIELD_ANGLE:
        section.edge = !section.edge;
        section.diagram_ready = false;
        return;
    case SECTION_BAND:
        section.band = (section.band + 1) % 4;
        return;
    case SECTION_OPEN:
        section.channel = LENS_GREEN;
        section.colored = section.mtf = section.mapped = section.plotted = false;
        section.col = LENS_FIELD_HALF;
        section.row = -LENS_FIELD_HALF;
        section.range = 0;
        section.stats = section.edge = section.diagram_ready = false;
        section.paths = section.band = 0;
        section.show_coverage = section.scanned = false;
        section.build = false;
        section.open = true;
        section.entry = live.wanted;
        section.element = section.back = 0;
        section.field = GLASS_INDEX;
        section.measured = false;
        return;
    case SECTION_DONE:
        section.open = false;
        return;
    case SECTION_RESET:
        section.element = section.back = 0;
        if (section.field >= FACE_B) section.field = FACE_CURVE;
        live_change(section.entry, draft);
        return;
    case SECTION_ELEMENT:
        section.element = (section.element + 1) % p->count;
        break;
    case SECTION_FACE:
        section.back = !section.back;
        break;
    case SECTION_GRAPH:
        for (int j = 0; j < p->count; j++)
            if (abs(section.centers[j] - x) < abs(section.centers[section.element] - x))
                section.element = j;
        if (section.build) return;
        section.field = section.element ? AXIAL_GAP : AXIAL_THICKNESS;
        /* fall through */
    case SECTION_VALUE:
        section.drag_scale = section.scale;
        section.origin_x = x;
        live.drag = id;
        section.start = lens;
        return;
    case SECTION_MINUS:
    case SECTION_PLUS:
        section.start = lens;
        section_adjust(id == SECTION_PLUS ? 1 : -1, draft);
        return;
    default: {
        int count = p->faces[2 * section.element + section.back].sphere ? FACE_B : SECTION_FIELDS;
        section.field = (section.field + count + (id == SECTION_PREV ? -1 : 1)) % count;
        return;
    }
    }
    if (section.field >= FACE_B && p->faces[2 * section.element + section.back].sphere)
        section.field = FACE_CURVE;
}
