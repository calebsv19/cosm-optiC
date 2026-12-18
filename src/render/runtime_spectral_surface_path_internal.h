#ifndef RUNTIME_SPECTRAL_SURFACE_PATH_INTERNAL_H
#define RUNTIME_SPECTRAL_SURFACE_PATH_INTERNAL_H
#include "render/runtime_spectral_surface_path.h"
#include "render/runtime_specular_bsdf_3d.h"
#include <math.h>
#include "render/runtime_material_payload_3d.h"
#include "render/runtime_opaque_response_3d.h"
#include "render/runtime_surface_views.h"

typedef struct {
    bool found;
    HitInfo3D hit;
    bool resolved;
    RuntimeMaterialPayload3D payload;
    RuntimeOpaqueResponse3D response;
} SpectralPrimary;

typedef struct {
    SpectralPrimary *primary;
    bool reuse_primary;
    uint64_t key, stream_key;
    unsigned dimension, event, sample_index, cached_pair;
    double pair[2];
    bool qmc;
} PathRandom;
PathRandom spectral_path_random_init(uint64_t pixel, unsigned seed, unsigned sample, bool qmc);
void spectral_path_random_event(PathRandom *, unsigned event);
void spectral_path_random_fork(PathRandom *, uint64_t salt);
typedef struct {
    double direct, indirect, volume, caustic, caustic_bounce, volume_caustic, replaced_source;
    double depth[SPECTRAL_PATH_DEPTHS];
    double volume_order[4];
    double nonscattered_indirect[5];
    Vec3 surface_view, screen_xyz;
    Vec3 face,peer;
    double rho,tau;
    int prim,face_tri,peer_tri;
    bool failed;
    const char *failure_object, *failure_reason;
} PathSignal;
typedef struct {
    Vec3 direction;
    double distance, pdf, weight, selection_pdf, stratum_pdf;
    bool valid, delta, thermal, ember;
    int source_index;
} SourceSample;
typedef struct {
    double rho, diffuse, specular, probability, area;
    Vec3 detail_normal;
    RuntimePrincipledBSDF3D ggx;
    bool opaque_dielectric;
} SpectralFinish;
typedef struct {
    SpectralFinish finishes[OPTIC_MAX_FINISHES];
    int finish_count;
    double film_coverage,film_depth;
    double rho, diffuse, specular, probability;
    RuntimePrincipledBSDF3D ggx;
    bool two_sided, mirror, opaque_dielectric;
    double emission, transmission, ior, interface_tint, absorption_per_m;
    bool thin_walled;
    double glass_roughness;
    Vec3 base_color;
    double height, coverage, layer_coverage, slope_u, slope_v;
    bool detail_active, limited, graph_detail, authored;
} PathMaterial;
typedef struct SpectralComponentWriter SpectralComponentWriter;
SpectralComponentWriter *spectral_components_begin(const char *, int, int);
bool spectral_components_pixel(SpectralComponentWriter *,const RuntimeSpectralPathProbe *);
bool spectral_components_finish(SpectralComponentWriter *,const char *,bool,RuntimeSpectralSurfacePathReadout *);
void spectral_components_abort(SpectralComponentWriter *);
typedef struct {
    const RuntimeTriangle3D *triangle;
    double cumulative_area;
} SpectralEmitterFace;
typedef struct {
    SpectralEmitterFace *faces;
    int face_count;
    RuntimePlane3D plane;
    int primitive;
    double area_m2, burn_area_m2;
    bool emits;
} SpectralThermalPlane;
typedef struct {
    const RuntimeSpectralGlass *glass;
    int material; /* -1 selects native hit evaluation unless this is glass. */
    bool graph_dielectric;
    double graph_f0;
} SpectralPrimitiveBinding;

struct RuntimeSpectralSurfacePath {
    void *optical_sites;
    char component_path[4096];
    int band_workers;
    bool component_overwrite;
    SpectralComponentWriter *component_writer;
    RuntimeSpectralPixelConsumer pixel_consumer;
    void *pixel_consumer_context;
    const RuntimeSpectralPencil *profile;
    const RuntimeScene3D *scene;
    RuntimeSpectralProfile *spectrum, *area_spectrum, *camera_proposal;
    const SpectralPrimitiveBinding *bindings;
    int binding_count, source_count, native_source_indices[32];
    SpectralThermalPlane thermal_planes[SPECTRAL_THERMAL_PLANES];
    int emitting_plane_count;
    bool ember_emits;
    const RuntimeSpectralThermalCell *thermal_cells;
    RuntimeSpectralThermalCell *owned_thermal_cells;
    Vec3 thermal_light_center;
    double thermal_light_radius;
    double native_normalization;
    bool native_transport;
    int glass_primitive;
    RuntimeSpectralGlass fallback;
    Vec3 guide_lo,guide_hi;
    bool volume_caustics;
    RuntimeSpectralPencil *photon_profile;
    RuntimeSpectralSurfaceMap *caustic_map;
    RuntimeSpectralMapStats caustic_stats;
};
typedef struct {
    double transmittance, radiance, collision_t;
    double absorption_per_m, scattering_per_m;
} SpectralThermalSegment;
SpectralThermalSegment spectral_thermal_segment(const RuntimeSpectralSurfacePath *,
    Ray3D, double distance, double nm, bool emission, double optical_depth);
typedef struct {
    Vec3 direction;
    double pdf, radiance;
    const char *occluder;
} SpectralThermalLight;
void spectral_thermal_prepare_light(RuntimeSpectralSurfacePath *);
SpectralThermalLight spectral_thermal_sample_light(const RuntimeSpectralSurfacePath *,
    Vec3 at, double nm, PathRandom *);
bool spectral_path_prepare_sources(RuntimeSpectralSurfacePath *, char *, size_t);
double spectral_path_thermal_pdf(const RuntimeSpectralSurfacePath *, int, Vec3, Vec3, double);
double spectral_path_thermal_radiance(const RuntimeSpectralSurfacePath *, int, Vec3, double);
int spectral_thermal_plane_index(const RuntimeSpectralSurfacePath *, int);
bool spectral_growth_prepare(SpectralThermalPlane *, const RuntimeSpectralGrowthSurface *,
                             const RuntimeSpectralSurfaceEmission *, char *, size_t);
double spectral_growth_reflectance(const RuntimeSpectralGrowthSurface *, Vec3, double, double, double *);
double spectral_ember_intersection(const RuntimeSpectralSurfacePath *, Ray3D, double);
double spectral_ember_pdf(const RuntimeSpectralSurfacePath *, Vec3, Vec3, double);
double spectral_ember_radiance(const RuntimeSpectralSurfacePath *, double);
SourceSample spectral_ember_sample(const RuntimeSpectralSurfacePath *, Vec3, double, PathRandom *);
const char *spectral_path_source_id(const RuntimeSpectralSurfacePath *, const SourceSample *);
typedef struct { double ballistic, scattered, distance, conditional_pdf; } SpectralMediumSplit;
SpectralMediumSplit spectral_medium_split(double sigma_a,double sigma_s,double length,double u);
void spectral_nonscattered_add(PathSignal *,double,int,int,bool,int,int);
void spectral_surface_pdf_audit(const RuntimeSpectralSurfacePath *,RuntimeSpectralSurfacePathReadout *,Vec3,const SourceSample *,int);
struct json_object *spectral_nonscattered_json(const RuntimeSpectralSurfacePathConfig *,const RuntimeSpectralSurfacePathReadout *);
void spectral_path_signal_accumulate(PathSignal *,const PathSignal *);
int spectral_path_max_branches(const RuntimeSpectralSurfacePathConfig *);
double spectral_path_roulette_survival(const RuntimeSpectralSurfacePathConfig *,double beta,int volume_events);
PathSignal spectral_path_trace(const RuntimeSpectralSurfacePath *,Ray3D,double,RuntimeSpectralMeasure,
    PathRandom *,RuntimeSpectralSurfacePathReadout *,RuntimeSpectralSurfacePathReadout *);
double spectral_path_random(PathRandom *);
void spectral_path_audit_sample(RuntimeSpectralSurfacePathReadout *, int limit, int sample,
    double nm, double weight, double px, double py, Vec3 color, const PathSignal *,
    unsigned long long source_hits, unsigned long long volume_events);
struct json_object *spectral_path_audit_json(const RuntimeSpectralSurfacePathConfig *,
    const RuntimeSpectralSurfacePathReadout *);
typedef struct {
    Vec3 axis, u_axis, v_axis, normal;
    double one_minus_cosine, pdf;
    double x0,x1,y0,y1,h,solid_angle,b0,b1,angle_offset;
    bool active, light_only, rectangle;
} SpectralVolumeProposal;
bool spectral_volume_rectangle_init(SpectralVolumeProposal *,const RuntimeSpectralSurfacePathConfig *,Vec3);
Vec3 spectral_volume_sample_proposal(const SpectralVolumeProposal *,double,double);
void spectral_volume_diagnostic(const RuntimeSpectralSurfacePathConfig *,RuntimeSpectralSurfacePathReadout *,Vec3,int,int,int,double);
struct json_object *spectral_volume_diagnostics_json(const RuntimeSpectralSurfacePathReadout *);
double spectral_volume_phase(double g,double cosine);
SpectralVolumeProposal spectral_volume_proposal(const RuntimeSpectralSurfacePath *,Vec3,int order);
double spectral_volume_light_pdf(const SpectralVolumeProposal *,Vec3);
double spectral_volume_direction_pdf(double,Vec3,Vec3,const SpectralVolumeProposal *);
Vec3 spectral_volume_sample_direction(double,Vec3,const SpectralVolumeProposal *,double,double,double *,double *);
SourceSample spectral_volume_sample_light(const RuntimeSpectralSurfacePath *,Vec3,const SpectralVolumeProposal *,PathRandom *);
Vec3 spectral_path_direction(Vec3, double, double);
double spectral_path_source_intersection(const RuntimeSpectralSurfacePath *, Ray3D);
double spectral_studio_gain(const RuntimeSpectralSurfacePathConfig *, Vec3);
double spectral_path_source_pdf(const RuntimeSpectralSurfacePath *, Ray3D, double);
SourceSample spectral_path_sample_source(const RuntimeSpectralSurfacePath *, Vec3, double, PathRandom *);
bool spectral_path_material(const RuntimeSpectralSurfacePath *, HitInfo3D *, double, PathMaterial *, SpectralPrimary *);
double spectral_path_material_eval(const PathMaterial *, const HitInfo3D *, Vec3, Vec3, double *);
bool spectral_path_material_sample(const PathMaterial *, const HitInfo3D *, Vec3, PathRandom *, Vec3 *, double *, double *);
RuntimeSpectralPathEvent *spectral_path_event(RuntimeSpectralSurfacePathReadout *, const char *, const char *, const char *,
    Vec3, Vec3, double, double, double, int, int);
#endif
