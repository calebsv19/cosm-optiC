#ifndef RENDER_RUNTIME_SPECTRAL_SURFACE_PATH_H
#define RENDER_RUNTIME_SPECTRAL_SURFACE_PATH_H
#include "render/runtime_spectral_film.h"
#include "render/runtime_native_3d_tile_scheduler.h"
#include <stdio.h>

typedef struct RuntimeSpectralSurfacePath RuntimeSpectralSurfacePath;
void RuntimeSpectralSurfacePath_SetWorkerBudget(RuntimeSpectralSurfacePath *, int height, const RuntimeNative3DResourceBudget *);
bool RuntimeSpectralSurfacePath_ConfigureOutput(RuntimeSpectralSurfacePath *,const char *,bool);
/* Optional row-major consumer of the unexposed per-pixel transport mean. */
typedef bool (*RuntimeSpectralPixelConsumer)(const RuntimeSpectralPathProbe *, void *);
void RuntimeSpectralSurfacePath_SetPixelConsumer(RuntimeSpectralSurfacePath *,
                                                RuntimeSpectralPixelConsumer, void *);
bool RuntimeSpectralThermalVolume_ProjectCell(const RuntimeSpectralReactingOptics *,
    const double fields[4], bool solid, RuntimeSpectralThermalCell *);
void RuntimeSpectralThermalVolume_CountCell(RuntimeSpectralThermalVolume *,
    const double fields[4], const RuntimeSpectralThermalCell *);
bool RuntimeSpectralThermalVolume_ReadAsset(const RuntimeSpectralThermalVolume *,
    RuntimeSpectralThermalVolume *counts, RuntimeSpectralThermalCell *cells);
void RuntimeSpectralSurfacePath_Defaults(RuntimeSpectralPencil *);
RuntimeSpectralSurfacePath *RuntimeSpectralSurfacePath_Create(const RuntimeSpectralPencil *,
    const RuntimeScene3D *, int, int, char *, size_t);
void RuntimeSpectralSurfacePath_Free(RuntimeSpectralSurfacePath *);
void RuntimeSpectralSurfacePath_GetMetadata(const RuntimeSpectralSurfacePath *, const RuntimeScene3D *,
    RuntimeSpectralReadout *);
bool RuntimeSpectralSurfacePath_SurfaceMapKey(const RuntimeSpectralSurfacePath *, unsigned seed, char key[65]);
bool RuntimeSpectralSurfacePath_AddCameraLensJSON(struct json_object *,
    const RuntimeSpectralSurfacePathConfig *);
struct json_object *RuntimeSpectralSurfacePath_GlassReadoutJSON(const RuntimeSpectralPencil *,
    const RuntimeSpectralReadout *);
bool RuntimeSpectralSurfacePath_Region(RuntimeSpectralSurfacePath *,
    const RuntimeNative3DPreparedFrame *, int, int, int, int, uint8_t *, float *, int,
    RuntimeSpectralReadout *, const RuntimeNative3DTileSchedulerCancelToken *, char *, size_t);
bool RuntimeSpectralSurfacePath_Render(RuntimeSpectralSurfacePath *,
    const RuntimeNative3DPreparedFrame *, uint8_t *, RuntimeSpectralReadout *,
    const RuntimeNative3DTileSchedulerCancelToken *, RuntimeNative3DTileSchedulerProgressCallback,
    void *, char *, size_t);
bool RuntimeSpectralSurfacePath_Run(const RuntimeSpectralPencil *,
    const RuntimeNative3DPreparedFrame *, uint8_t *, RuntimeSpectralReadout *, char *, size_t);
void RuntimeSpectralSurfacePath_Write(FILE *, const RuntimeSpectralPencil *,
                                     const RuntimeSpectralReadout *);
#endif
