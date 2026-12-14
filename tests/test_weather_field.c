#include "render/runtime_weather_field.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    double along=0, across=0, young=0, mature=0, eroded=0;
    for (int i=0;i<128;i++) for (int j=0;j<128;j++) {
        double p[]={i*.003,-.12,j*.003};
        double a=optic_weather(p,.085,.9,.34,.34,73);
        double b=optic_weather(p,.085,.9,.535,.34,73);
        double c=optic_weather(p,.085,.9,.535,.8,73);
        assert(a>=0 && a<=b && b<=1 && c<=b);
        assert(b==optic_weather(p,.085,.9,.535,.34,73));
        assert(optic_weather(p,.085,.9,0,0,73)==0);
        young+=a; mature+=b; eroded+=c;
        double q[]={p[0]+.006,p[1],p[2]};
        double r[]={p[0],p[1],p[2]+.006};
        along+=fabs(b-optic_weather(r,.085,.9,.535,.34,73));
        across+=fabs(b-optic_weather(q,.085,.9,.535,.34,73));
    }
    assert(young<mature && eroded<mature && along<across);
    printf("128x128 plane: recent %.4f mature %.4f eroded %.4f vertical/transverse variation %.3f\n",
           young/16384,mature/16384,eroded/16384,along/across);
}
