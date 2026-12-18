/* Opt-in photon proposals for a measured entrance pupil. Keep the original
 * spectral CDF as the integration domain, including atoms (emission lines).
 * Bias only which equal-probability interval gets visited. */
enum { STUDIO_BINS=128 };
typedef struct { double edge[STUDIO_BINS+1]; } StudioCDF;
static bool studio_prepare(StudioCDF *table,const RuntimeSpectralProfile *light) {
    table->edge[0]=0;
    for(int i=0;i<STUDIO_BINS;i++){
        RuntimeSpectralDraw draw;
        if(!RuntimeSpectral_Sample(light,(i+.5)/STUDIO_BINS,&draw))return false;
        Vec3 c=RuntimeSpectral_CIE1931(draw.nm);
        double score=.075+sqrt(c.x*c.x+2*c.y*c.y+c.z*c.z);
        table->edge[i+1]=table->edge[i]+score;
    }
    return true;
}
static double studio_wavelength(const StudioCDF *table,double q,double *ratio) {
    double total=table->edge[STUDIO_BINS],x=fmin(q*total,nextafter(total,0));
    int l=0,h=STUDIO_BINS;
    while(h-l>1){
        int m=(l+h)/2;
        if(table->edge[m]<=x)l=m;else h=m;
    }
    double width=table->edge[l+1]-table->edge[l];
    *ratio=STUDIO_BINS*width/total;
    return fmin((l+(x-table->edge[l])/width)/STUDIO_BINS,nextafter(1.,0.));
}

/* A uniform rectangle, a wider rectangle and a cosine tail. Evaluate all
 * overlapping proposals in solid angle, also on the original cosine rays. */
static Ray3D studio_pupil(Ray3D ray,Vec3 normal,LaunchGuide g,uint64_t id,double *weight) {
    Vec3 delta=vec3_sub(g.center,ray.origin);
    double height=vec3_dot(delta,g.normal);
    if(fabs(height)<1e-8)return ray;
    const double core=.925,wide=.055,scale=1.8;
    double choice=RuntimeSpectral_Uniform64(id^UINT64_C(0xd6e8feb86659fd93));
    if(choice<core+wide){
        double a=RuntimeSpectral_Uniform64(id^UINT64_C(0x589965cc75374cc3));
        double b=RuntimeSpectral_Uniform64(id^UINT64_C(0xa0761d6478bd642f));
        double u=(choice<core?1:scale)*(2*a-1);
        double v=(choice<core?1:scale)*(2*b-1);
        ray.direction=vec3_normalize(vec3_add(delta,vec3_add(vec3_scale(g.u,u),vec3_scale(g.v,v))));
    }
    double c=vec3_dot(ray.direction,g.normal),t=c?height/c:0;
    double density=0;
    if(t>0){
        Vec3 x=vec3_sub(vec3_scale(ray.direction,t),delta);
        double u=vec3_dot(x,g.u)/vec3_dot(g.u,g.u),v=vec3_dot(x,g.v)/vec3_dot(g.v,g.v);
        if(fabs(u)<=scale && fabs(v)<=scale)density+=wide/(scale*scale*g.area);
        if(fabs(u)<=1 && fabs(v)<=1)density+=core/g.area;
        if(density>0)density*=t*t/fabs(c);
    }
    double base=fmax(0,vec3_dot(ray.direction,normal))/M_PI;
    double pdf=density+(1-core-wide)*base;
    *weight=pdf>0?base/pdf:0;
    return ray;
}
