/* The sensor and illumination circle share one film-plane scale. */
static void section_coverage(SDL_Renderer *r, int x, int y, int width, int size) {
    SDL_Color ink = {207, 221, 234, 255}, blue = {100, 210, 241, 255}, amber = {255, 195, 98, 255};
    if (!live.wanted.definition.sensor_width_mm) {
        scene_editor_shared_label_at(r, "Choose Build > Sensor", x, y + 10, ink, 12);
        scene_editor_shared_label_at(r, "to measure a physical format", x, y + 29, ink, 11);
        return;
    }
    SpectralLensCoverage *c = &section.coverage;
    if (!section.scanned && live.drag) {
        scene_editor_shared_label_at(r, "Release to measure", x, y + 10, ink, 11);
        return;
    }
    if (!section.scanned) {
        section.scan_valid = RuntimeSpectralLensCoverage(&live.wanted, c);
        section.scanned = true;
    }
    if (!section.scan_valid) {
        scene_editor_shared_label_at(r, "No center transmission", x, y, amber, 11);
        return;
    }
    double diag = hypot(c->width_mm, c->height_mm);
    bool fits = diag <= c->diameter_mm && c->corner_light >= .5 && c->edge_light >= .5;
    int cx = x + size / 2, cy = y + size / 2;
    double scale = (size - 10) / fmax(diag, c->diameter_mm);
    double radius = c->diameter_mm * scale / 2;
    SDL_Rect box = {x, y, size, size};
    SDL_SetRenderDrawColor(r, 9, 16, 24, 255);
    SDL_RenderFillRect(r, &box);
    SDL_SetRenderDrawColor(r, 22, 57, 74, 255);
    for (int i = 0; i <= floor(radius); i++) {
        int w = lround(sqrt(fmax(0, radius * radius - i * i)));
        SDL_RenderDrawLine(r, cx - w, cy + i, cx + w, cy + i);
        SDL_RenderDrawLine(r, cx - w, cy - i, cx + w, cy - i);
    }
    SDL_SetRenderDrawColor(r, blue.r, blue.g, blue.b, 255);
    int px = cx + lround(radius), py = cy;
    for (int i = 1; i <= 96; i++) {
        double a = i * acos(-1.) / 48;
        int u = cx + lround(radius * cos(a)), v = cy + lround(radius * sin(a));
        if (!c->lower_bound || i % 4 < 2)
            SDL_RenderDrawLine(r, px, py, u, v);
        px = u;
        py = v;
    }
    int w = fmax(1, lround(c->width_mm * scale / 2)), h = fmax(1, lround(c->height_mm * scale / 2));
    SDL_SetRenderDrawColor(r, amber.r, amber.g, amber.b, 255);
    SDL_RenderDrawLine(r, cx - w, cy - h, cx + w, cy - h);
    SDL_RenderDrawLine(r, cx - w, cy + h, cx + w, cy + h);
    SDL_RenderDrawLine(r, cx - w, cy - h, cx - w, cy + h);
    SDL_RenderDrawLine(r, cx + w, cy - h, cx + w, cy + h);
    if (!fits) {
        SDL_SetRenderDrawColor(r, 255, 103, 91, 255);
        for (int i = -1; i <= 1; i += 2)
            for (int j = -1; j <= 1; j += 2) {
                SDL_Rect flag = {cx + i * w - 2, cy + j * h - 2, 5, 5};
                SDL_RenderFillRect(r, &flag);
            }
    }
    char (*line)[64] = section.scan_text;
    snprintf(line[0], 64, "50%% %s%.0f mm", c->lower_bound ? ">=" : "~", c->diameter_mm);
    snprintf(line[1], 64, "Diag %.1f mm", diag);
    snprintf(line[2], 64, "Corner %.1f%%", c->corner_light * 100);
    snprintf(line[3], 64, "RMS %.1f um", 1000 * c->corner.rms_mm);
    snprintf(line[4], 64, "Dist %+.2f%%", c->corner_distortion_pct);
    if (!c->corner.accepted)
        snprintf(line[3], 64, "RMS unavailable");
    if (!c->chief_valid)
        snprintf(line[4], 64, "No chief ray");
    for (int j = 0; j < 5; ++j)
        scene_editor_shared_label_at(r, line[j], x + size + 6, y + j * 16,
                                     j == 0   ? blue
                                     : j == 1 ? amber
                                              : ink,
                                     11);
    if (width < 400)
        return;
    int left = x + size + 127, span = width - size - 138;
    snprintf(line[5], 64, "546 nm   %s", fits ? "Inside 50%" : "Outside 50%");
    snprintf(line[6], 64, "Side %.1f%%   /   0 - %.0f mm", 100 * c->edge_light, c->scan_radius_mm);
    scene_editor_shared_label_at(r, line[5], left, y, fits ? blue : amber, 11);
    scene_editor_shared_label_at(r, line[6], left, y + 89, ink, 11);
    SDL_SetRenderDrawColor(r, 90, 109, 129, 255);
    SDL_RenderDrawLine(r, left, y + 54, left + span, y + 54);
    SDL_RenderDrawLine(r, left, y + 84, left + span, y + 84);
    px = left;
    py = y + 24;
    SDL_SetRenderDrawColor(r, blue.r, blue.g, blue.b, 255);
    for (int i = 1; i <= LENS_COVERAGE_STEPS; ++i) {
        int u = left + i * span / LENS_COVERAGE_STEPS, v = y + 84 - lround(60 * fmin(1.1, c->profile[i]));
        SDL_RenderDrawLine(r, px, py, u, v);
        px = u;
        py = v;
    }
    int corner = left + lround(span * diag / (2 * c->scan_radius_mm));
    SDL_SetRenderDrawColor(r, amber.r, amber.g, amber.b, 255);
    SDL_RenderDrawLine(r, corner, y + 20, corner, y + 84);
}
