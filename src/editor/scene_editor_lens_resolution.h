/* RMS and lateral maps use fixed log scales. Axial spread has a large
 * common offset, so its legend spans the measured range in micrometers. */
static SDL_Color resolution_color(double value) {
    double t = fmin(1, fmax(0, value));
    const SDL_Color stops[] = {
        {39, 104, 204, 255}, {50, 211, 193, 255}, {252, 193, 74, 255}, {181, 45, 65, 255}};
    int i = t == 1 ? 2 : (int)(3 * t);
    double a = 3 * t - i;
    SDL_Color l = stops[i], h = stops[i + 1];
    return (SDL_Color){l.r + (h.r - l.r) * a, l.g + (h.g - l.g) * a, l.b + (h.b - l.b) * a, 255};
}
static void axial_range(double *lo, double *hi) {
    *lo = INFINITY;
    *hi = 0;
    for (int j = 0; j <= LENS_FIELD_HALF; j++)
        for (int i = 0; i <= LENS_FIELD_HALF; i++) {
            SpectralLensSpot s = section.map.spots[j][i];
            if (s.accepted) {
                *lo = fmin(*lo, floor(1000 * s.rms_mm));
                *hi = fmax(*hi, ceil(1000 * s.rms_mm));
            }
        }
    if (!isfinite(*lo))
        *lo = 0;
    *hi = fmax(*hi, *lo + 1);
}
static void resolution_map(SDL_Renderer *r, SDL_Rect b, double lo, double hi) {
    const SpectralPrescription *p = &live.wanted.definition;
    const int n = LENS_FIELD_HALF;
    double scale = fmin((b.w - 2.) / p->sensor_width_mm, (b.h - 2.) / p->sensor_height_mm);
    int w = fmax(2, lround(p->sensor_width_mm * scale)), h = fmax(2, lround(p->sensor_height_mm * scale));
    int x = b.x + (b.w - w) / 2, y = b.y + (b.h - h) / 2;
    live.controls[SECTION_MAP] = (SDL_Rect){x, y, w + 1, h + 1};
    SDL_SetRenderDrawColor(r, 10, 17, 24, 255);
    SDL_RenderFillRect(r, &b);
    for (int j = 0; j <= 2 * n; j++)
        for (int i = 0; i <= 2 * n; i++) {
            SpectralLensSpot s = section.map.spots[abs(j - n)][abs(i - n)];
            double um = 1000 * s.rms_mm;
            double fraction = section.channel == LENS_AXIAL
                           ? (um - lo) / (hi - lo)
                           : log10(fmax(1, um / (section.channel == LENS_LATERAL ? .5 : 5))) / 3;
            SDL_Color c = s.accepted ? resolution_color(fraction) : (SDL_Color){53, 54, 61, 255};
            int l = i ? ((2 * i - 1) * w) / (4 * n) : 0, t = j ? ((2 * j - 1) * h) / (4 * n) : 0;
            int right = i == 2 * n ? w + 1 : ((2 * i + 1) * w) / (4 * n),
                bottom = j == 2 * n ? h + 1 : ((2 * j + 1) * h) / (4 * n);
            SDL_Rect cell = {x + l, y + t, right - l, bottom - t};
            if (cell.w && cell.h) {
                SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
                SDL_RenderFillRect(r, &cell);
            }
        }
    int u = x + lround((section.col + n) * w / (2. * n)), v = y + lround((section.row + n) * h / (2. * n));
    SDL_Rect mark = {u - 3, v - 3, 7, 7}, core = {u - 2, v - 2, 5, 5};
    SDL_SetRenderDrawColor(r, 15, 20, 27, 255);
    SDL_RenderFillRect(r, &mark);
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    SDL_RenderFillRect(r, &core);
}
static void resolution_graph(SDL_Renderer *r, SDL_Rect b, SDL_Color radial, SDL_Color transverse) {
    SDL_SetRenderDrawColor(r, 10, 17, 24, 255);
    SDL_RenderFillRect(r, &b);
    SDL_SetRenderDrawColor(r, 58, 76, 93, 255);
    for (int j = 0; j <= 4; j++) {
        int x = b.x + j * (b.w - 1) / 4, y = b.y + j * (b.h - 1) / 4;
        SDL_RenderDrawLine(r, b.x, y, b.x + b.w - 1, y);
        SDL_RenderDrawLine(r, x, b.y, x, b.y + b.h - 1);
    }
    if (!section.curve_valid)
        return;
    for (int k = 0; k < 2; k++) {
        const double *m = k ? section.curve.transverse : section.curve.radial;
        SDL_Color c = k ? transverse : radial;
        SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
        int x = b.x, y = b.y;
        for (int i = 1; i <= LENS_MTF_BINS; i++) {
            int u = b.x + i * (b.w - 1) / LENS_MTF_BINS, v = b.y + lround((1 - m[i]) * (b.h - 1));
            if (!k || i % 6 < 4)
                SDL_RenderDrawLine(r, x, y, u, v);
            x = u;
            y = v;
        }
    }
}
static void section_resolution(SDL_Renderer *r, int x, int y, int w, bool compact) {
    SDL_Color ink = {209, 226, 239, 255}, blue = {91, 206, 249, 255}, gold = {255, 194, 95, 255};
    if (!live.wanted.definition.sensor_width_mm || live.drag) {
        scene_editor_shared_label_at(r, live.drag ? "Release to measure" : "Choose Build > Sensor", x, y + 12,
                                     ink, 12);
        return;
    }
    if (!section.mapped) {
        if (section.channel == LENS_GREEN && !section.colored)
            section.map_valid = RuntimeSpectralSharpnessMap(&live.wanted, &section.map);
        else {
            if (!section.colored)
                section.colored = RuntimeSpectralColorMaps(&live.wanted, &section.colors);
            section.map_valid = section.colored;
            if (section.colored)
                section.map = section.colors.maps[section.channel];
        }
        section.mapped = true;
    }
    if (!section.map_valid) {
        scene_editor_shared_label_at(r, "No center transmission", x, y + 12, ink, 12);
        return;
    }
    int i = abs(section.col), j = abs(section.row);
    int limit = (int[]){20, 50, 5}[section.range];
    if (!section.plotted) {
        section.curve_valid =
            RuntimeSpectralColorMTF(&live.wanted, i, j, limit, section.channel, &section.curve);
        section.plotted = true;
    }
    int mw = compact ? w : w * 45 / 100, gw = compact ? w : w - mw - 15, gx = compact ? x : x + mw + 15,
        gy = compact ? y + 94 : y;
    char (*s)[64] = section.res_text;
    SpectralLensSpot spot = section.map.spots[j][i];
    static const char *const channels[] = {"546 nm", "Poly", "Lateral", "Axial", "450 nm", "650 nm"};
    bool ca = section.channel == LENS_LATERAL || section.channel == LENS_AXIAL;
    snprintf(s[0], 64, "%s   %s %.2f um", channels[section.channel], ca ? "CA" : "RMS", 1000 * spot.rms_mm);
    scene_editor_shared_label_at(r, spot.accepted ? s[0] : "No valid field", x, y, ink, 11);
    int mh = compact ? 55 : 105;
    double lo = 0, hi = 1;
    if (section.channel == LENS_AXIAL)
        axial_range(&lo, &hi);
    resolution_map(r, (SDL_Rect){x, y + 17, compact ? mw - 77 : mw, mh}, lo, hi);
    if (section.channel == LENS_AXIAL) {
        snprintf(s[8], 64, "%.5g um", lo);
        snprintf(s[9], 64, "%.5g um", hi);
        scene_editor_shared_label_at(r, s[8], x, y + mh + 20, blue, 11);
        scene_editor_shared_label_at(r, "Auto", x + mw / 2 - 16, y + mh + 20, ink, 11);
        scene_editor_shared_label_at(r, s[9], x + mw - 55, y + mh + 20, (SDL_Color){255, 120, 113, 255}, 11);
    } else
        for (int k = 0; k < 4; k++) {
            const char *label = section.channel == LENS_LATERAL
                                    ? ((const char *[]){".5", "5", "50", "500 um"})[k]
                                    : ((const char *[]){"5", "50", "500", "5k um"})[k];
            scene_editor_shared_label_at(r, label, x + mw * k / 4, y + mh + 20, resolution_color(k / 3.), 11);
        }
    int gh = compact ? 51 : 105;
    resolution_graph(r, (SDL_Rect){gx, gy + 17, gw, gh}, blue, gold);
    snprintf(s[1], 64, "%s MTF   0 - %d lp/mm", ca ? "Poly" : channels[section.channel], limit);
    scene_editor_shared_label_at(r, s[1], gx, gy, ink, 11);
    if (section.curve_valid) {
        snprintf(s[2], 64, "Rad %.0f%%", 100 * section.curve.radial[50]);
        snprintf(s[3], 64, "Tan %.0f%%", 100 * section.curve.transverse[50]);
        snprintf(s[4], 64, "@ %g", limit * .5);
        scene_editor_shared_label_at(r, s[2], gx, gy + gh + 20, blue, 11);
        scene_editor_shared_label_at(r, s[3], gx + gw * 37 / 100, gy + gh + 20, gold, 11);
        scene_editor_shared_label_at(r, s[4], gx + gw * 76 / 100, gy + gh + 20, ink, 11);
    } else
        scene_editor_shared_label_at(r, "No valid point spread", gx, gy + gh + 20, ink, 11);
    int by = gy + gh + 40;
    snprintf(s[5], 64, "%.3g mm", 1000 * live.wanted.aperture_diameter_m);
    const char *field = !i && !j ? "Center" : i == 8 && j == 8 ? "Corner" : i == 8 && !j ? "Side" : "Point";
    snprintf(s[6], 64, "Focus %.5g nm", SpectralFocusNm(&live.wanted.definition));
    snprintf(s[7], 64, "%s >", channels[section.channel]);
    int split = compact ? 76 : w / 2;
    live_button(r, SECTION_CHANNEL, x, by + 27, split - 2, s[7], section.channel != LENS_GREEN);
    live_button(r, SECTION_FOCUS_NM, x + split + 2, by + 27, w - split - 2, s[6],
                live.wanted.definition.focus_nm != 0);
    live_button(r, SECTION_LOCATION, x, by, w / 3 - 2, field, false);
    live_button(r, SECTION_RANGE, x + w / 3 + 1, by, w / 3 - 2, "Range", false);
    live_button(r, SECTION_STOP, x + 2 * w / 3 + 2, by, w / 3 - 2, s[5], false);
}
