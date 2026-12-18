/* Optical and pigment passes use the same local field at the hit.
 * Each operation reads the remaining film and accumulated dirt. */
#include "render/runtime_stock_contact.h"
#include "render/runtime_use_trace.h"
typedef struct FinishHistory {
    TraceLog traces;
    StockContact stock;
    int order[6],count;
    double amount[6],pitch;
    unsigned seed;
} FinishHistory;
static bool history_read(json_object *v,FinishHistory *h) {
    const char *keys[]={"abrade","stain","deposit","wipe","reseal","scuff"};
    json_object *ops=field(v,"order");
    if(!json_object_is_type(ops,json_type_array) || !json_object_array_length(ops) ||
       json_object_array_length(ops)>6 || !number(field(v,"scale_m"),&h->pitch) ||
       h->pitch<.002 || h->pitch>1)return false;
    if(field(v,"edge_radius_m")){
        StockContact *b=&h->stock;
        if(!vector(v,"stock_min",b->lo,3) || !vector(v,"stock_max",b->hi,3) ||
           !number(field(v,"edge_radius_m"),&b->radius) || b->radius<.0001 || b->radius>1 ||
           !number(field(v,"contact_center"),&b->center) || b->center<0 || b->center>1 ||
           !number(field(v,"contact_width"),&b->width) || b->width<.01 || b->width>1 ||
           !number(field(v,"pressure"),&b->pressure) || b->pressure<0 || b->pressure>1)return false;
        for(int i=0;i<3;i++)if(!(b->hi[i]>b->lo[i]))return false;
    }
    if(!trace_read(v,&h->traces))return false;
    unsigned seen=0;
    for(size_t k=0;k<json_object_array_length(ops);k++){
        json_object *op=json_object_array_get_idx(ops,k);
        if(!json_object_is_type(op,json_type_string))return false;
        int j=0;
        while(j<6 && strcmp(keys[j],json_object_get_string(op)))j++;
        if(j==6 || (seen&(1u<<j)) || !number(field(v,keys[j]),h->amount+j) ||
           h->amount[j]<0 || h->amount[j]>1)return false;
        seen|=1u<<j;
        h->order[h->count++]=j;
    }
    return true;
}
static double history_field(const double pos[3],unsigned salt) {
    double w[3],sum=0;
    unsigned cell[3];
    for(int i=0;i<3;i++){
        if(!isfinite(pos[i]) || fabs(pos[i])>1e12)return 0;
        cell[i]=(unsigned)(int64_t)floor(pos[i]);
        double t=pos[i]-floor(pos[i]);w[i]=t*t*(3-2*t);
    }
    for(unsigned k=0;k<8;k++){
        unsigned h=salt;
        double a=1;
        for(int j=0;j<3;j++){
            unsigned b=(k>>j)&1u;
            h=h*16777619u^(cell[j]+b);
            a*=b?w[j]:1-w[j];
        }
        sum+=a*fibre_value(h);
    }
    return fmin(1.,fmax(0.,.35+.85*sum));
}
static double history_apply(const FinishHistory *h,const Binding *b,const HitInfo3D *hit,
                            double coat,RuntimeMaterialPayload3D *out){
    if(!h->count || !(b->world_scale>0))return coat;
    Vec3 p=vec3_sub(vec3_scale(hit->position,1./b->world_scale),
                    vec3(b->position[0],b->position[1],b->position[2]));
    double broad[3],fine[3];
    for(int i=0;i<3;i++){
        if(fabs(b->scale[i])<1e-12)return coat;
        broad[i]=vec3_dot(p,vec3(b->basis[i][0],b->basis[i][1],b->basis[i][2]))/(h->pitch*b->scale[i]);
        fine[i]=broad[i]*5.7;
    }
    double patch=history_field(broad,h->seed),grain=history_field(fine,h->seed+13);
    double point[3],pull[3];
    for(int i=0;i<3;i++)point[i]=broad[i]*h->pitch;
    double edge=stock_exposure(&h->stock,point,pull);
    double up=fmax(0.,hit->geometricNormal.z);
    double dirt=0,absorb=0,raw=0;
    for(int k=0;k<h->count;k++){
        int i=h->order[k];
        double a=h->amount[i]*(i==5?grain:patch*(.55+.45*grain));
        if(h->stock.radius>0) {
            if(i==0 || i==5)a=fmin(1.,a*.45+h->amount[i]*1.8*edge);
            if(i==2)a*=.16+.84*up;
            if(i==3)a=fmin(1.,a+edge*h->amount[i]);
        }
        switch(i){
        case 0:case 5: dirt*=1-a; absorb*=1-.35*a;raw+=(1-raw)*a;coat*=1-a;break;
        case 1:absorb+=(1-absorb)*a*(1-coat);break;
        case 2:dirt+=(1-dirt)*a*(.45+.55*raw);break;
        case 3:dirt*=1-a;break;
        case 4:coat+=(1-coat)*a;break;
        }
    }
    if(h->traces.count){
        double loss,wet;
        trace_state(&h->traces,point,&loss,&wet);
        raw+=(1.-raw)*loss;
        dirt*=1.-loss;
        coat*=1.-loss;
        absorb+=(1.-absorb)*wet*(1.-coat)*(.45+.55*grain);
    }
    if(out) {
        double scale=(1+((h->stock.radius>0)?.85:.35)*raw)*(1-.56*absorb)*(1-dirt);
        out->baseColorR=out->bsdf.baseColorR=fmin(1.,out->baseColorR*scale+.085*dirt);
        out->baseColorG=out->bsdf.baseColorG=fmin(1.,out->baseColorG*scale+.049*dirt);
        out->baseColorB=out->bsdf.baseColorB=fmin(1.,out->baseColorB*scale+.023*dirt);
        double r=out->bsdf.roughness;
        out->bsdf.roughness=fmin(1.,r+(1-r)*(.45*raw+.48*dirt));
    }
    return coat*(1-dirt);
}
