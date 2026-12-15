#ifndef RUNTIME_STUDIO_PREVIEW_H
#define RUNTIME_STUDIO_PREVIEW_H
#include "render/runtime_native_3d_render_shading_internal.h"
Vec3 RuntimeStudioPreview_Sky(const RuntimeStudioEnvironment *env,Vec3 direction);
bool RuntimeStudioPreview_Admit(const RuntimeScene3D *scene,char *diag,size_t size);
Vec3 RuntimeStudioPreview_Shade(const RuntimeScene3D *scene,const RuntimePrimaryHit3DResult *primary,
    const RuntimeMaterialPayload3D *payload,const RuntimeNative3DSamplingContext *sampling,
    RuntimeNative3DRenderStats *stats,Vec3 local);
#endif
