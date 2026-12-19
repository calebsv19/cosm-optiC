/* Cached on the UI thread. All bands share one film plane and plot origin. */
static const SDL_Color lens_colors[] = {{95, 163, 255, 255}, {104, 236, 165, 255}, {255, 114, 102, 255}};
static bool show_band(int i) { return !section.band || section.band == i + 1; }

static void draw_fan(SDL_Renderer *r, int x, int cy, double scale, double stop, double limit, double radius) {
    if (!section.diagram_valid || section.paths == 2)
        return;
    for (int k = 0; k < 3; k++) {
        if (!show_band(k))
            continue;
        const SpectralLensBand *b = &section.diagram.bands[k];
        SDL_Color color = lens_colors[k];
        for (int j = 0; j < LENS_BENCH_RAYS; j++) {
            /* Interleave wavelengths when differences are subpixel at drawing scale. */
            if (!section.band && j % 3 != k)
                continue;
            const LensMeridianRay *ray = &b->rays[j];
            SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
            for (int i = 1; i < ray->count; i++) {
                LensMeridianPoint a = ray->vertices[i - 1], z = ray->vertices[i];
                if (a.z > limit)
                    break;
                if (z.z > limit) {
                    z.x = a.x + (z.x - a.x) * (limit - a.z) / (z.z - a.z);
                    z.z = limit;
                }
                if (fabs(z.x)>radius && fabs(a.x)<=radius) {
                    double boundary=copysign(radius,z.x);
                    z.z=a.z+(z.z-a.z)*(boundary-a.x)/(z.x-a.x);
                    z.x=boundary;
                }
                SDL_RenderDrawLine(r, x + lround((a.z - stop) * scale), cy - lround(a.x * scale),
                                   x + lround((z.z - stop) * scale), cy - lround(z.x * scale));
            }
            if (!ray->reached_film) {
                LensMeridianPoint a = ray->vertices[ray->count - 1];
                SDL_Rect mark = {x + lround((a.z - stop) * scale) - 2, cy - lround(a.x * scale) - 2, 4, 4};
                SDL_SetRenderDrawColor(r, 255, 173, 49, 255);
                SDL_RenderFillRect(r, &mark);
            }
        }
    }
}

static void section_spots(SDL_Renderer *r, int x, int y, int width, int size) {
    SDL_Color ink = {205, 219, 235, 255};
    if (!section.diagram_valid) {
        scene_editor_shared_label_at(r, "No real rear focus", x, y, ink, 11);
        return;
    }
    const SpectralLensBand *bands = section.diagram.bands, *ref = &bands[1];
    if (!ref->spot.accepted)
        ref = bands[0].spot.accepted ? bands : &bands[2];
    double span = .001;
    for (int k = 0; k < 3; k++) {
        const SpectralLensBand *b = &bands[k];
        for (unsigned j = 0; j < b->spot.accepted; j++)
            span =
                fmax(span, fmax(fabs(b->hits[j].x - ref->centroid_x), fabs(b->hits[j].y - ref->centroid_y)));
    }
    double unit = pow(10., floor(log10(span)));
    span = ceil(span * size / (size - 6) / unit * 2) * unit / 2;
    int cx = x + size / 2, cy = y + size / 2;
    SDL_Rect box = {x, y, size, size};
    SDL_SetRenderDrawColor(r, 9, 14, 22, 255);
    SDL_RenderFillRect(r, &box);
    SDL_SetRenderDrawColor(r, 54, 70, 88, 255);
    SDL_RenderDrawLine(r, x, cy, x + size - 1, cy);
    SDL_RenderDrawLine(r, cx, y, cx, y + size - 1);
    double scale = (size / 2) / span;
    int tx = x + size + 6;
    scene_editor_shared_label_at(r, "nm   RMS (um)", tx, y, ink, 11);
    for (int k = 0; k < 3; k++) {
        const SpectralLensBand *b = &bands[k];
        SDL_Color color = lens_colors[k];
        if (show_band(k)) {
            SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
            /* Use a fixed subsample for display. Statistics use the full grid. */
            for (unsigned j = 0; j < b->spot.accepted; j += 4) {
                int px = cx + lround((b->hits[j].x - ref->centroid_x) * scale);
                int py = cy - lround((b->hits[j].y - ref->centroid_y) * scale);
                SDL_Rect dot = {px, py, 2, 2};
                SDL_RenderFillRect(r, &dot);
            }
        } else
            color = (SDL_Color){124, 138, 154, 255};
        if (b->spot.accepted)
            snprintf(section.legend[k], 64, "%.0f   %.1f", b->nm, b->spot.rms_mm * 1000);
        else
            snprintf(section.legend[k], 64, "%.0f   blocked", b->nm);
        scene_editor_shared_label_at(r, section.legend[k], tx, y + 16 * (k + 1), color, 11);
    }
    snprintf(section.legend[3], 64, "%.4g mm wide", 2 * span);
    scene_editor_shared_label_at(r, section.legend[3], tx, y + 66, ink, 11);
    if (width >= 400)
        section_metrics(r, tx + 109, y);
}
