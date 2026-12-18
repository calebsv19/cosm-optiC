#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "core_authored_surface_sampling.h"
#include "../src/render/materials/runtime_surface_residency.inc"

int main(void) {
    static float src[1024*512*4],copy[1024*512*4];
    for(unsigned i=0;i<1024*512*4;++i)
        src[i]=(float)((int)(i*31337u%65521)-30000)/4096.f;
    for(unsigned w=64;w<=1024;w*=2) for(unsigned h=64;h<=512;h*=2) {
        CoreAuthoredSurfacePyramid full={0};
        assert(core_authored_surface_pyramid_build(&full,w,h,4,src));
        for(unsigned skip=0;skip<=3;++skip) {
            CoreAuthoredSurfacePyramid lower={0};
            memcpy(copy,src,w*h*4*sizeof(float));
            sampling_reduce(copy,w,h,skip);
            assert(core_authored_surface_pyramid_build(&lower,w>>skip,h>>skip,4,copy));
            assert(lower.value_count+full.offsets[skip]==full.value_count);
            assert(!memcmp(lower.values,full.values+full.offsets[skip],lower.value_count*sizeof(float)));
            core_authored_surface_pyramid_free(&lower);
        }
        core_authored_surface_pyramid_free(&full);
    }
    puts("PASS 80 rectangular and square resident tails bit-exact");
}
