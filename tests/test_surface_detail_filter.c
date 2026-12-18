/* Standalone CPU qualification of the renderer adapter with the real mip sampler. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "core_authored_surface_sampling.h"
#include "../src/render/materials/runtime_surface_detail.inc"

int main(void) {
    float texels[4*64*32]={0};
    for(int y=0;y<32;y++)for(int x=0;x<64;x++)
        texels[4*(64*y+x)]=(y%8<4 ? .8f : .2f);
    detail_encode(texels,64,32);
    CoreAuthoredSurfacePyramid p={0};
    assert(core_authored_surface_pyramid_build(&p,64,32,4,texels));
    double uv[]={.53,9.5/32.},dx[]={8./64.,0},dy[]={0,1./32.};
    double old[4],now[4],rot[4],lod;
    assert(core_authored_surface_pyramid_sample(&p,uv,dx,dy,old,NULL));
    assert(detail_sample(&p,uv,dx,dy,now,&lod));
    assert(fabs(old[0]-.5)<1e-6 && now[0]>.7 && fabs(lod-1)<1e-6);
    assert(detail_sample(&p,uv,dy,dx,rot,NULL));
    for(int k=0;k<4;k++)assert(fabs(rot[k]-now[k])<1e-8);
    printf("cross-grain gain %.6f -> %.6f\n",old[0],now[0]);
    dy[1]=8./32.;
    assert(detail_sample(&p,uv,dx,dy,now,&lod));
    assert(core_authored_surface_pyramid_sample(&p,uv,dx,dy,old,NULL));
    assert(!memcmp(now,old,sizeof(old)));
    double var=detail_variance(now,lod,.5,.5);
    assert(var>0 && var<.12 && detail_variance(now,0,1,1)==0);
    assert(detail_variance(now,lod,100,100)<=.12);
    printf("slope variance %.9f; fully resolved and isotropic checks passed\n",var);
    for(int i=0;i<4;++i)now[i]=0;
    dy[1]=.5/32.;
    double maximum=0;
    for(int i=0;i<=8000;++i) {
        dx[0]=(.5+i*.001)/64.;
        assert(detail_sample(&p,uv,dx,dy,rot,&lod));
        if(i)maximum=fmax(maximum,fabs(rot[0]-now[0]));
        memcpy(now,rot,sizeof(now));
    }
    printf("8001 footprints, maximum adjacent change %.9g\n",maximum);
    assert(maximum<.001);
    core_authored_surface_pyramid_free(&p);
}
