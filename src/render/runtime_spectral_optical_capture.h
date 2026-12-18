/* Native fixed-back optical exposures. Included in the surface-path coordinator.
 * Each checkpoint is an immutable sum of independent maps, never display RGB. */
#include "runtime_spectral_surface_map_internal.h"
#include "render/runtime_caustic_photon_surface_kernel_3d.h"
#include <unistd.h>
#include <stdio.h>
#define OC_SIDE 1024
#define OC_PIXELS (OC_SIDE*OC_SIDE)
typedef struct {
    Vec3 a,b,reference;
    double rho,tau;
    int primitive,front_tri,back_tri;
} OpticalSite;
typedef struct { int pixel; Vec3 p; } OpticalPoint;
typedef struct {
    int id,root;
    double factor;
    Vec3 lo;
    int nx,nz;
    int *start;
    OpticalPoint *points;
} OpticalGrid;

static int optical_cell(const OpticalGrid *g,Vec3 p,double r) {
    int x=(int)floor((p.x-g->lo.x)/r),z=(int)floor((p.z-g->lo.z)/r);
    return z*g->nx+x;
}
static bool optical_index(OpticalGrid *g,OpticalSite *sites,bool peer,double r,
                          const RuntimeSpectralSurfaceMap *m) {
    g->id=sites[0].primitive;
    g->factor=peer?sites[0].tau:sites[0].rho;
    Vec3 hi=g->lo=peer?sites[0].b:sites[0].a;
    if (!m->patches || !isfinite(g->factor) || !(r>=1e-6)) do {fprintf(stderr,"optical rejection %d\n",__LINE__);return false;}while(0);
    for (int i=0;i<OC_PIXELS;i++) {
        OpticalSite s=sites[i];
        Vec3 p=peer?s.b:s.a;
        if (s.primitive!=g->id || !(s.tau>0) || fabs((peer?s.tau:s.rho)-g->factor)>1e-12 ||
            !isfinite(p.x+p.y+p.z) || fabs(p.y-hi.y)>1e-9) do {fprintf(stderr,"optical rejection %d\n",__LINE__);return false;}while(0);
        int root=m->patches[peer?s.back_tri:s.front_tri].root;
        if (i && root!=g->root) do {fprintf(stderr,"optical rejection %d\n",__LINE__);return false;}while(0);
        g->root=root;
        g->lo.x=fmin(g->lo.x,p.x);g->lo.z=fmin(g->lo.z,p.z);
        hi.x=fmax(hi.x,p.x);hi.z=fmax(hi.z,p.z);
    }
    if ((hi.x-g->lo.x)/r>2047 || (hi.z-g->lo.z)/r>2047) do {fprintf(stderr,"optical rejection %d\n",__LINE__);return false;}while(0);
    g->nx=1+(int)floor((hi.x-g->lo.x)/r);
    g->nz=1+(int)floor((hi.z-g->lo.z)/r);
    int n=g->nx*g->nz;
    g->start=calloc(n+1,sizeof(int));
    g->points=malloc(OC_PIXELS*sizeof(OpticalPoint));
    if (!g->start || !g->points) do {fprintf(stderr,"optical rejection %d\n",__LINE__);return false;}while(0);
    for (int i=0;i<OC_PIXELS;i++) g->start[optical_cell(g,peer?sites[i].b:sites[i].a,r)]++;
    for (int i=1;i<=n;i++) g->start[i]+=g->start[i-1];
    for (int i=0;i<OC_PIXELS;i++) {
        Vec3 p=peer?sites[i].b:sites[i].a;
        g->points[--g->start[optical_cell(g,p,r)]]=(OpticalPoint){i,p};
    }
    return true;
}
/* Transpose the normal gather. Same receiver patch, side, kernel, edge mass,
 * wavelength and camera sample. Only the floating-point summation order changes. */
static void optical_project(OpticalGrid *g,Vec3 *film,const RuntimeSpectralSurfaceMap *m,double r) {
    for (int i=0;i<m->count;i++) {
        const Deposit *d=&m->records[i];
        if (!d->front || d->primitive!=g->id || d->patch!=g->root) continue;
        double u=(d->position.x-g->lo.x)/r,v=(d->position.z-g->lo.z)/r;
        if (!(u>=-1 && u<g->nx+1 && v>=-1 && v<g->nz+1)) continue;
        int x=(int)floor(u),z=(int)floor(v);
        Vec3 xyz=vec3_scale(RuntimeSpectral_CIE1931(d->vacuum_nm),g->factor*d->watts*d->inverse_mass/M_PI);
        for (int j=z-1;j<=z+1;j++) {
            if(j<0 || j>=g->nz) continue;
            int a=g->start[j*g->nx+(x>0?x-1:0)],b=g->start[j*g->nx+(x+2<g->nx?x+2:g->nx)];
            for (int k=a;k<b;k++) {
                OpticalPoint pt=g->points[k];
                Vec3 delta=vec3_sub(pt.p,d->position);
                double q=vec3_dot(delta,delta);
                if (q>=r*r) continue;
                double w=RuntimeCausticPhotonSurfaceKernel3D_Weight(sqrt(q),r);
                film[pt.pixel]=vec3_add(film[pt.pixel],vec3_scale(xyz,w));
            }
        }
    }
}
static bool optical_publish(const char *folder,int block,int count,Vec3 *film,const char *log) {
    char path[4096],temp[4096],sha[65];
    size_t bytes=OC_PIXELS*sizeof(Vec3);
    if (snprintf(path,sizeof path,"%s/%06d.v3",folder,block)>4000 ||
        !ray_tracing_sha256_bytes(film,bytes,sha)) do {fprintf(stderr,"optical rejection %d\n",__LINE__);return false;}while(0);
    snprintf(temp,sizeof temp,"%s.%d.part",path,getpid());
    FILE *f=fopen(temp,"wbx");
    if (!f) do {fprintf(stderr,"optical rejection %d\n",__LINE__);return false;}while(0);
    bool ok=fprintf(f,"V3XYZ1 %d %d %s\n%s",block,count,sha,log)>0 &&
        fwrite(film,1,bytes,f)==bytes && !fflush(f) && !fsync(fileno(f));
    if (fclose(f) || !ok || link(temp,path)) {unlink(temp);do {fprintf(stderr,"optical rejection %d\n",__LINE__);return false;}while(0);}
    unlink(temp);
    return true;
}
static bool optical_run(RuntimeSpectralSurfacePath *state,const RuntimeNative3DTileSchedulerCancelToken *cancel) {
    OpticalSite *sites=state->optical_sites;
    OpticalGrid grids[2]={0};
    Vec3 *sum=calloc(OC_PIXELS,sizeof(Vec3));
    RuntimeSpectralPencil *p=malloc(sizeof(*p));
    int first,end,stride,n;char extra;
    const char *spec=getenv("OPTIC_V3_BLOCKS"),*folder=getenv("OPTIC_V3_FILM");
    bool ok=false;
    if(!sum || !p || !spec || !folder || !state->caustic_map ||
        sscanf(spec,"%d,%d,%d,%d%c",&first,&end,&stride,&n,&extra)!=4 ||
        first<0 || first>=end || end>4096 || stride<1 || stride>64 || n<1 || n>16) do {fprintf(stderr,"optical failure %d\n",__LINE__);goto done;}while(0);
    *p=*state->photon_profile;
    double radius=p->receiver_radius_m;
    for(int j=0;j<2;j++) {
        if(!optical_index(&grids[j],sites,j,radius,state->caustic_map)) do {fprintf(stderr,"optical failure %d\n",__LINE__);goto done;}while(0);
        optical_project(&grids[j],sum,state->caustic_map,radius);
    }
    double error=0;
    for(int i=0;i<OC_PIXELS;i++) {
        double e=vec3_length(vec3_sub(sum[i],sites[i].reference));
        if (!(e<1e-10)) do {fprintf(stderr,"optical failure %d\n",__LINE__);goto done;}while(0);
        error=fmax(e,error);
    }
    fprintf(stderr,"V3 optical reference error %.17g\n",error);
    p->map.samples=262144;
    for(int b=first;b<end;b+=stride) {
        memset(sum,0,OC_PIXELS*sizeof(Vec3));
        char log[4096]={0};
        for(int k=0;k<n;k++) {
            if(RuntimeNative3DTileSchedulerCancelToken_IsRequested(cancel)) do {fprintf(stderr,"optical failure %d\n",__LINE__);goto done;}while(0);
            p->map.seed=19+313*(b*n+k);
            RuntimeSpectralMapStats st={0};
            bool old=RuntimeRay3D_SetInclusiveTriangleEdges(true);
            RuntimeSpectralSurfaceMap *m=RuntimeSpectralSurfaceMap_Build(p,state->scene,&st);
            RuntimeRay3D_SetInclusiveTriangleEdges(old);
            if(!m) do {fprintf(stderr,"optical failure %d\n",__LINE__);goto done;}while(0);
            for(int j=0;j<2;j++) optical_project(&grids[j],sum,m,radius);
            RuntimeSpectralSurfaceMap_Free(m);
            double residual=fabs(st.mesh_incident_w-st.mesh_reflected_w-st.mesh_transmitted_w-st.mesh_absorbed_w);
            for(int j=0;j<st.band_count;j++) {
                RuntimeSpectralBand a=st.bands[j];
                double err=fabs(a.launched_w-a.receiver_w-a.absorbed_w-a.limited_w-a.escaped_w-a.glass_absorbed_w-a.optical_loss_w);
                if (!(err<1e-8)) do {fprintf(stderr,"optical failure %d\n",__LINE__);goto done;}while(0);
                residual=fmax(residual,err);
            }
            if (!(residual<1e-8) || st.launched!=p->map.samples || !st.mesh_deposits) do {fprintf(stderr,"optical failure %d\n",__LINE__);goto done;}while(0);
            RuntimeSpectralSurfaceMap_Key(p,state->scene,st.key);
            if(p->surface_path.subject_half_slope>0)
                fprintf(stderr,"SUBJECT %u %d %d %d %d %d\n",p->map.seed,st.subject_mirror,
                        st.subject_transmitted,st.subject_fresnel,st.subject_limited,st.subject_rough);
            size_t used=strlen(log);
            int len=snprintf(log+used,sizeof(log)-used,"%u %s %d %d %.17g %.17g %.17g\n",
                p->map.seed,st.key,st.launched,st.mesh_deposits,st.mesh_transmitted_w,residual,error);
            if (len<=0 || (size_t)len>=sizeof(log)-used) do {fprintf(stderr,"optical failure %d\n",__LINE__);goto done;}while(0);
        }
        if (!optical_publish(folder,b,n,sum,log)) do {fprintf(stderr,"optical failure %d\n",__LINE__);goto done;}while(0);
    }
    ok=true;
done:
    for(int j=0;j<2;j++){free(grids[j].start);free(grids[j].points);}
    free(sum);free(p);
    return ok;
}
