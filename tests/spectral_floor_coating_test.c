/* Limiting cases for the recorded powder layer and the legacy floor. */
#include "render/runtime_floor_replay.h"
#include <assert.h>
#include <stdlib.h>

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
