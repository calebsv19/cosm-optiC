#include "core_scene_placement_json.h"
#include "cJSON.h"
#include <math.h>
#include <stdbool.h>
#include <string.h>

static const cJSON *field(const cJSON *row, const char *key) {
    return cJSON_GetObjectItemCaseSensitive(row, key);
}

static bool valid_id(const char *s) {
    if (!s || !*s || strlen(s) > 63) return false;
    return strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.") == strlen(s);
}

static bool unique_fields(const cJSON *row) {
    if (!cJSON_IsObject(row)) return false;
    for (const cJSON *f = row->child; f; f = f->next)
        if (field(row, f->string) != f) return false;
    return true;
}

static bool table(const cJSON *rows, int limit) {
    if (!cJSON_IsObject(rows) || !rows->child || cJSON_GetArraySize(rows) > limit) return false;
    for (const cJSON *r = rows->child; r; r = r->next) {
        if (!valid_id(r->string) || field(rows, r->string) != r) return false;
    }
    return true;
}

static bool vector(const cJSON *v) {
    if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) != 3) return false;
    for (const cJSON *n = v->child; n; n = n->next)
        if (!cJSON_IsNumber(n) || !isfinite(n->valuedouble)) return false;
    return true;
}

static bool pose(const cJSON *row) {
    const cJSON *scale = field(row, "scale");
    return vector(field(row, "translation_m")) && vector(field(row, "rotation_deg"))
        && cJSON_IsNumber(scale) && isfinite(scale->valuedouble) && scale->valuedouble > 0;
}

static const char *text(const cJSON *row, const char *key) {
    return cJSON_GetStringValue(field(row, key));
}

const char *core_scene_placement_check(const cJSON *catalog) {
    const cJSON *defs = field(catalog, "definitions");
    const cJSON *placements = field(catalog, "placements");
    if (!unique_fields(catalog)) return "invalid catalog or duplicate field";
    if (!text(catalog, "schema") || strcmp(text(catalog, "schema"), "shared_object_v1"))
        return "unsupported object framework schema";
    if (!table(defs, 256) || !table(placements, 512)) return "invalid definition or placement table";
    for (const cJSON *def = defs->child; def; def = def->next) {
        const cJSON *parts = field(def, "parts");
        if (!unique_fields(def) || !valid_id(text(def, "revision")) || !table(parts, 256)) return "invalid definition revision or parts";
        for (const cJSON *part = parts->child; part; part = part->next) {
            if (!unique_fields(part) || !pose(part) || !valid_id(text(part, "geometry_id"))) return "invalid part pose or geometry";
            const char *kind=text(part,"representation");
            if (!kind || (strcmp(kind,"mesh") && strcmp(kind,"rooted_curves"))) return "unsupported part representation";
            if (!strcmp(kind,"rooted_curves") && !text(part,"parent")) return "missing curve carrier";
            const char *digest=text(part,"source_sha256");
            if (!digest || strlen(digest)!=64 || strspn(digest,"0123456789abcdef")!=64)
                return "invalid part source digest";
            const cJSON *current = part;
            int remaining = cJSON_GetArraySize(parts);
            while (field(current, "parent")) {
                const char *id = text(current, "parent");
                if (!valid_id(id) || !(current = field(parts, id))) return "unknown part parent";
                if (--remaining == 0) return "part hierarchy cycle";
            }
        }
    }
    /* Scene object IDs occupy one namespace, independent of placement. */
    const char *draw_ids[2048];
    size_t count = 0;
    for (const cJSON *p = placements->child; p; p = p->next) {
        const char *id = text(p, "definition");
        const cJSON *def = valid_id(id) ? field(defs, id) : NULL;
        if (!def || !text(p, "revision") || strcmp(text(p, "revision"), text(def, "revision")))
            return "unresolved definition revision";
        if (!unique_fields(p) || !pose(p)) return "invalid placement pose";
        if (field(p, "parent")) return "nested placements require a newer schema";
        const cJSON *overrides = field(p, "overrides");
        if (overrides) {
            if (!unique_fields(overrides)) return "invalid overrides";
            for (const cJSON *o = overrides->child; o; o = o->next) {
                const cJSON *tint = field(o, "tint");
                if (!field(field(def, "parts"), o->string) || !unique_fields(o) ||
                    cJSON_GetArraySize(o) != 1 || !vector(tint)) return "unsupported part override";
                for (const cJSON *n = tint->child; n; n = n->next)
                    if (n->valuedouble < 0 || n->valuedouble > 1) return "tint outside linear RGB range";
            }
        }
        const cJSON *draws = field(p, "members");
        const cJSON *parts = field(def, "parts");
        if (!table(draws, 256) || cJSON_GetArraySize(draws) != cJSON_GetArraySize(parts))
            return "incomplete placement membership";
        for (const cJSON *d = draws->child; d; d = d->next) {
            const char *draw = cJSON_GetStringValue(d);
            if (!field(parts, d->string) || !valid_id(draw)) return "invalid placement member";
            if (count == sizeof(draw_ids)/sizeof(draw_ids[0])) return "scene membership limit exceeded";
            for (size_t i = 0; i < count; ++i)
                if (!strcmp(draw_ids[i], draw)) return "duplicate scene member";
            draw_ids[count++] = draw;
        }
    }
    return NULL;
}
