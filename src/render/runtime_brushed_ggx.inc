/* Elliptical GGX NDF. Preserve alpha_x * alpha_y. The tool direction
 * gives the narrow slope axis. Reject degenerate frames before normalization. */
typedef struct BrushFrame { Vec3 t,b; double x,y; } BrushFrame;
static bool brush_frame(const RuntimePrincipledBSDF3D *m,Vec3 n,BrushFrame *f) {
    if (!(m->anisotropy>0 && m->anisotropy<=1)) return false;
    Vec3 t=m->machiningDirection;
    t=vec3_sub(t,vec3_scale(n,vec3_dot(n,t)));
    double length=vec3_length(t);
    if (!isfinite(length) || length<1e-6) return false;
    f->t=vec3_scale(t,1/length);
    f->b=vec3_cross(n,f->t);
    double ratio=sqrt(1-.9*m->anisotropy);
    f->x=alpha_for(m)*ratio;
    f->y=alpha_for(m)/ratio;
    return true;
}
static double brush_ndf(BrushFrame f,Vec3 h,double nh) {
    double x=vec3_dot(f.t,h)/f.x, y=vec3_dot(f.b,h)/f.y;
    double d=x*x+y*y+nh*nh;
    return 1/(pi*f.x*f.y*d*d);
}
static double brush_g1(BrushFrame f,Vec3 v,double nv) {
    if (!(nv>0)) return 0;
    double x=f.x*vec3_dot(f.t,v),y=f.y*vec3_dot(f.b,v);
    return 2*nv/(nv+sqrt(nv*nv+x*x+y*y));
}
static Vec3 brush_half(BrushFrame f,Vec3 n,double phi,double v) {
    double r=sqrt(v/(1-v));
    return vec3_normalize(vec3_add(n,vec3_add(vec3_scale(f.t,f.x*r*cos(phi)),
                                             vec3_scale(f.b,f.y*r*sin(phi)))));
}
