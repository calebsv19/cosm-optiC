/* Limiting cases for the recorded powder layer and the legacy floor. */
#include "render/runtime_floor_replay.h"
#include "import/particle_powder_spectrum.h"
#include <assert.h>
#include <stdlib.h>

static void check_spectrum(RuntimeSpectralPencil *p, Vec3 right) {
    RuntimePowderSpectrum layer = {0};
    json_object *map=json_tokener_parse(
        "{\"spectrum_v1\":{\"sigma_a_per_m\":[[380,0],[580,1],[780,2]],"
        "\"sigma_s_per_m\":[[380,0],[780,0]]}}");
    assert(map && PowderSpectrumDecode(map,&layer) && layer.independent);
    assert(!PowderSpectrumDecode(map,NULL));
    /* Interpolated 0.5/m on the normal two-way absorbing path. */
    double target=.2*exp(-1.);
    assert(fabs(FloorPowderReflectanceWithSpectrum(p,&layer,right,480)-target)<1e-12);
    RuntimeSpectralVolumeConfig saved=p->volume;
    p->volume.scattering.points[0][1]=p->volume.scattering.points[1][1]=9;
    assert(FloorPowderReflectance(p,right,480)>.2);
    assert(fabs(FloorPowderReflectanceWithSpectrum(p,&layer,right,480)-target)<1e-12);
    assert(FloorPowderReflectanceWithSpectrum(p,&layer,right,380)==.2);
    json_object *pair=json_object_object_get(map,"spectrum_v1");
    json_object_object_add(pair,"sigma_a_per_m",json_tokener_parse("[[380,0],[780,0]]"));
    json_object_object_add(pair,"sigma_s_per_m",json_tokener_parse("[[380,2],[780,2]]"));
    assert(PowderSpectrumDecode(map,&layer));
    assert(fabs(FloorPowderReflectanceWithSpectrum(p,&layer,right,480)-(1-.8/1.8))<1e-12);
    assert(FloorPowderReflectanceWithSpectrum(p,&layer,(Vec3){-1,0,0},480)==.2);
    json_object_object_add(pair,"extra",json_object_new_int(1));
    assert(!PowderSpectrumDecode(map,&layer));
    json_object_object_del(pair,"extra");
    const char *bad[]={"[[380,1]]", "[[380,-1],[780,0]]", "[[380,true],[780,0]]",
                       "[[380,1],[380,0],[780,0]]", "[[381,1],[780,0]]",
                       "[[380,1],[779,0]]", "[[380,NaN],[780,0]]", "[[380,1],[780,1e13]]",
                       "[[380,0],[780,1,2]]", "[[380,1],[780,null]]"};
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);++i) {
        json_object_object_add(pair,"sigma_a_per_m",json_tokener_parse(bad[i]));
        assert(!PowderSpectrumDecode(map,&layer));
    }
    json_object *too_many=json_object_new_array();
    for (int i=0; i<=SPECTRAL_MAP_KNOTS; ++i) {
        json_object *point=json_object_new_array();
        json_object_array_add(point,json_object_new_double(380.+400.*i/SPECTRAL_MAP_KNOTS));
        json_object_array_add(point,json_object_new_double(1.));
        json_object_array_add(too_many,point);
    }
    json_object_object_add(pair,"sigma_a_per_m",too_many);
    assert(!PowderSpectrumDecode(map,&layer));
    json_object_object_del(pair,"sigma_a_per_m");
    assert(!PowderSpectrumDecode(map,&layer));
    json_object_object_add(map,"spectrum_v1",NULL);
    assert(!PowderSpectrumDecode(map,&layer));
    json_object_object_del(map,"spectrum_v1");
    assert(PowderSpectrumDecode(map,&layer) && !layer.independent);
    assert(FloorPowderReflectanceWithSpectrum(p,&layer,right,480)==FloorPowderReflectance(p,right,480));
    p->volume=saved;
    json_object_put(map);
}

int main(void) {
    RuntimeSpectralPencil p={0};
    p.floor.n=1;
    p.floor.dx=p.floor.dy=1;
    p.floor.uniform_substrate=true;
    p.floor.base_reflectance=.20;
    Vec3 left={.25,.25,0}, right={.75,.25,0}, middle={.5,.25,0};
    assert(FloorPowderReflectance(&p,left,550)==FloorReplayReflectance(&p.floor,left));
    RuntimeSpectralCoating *c=calloc(1,sizeof(*c)+4*sizeof(float));
    assert(c);
    c->side=2;
    c->reference_area_density=1;
    c->area_ratio[1]=c->area_ratio[3]=1;
    p.floor.coating=c;
    p.volume.absorption=(RuntimeSpectralCurve){.count=2,.points={{400,1},{700,1}}};
    p.volume.scattering=(RuntimeSpectralCurve){.count=2,.points={{400,0},{700,0}}};
    assert(FloorPowderReflectance(&p,left,550)==.2);
    assert(fabs(FloorPowderReflectance(&p,right,550)-.2*exp(-2))<1e-12);
    assert(fabs(FloorPowderReflectance(&p,middle,550)-.2*exp(-1))<1e-12);
    check_spectrum(&p,right);
    p.volume.scattering=(RuntimeSpectralCurve){.count=2,.points={{400,1},{700,9}}};
    c->area_ratio[1]=1000;
    assert(FloorPowderReflectance(&p,right,700)>FloorPowderReflectance(&p,right,400));
    double k=sqrt(.1);
    assert(fabs(FloorPowderReflectance(&p,right,700)-(1-k)/(1+k))<1e-12);
    p.volume.absorption.points[0][1]=p.volume.absorption.points[1][1]=0;
    assert(FloorPowderReflectance(&p,right,550)<=1);
    assert(FloorPowderReflectance(&p,right,550)>.99);
    free(c);
}
