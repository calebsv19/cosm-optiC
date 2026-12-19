#ifndef RENDER_RUNTIME_SPECTRAL_PENCIL_H
#define RENDER_RUNTIME_SPECTRAL_PENCIL_H

#include "render/runtime_spectral_prescription.h"
#include <stdint.h>
#include "render/runtime_spectral_sampling.h"
#include "render/runtime_spectral_profile.h"
#include "render/runtime_ray_3d.h"

/* Local headless calibration instrument. Exact quadrature over discrete atoms. */
#define RUNTIME_SPECTRAL_PENCIL_MAX_LINES 16
typedef struct RuntimeSpectralCameraCache RuntimeSpectralCameraCache;
#define SPECTRAL_FLOOR_MAX_SIDE 32
typedef struct {
    int side;
    double reference_area_density; /* reference grain cross section per cubic metre */
    float area_ratio[]; /* projected grain area / floor area, row-major */
} RuntimeSpectralCoating;
typedef struct {
    int n;
    double x,y,dx,dy,radius;
    Vec3 center, ball_albedo;
    bool uniform_substrate;
    double base_reflectance;
    const RuntimeSpectralCoating *coating; /* borrowed for the prepared frame */
    float loading[SPECTRAL_FLOOR_MAX_SIDE*SPECTRAL_FLOOR_MAX_SIDE];
} RuntimeSpectralFloor;

typedef struct {
    double vacuum_nm, watts, absorption_per_m;
    uint64_t sample_id;
    int band;
    RuntimeSpectralCameraCache *camera_cache; /* Borrowed, private to this camera region. */
} RuntimeSpectralPencilLine;

enum {
    SPECTRAL_MAP_LIGHTS = 4,
    SPECTRAL_MAP_KNOTS = 32,
    SPECTRAL_MAP_BINS = 128,
    SPECTRAL_MAP_MAX_BANDS = SPECTRAL_MAP_BINS + SPECTRAL_MAP_LIGHTS * RUNTIME_SPECTRAL_PENCIL_MAX_LINES
};
typedef struct {
    Vec3 origin, direction;
    double aperture_m, angular_radius_rad;
    const char *spectrum_model; /* Static parser-owned label; NULL for tabulated and line sources. */
    int nlines, nknots;
    RuntimeSpectralLine lines[RUNTIME_SPECTRAL_PENCIL_MAX_LINES];
    RuntimeSpectralKnot knots[129]; /* generated spectrum grid, at most four resolved peaks */
} RuntimeSpectralLamp;
typedef struct {
    bool enabled;
    bool adaptive_scattered;
    double scattered_support_m; /* Optional maximum support for scattered receiver records only. */
    int scattered_neighbors;
    int samples, bins, source_count;
    unsigned seed;
    double absorption_per_m;
    int absorption_knots;
    double absorption_curve[SPECTRAL_MAP_KNOTS][2]; /* vacuum nm, inverse meters */
    char config_hash[65];
    RuntimeSpectralLamp sources[SPECTRAL_MAP_LIGHTS];
} RuntimeSpectralMapConfig;

typedef struct {
    int count;
    double points[SPECTRAL_MAP_KNOTS][2];
} RuntimeSpectralCurve;

typedef struct {
    RuntimeSpectralCurve response;
    bool quantum_efficiency;
} RuntimeSpectralSensor;

typedef enum {
    SPECTRAL_VOLUME_NONE,
    SPECTRAL_VOLUME_BOX,
    SPECTRAL_VOLUME_VF3D,
    SPECTRAL_VOLUME_WATER
} RuntimeSpectralVolumeKind;
typedef enum {
    SPECTRAL_RECONSTRUCTION_BOX,
    SPECTRAL_RECONSTRUCTION_CONTINUOUS,
    SPECTRAL_RECONSTRUCTION_ADAPTIVE,
    SPECTRAL_RECONSTRUCTION_KERNEL
} RuntimeSpectralReconstructionMode;
typedef struct {
    RuntimeSpectralVolumeKind kind;
    bool content_identity; /* Explicit authenticated shutter pins provide path-independent identity. */
    RuntimeSpectralReconstructionMode reconstruction;
    bool direct_single_scatter;
    bool single_scatter_only;
    bool disable_camera_cache; /* Reference camera traversal/source switch; false preserves exact reuse. */
    double phase_tolerance; /* Relative HG bound; zero requests exact per-ray evaluation. */
    RuntimeSpectralCurve absorption, scattering;
    double g, cell_m;
    double reconstruction_cell_m; /* Optional finer evaluation lattice; photon support stays cell_m. */
    double higher_scatter_support_m; /* Kernel mode: optional sparse higher-order bandwidth. */
    double local_refinement_step_m; /* Camera quadrature only; no change to medium/averaging. */
    Vec3 local_refinement_lo, local_refinement_hi;
    Vec3 lo, hi;
    int frame_index;
    char path[4096], profile_hash[65];
    char mie_phase_path[4096];
} RuntimeSpectralVolumeConfig;
typedef struct RuntimeSpectralVolume RuntimeSpectralVolume;
typedef struct {
    bool enabled;
    int x, y;
} RuntimeSpectralProbeConfig;
typedef struct {
    bool enabled, indirect;
    int grid;
    char panel_id[64];
    RuntimeSpectralCurve panel_reflectance;
    int sky_grid; /* Zero selects the existing point source. */
    Vec3 sky_axis;
    double sky_half_angle_deg;
    double sky_radiance[RUNTIME_SPECTRAL_PENCIL_MAX_LINES];
} RuntimeSpectralDiffuseConfig;
typedef struct {
    double radiance, deposited_watts, vacuum_nm, support_m, kernel_per_m2;
    Vec3 incident;
    int record, source;
    bool scattered;
} RuntimeSpectralDepositProbe;
typedef struct {
    double direct, indirect, sky_direct, mapped_surface, single_scatter, multiple_scatter;
    double mean_receiver_reflectance;
    RuntimeSpectralDepositProbe largest_deposit;
    double camera_throughput;
    unsigned long long candidates;
    unsigned samples, interfaces, depth_limited;
} RuntimeSpectralProbeBand;
typedef struct {
    bool valid, hit;
    int primitive, panel_accepted, panel_occluded;
    Vec3 position, xyz, signed_rgb;
    double direct_geometry, indirect_geometry, base_support_m, scattered_support_m;
    RuntimeSpectralProbeBand bands[SPECTRAL_MAP_MAX_BANDS];
} RuntimeSpectralProbeReadout;
enum { SPECTRAL_PATH_MATERIALS = 32, SPECTRAL_PATH_PROBES = 8, SPECTRAL_PATH_DEPTHS = 13 };
typedef struct {
    char object_id[64];
    RuntimeSpectralCurve reflectance;
    double roughness, brush_strength;
    Vec3 brush_axis;
    bool ggx, mirror, two_sided, opaque_dielectric;
    double dielectric_f0;
    bool mesh_receiver, ground_glass;
    double thickness_m; /* Zero denotes a single sheet. */
    /* Same wavelengths as reflectance. Linear interpolation preserves R+T <= 1. */
    double transmittance[SPECTRAL_MAP_KNOTS];
} RuntimeSpectralPathMaterial;
typedef struct {
    char name[32];
    int x, y;
} RuntimeSpectralPathProbeConfig;
typedef struct {
    char object_id[64];
    double temperature_k, emissivity;
    bool two_sided;
} RuntimeSpectralSurfaceEmission;
enum { SPECTRAL_GROWTH_GRID_SIDE = 33, SPECTRAL_THERMAL_PLANES = 2 };
typedef struct {
    int64_t time_us;
    char checkpoint_sha256[65];
} RuntimeSpectralAcceptedSource;
typedef struct {
    double fuel, burn, char_fraction, ash, temperature_k;
} RuntimeSpectralGrowthNode;
typedef struct {
    bool enabled, residue_palette;
    Vec3 warm_rgb, char_rgb, ash_rgb;
    double heating_start_k, heating_full_k;
    double fuel_reflectance_scale, char_reflectance_scale, ash_reflectance_scale;
    double ash_emission_scale;
} RuntimeSpectralGrowthMaterialResponse;
typedef struct {
    int width, height;
    bool bilinear, solid_model_temperature;
    Vec3 origin_m;
    double cell_size_m;
    RuntimeSpectralAcceptedSource source;
    RuntimeSpectralGrowthMaterialResponse material_response;
    RuntimeSpectralGrowthNode nodes[SPECTRAL_GROWTH_GRID_SIDE * SPECTRAL_GROWTH_GRID_SIDE];
} RuntimeSpectralGrowthSurface;
typedef struct {
    char id[64];
    Vec3 center_m;
    double radius_m, temperature_k, emissivity;
    RuntimeSpectralAcceptedSource source;
    bool airborne, landed, authored_temperature;
} RuntimeSpectralEmber;
enum {
    SPECTRAL_THERMAL_VOLUME_SIDE = 32,
    SPECTRAL_THERMAL_VOLUME_ASSET_SIDE = 64,
    SPECTRAL_THERMAL_VOLUME_ASSET_ROW_BYTES = 20,
    SPECTRAL_THERMAL_VOLUME_CELLS = SPECTRAL_THERMAL_VOLUME_SIDE *
        SPECTRAL_THERMAL_VOLUME_SIDE * SPECTRAL_THERMAL_VOLUME_SIDE
};
typedef struct {
    float absorption_per_m, scattering_per_m, emission_per_m, temperature_k;
    float visible_gas_w_m3_sr;
} RuntimeSpectralThermalCell;
typedef struct {
    bool enabled;
    double reaction_emission_m2_per_w, soot_mass_absorption_m2_per_kg;
    double smoke_mass_extinction_m2_per_kg, smoke_single_scatter_albedo;
    double visible_gas_fraction;
    RuntimeSpectralCurve visible_gas_spectrum; /* Normalized density per nm. */
    char visible_gas_spectrum_id[64];
    unsigned reaction_cells, hot_soot_cells, smoke_cells, visible_gas_cells;
} RuntimeSpectralReactingOptics;
typedef struct {
    char id[64];
    Vec3 lower, upper;
    int dimensions[3];
    double g;
    unsigned masked_cells, emitting_cells;
    bool scatters, interpolate_cells;
    RuntimeSpectralAcceptedSource source;
    RuntimeSpectralReactingOptics reacting_optics;
    char asset_path[4096], asset_sha256[65];
    RuntimeSpectralThermalCell cells[SPECTRAL_THERMAL_VOLUME_CELLS];
} RuntimeSpectralThermalVolume;
typedef struct {
    Vec3 origin, axis_u, axis_v, normal;
    double width, height, gain[3];
} RuntimeSubjectPanel;
typedef struct {
    bool enabled, sky;
    int caustic_passes, caustic_photons_per_pass, caustic_seed, caustic_bands;
    double caustic_absorption;
    Vec3 pupil_center, pupil_u, pupil_v; /* World-space guide and half-edges in metres. */
    bool pupil_guide, deposited_xyz, studio_sampling;
    int panel_count;
    RuntimeSubjectPanel panels[2];
    bool subject_mis, subject_bounce;
    double subject_half_slope;
    bool caustic_guided, diffuse_launch, glass_split_first, glass_split_bounded;
    bool medium_split_first, glass_split_camera_exit, fog_survival, volume_light_mis, volume_light_only, volume_rectangle_mis;
    bool native_sources, native_materials; /* Explicitly reported RGB compatibility adapters. */
    bool linear_components; /* Final jobs export unexposed float64 XYZ unless opted out. */
    int samples, max_depth, seed, material_count, probe_count, output_component;
    Vec3 origin, axis_u, axis_v, normal, sky_axis;
    double width, height, sky_angle;
    /* Distant uniform disks share the source spectrum. Mass is gain times steradians. */
    int disk_count;
    double disk_mass;
    struct { Vec3 axis; double cosine, gain, mass; } disks[8];
    int line_count, knot_count;
    RuntimeSpectralLine lines[16];
    RuntimeSpectralKnot knots[32];
    RuntimeSpectralPathMaterial materials[SPECTRAL_PATH_MATERIALS];
    int thermal_plane_count;
    RuntimeSpectralSurfaceEmission emission[SPECTRAL_THERMAL_PLANES];
    RuntimeSpectralGrowthSurface growth[SPECTRAL_THERMAL_PLANES];
    RuntimeSpectralEmber ember;
    RuntimeSpectralThermalVolume thermal_volume;
    RuntimeSpectralPathProbeConfig probes[SPECTRAL_PATH_PROBES];
    bool medium;
    Vec3 medium_lo, medium_hi;
    RuntimeSpectralCurve sigma_a, sigma_s;
    double g, caustic_cell_m;
    int lens_model;
    SpectralPrescription lens_definition;
    double lens_focus_distance_m, lens_aperture_diameter_m;
    bool lens_focus_locked; /* Explicit one-render lens override. */
    bool observer_sampling;
    bool paired_sampling, area_continuation;
    int dielectric_interface_reserve; /* Additional area-MIS glass events, zero by default. */
    char sample_grid[257]; /* 16 x 16 independent pilot allocation, row major */
    int film_worker_limit; /* per-job Desktop budget, zero preserves serial execution */
    bool camera_qmc; /* Explicit candidate; defaults remain hashed until qualified. */
    bool sample_audit_enabled;
    int sample_audit_x, sample_audit_y, sample_audit_limit;
    bool trace_enabled;
    int trace_x, trace_y, trace_sample;
} RuntimeSpectralSurfacePathConfig;
enum { SPECTRAL_PATH_TRACE_EVENTS = 128 };
typedef struct {
    char event[24], object_id[64], occluder_id[64], reason[32], component[24];
    Vec3 position, direction, normal;
    bool integrated_light, distant_source, wavelength_is_line;
    double wavelength_pdf, wavelength_weight, continuation_weight, selection_pdf, stratum_pdf;
    double wavelength_nm, beta_in, beta_out, reflectance, distance;
    double bsdf_pdf, light_pdf, mis_weight, contribution, survival;
    double bsdf_fcos, source_weight, transmittance, absorption_per_m, scattering_per_m;
    int surface_depth, volume_events;
    bool surface_sample, detail_active, detail_limited, graph_detail;
    Vec3 smooth_normal, shading_normal, base_color;
    double detail_height, detail_coverage, slope_u, slope_v, roughness;
} RuntimeSpectralPathEvent;
typedef struct {
    Vec3 direct, indirect, volume, total, caustic, caustic_bounce, volume_caustic;
    double luminance_variance, mean_nm, depth_radiance[SPECTRAL_PATH_DEPTHS];
    Vec3 nonscattered_indirect[5]; /* Disjoint subset of indirect; see diagnostics. */
    Vec3 volume_order[4]; /* Ordinary camera scattering: 1, 2, 3-4, 5+. */
} RuntimeSpectralPathProbe;
enum { SPECTRAL_SAMPLE_AUDIT_LIMIT = 16 };
typedef struct {
    int sample;
    double wavelength_nm, wavelength_weight, pixel_x, pixel_y;
    Vec3 xyz;
    double component_y[11]; /* Unaveraged sample XYZ-Y; volume subsets are not additive. */
    unsigned long long source_hits, volume_events;
} RuntimeSpectralSampleAudit;
typedef struct {
    unsigned long long attempts, angular, angular_missed, rectangle, missed, occluded, visible, source_hits;
    double nee_sum, nee_sum2, nee_max, hit_sum, hit_sum2, hit_max;
} RuntimeSpectralVolumeLightBucket;
typedef struct {
    int film_threads;
    RuntimeSpectralVolumeLightBucket volume_light[16];
    Vec3 film_nonscattered_indirect[5];
    unsigned long long surface_nee_after_multiple_scattering, surface_nee_pdf_mismatches;
    double surface_nee_pdf_relative_error_max;
    unsigned long long paths, surface_events, volume_events, absorbed, escaped, limited;
    unsigned long long surface_absorbed, medium_absorbed, backface, bsdf_rejected, roulette;
    unsigned long long event_limited, depth_limited, source_hit, dark_escape;
    Vec3 film_direct, film_indirect, film_volume, film_caustic, film_caustic_bounce, film_replaced_source;
    Vec3 film_volume_caustic;
    Vec3 film_volume_order[4];
    unsigned long long volume_order_contributions[4];
    bool components_written;
    unsigned long long components_bytes;
    char components_file[256],components_sha256[65];
    unsigned long long medium_splits, internal_interface_splits, specular_roulette_skipped;
    unsigned long long fog_roulette_events, fog_roulette_survived;
    unsigned long long glass_reflections, glass_transmissions, glass_tir, replaced_source_hits;
    unsigned long long native_emission_hits, native_emitter_connections;
    unsigned long long replaced_volume_source_hits;
    unsigned long long first_interface_splits;
    double caustic_radius_m;
    double surface_emission_area_m2[SPECTRAL_THERMAL_PLANES];
    double growth_burn_area_m2[SPECTRAL_THERMAL_PLANES];
    int thermal_sources;
    unsigned long long thermal_surface_hits;
    unsigned long long thermal_volume_segments, thermal_volume_scattering;
    unsigned long long thermal_volume_light_samples, thermal_volume_light_contributions;
    unsigned long long pixels;
    int source_count;
    struct {char id[64];int kind,radiometry;} sources[32];
    int authored_dielectric_count;
    struct {char id[64]; double f0;} authored_dielectrics[SPECTRAL_PATH_MATERIALS];
    int sample_audit_count, sample_audit_observed;
    Vec3 sample_audit_sum;
    RuntimeSpectralSampleAudit sample_audit[SPECTRAL_SAMPLE_AUDIT_LIMIT];
    int trace_count;
    bool trace_truncated;
    RuntimeSpectralPathEvent trace[SPECTRAL_PATH_TRACE_EVENTS];
    RuntimeSpectralPathProbe probes[SPECTRAL_PATH_PROBES];
} RuntimeSpectralSurfacePathReadout;
typedef struct {
    char id[64];
    double ior, absorption;
    bool bk7;
    /* Optional piecewise linear extinction at 450, 550 and 650 nm. */
    bool tinted;
    double extinction[3];
    double ior_samples[3]; /* Optional n at 450, 546 and 650 nm. */
    double reflection_reduction; /* Lossless idealized coating. Zero is bare. */
    bool sampled_ior;
} RuntimeSpectralGlass;
typedef struct {
    int glass_count;
    RuntimeSpectralGlass glasses[SPECTRAL_PATH_MATERIALS];
    RuntimeSpectralSurfacePathConfig surface_path;
    bool legacy_direct; /* Explicit opt-out; omission resolves ordinary V3 surface transport. */
    RuntimeSpectralSamplingConfig sampling;
    RuntimeSpectralDiffuseConfig diffuse;
    RuntimeSpectralProbeConfig probe;
    RuntimeSpectralVolumeConfig volume;
    RuntimeSpectralFloor floor;
    RuntimeSpectralVolume *active_volume; /* borrowed during headless preparation/render */
    RuntimeSpectralMapConfig map;
    double exterior_ior, glass_roughness;
    bool soft_display, exact_surface_observer;
    int strip_x, strip_y, strip_count;
    int pixel_grid; /* Regular subpixel quadrature. Zero selects one centered ray. */
    int fresnel_camera_samples; /* Zero preserves ballistic smooth glass. */
    RuntimeSpectralCurve reflectance;
    bool use_scene_texture;
    int sensor_count, display_sensor;
    RuntimeSpectralSensor sensors[4];
    char glass_id[64], receiver_id[64];
    Vec3 origin_m, direction;
    double constant_ior, receiver_radius_m, exposure;
    bool use_n_bk7;
    int count;
    RuntimeSpectralPencilLine lines[RUNTIME_SPECTRAL_PENCIL_MAX_LINES];
} RuntimeSpectralPencil;

static inline bool RuntimeSpectralPencil_HasElementOptics(const RuntimeSpectralPencil *p) {
    const RuntimeSpectralGlass *g=&p->glasses[0];
    return p->glass_count>1 || g->tinted || g->sampled_ior || g->reflection_reduction!=0;
}

typedef struct {
    Vec3 position, direction, receiver_rgb;
    double weight, glass_m, vacuum_nm;
    int interfaces, primitive, scatters;
    bool crossed_multiple_glasses, stop_absorbed;
    int receiver_triangle;
    int fresnel_reflections, total_internal_reflections;
    double glass_absorbed_w, medium_absorbed_w, medium_scattered_w;
    double inscattered, single_scatter;
    bool volume_absorbed, floor_ball_hit;
    bool receiver, receiver_front, depth_limited;
} RuntimeSpectralPathReadout;

typedef struct {
    double nm, width_nm, watts, center_radiance;
    double center_single, center_multiple;
    double launched_w, receiver_w, escaped_w, absorbed_w, limited_w, optical_loss_w;
    double glass_absorbed_w, medium_absorbed_w, medium_scattered_w;
    unsigned long long fresnel_reflections, total_internal_reflections;
    double first_scatter_w, higher_scatter_w, cosine_sum;
    unsigned long long collisions;
    Vec3 moment;
    unsigned count;
} RuntimeSpectralBand;
typedef struct {
    char key[65], launch_key[65];
    int band_count, launched, deposits, direct_arrivals, missed, depth_limited;
    int expanded_deposits;
    int multi_glass_deposits;
    int subject_rough;
    int subject_mirror,subject_transmitted,subject_fresnel,subject_limited;
    int mesh_deposits, mesh_edge_deposits;
    double mesh_incident_w, mesh_reflected_w, mesh_transmitted_w, mesh_absorbed_w;
    unsigned long long photon_interfaces;
    bool fresnel_transport;
    bool adaptive_scattered;
    double scattered_support_m; /* Optional maximum support for scattered receiver records only. */
    int scattered_neighbors;
    unsigned long long candidates;
    double build_ms, film_ms;
    bool reused;
    char volume_digest[65], volume_source_sha[65], volume_frame_sha[65];
    int volume_frame;
    bool direct_single_scatter, single_scatter_only;
    double volume_time, volume_dt;
    unsigned long long reconstruction_bytes, reconstruction_peak_bytes;
    unsigned long long reconstruction_nodes, reconstruction_links;
    unsigned long long reconstruction_cached_queries, reconstruction_exact_queries;
    unsigned long long reconstruction_spatial_hits, reconstruction_spatial_misses;
    int reconstruction_regions;
    unsigned long long camera_cache_hits, camera_cache_misses, camera_cache_segments, camera_cache_overflows;
    size_t camera_cache_bytes;
    RuntimeSpectralBand bands[SPECTRAL_MAP_MAX_BANDS];
} RuntimeSpectralMapStats;
typedef struct {
    RuntimeSpectralSamplingStats sampling;
    RuntimeSpectralSurfacePathReadout surface_path;
    RuntimeSpectralProbeReadout probe;
    RuntimeSpectralMapStats map;
    Vec3 center_pixel_xyz;
    Vec3 strip_xyz[512];
    double sensor_signal[4];
    RuntimeSpectralPathReadout forward[RUNTIME_SPECTRAL_PENCIL_MAX_LINES];
    RuntimeSpectralPathReadout camera[RUNTIME_SPECTRAL_PENCIL_MAX_LINES];
    double ior[RUNTIME_SPECTRAL_PENCIL_MAX_LINES];
} RuntimeSpectralReadout;
double RuntimeSpectral_PlanckRadiancePerNm(double vacuum_nm, double temperature_k);
bool RuntimeSpectralLamp_PrepareModel(RuntimeSpectralLamp *lamp, double watts, double temperature,
                                      int peaks, const double center[4], const double sigma[4],
                                      const double weight[4]);
double RuntimeSpectral_Uniform64(uint64_t id);
double RuntimeSpectralCurve_Value(const RuntimeSpectralCurve *curve, double nm);
double RuntimeSpectralBK7Index(double vacuum_nm);
double RuntimeSpectralPencil_Index(const RuntimeSpectralPencil *p, double vacuum_nm);
bool RuntimeSpectralPencil_Trace(const RuntimeScene3D *scene, const RuntimeSpectralPencil *p,
                                 const RuntimeSpectralPencilLine *line, double index, Ray3D ray,
                                 bool camera, RuntimeSpectralPathReadout *out);
#endif
