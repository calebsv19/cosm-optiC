/* Filter analytic rest-space slopes before combining with the authored height.
 * Unresolved slope power broadens the existing V3 dielectric lobe. */
typedef struct FibreFinish {
    double pitch, stretch, slope, contrast, gloss, f0, seal;
    int axis,family;
    double density,checks,strength;
    RuntimeFinishCoat coat;
    unsigned seed;
    bool inherit, bounded;
    double bounds[4], gain;
} FibreFinish;

static bool fibre_read(json_object *v,FibreFinish *f) {
    json_object *axis=field(v,"axis"),*seed=field(v,"seed");
    if(!json_object_is_type(axis,json_type_int) || json_object_get_int64(axis)<0 ||
       json_object_get_int64(axis)>2 || !json_object_is_type(seed,json_type_int) ||
       json_object_get_int64(seed)<0 || json_object_get_int64(seed)>2147483647)return false;
    json_object *family=field(v,"structure");
    if(family) {
        f->family=token(v,"structure","wood")?1:token(v,"structure","plaster")?2:token(v,"structure","paper")?3:
            token(v,"structure","canvas")?4:token(v,"structure","leather")?5:0;
        if(!f->family || !number(field(v,"density"),&f->density) || f->density<0 || f->density>1)return false;
    }
    if(field(v,"structure_strength") && ((f->family!=1 && f->family!=4 && f->family!=5) ||
        !number(field(v,"structure_strength"),&f->strength) || f->strength<0 || f->strength>2))return false;
    if(field(v,"checks") && (f->family!=1 || !number(field(v,"checks"),&f->checks) ||
        f->checks<0 || f->checks>1))return false;
    json_object *coat=field(v,"coat_v1");
    if(coat && (!number(field(coat,"coverage"),&f->coat.coverage) || f->coat.coverage<0 || f->coat.coverage>1 ||
        !number(field(coat,"roughness"),&f->coat.roughness) || f->coat.roughness<.08 || f->coat.roughness>1 ||
        !number(field(coat,"f0"),&f->coat.f0) || f->coat.f0<.01 || f->coat.f0>.12 ||
        !number(field(coat,"depth"),&f->coat.depth) || f->coat.depth<0 || f->coat.depth>4 ||
        !number(field(coat,"level"),&f->coat.level) || f->coat.level<0 || f->coat.level>1))return false;
    if (f->inherit) {
        json_object *unused;
        if (json_object_object_get_ex(v,"f0",&unused) || !token(v,"optics","inherit") ||
            !number(field(v,"detail_strength"),&f->gain) || f->gain<0 || f->gain>1)
            return false;
        if (json_object_object_get_ex(v,"uv_rect",&unused)) {
            if (!vector(v,"uv_rect",f->bounds,4)) return false;
            for (int i=0;i<2;i++)
                if (f->bounds[i]<0 || f->bounds[i+2]>1 || f->bounds[i]>=f->bounds[i+2])
                    return false;
            f->bounded=true;
        }
    }
    f->axis=json_object_get_int(axis);
    f->seed=(unsigned)json_object_get_int(seed);
    return number(field(v,"pitch_m"),&f->pitch) && f->pitch>=.00005 && f->pitch<=.05 &&
           number(field(v,"stretch"),&f->stretch) && f->stretch>=1 && f->stretch<=100 &&
           number(field(v,"slope"),&f->slope) && f->slope>=0 && f->slope<=.5 &&
           number(field(v,"contrast"),&f->contrast) && f->contrast>=0 && f->contrast<=.6 &&
           number(field(v,"gloss"),&f->gloss) && f->gloss>=0 && f->gloss<=1 &&
           (f->inherit || (number(field(v,"f0"),&f->f0) && f->f0>=.01 && f->f0<=.12)) &&
           number(field(v,"seal"),&f->seal) && f->seal>=0 && f->seal<=1;
}
static double fibre_value(unsigned h) {
    h^=h>>16; h*=0x7feb352du; h^=h>>15; h*=0x846ca68bu; h^=h>>16;
    return (double)(h&65535u)/32767.5-1.;
}
#include "runtime_structure.inc"
#include "runtime_material_structure.inc"
static void fibre_apply(const FibreFinish *f,const CoreSurfaceGraphQuery *q,
                        const Vec3 gradients[3],const HitInfo3D *hit,RuntimeMaterialPayload3D *out) {
    if(!f->pitch)return;
    double coverage=f->seal*fmax(0.,fmin(1.,1.25-1.38*out->bsdf.roughness));
    double amount=f->slope*(1-.6*coverage);
    double rough=out->bsdf.roughness*(1-coverage)+coverage*(.55-.43*f->gloss);
    if (!f->inherit) {
        out->hasAuthoredDielectricF0=true;
        out->authoredDielectricF0=f->f0*(.78+.22*coverage);
    }
    double power=0.,tone=0.;
    Vec3 slope=vec3(0,0,0);
    for(int layer=0;layer<2;layer++) {
        double pitch=f->pitch*(layer?.38:1.);
        double gain=layer?.45:1.,rho2=0.,w[3],dw[3];
        unsigned index[3];
        /* Rotate the lattice after stretching in rest coordinates. Carry
         * the same basis through derivatives and transpose for slopes. */
        const double basis[2][3][3]={
            {{2./3,-2./3,1./3},{1./3,2./3,2./3},{-2./3,-1./3,2./3}},
            {{-2./3,1./3,2./3},{2./3,2./3,1./3},{-1./3,2./3,-2./3}}};
        double stretch[3]={1,1,1};
        stretch[(f->axis+layer)%3]=layer?sqrt(f->stretch):f->stretch;
        for(int a=0;a<3;a++) {
            double pos=0.,x=0.,y=0.;
            for(int b=0;b<3;b++) {
                double scale=basis[layer][a][b]/(pitch*stretch[b]);
                pos+=q->position[0][b]*scale;
                x+=q->dx[0][b]*scale;
                y+=q->dy[0][b]*scale;
            }
            if(!isfinite(pos)||fabs(pos)>1e12)return;
            index[a]=(unsigned)(int64_t)floor(pos);
            double u=pos-floor(pos);
            w[a]=u*u*(3-2*u);
            dw[a]=6*u*(1-u);
            rho2+=x*x+y*y;
        }
        double keep=(!hit->hasPixelFootprint || q->unbounded)?0.:1./(1.+.85*rho2);
        power+=gain*gain*(1.-keep*keep);
        if(keep<.002)continue;
        double grad[3]={0},value=0.;
        for(unsigned mask=0;mask<8;mask++) {
            unsigned hash=f->seed+layer*7919u;
            double t[3],dt[3];
            for(int a=0;a<3;a++) {
                unsigned side=(mask>>a)&1;
                hash=hash*16777619u^(index[a]+side);
                t[a]=side?w[a]:1.-w[a];
                dt[a]=side?dw[a]:-dw[a];
            }
            double v=fibre_value(hash)*gain*keep;
            value+=v*t[0]*t[1]*t[2];
            for(int a=0;a<3;a++)grad[a]+=v*dt[a]*t[(a+1)%3]*t[(a+2)%3];
        }
        tone+=value;
        for(int b=0;b<3;b++) {
            double component=0;
            for(int a=0;a<3;a++)component+=basis[layer][a][b]*grad[a];
            slope=vec3_add(slope,vec3_scale(gradients[b],component/stretch[b]));
        }
    }
    if(f->family<=3)structure_apply(hit->hasPixelFootprint,f,q,gradients,&slope,&tone,&power);
    if(hit->hasPixelFootprint)material_relief(f,q,gradients,&slope,&tone,&power);
    if(hit->hasPixelFootprint)timber_checks(f,q,gradients,&slope,&tone);
    if (!f->inherit || f->contrast>0) {
    double tint=fmax(0.,1.+f->contrast*tone);
    out->baseColorR=out->bsdf.baseColorR=fmin(1.,out->baseColorR*tint);
    out->baseColorG=out->bsdf.baseColorG=fmin(1.,out->baseColorG*tint);
    out->baseColorB=out->bsdf.baseColorB=fmin(1.,out->baseColorB*tint);
    }
    if (f->inherit && amount==0 && coverage==0) return;
    rough=fmax(.08,rough+.26*amount*tone);
    out->bsdf.roughness=fmin(1.,sqrt(rough*rough+.45*amount*amount*power));
    if(amount<=0 || vec3_length(slope)<1e-10)return;
    Vec3 n=out->hasMicrodetailNormal?out->microdetailShadingNormal:hit->shadingNormal;
    Vec3 tangent=vec3_sub(slope,vec3_scale(n,vec3_dot(slope,n)));
    Vec3 normal=vec3_normalize(vec3_sub(n,vec3_scale(tangent,amount)));
    if(vec3_dot(normal,hit->geometricNormal)>1e-5) {
        out->hasMicrodetailNormal=true;
        out->microdetailShadingNormal=normal;
    }
}
