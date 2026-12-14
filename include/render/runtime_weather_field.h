#ifndef OPTIC_RUNTIME_WEATHER_FIELD_H
#define OPTIC_RUNTIME_WEATHER_FIELD_H
#include <math.h>
#include <stdint.h>

/* Continuous, world-vertical deposition. The same function is usable by
 * geometry authoring. Age grows a fixed field rather than reseeding it. */
static inline double weather_smooth(double x) {
    x=fmin(1,fmax(0,x));
    return x*x*(3-2*x);
}
static inline double weather_noise(double x,double y,double z,uint32_t seed) {
    double v[3]={x,y,z},t[3];
    uint32_t cell[3];
    for(int a=0;a<3;++a) {
        double lo=floor(v[a]);
        cell[a]=(uint32_t)(int64_t)lo;
        t[a]=weather_smooth(v[a]-lo);
    }
    double result=0;
    for(unsigned i=0;i<8;++i) {
        uint32_t h=seed;
        double weight=1;
        for(unsigned a=0;a<3;++a) {
            unsigned bit=(i>>a)&1;
            weight*=bit?t[a]:1-t[a];
            h=(h^(cell[a]+bit))*16777619u;
        }
        h^=h>>16; h*=0x7feb352du; h^=h>>15; h*=0x846ca68bu; h^=h>>16;
        result+=weight*((double)h/4294967295.);
    }
    return result;
}
static inline double optic_weather(const double p[3],double scale,double streak,
                                   double age,double erosion,uint32_t seed) {
    double x=p[0]/scale,y=p[1]/scale,z=p[2]/scale;
    if (!(fabs(x)<1e16 && fabs(y)<1e16 && fabs(z)<1e16) || age<=0) return 0;
    double patch=weather_noise(x,y,z,seed);
    double run=weather_noise(4*x+patch,4*y-patch,4*z/(1+19*streak),seed+1);
    double grit=weather_noise(17*x,17*y,17*z,seed+2);
    double band=.45*patch+.37*run+.18*grit;
    return weather_smooth((band+.84*age-.75-erosion*(1-grit)*.45)/.29);
}
#endif
