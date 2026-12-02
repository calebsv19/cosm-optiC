#include "render/runtime_spectral_shutter_film.h"

#include "app/ray_tracing_durable_io.h"
#include "render/pipeline/ray_tracing2_native3d_overlay.h"
#include "render/runtime_spectral_observer.h"
#include "runtime_spectral_surface_path_internal.h"
#include <stdlib.h>
#include <unistd.h>

typedef struct ShutterPixel {
    Vec3 direct, indirect, volume, caustic, caustic_bounce, volume_caustic;
    Vec3 volume_order[4];
} ShutterPixel;

struct RuntimeSpectralShutterFilm {
    int width, height;
    size_t count, cursor;
    double weight;
    ShutterPixel *pixels;
};

RuntimeSpectralShutterFilm *RuntimeSpectralShutterFilm_Create(int width, int height) {
    if (width <= 0 || height <= 0) return NULL;
    RuntimeSpectralShutterFilm *film = calloc(1, sizeof(*film));
    if (!film) return NULL;
    film->width = width;
    film->height = height;
    film->count = (size_t)width * height;
    film->pixels = calloc(film->count, sizeof(*film->pixels));
    if (!film->pixels) {
        free(film);
        return NULL;
    }
    return film;
}

void RuntimeSpectralShutterFilm_Free(RuntimeSpectralShutterFilm *film) {
    if (!film) return;
    free(film->pixels);
    free(film);
}

void RuntimeSpectralShutterFilm_BeginSample(RuntimeSpectralShutterFilm *film, double weight) {
    film->cursor = 0;
    film->weight = weight;
}

static bool accumulate(Vec3 *sum, Vec3 value, double weight) {
    *sum = vec3_add(*sum, vec3_scale(value, weight));
    return isfinite(sum->x) && isfinite(sum->y) && isfinite(sum->z);
}

bool RuntimeSpectralShutterFilm_Accumulate(const RuntimeSpectralPathProbe *pixel, void *context) {
    RuntimeSpectralShutterFilm *film = context;
    if (film->cursor >= film->count) return false;
    ShutterPixel *sum = &film->pixels[film->cursor++];
    const double w = film->weight;
    if (!accumulate(&sum->direct, pixel->direct, w) ||
        !accumulate(&sum->indirect, pixel->indirect, w) ||
        !accumulate(&sum->volume, pixel->volume, w) ||
        !accumulate(&sum->caustic, pixel->caustic, w) ||
        !accumulate(&sum->caustic_bounce, pixel->caustic_bounce, w) ||
        !accumulate(&sum->volume_caustic, pixel->volume_caustic, w)) return false;
    for (int i = 0; i < 4; ++i) {
        if (!accumulate(&sum->volume_order[i], pixel->volume_order[i], w)) return false;
    }
    return true;
}

bool RuntimeSpectralShutterFilm_SampleComplete(const RuntimeSpectralShutterFilm *film) {
    return film->cursor == film->count;
}

bool RuntimeSpectralShutterFilm_Write(const RuntimeSpectralShutterFilm *film,
                                    const char *linear_path, const char *image_path,
                                    double exposure, bool soft_display) {
    uint8_t *rgba = malloc(film->count * 4);
    if (!rgba) return false;
    SpectralComponentWriter *writer = spectral_components_begin(linear_path, film->width, film->height);
    if (!writer) {
        free(rgba);
        return false;
    }
    bool ok = true;
    for (size_t i = 0; i < film->count && ok; ++i) {
        const ShutterPixel *sum = &film->pixels[i];
        RuntimeSpectralPathProbe pixel = {
            .direct = sum->direct, .indirect = sum->indirect, .volume = sum->volume,
            .caustic = sum->caustic, .caustic_bounce = sum->caustic_bounce,
            .volume_caustic = sum->volume_caustic
        };
        for (int k = 0; k < 4; ++k) pixel.volume_order[k] = sum->volume_order[k];
        pixel.total = vec3_add(vec3_add(vec3_add(pixel.direct, pixel.indirect), pixel.volume),
                              vec3_add(pixel.caustic, pixel.caustic_bounce));
        ok = spectral_components_pixel(writer, &pixel);
        RuntimeSpectral_DisplayPixelWithTransform(rgba + 4*i,
            RuntimeSpectral_LinearRGB(vec3_scale(pixel.total, exposure)), soft_display);
    }
    if (ok) {
        RuntimeSpectralSurfacePathReadout report = {0};
        ok = spectral_components_finish(writer, linear_path, false, &report);
    } else {
        spectral_components_abort(writer);
    }
    if (ok) {
        char temporary[PATH_MAX] = {0};
        ok = ray_tracing_durable_prepare_external_write(image_path, temporary, sizeof(temporary)) &&
             RayTracing2Native3DOverlay_ExportFrameBMP(temporary, film->width, film->height, rgba, NULL) &&
             ray_tracing_durable_validate_bmp(temporary, film->width, film->height) &&
             ray_tracing_durable_commit_external_write(temporary, image_path);
        if (!ok && temporary[0]) unlink(temporary);
    }
    free(rgba);
    return ok;
}
