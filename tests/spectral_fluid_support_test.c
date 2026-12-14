/* Analytic optical lengths for a sphere and floor crossing a single interpolant. */
#include "render/runtime_spectral_volume_internal.h"
#include "import/particle_thin_layer.h"
#include "render/runtime_spectral_surface_map_internal.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static double cached(RuntimeSpectralCameraCache *cache, RuntimeSpectralVolume *volume,
                     Ray3D ray, double limit) {
    SpectralFieldRay it;
    double a,b,column,sum=0;
    if (spectral_camera_begin(cache,&it,volume,ray,limit,false))
        while (spectral_camera_next(cache,&it,&a,&b,&column)) sum+=column;
    return sum;
}

static void check(RuntimeSpectralVolume *volume, Vec3 start, Vec3 direction,
                  double length, double expected, double tolerance) {
    Ray3D ray = {.origin=start,.direction=direction};
    double transmission = RuntimeSpectralVolume_Transmission(volume,ray,length,550);
    assert(fabs(transmission-exp(-expected)) < tolerance);
    RuntimeSpectralCameraCache *cache = RuntimeSpectralCameraCache_Create();
    assert(cache);
    for (int i=0;i<2;++i) assert(fabs(cached(cache,volume,ray,length)-expected)<tolerance);
    RuntimeSpectralCameraCache_Free(cache,NULL);
}

int main(void) {
    RuntimeSpectralVolume volume={0};
    RuntimeVolumeAttachment3D *vf=&volume.vf;
    float density[64];
    for (int i=0;i<64;++i) density[i]=1;
    vf->enabled=vf->affectsLighting=vf->hasData=true;
    vf->channels.channelMask=RUNTIME_VOLUME_3D_CHANNEL_DENSITY;
    vf->channels.density=density;
    volume.lo=vec3(-2,-2,-.5);
    volume.hi=vec3(2,2,3.5);
    assert(RuntimeVolumeGrid3D_Configure(&vf->grid,1,4,4,4,0.,0,1.,volume.lo,1.,vec3(0,0,1),0));
    volume.config.kind=SPECTRAL_VOLUME_VF3D;
    volume.config.scattering=(RuntimeSpectralCurve){.count=2,.points={{380,0},{780,0}}};
    volume.config.absorption=(RuntimeSpectralCurve){.count=2,.points={{380,1},{780,1}}};
    Vec3 vertical=vec3(0,0,1), horizontal=vec3(1,0,0), start=vec3(.5,0,-.25);
    check(&volume,start,vertical,.5,.5,1e-14);
    double gap=1e-5, radius=.375, z=radius+gap;
    volume.support_center=vec3(.5,0,z);
    volume.support_radius_sq=radius*radius;
    assert(spectral_field_density(&volume,volume.support_center)==0);
    assert(spectral_field_density(&volume,start)==0);
    assert(spectral_field_density(&volume,vec3(.5,0,gap/2))==1);
    check(&volume,start,vertical,.5,gap,1e-14);
    check(&volume,vec3(.5,0,.25),vec3(0,0,-1),.5,gap,1e-14);
    check(&volume,vec3(0,0,z),horizontal,1.,.25,1e-14);
    check(&volume,vec3(0,radius,z),horizontal,1.,1.,1e-14);
    check(&volume,vec3(0,0,-.1),horizontal,1.,0.,1e-14);
    check(&volume,vec3(.5,0,z),horizontal,.2,0.,1e-14);
    check(&volume,vec3(0,0,z),horizontal,.25,.125,1e-14);

    /* Layer-cell contributions are additive only in their own support. */
    RuntimeSpectralFloor f={.n=1,.x=-1.,.y=-1.,.dx=2.,.dy=2.,.center={.5,0,.37501},.radius=.375};
    json_object *input=json_tokener_parse(
        "{\"side\":2,\"layers\":2,\"dz_m\":0.000016,\"cells\":[[0,2],[4,4]]}");
    RuntimeThinLayer *layer=NULL;
    assert(input && DecodeThinLayer(input,&f,&layer));
    volume.layer=layer;
    check(&volume,vec3(-.5,-.5,-.0001),vertical,.0002,.0001+6*16e-6,1e-13);
    check(&volume,vec3(-.5,-.5,.0001),vec3(0,0,-1),.0002,.0001+6*16e-6,1e-13);
    check(&volume,vec3(-.5,-.5,24e-6),horizontal,1.,3.,1e-13);
    assert(spectral_field_density(&volume,vec3(-.5,-.5,32e-6))==1);
    free(layer); volume.layer=NULL; layer=NULL;
    f.center.x=-.5; f.center.y=-.5;
    assert(!DecodeThinLayer(input,&f,&layer));
    json_object_object_add(input,"cells",json_tokener_parse("[[0,1],[0,2]]"));
    f.center.z=1.;
    assert(!DecodeThinLayer(input,&f,&layer));
    json_object_put(input);

    RuntimeSpectralPencil p={0};
    RuntimeSpectralSurfaceMap map={0};
    p.active_volume=&volume;
    p.volume.direct_single_scatter=true;
    p.map.source_count=1;
    p.map.sources[0].direction=horizontal;
    spectral_prepare_axis_column(&p,&map);
    assert(!map.axis_column[0]);

    /* z=-.5..+.5 interpolates 2..4. Neither node is a legal query
     * on the central axis, but fluid between the nodes is still lit. */
    for (int i=0;i<64;++i) density[i]=2+2*(i/16);
    check(&volume,start,vertical,.5,3*gap+gap*gap,2e-12);
    volume.support_center.z=radius;
    check(&volume,start,vertical,.5,0.,1e-14);
    volume.support_radius_sq=0;
    check(&volume,start,vertical,.5,1.5,1e-7);
    spectral_prepare_axis_column(&p,&map);
    assert(map.axis_column[0]);
    free(map.axis_column[0]);
    puts("PASS clipped VF3D points, subcell chord, gap, tangent, camera cache and shadow prefix");
}
