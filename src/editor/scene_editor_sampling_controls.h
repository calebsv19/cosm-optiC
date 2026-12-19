#pragma once
typedef struct SamplingControl {
    const char *group,*key,*label;
    double min,max;
} SamplingControl;
static const SamplingControl sampling_controls[]={
    {"interior_v1","interior_red","Cut red (linear)",0,1},
    {"interior_v1","interior_green","Cut green (linear)",0,1},
    {"interior_v1","interior_blue","Cut blue (linear)",0,1},
    {"interior_v1","interior_roughness","Cut roughness",.02,1},
    {"exposure_stock_v1","exposure_depth_mm","Exposure cut (mm)",.001,4},
    {"camera_detail_v1","importance","Detail priority",.1,10},
    {"camera_detail_v1","near_m","Full detail (m)",.000001,1e6},
    {"camera_detail_v1","far_m","Base detail (m)",.000001,1e6},
    {"camera_detail_v1","reach_m","Surface reach (m)",0,1e6},
    {"finish_fibres_v2","detail_strength","Inherited optics / detail",0,1},
    {"finish_fibres_v1","pitch_m","Grain pitch (m)",.00005,.05},
    {"finish_fibres_v1","stretch","Grain stretch",1,100},
    {"finish_fibres_v1","slope","Fine relief",0,.5},
    {"finish_fibres_v1","contrast","Pigment variation",0,.6},
    {"finish_fibres_v1","gloss","Finish gloss",0,1},
    {"finish_fibres_v1","f0","Legacy finish F0",.01,.12},
    {"finish_fibres_v1","seal","Seal coverage",0,1},
    {"finish_fibres_v1","checks","Timber checks",0,1},
    {"finish_fibres_v1","density","Feature density",0,1},
    {"uv_rect","u_min","Finish U min",0,1},
    {"uv_rect","v_min","Finish V min",0,1},
    {"uv_rect","u_max","Finish U max",0,1},
    {"uv_rect","v_max","Finish V max",0,1},
    {"coat_v1","coat_coverage","Film coverage",0,1},
    {"coat_v1","coat_roughness","Film roughness",.08,1},
    {"coat_v1","coat_f0","Film F0",.01,.12},
    {"coat_v1","coat_depth","Optical depth",0,4},
    {"finish_fibres_v1","structure_strength","Structure strength",0,2},
    {"history_v1","edge_radius_m","Edge reach (m)",.0001,1},
    {"history_v1","contact_center","Contact center",0,1},
    {"history_v1","contact_width","Contact width",.01,1},
    {"history_v1","pressure","Contact bias",0,1},
    {"history_v1","loss_mm","Edge loss (mm)",0,4},
    {"history_v1","from_x","Stroke from X (m)",-1000,1000},
    {"history_v1","from_y","Stroke from Y (m)",-1000,1000},
    {"history_v1","from_z","Stroke from Z (m)",-1000,1000},
    {"history_v1","to_x","Stroke to X (m)",-1000,1000},
    {"history_v1","to_y","Stroke to Y (m)",-1000,1000},
    {"history_v1","to_z","Stroke to Z (m)",-1000,1000},
    {"history_v1","trace_radius","Stroke radius (m)",.0001,1},
    {"history_v1","trace_load","Contact load",0,1},
    {"history_v1","moisture","Absorbed moisture",0,1},
    {"history_v1","cut_mm","Incision (mm)",0,4},
    {"history_v1","scale_m","Wear scale (m)",.002,1},
    {"history_v1","abrade","Abrade",0,1},
    {"history_v1","stain","Stain",0,1},
    {"history_v1","deposit","Deposit",0,1},
    {"history_v1","wipe","Wipe",0,1},
    {"history_v1","reseal","Reseal",0,1},
    {"history_v1","scuff","Scuff",0,1},
    {"coat_v1","coat_level","Film leveling",0,1}
};
enum { DETAIL_CONTROLS=sizeof(sampling_controls)/sizeof(sampling_controls[0]),
       RESOURCE_FIELDS=4+DETAIL_CONTROLS };

static inline int sampling_bound_index(const SamplingControl *c) {
    if(strcmp(c->group,"uv_rect")) return -1;
    return (c->key[0]=='v')+2*(!strcmp(c->key+2,"max"));
}
