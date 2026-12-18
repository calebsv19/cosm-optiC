#include "render/runtime_structure_nodes.h"
/* Local profiles return height and pigment. The two use the same phase. */
static double material_profile(const FibreFinish *f,const double x[3],int a,int b,double *tone,int field_id){
    const double tau=6.283185307179586;
    double phase=(f->seed%1009)*.0062,u=x[a]/f->pitch,v=x[b]/f->pitch;
    if(f->family==1){
        double along=x[f->axis]/f->pitch;
        double y=u+4*sin(.039*along+phase)+.3*sin(.17*along+phase);
        double z=v+22+7*cos(phase)+.23*sin(.087*along);
        double r=hypot(y,z),angle=atan2(y,z);
        double rings=r+.43*sin(.73*r+phase)+.17*sin(4*angle+.21*r);
        double late=pow(.5+.5*cos(tau*rings),5);
        double ray=pow(.5+.5*sin(81*angle+.25*sin(r)),12);
        if(field_id)return field_id==FIELD_BAND?late:ray;
        *tone=.28-1.55*late+.48*ray;
        return -.145*late+.029*ray;
    }
    if(f->family==4) {
        /* Smoothly alternate over and under at consecutive crossings. */
        double p=cos(M_PI*u),q=cos(M_PI*v);
        double warp=p*p*(.68+.32*p*q),weft=q*q*(.68-.32*p*q);
        if(field_id)return (warp+weft)*.68;
        *tone=.6*(warp-weft)-.9*(1-p*p)*(1-q*q);
        return .39*(warp+weft-.5);
    }
    /* Leather cells and depressed follicles. */
    double r=4,s=4;
    for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++){
        double h=floor(u)+i,k=floor(v)+j;
        unsigned key=f->seed^((unsigned)(int64_t)h*73856093u)^((unsigned)(int64_t)k*19349663u);
        double d=hypot(u-h-.5-.37*fibre_value(key),v-k-.5-.37*fibre_value(key+1));
        if(d<r){s=r;r=d;}else if(d<s)s=d;
    }
    double seam=exp(-13*(s-r)),pore=exp(-130*r*r);
    if(field_id)return pore;
    *tone=.19-.85*seam-1.8*pore;
    return -.045*seam-.12*pore;
}

static void material_relief(const FibreFinish *f,const CoreSurfaceGraphQuery *q,
                            const Vec3 axes[3],Vec3 *slope,double *tone,double *power){
    if(!(f->strength>0) || q->unbounded)return;
    double x[3],rho=0;
    for(int i=0;i<3;i++){
        x[i]=q->position[0][i];
        if(!isfinite(x[i]) || fabs(x[i])>1e8)return;
        rho=fmax(rho,hypot(q->dx[0][i],q->dy[0][i])/f->pitch);
    }
    double keep=1./(1.+16*rho*rho);
    *power+=f->strength*f->strength*(1-keep)*.7;
    /* Crossfade projections over rounded panels. Keep growth rings volumetric. */
    double weights[3],sum=0;
    for(int i=0;i<3;i++){
        double c=q->normal[0][i];
        weights[i]=f->family==1?(i==f->axis):c*c*c*c;
        sum+=weights[i];
    }
    if(!(sum>0) || keep<=.002)return;
    keep*=fmin(1.,(keep-.002)/.01);
    for(int n=0;n<3;n++){
        if(weights[n]<=0)continue;
        int a=(n+1)%3,b=(n+2)%3;
        double t,amp=keep*f->strength*weights[n]/sum;
        material_profile(f,x,a,b,&t,0);
        *tone+=amp*t;
        double e=fmin(.28,.023+rho*.38);
        for(int i=0;i<3;i++){
            if(i==n && f->family!=1)continue;
            double old=x[i];
            x[i]=old+e*f->pitch;
            double h=material_profile(f,x,a,b,&t,0);
            x[i]=old-e*f->pitch;
            double l=material_profile(f,x,a,b,&t,0);
            x[i]=old;
            *slope=vec3_add(*slope,vec3_scale(axes[i],amp*(h-l)/(2*e)));
        }
    }
}
