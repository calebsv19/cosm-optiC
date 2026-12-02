#ifndef RUNTIME_SPECTRAL_SHUTTER_FILM_H
#define RUNTIME_SPECTRAL_SHUTTER_FILM_H

#include "render/runtime_spectral_surface_path.h"

typedef struct RuntimeSpectralShutterFilm RuntimeSpectralShutterFilm;

RuntimeSpectralShutterFilm *RuntimeSpectralShutterFilm_Create(int width, int height);
void RuntimeSpectralShutterFilm_Free(RuntimeSpectralShutterFilm *film);
void RuntimeSpectralShutterFilm_BeginSample(RuntimeSpectralShutterFilm *film, double weight);
bool RuntimeSpectralShutterFilm_Accumulate(const RuntimeSpectralPathProbe *pixel, void *context);
bool RuntimeSpectralShutterFilm_SampleComplete(const RuntimeSpectralShutterFilm *film);
bool RuntimeSpectralShutterFilm_Write(const RuntimeSpectralShutterFilm *film,
                                    const char *linear_path, const char *image_path,
                                    double exposure, bool soft_display);

#endif
