/* Rest-space cells contain irregular elongated pores, trowel aggregate or
 * paper fibres. The same analytic kernel drives tone and the surface slope. */
static void structure_apply(bool footprint,const FibreFinish *f,const CoreSurfaceGraphQuery *q,
    const Vec3 gradients[3],Vec3 *slope,double *tone,double *power) {
    if(!f->family || !f->density)return;
    int a=f->axis,b=(a+1)%3,c=(a+2)%3;
    if(f->family==3){b=(a+2)%3;c=(a+1)%3;}
    double scale[3]={1,1,1};
    double size=f->pitch*(f->family==1?.50:f->family==2?1.25:.46);
    scale[a]=f->family==2?1.:fmin(12.,sqrt(f->stretch)*1.75);
    scale[c]=f->family==3?2.:1.;
    double pos[3],rho=0;
    int64_t cell[3];
    for(int i=0;i<3;i++){
        double d=size*scale[i];
        pos[i]=q->position[0][i]/d;
        if(!isfinite(pos[i]) || fabs(pos[i])>1e12)return;
        cell[i]=(int64_t)floor(pos[i]);
        rho+=pow(q->dx[0][i]/d,2)+pow(q->dy[0][i]/d,2);
    }
    double keep=(!footprint || q->unbounded)?0.:1./(1.+rho*4);
    *power+=.4*f->density*(1.-keep*keep);
    if(keep<.015)return;
    for(int x=-1;x<=1;x++)for(int y=-1;y<=1;y++)for(int z=-1;z<=1;z++) {
        int offset[]={x,y,z};
        unsigned h=f->seed;
        for(int i=0;i<3;i++)h=h*16777619u^(unsigned)(cell[i]+offset[i]);
        if(.5+.5*fibre_value(h)>f->density)continue;
        double p[3];
        for(int i=0;i<3;i++)p[i]=pos[i]-(cell[i]+offset[i]+.5+.44*fibre_value(h+19u+i));
        double twist=fibre_value(h+41)*(f->family==3?.69:.11);
        double u=p[a],v=p[b]+twist*u,w=p[c];
        double r=.29+.115*fibre_value(h+59);
        double weight=f->family==1?-1.:f->family==2?fibre_value(h+73):.65;
        double ra=f->family==2?r:.58,rb=f->family==3?.115:r,rc=f->family==3?.58:r;
        double t=1.-u*u/(ra*ra)-v*v/(rb*rb)-w*w/(rc*rc);
        if(t<=0)continue;
        double d[3];
        d[a]=u/(ra*ra)+twist*v/(rb*rb);d[b]=v/(rb*rb);d[c]=w/(rc*rc);
        double gain=keep*weight*t*t;
        *tone+=gain;
        for(int i=0;i<3;i++)*slope=vec3_add(*slope,vec3_scale(gradients[i],-.64*keep*weight*t*d[i]/scale[i]));
    }
}

/* Short, tapered drying checks along grain. In each transverse direction
 * use the projected footprint to broaden thin lines and conserve contrast. */
static void timber_checks(const FibreFinish *f,const CoreSurfaceGraphQuery *q,
                          const Vec3 axes[3],Vec3 *slope,double *tone) {
    if(!f->checks || f->family!=1 || q->unbounded)return;
    int a=f->axis;
    double period=f->pitch*36;
    double x=q->position[0][a]/period;
    if(!isfinite(x) || fabs(x)>1e10)return;
    for(int j=1;j<=2;j++) {
        int b=(a+j)%3;
        double pitch=f->pitch*3.1;
        double y=q->position[0][b]/pitch;
        double footprint=hypot(q->dx[0][b],q->dy[0][b])/pitch;
        if(!isfinite(y) || !isfinite(footprint) || fabs(y)>1e10 || footprint>.6)continue;
        unsigned h=f->seed^((unsigned)(int64_t)floor(x)*104729u)^((unsigned)(int64_t)floor(y)*65537u)^j;
        double u=x-floor(x)-.5;
        double taper=fmax(0.,1.-4*u*u);
        double across=y-floor(y)-.5-.26*fibre_value(h)-.041*sin(u*12+h%17)-.019*sin(u*39);
        double width=(.031+.018*fibre_value(h+1))*taper;
        double radius=hypot(width,.6*footprint);
        if(radius<1e-7 || fabs(across)>=radius)continue;
        double t=across/radius;
        double strength=f->checks*taper*width/radius*(1-t*t)*(1-footprint/.6);
        *tone-=2.3*strength*(1-t*t);
        *slope=vec3_add(*slope,vec3_scale(axes[b],7*strength*t));
    }
}
