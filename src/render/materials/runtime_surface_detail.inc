/* Authored charts use linear height. Preserve the first and second moments
 * of its texel slopes in the unused lanes of the same four-float pyramid. */
static void detail_encode(float *p, int w, int h) {
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
        float *q=p+4*(y*w+x);
        float gx=x && x+1<w ? .5f*(q[4]-q[-4]) : 0;
        float gy=y && y+1<h ? .5f*(q[4*w]-q[-4*w]) : 0;
        q[1]=gx;
        q[2]=gy;
        q[3]=gx*gx+gy*gy;
    }
}

/* Shorten the dominant singular axis of the screen-to-texel Jacobian.
 * Integrate four sub-footprints along that axis. Blend in continuously
 * near isotropy and at magnification, including crossing a mip level. */
static bool detail_sample(const CoreAuthoredSurfacePyramid *p,const double uv[2],
                          const double dx[2],const double dy[2],double *out,double *lod) {
    double a=dx[0]*p->width,b=dy[0]*p->width,c=dx[1]*p->height,d=dy[1]*p->height;
    double xx=a*a+b*b, yy=c*c+d*d, xy=a*c+b*d;
    double major=sqrt(.5*(xx+yy+hypot(xx-yy,2*xy)));
    if (!isfinite(major) || major<=1)
        return core_authored_surface_pyramid_sample(p,uv,dx,dy,out,lod);
    double minor=fabs(a*d-b*c)/major;
    double weight=fmin(1.,fmax(0.,major/fmax(1.,minor)-1.));
    if (!(weight>0.) || minor>=fmax(p->width,p->height))
        return core_authored_surface_pyramid_sample(p,uv,dx,dy,out,lod);
    double theta=.5*atan2(2*xy,xx-yy),cs=cos(theta),sn=sin(theta);
    double axis[]={major*cs/p->width,major*sn/p->height};
    double along[]={axis[0]*.25,axis[1]*.25};
    double across[]={-minor*sn/p->width,minor*cs/p->height};
    double tap[8],level=0,base=0;
    if (weight<1 && !core_authored_surface_pyramid_sample(p,uv,dx,dy,out,&base))return false;
    for (unsigned k=0;k<p->channels;++k)out[k]=weight<1 ? out[k]*(1-weight) : 0;
    for(int i=-3;i<=3;i+=2) {
        double at[]={uv[0]+axis[0]*i*.125,uv[1]+axis[1]*i*.125};
        if (!core_authored_surface_pyramid_sample(p,at,along,across,tap,&level))return false;
        for(unsigned k=0;k<p->channels;++k)out[k]+=.25*weight*tap[k];
    }
    if (lod)*lod=base*(1-weight)+level*weight;
    return true;
}

static double detail_variance(const double v[4],double lod,double u,double w) {
    /* Isotropic unresolved approximation in the local texel metric.
     * Never broaden a fully resolved sample or an invalid tangent frame. */
    double residual=fmax(0,v[3]-v[1]*v[1]-v[2]*v[2]);
    double scale=.5*(u*u+w*w);
    return isfinite(scale) ? fmin(.12,residual*scale)*fmin(1,fmax(0,lod)) : 0;
}
