#ifndef SDL_MENU_STATE_H
#define SDL_MENU_STATE_H

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdbool.h>
#include <limits.h>
#include <stddef.h>

#include "app/render_export_batch.h"
#include "platform/ray_tracing_folder_picker.h"
#include "render/runtime_caustic_settings_3d.h"
#include "ui/menu_pane_host.h"
#include "ui/menu_workspace.h"
#include "ui/menu_numeric_model.h"
#include "ui/menu_scroll.h"
#include "ui/menu_shared_controls.h"

#define SDL_MENU_MAX_MANIFEST_OPTIONS 128
#define SDL_MENU_MANIFEST_ITEM_HEIGHT 26

#define SDL_MENU_DEFAULT_BOUNCE_LIMIT 10
#define SDL_MENU_DEFAULT_FRAME_LIMIT 50
#define SDL_MENU_DEFAULT_FRAME_FOR_TRAVEL 40

#define SDL_MENU_FORWARD_FALLOFF_DISTANCE_MIN 100
#define SDL_MENU_FORWARD_FALLOFF_DISTANCE_MAX 40000

typedef struct {
    char name[128];
    char path[PATH_MAX];
    int source;
} ManifestOption;

typedef struct {
    char name[128];
    char path[PATH_MAX];
    int kind;
} VolumeSourceOption;

typedef enum {
    MENU_SCENE_LIBRARY_2D_CONFIG = 0,
    MENU_SCENE_LIBRARY_FLUID_MANIFEST = 1,
    MENU_SCENE_LIBRARY_RUNTIME_SCENE = 2
} MenuSceneLibraryLane;

typedef enum {
    MENU_VIEW_MAIN = 0,
    MENU_VIEW_SCENE_EDITOR = 1
} MenuViewMode;

typedef enum {
    MENU_RENDERER_CONTROLS_LIGHTING = 0,
    MENU_RENDERER_CONTROLS_PERFORMANCE = 1,
    MENU_RENDERER_CONTROLS_CAUSTICS = 2
} MenuRendererControlsTab;

typedef enum {
    MENU_FOLDER_PICKER_NONE = 0,
    MENU_FOLDER_PICKER_INPUT_ROOT,
    MENU_FOLDER_PICKER_MESH_ASSET_ROOT,
    MENU_FOLDER_PICKER_OUTPUT_ROOT,
    MENU_FOLDER_PICKER_FRAME_DIR,
    MENU_FOLDER_PICKER_VIDEO_ROOT
} MenuFolderPickerTarget;

typedef struct MenuRuntimeState {
    MenuSharedControls sharedControls;
    bool draggingSlider;
    int *selectedSlider;
    int selectedSliderMin;
    int selectedSliderMax;
    int sliderStartX;
    int sliderWidth;
    MenuNumericEdit numericEdit;
    bool renderInfoExpanded;
    MenuScroll scrolls[MENU_SCROLL_COUNT];
    float controlsScroll;

    char inputBuffer[10];
    bool editingBounce;
    bool editingFrame;
    bool editingStartFrame;
    bool editingInputRoot;
    bool editingMeshAssetRoot;
    bool editingOutputRoot;
    bool editingFrameDir;
    bool editingVideoOutputRoot;
    char pathInputBuffer[PATH_MAX];
    bool pathSelectAll;
    RayTracingFolderPickerRequest folderPickerRequest;
    MenuFolderPickerTarget folderPickerTarget;

    int rouletteSliderValue;
    int envSliderValue;
    int cacheWeightSliderValue;
    int lightIntensitySliderValue;
    int lightDecaySoftnessSliderValue;
    int forwardDecaySliderValue;
    int topFillStrengthSliderValue;
    int environmentBackgroundBrightnessSliderValue;
    int environmentBackgroundRedSliderValue;
    int environmentBackgroundGreenSliderValue;
    int environmentBackgroundBlueSliderValue;
    int bounceDepth3DSliderValue;
    int rouletteThreshold3DSliderValue;
    int secondaryDiffuseSamples3DSliderValue;
    int transmissionSamples3DSliderValue;
    int temporalFrames3DSliderValue;
    int renderScale3DSliderValue;
    int oldWindowWidth;
    int oldWindowHeight;

    Uint32 statusExpireMs;
    SDL_Color statusColor;
    char statusLabel[64];
    RayTracingRenderExportStatus exportBatchStatus;
    MenuViewMode activeView;
    MenuRendererControlsTab rendererControlsTab;
    int activeSceneSource;
    MenuSceneLibraryLane activeSceneLibraryLane;

    bool exportBatchPending;
    bool catalogRefreshPending;
    uint64_t catalogRevision;
    ManifestOption manifestOptions[SDL_MENU_MAX_MANIFEST_OPTIONS];
    size_t manifestOptionCount;
    bool manifestDropdownOpen;
    bool manifestLoadEnabled;
    SDL_Rect manifestPanelRect;
    SDL_Rect manifestListRect;
    char sceneFilter[96];
    bool filteringScenes, revealScene;
    SDL_Rect sceneFilterRect, sceneClearRect;
    int manifestItemHeight; /* Painted scene name + directory; volume rows remain independent. */
    SDL_Rect manifestScrollbarRect;
    bool manifestScrollbarVisible;
    float manifestThumbHeight;
    float manifestTrackHeight;
    float manifestScroll;
    float manifestMaxScroll;

    VolumeSourceOption volumeOptions[SDL_MENU_MAX_MANIFEST_OPTIONS];
    size_t volumeOptionCount;
    bool volumeDropdownOpen;
    SDL_Rect volumePanelRect;
    SDL_Rect volumeListRect;
    SDL_Rect volumeScrollbarRect;
    bool volumeScrollbarVisible;
    float volumeThumbHeight;
    float volumeTrackHeight;
    float volumeScroll;
    float volumeMaxScroll;
    bool volumeSummaryValid;
    char volumeSummaryLine1[160];
    char volumeSummaryLine2[160];
    char volumeSummaryPath[PATH_MAX];
    int volumeSummaryKind;
    bool volumeSummaryEnabled;

    SDL_Rect sliderPanelRect;
    float sliderScroll;
    float sliderMaxScroll;
    RayTracingMenuPaneHost menuPaneHost;
    MenuWorkspaceHost menuWorkspaceHost;
    RuntimeCausticSettings3D causticSettings;
} MenuRuntimeState;

void menu_state_init(MenuRuntimeState* state);
void menu_state_reset_defaults(MenuRuntimeState* state);
void menu_state_sync_from_anim(MenuRuntimeState* state);
void menu_state_apply_effective_render_recipe(const MenuRuntimeState* state);

void menu_state_manifest_clamp_scroll(MenuRuntimeState* state);
void menu_state_manifest_scroll_by(MenuRuntimeState* state, float delta);
void menu_state_volume_clamp_scroll(MenuRuntimeState* state);
void menu_state_volume_scroll_by(MenuRuntimeState* state, float delta);
float menu_state_slider_clamp_scroll(float value, float maxScroll);

bool menu_state_poll_catalog(MenuRuntimeState* state);
void menu_state_refresh_manifest_options(MenuRuntimeState* state);
void menu_state_refresh_volume_options(MenuRuntimeState* state);
void menu_state_set_load_scene_enabled(MenuRuntimeState* state, bool enabled);
void menu_state_set_volume_load_enabled(MenuRuntimeState* state, bool enabled);
void menu_state_apply_special_slider_rules(MenuRuntimeState* state, int* target);
void menu_state_reanchor_camera_after_resize(int previousWidth, int previousHeight);

void menu_state_build_manifest_label(const char *path, char *out, size_t outSize);
bool menu_state_manifest_option_visible(const MenuRuntimeState* state,
                                        const ManifestOption* option);

bool menu_state_reload_font(TTF_Font** font);

#endif
