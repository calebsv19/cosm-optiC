#pragma once
#include <math.h>
/* Local metre coordinates. Edge exposure requires proximity to two faces.
 * The contact strip is specified along the long axis of the stock. */
typedef struct StockContact {
    double lo[3],hi[3],radius,center,width,pressure;
    unsigned seed;
} StockContact;
static inline double stock_exposure(const StockContact *s,const double p[3],double pull[3]){
    if(!(s->radius>0))return 0;
    int a=0;double w[3];
    for(int i=0;i<3;i++){
        if(s->hi[i]-s->lo[i]>s->hi[a]-s->lo[a])a=i;
        double l=p[i]-s->lo[i],h=s->hi[i]-p[i];
        double t=fmin(1.,fmax(0.,1.-fmin(l,h)/s->radius));
        w[i]=t*t*(3-2*t);
        pull[i]=l<h?1.:-1.;
    }
    double u=(p[a]-s->lo[a])/(s->hi[a]-s->lo[a]);
    double x=(u-s->center)/s->width;
    double contact=exp(-x*x);
    double phase=(s->seed%991)*.032;
    double f=p[a]/s->radius;
    double marks=.56+.21*sin(f*.83+phase)+.16*cos(f*2.75+phase)+.07*sin(f*5.7);
    double edge=0;
    for(int i=0;i<3;i++){
        double q=w[i]*fmax(w[(i+1)%3],w[(i+2)%3]);
        edge=fmax(edge,q);
        pull[i]*=q;
    }
    return edge*marks*(1.-s->pressure+s->pressure*contact);
}
