#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include <stdbool.h>
#include <limits.h>
#include <json-c/json.h>
#include "path/path_system.h"  // Ensure Bézier path handling is included
#include "camera/camera.h"
#include "camera/camera_path_3d.h"
#include "scene/object_manager.h"
#include "material/material.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define MAX_SHAPE_POINTS 256  // Supports up to 256 points for custom shapes

typedef enum {
    FORWARD_FALLOFF_MODE_QUADRATIC = 0,
    FORWARD_FALLOFF_MODE_LINEAR = 1,
    FORWARD_FALLOFF_MODE_NONE = 2
} ForwardFalloffMode;

typedef enum {
    RENDER_QUALITY_LOW = 0,
    RENDER_QUALITY_MEDIUM = 1,
    RENDER_QUALITY_HIGH = 2
} RenderQuality;

typedef enum {
    SPACE_MODE_2D = 0,
    SPACE_MODE_3D = 1
} SpaceMode;

typedef enum {
    ENVIRONMENT_LIGHT_MODE_OFF = 0,
    ENVIRONMENT_LIGHT_MODE_TOP_FILL = 1,
    ENVIRONMENT_LIGHT_MODE_AMBIENT = 2
} EnvironmentLightMode;

typedef enum {
    ENVIRONMENT_PRESET_NEUTRAL = 0,
    ENVIRONMENT_PRESET_SKY = 1,
    ENVIRONMENT_PRESET_WARM_SKY = 2
} EnvironmentPreset;

typedef enum {
    SCENE_SOURCE_CONFIG_2D = 0,
    SCENE_SOURCE_FLUID_MANIFEST = 1,
    SCENE_SOURCE_RUNTIME_SCENE = 2
} SceneSource;

typedef enum {
    VOLUME_SOURCE_NONE = 0,
    VOLUME_SOURCE_MANIFEST = 1,
    VOLUME_SOURCE_RAW_VF3D = 2,
    VOLUME_SOURCE_PACK = 3
} VolumeSourceKind;

#define RUNTIME_3D_SECONDARY_SAMPLES_MIN 4
#define RUNTIME_3D_SECONDARY_SAMPLES_MAX 64
#define RUNTIME_3D_SECONDARY_SAMPLES_STEP 4
#define RUNTIME_3D_SECONDARY_SAMPLES_DEFAULT 48

#define RUNTIME_3D_BOUNCE_DEPTH_MIN 1
#define RUNTIME_3D_BOUNCE_DEPTH_MAX 64
#define RUNTIME_3D_BOUNCE_DEPTH_DEFAULT 3

#define RUNTIME_3D_SPECULAR_DEPTH_MIN 1
#define RUNTIME_3D_SPECULAR_DEPTH_MAX 64
#define RUNTIME_3D_SPECULAR_DEPTH_DEFAULT 3

#define RUNTIME_3D_TRANSMISSION_DEPTH_MIN 1
#define RUNTIME_3D_TRANSMISSION_DEPTH_MAX 64
#define RUNTIME_3D_TRANSMISSION_DEPTH_DEFAULT 8

#define RUNTIME_3D_ROULETTE_THRESHOLD_MIN 0.0
#define RUNTIME_3D_ROULETTE_THRESHOLD_MAX 0.1
#define RUNTIME_3D_ROULETTE_THRESHOLD_DEFAULT 0.01

#define RUNTIME_3D_TRANSMISSION_SAMPLES_MIN 1
#define RUNTIME_3D_TRANSMISSION_SAMPLES_MAX 32
#define RUNTIME_3D_TRANSMISSION_SAMPLES_DEFAULT 16

#define RUNTIME_3D_TEMPORAL_FRAMES_MIN 1
#define RUNTIME_3D_TEMPORAL_FRAMES_MAX 32
#define RUNTIME_3D_TEMPORAL_FRAMES_DEFAULT 12

#define RUNTIME_3D_RENDER_SCALE_HIDPI 0
#define RUNTIME_3D_RENDER_SCALE_MIN 0
#define RUNTIME_3D_RENDER_SCALE_MAX 8
#define RUNTIME_3D_RENDER_SCALE_DEFAULT RUNTIME_3D_RENDER_SCALE_HIDPI

typedef enum {
    RUNTIME_3D_UPSCALE_MODE_OFF = 0,
    RUNTIME_3D_UPSCALE_MODE_NEAREST = 1,
    RUNTIME_3D_UPSCALE_MODE_BILINEAR = 2
} Runtime3DUpscaleMode;

#define RUNTIME_3D_UPSCALE_MODE_MIN RUNTIME_3D_UPSCALE_MODE_OFF
#define RUNTIME_3D_UPSCALE_MODE_MAX RUNTIME_3D_UPSCALE_MODE_BILINEAR
#define RUNTIME_3D_UPSCALE_MODE_DEFAULT RUNTIME_3D_UPSCALE_MODE_OFF

typedef enum {
    RAY_TRACING_MESH_IMPORT_NORMAL_MODE_NONE = 0,
    RAY_TRACING_MESH_IMPORT_NORMAL_MODE_SMOOTH = 1,
    RAY_TRACING_MESH_IMPORT_NORMAL_MODE_CREASE_AWARE = 2
} RayTracingMeshImportNormalMode;

#define RAY_TRACING_MESH_IMPORT_NORMAL_MODE_DEFAULT \
    RAY_TRACING_MESH_IMPORT_NORMAL_MODE_CREASE_AWARE
#define RAY_TRACING_MESH_IMPORT_CREASE_ANGLE_MIN 1.0
#define RAY_TRACING_MESH_IMPORT_CREASE_ANGLE_MAX 180.0
#define RAY_TRACING_MESH_IMPORT_CREASE_ANGLE_DEFAULT 60.0

#define RUNTIME_3D_CAUSTIC_MODE_MIN 0
#define RUNTIME_3D_CAUSTIC_MODE_MAX 3
#define RUNTIME_3D_CAUSTIC_MODE_DEFAULT 0
#define RUNTIME_3D_CAUSTIC_ENGINE_MIN 0
#define RUNTIME_3D_CAUSTIC_ENGINE_MAX 1
#define RUNTIME_3D_CAUSTIC_ENGINE_DEFAULT 0
#define RUNTIME_3D_CAUSTIC_SAMPLE_BUDGET_MAX 1000000
#define RUNTIME_3D_CAUSTIC_PATH_DEPTH_MAX 16
#define MENU_WORKSPACE_MODULE_DEFAULT 0
#define MENU_WORKSPACE_MODULE_MAX 2
#define MENU_PANE_SCENE_WIDTH_DEFAULT 390
#define MENU_PANE_HEALTH_WIDTH_DEFAULT 340

#define RAY_TRACING_RUNTIME_WINDOW_WIDTH_DEFAULT 1200
#define RAY_TRACING_RUNTIME_WINDOW_HEIGHT_DEFAULT 800
#define RAY_TRACING_RUNTIME_WINDOW_DIMENSION_MIN 200
#define RAY_TRACING_RUNTIME_WINDOW_WIDTH_MAX 4000
#define RAY_TRACING_RUNTIME_WINDOW_HEIGHT_MAX 2400
#define RAY_TRACING_RUNTIME_RAY_COUNT_DEFAULT 2000
#define RAY_TRACING_RUNTIME_RAY_COUNT_MIN 1
#define RAY_TRACING_RUNTIME_RAY_COUNT_MAX 10000

#define RAY_TRACING_DEFAULT_LIGHT_INTENSITY 0.4

// **Animation Config Struct**
typedef struct {
    bool interactiveMode;
    bool deepRenderMode;
    bool asyncDeepRender;
    bool bounceMode;
    bool autoMP4;
    int bounceLimit;
    int frameLimit;
    int framesForTravel;
    int startFrameIndex;
    bool resumeFromExistingFrames;
    int maxLoopCount;
    int fps;
    double frameDuration;
    char inputRoot[256];
    char meshAssetRoot[PATH_MAX];
    int meshImportNormalMode;
    double meshImportCreaseAngleDegrees;
    char outputRoot[256];
    char frameDir[256];
    char videoOutputRoot[256];
    char loopMode[64];
    int lightMode;
    int blurMode;
    bool lightDiffusionEnabled;
    int lightDiffusionRadius;
    double lightDiffusionStrength;
    bool useTiledRenderer;
    bool tilePreviewEnabled;
    int tileSize;
    double rouletteThreshold;
    int integratorMode;
    int integratorMode3D;
    bool previewMode;
    double previewDuration;
    /* Desktop session only. Never persisted or inherited by headless jobs. */
    bool reviewOpaque3D;
    int reviewNormals3D; /* 0 authored, 1 flat, 2 smooth, 3 crease */
    double reviewCrease3D;
    int spectralEV3D;
    bool spectralComponents3D;
    int spectralSamples3D;
    int spectralDepth3D;
    int pathSamplesPerPixel;
    int pathMaxDepth;
    bool pathDirectLighting;
    bool pathRussianRoulette;
    bool pathEnableMIS;
    double environmentBrightness;
    int environmentPreset;
    bool environmentBackgroundLightingAuthored;
    bool environmentBackgroundBrightnessAuto;
    double environmentBackgroundBrightness;
    double environmentBackgroundColorR;
    double environmentBackgroundColorG;
    double environmentBackgroundColorB;
    int pathSeed;
    int editorMode;
    SpaceMode spaceMode;
    int textZoomStep;
    double cacheContributionWeight;
    int bsdfModel;
    double lightIntensity;
    double forwardDecay;    // Forward falloff distance (world units)
    ForwardFalloffMode forwardFalloffMode;
    RenderQuality renderQuality;
    double cacheVarianceCutoff;   // Variance rejection threshold for irradiance cache bins
    double cacheHaloRadius;       // Multiplier for light radius to suppress GI near the emitter
    double lightDecaySoftness;    // >1.0 flattens decay, <1.0 steepens decay
    double lightRadius;           // Authored light source radius in world units (0 = auto)
    double lightHeight;           // Z-height of the light above the ground plane for Disney path/2.5D shading
    int environmentLightMode;     // Extra fill-light lane: off, top-fill, or ambient
    double topFillStrength;       // Standalone top-fill strength for the environment-light top-fill mode
    bool disneyDenoiseEnabled;    // Disney-only native 3D denoise post-pass toggle
    int bounceDepth3D;
    int specularDepth3D;
    int transmissionDepth3D;
    double rouletteThreshold3D;
    int secondaryDiffuseSamples3D;
    int transmissionSamples3D;
    int temporalFrames3D;
    int renderScale3D;
    int upscaleMode3D;
    int causticMode3D;
    int causticTransportEngine3D;
    bool causticSurfaceCacheEnabled3D;
    bool causticVolumeCacheEnabled3D;
    int causticSampleBudget3D;
    int causticMaxPathDepth3D;
    bool causticDebugSummaryEnabled3D;
    bool causticDebugExportEnabled3D;
    int menuWorkspaceModule;
    int menuPaneSceneWidth;
    int menuPaneHealthWidth;
    int runtimeWindowWidth;
    int runtimeWindowHeight;
    int runtimeRayCount;
    // Integrator mode: 0 = forward, 1 = hybrid (camera-path GI), 2 = direct light (Disney path paused).
    int cameraIntegratorMode;

    // Legacy scene source lane. This still chooses between the historical
    // 2D config, planar fluid manifest, or runtime geometry scene.
    SceneSource sceneSource;
    bool useFluidScene;
    char fluidManifest[PATH_MAX];
    char runtimeScenePath[PATH_MAX];

    // Native 3D participating-media lane. This remains separate from the
    // legacy sceneSource contract so runtime geometry and optional VF3D
    // atmosphere can coexist.
    bool volumeInteractionEnabled;
    int volumeSourceKind;
    char volumeSourcePath[PATH_MAX];
    bool volumeAffectsLighting;
    bool volumeDebugOverlayEnabled;
} AnimationConfig;


// **Scene Config Struct**
typedef struct {
    int windowWidth;
    int windowHeight;
    SceneObject sceneObjects[MAX_OBJECTS];  // Stores up to MAX_OBJECTS objects
    int objectCount;
    Path bezierPath;   // Light path
    CameraPath3D bezierPath3D; // Light path depth authoring for controlled-3D lane
    Path cameraPath;   // Camera animation path
    CameraPath3D cameraPath3D; // Camera depth authoring path for controlled-3D lane
    int rays;
    Camera camera;
    double cameraZ;
    double cameraMargin;
} SceneConfig;

// Global instances
extern AnimationConfig animSettings;
extern SceneConfig sceneSettings;

typedef struct AnimationConfigSceneSourceState {
    int source;
    bool useFluidScene;
    char fluidManifest[PATH_MAX];
    char runtimeScenePath[PATH_MAX];
    bool volumeInteractionEnabled;
    int volumeSourceKind;
    char volumeSourcePath[PATH_MAX];
} AnimationConfigSceneSourceState;

// Function prototypes
/* Checked saves atomically replace each file; SaveAll is not a multi-file transaction. */
bool SaveAllSettingsChecked(void);
bool SaveSceneConfigChecked(void);
bool SaveAnimationConfigChecked(void);
void SaveAllSettings(void);
void LoadAllSettings(void);
void SaveAnimationConfig(void);
void LoadAnimationConfig(void);
void SaveSceneConfig(void);
void LoadSceneConfig(void);
void ApplyAnimationWindowSizeOverride(void);


void LoadObjectProperties(struct json_object* obj, SceneObject* sceneObject);
void LoadSceneObjects(struct json_object* config);

int animation_config_text_zoom_step_clamp(int step);
int animation_config_text_zoom_percent_from_step(int step);
int animation_config_scale_text_point_size(const AnimationConfig* cfg,
                                           int base_point_size,
                                           int min_point_size);
int animation_config_environment_light_mode_clamp(int mode);
int animation_config_environment_preset_clamp(int preset);
int animation_config_space_mode_clamp(int mode);
int animation_config_scene_source_clamp(int source);
int animation_config_volume_source_kind_clamp(int kind);
bool animation_config_scene_source_is_fluid(int source);
void animation_config_scene_source_state_capture(const AnimationConfig* cfg,
                                                 AnimationConfigSceneSourceState* out_state);
void animation_config_scene_source_state_restore(AnimationConfig* cfg,
                                                 const AnimationConfigSceneSourceState* state);
bool animation_config_set_scene_source_selection(AnimationConfig* cfg,
                                                int source,
                                                const char* path);
bool animation_config_set_volume_source_selection(AnimationConfig* cfg,
                                                 int kind,
                                                 const char* path);
void animation_config_clear_volume_source_selection(AnimationConfig* cfg);

#endif // CONFIG_MANAGER_H
