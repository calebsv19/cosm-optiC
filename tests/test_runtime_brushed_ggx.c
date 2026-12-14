/* Standalone regression, linked to the production specular BSDF and Fresnel. */
#include "render/runtime_specular_bsdf_3d.h"
#include <math.h>
#include <assert.h>
#include <stdio.h>
static double check(RuntimePrincipledBSDF3D m,HitInfo3D h,Vec3 v) {
    double energy=0;
    for(int i=0;i<256;i++) for(int j=0;j<256;j++) {
        RuntimeSpecularBSDF3DSample s=RuntimeSpecularBSDF3D_Sample(&m,&h,v,1,(i+.5)/256,(j+.5)/256);
        if(!s.valid) continue;
        double pdf=RuntimeSpecularBSDF3D_Pdf(&m,&h,v,s.direction);
        double f=RuntimeSpecularBSDF3D_EvaluateCos(&m,&h,v,s.direction).x;
        assert(isfinite(f) && f>=0 && pdf>0 && fabs(pdf-s.pdf)<1e-8*(1+pdf));
        assert(fabs(f/pdf-s.throughputR)<1e-7*(1+s.throughputR));
        energy+=s.throughputR;
    }
    energy/=65536;
    assert(energy>0 && energy<=1.001);
    return energy;
}
int main(void) {
    HitInfo3D h={0};Vec3 n=vec3(0,0,1);
    h.shadingNormal=h.normal=h.geometricNormal=n;
    RuntimePrincipledBSDF3D m={.valid=true,.roughness=.37,.specularF0R=.58};
    Vec3 x=vec3_normalize(vec3(.32,0,1)),y=vec3_normalize(vec3(0,.32,1));
    double base=RuntimeSpecularBSDF3D_EvaluateCos(&m,&h,n,x).x;
    m.machiningDirection=vec3(1,0,0);
    assert(base==RuntimeSpecularBSDF3D_EvaluateCos(&m,&h,n,x).x);
    m.anisotropy=.91;
    double a=RuntimeSpecularBSDF3D_EvaluateCos(&m,&h,n,x).x;
    double b=RuntimeSpecularBSDF3D_EvaluateCos(&m,&h,n,y).x;
    assert(b>5*a);
    m.machiningDirection=vec3(0,-1,0);
    assert(b==RuntimeSpecularBSDF3D_EvaluateCos(&m,&h,n,x).x);
    printf("rotation ratio %.5f, reflected fractions %.6f %.6f\n",b/a,check(m,h,n),
        check(m,h,vec3_normalize(vec3(1,0,.035))));
    m.machiningDirection=n;
    assert(base==RuntimeSpecularBSDF3D_EvaluateCos(&m,&h,n,x).x);
    m.machiningDirection=vec3(NAN,0,0);
    assert(base==RuntimeSpecularBSDF3D_EvaluateCos(&m,&h,n,x).x);
}
