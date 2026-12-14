#include "src/render/materials/runtime_surface_mapping.c"
#include <assert.h>
int main(void) {
    Binding b={.world_scale=1,.scale={1,1,1},.basis={{1,0,0},{0,1,0},{0,0,1}}};
    Machining m={.axis={0,1,0},.steel=1,.strength=.9,.finish=.33,.pitch=.1,.turned=true};
    RuntimeMaterialPayload3D p={0};
    HitInfo3D h={.position={0,0,1}};
    double moment[]={1,0};
    machining_apply(&m,&b,&h,moment,&p);
    assert(p.machiningDirection.x>.99 && p.machiningDirection.y>.09);
    m.pitch=-.1;
    machining_apply(&m,&b,&h,moment,&p);
    assert(p.machiningDirection.x>.99 && p.machiningDirection.y<-.09);
    b.scale[0]=-1;
    machining_apply(&m,&b,&h,moment,&p);
    assert(p.machiningDirection.x<-.99 && p.machiningDirection.y<-.09);
    h.position=vec3(0,1,0);
    machining_apply(&m,&b,&h,moment,&p);
    assert(p.brushStrength==0);
    m.turned=false;
    moment[0]=.25;moment[1]=.25;
    machining_apply(&m,&b,&h,moment,&p);
    assert(p.steelArea==.25 && p.steelRoughness<.2);
    moment[0]=0;moment[1]=0;
    machining_apply(&m,&b,&h,moment,&p);
    assert(p.steelArea==0 && p.brushStrength==0);
    ScoreField f={.count=1,.unit=1,.lip=.5,
        .frame={1,0,0,0,0,1,0,0,0,0,1,0},
        .pass={{.c=1,.half_width=.2,.half_length=2,.force=1,.reach=.1}}};
    h.position=vec3(0,.1,0);
    h.shadingNormal=h.geometricNormal=vec3(0,0,1);
    Vec3 zero=vec3(0,0,0);
    score_apply(&f,&b,&h,zero,zero,&p);
    assert(p.hasMicrodetailNormal && p.microdetailShadingNormal.y<0);
    Vec3 n=p.microdetailShadingNormal;
    p.hasMicrodetailNormal=false;
    score_apply(&f,&b,&h,vec3(0,10,0),zero,&p);
    assert(!p.hasMicrodetailNormal);
    h.position=vec3(0,.1,.11);
    score_apply(&f,&b,&h,zero,zero,&p);
    assert(!p.hasMicrodetailNormal);
    h.position=vec3(-1,.1,0);
    f.frame[3]=-1;
    score_apply(&f,&b,&h,zero,zero,&p);
    assert(p.hasMicrodetailNormal && vec3_length(vec3_sub(p.microdetailShadingNormal,n))<1e-10);
    assert(score_height(1.04,1)>0 && score_height(1.04,0)==0);
    puts("PASS analytic slope, footprint, gap, component shift and raised lip");
    puts("PASS signed lead, mirrored basis, axis fallback, partial coverage, fresh cut and complete occlusion");
}
