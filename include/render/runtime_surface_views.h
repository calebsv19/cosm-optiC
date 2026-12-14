#pragma once
/* Keep the seven film component indices stable. Diagnostic views select
 * display pixels only. The spectral component file remains radiometric. */
#define OPTIC_SURFACE_COMPONENT_NAMES \
    "total", "direct", "surface_indirect", "volume", "caustic", "caustic_bounce", \
    "volume_caustic", "base_color", "roughness", "detail_coverage", "detail_height_mm", \
    "detail_slope", "geometric_normal", "smooth_normal", "shading_normal", \
    "normal_deviation", "detail_limited", "light_rejection", "specular_weight", \
    "layer_coverage", "direct_diffuse", "direct_specular"
enum {
    VIEW_BASE_COLOR = 7, VIEW_ROUGHNESS, VIEW_COVERAGE, VIEW_HEIGHT_MM,
    VIEW_SLOPE, VIEW_GEOMETRIC, VIEW_SMOOTH, VIEW_SHADING, VIEW_DEVIATION,
    VIEW_LIMITED, VIEW_REJECTION, VIEW_SPECULAR_WEIGHT, VIEW_LAYER_COVERAGE, VIEW_DIRECT_DIFFUSE, VIEW_DIRECT_SPECULAR
};
