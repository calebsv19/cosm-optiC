/* Profiles live in the authored rest frame. The texture still supplies the
 * weathering history and material fractions. Only the fine slopes are replaced. */
typedef struct ScorePass {
    double x,y,z,c,s,half_width,half_length,force,reach;
} ScorePass;
typedef struct ScoreField {
    int count;
    double unit,lip,frame[12];
    ScorePass pass[8];
} ScoreField;

static bool score_read(json_object *o,ScoreField *f) {
    json_object *a=field(o,"passes");
    if(!json_object_is_type(o,json_type_object) || !json_object_is_type(a,json_type_array) ||
       !json_object_is_type(field(o,"version"),json_type_int) || json_object_get_int(field(o,"version"))!=1 ||
       !number(field(o,"unit"),&f->unit) || f->unit<1e-9 || f->unit>10000 ||
       !number(field(o,"lip"),&f->lip) || f->lip<0 || f->lip>1 ||
       !vector(o,"frame",f->frame,12) || !json_object_array_length(a) || json_object_array_length(a)>8)
        return false;
    for(int i=0;i<3;i++) for(int j=0;j<=i;j++) {
        double dot=0;
        for(int k=0;k<3;k++)dot+=f->frame[4*i+k]*f->frame[4*j+k];
        if(!isfinite(dot) || fabs(dot-(i==j))>1e-5 || fabs(f->frame[4*i+3])>1e8)return false;
    }
    f->count=(int)json_object_array_length(a);
    for(int i=0;i<f->count;i++) {
        ScorePass *p=&f->pass[i];
        json_object *v=json_object_array_get_idx(a,i);
        double angle,w,len;
        if(!json_object_is_type(v,json_type_object) ||
           !number(field(v,"x"),&p->x) || fabs(p->x)>1e5 || !number(field(v,"y"),&p->y) || fabs(p->y)>1e5 ||
           !number(field(v,"plane"),&p->z) || fabs(p->z)>1e5 || !number(field(v,"angle"),&angle) || fabs(angle)>360 ||
           !number(field(v,"reach"),&p->reach) || p->reach<.001 || p->reach>1e5 ||
           !number(field(v,"length"),&len) || len<.01 || len>1e5 || !number(field(v,"width"),&w) || w<.01 || w>10 ||
           !number(field(v,"force"),&p->force) || p->force<0 || p->force>1)return false;
        angle*=.017453292519943295;
        p->c=cos(angle); p->s=sin(angle); p->half_width=.48*w; p->half_length=.5*len;
    }
    return true;
}
static double score_height(double x,double lip) {
    if(fabs(x)>=1.4)return 0;
    double groove=fmax(0,1-x*x),edge=fmax(0,1-pow((fabs(x)-1.04)/.36,2));
    return -groove*groove+lip*.30*edge*edge;
}
static void score_apply(const ScoreField *f,const Binding *b,const HitInfo3D *hit,
                        Vec3 dx,Vec3 dy,RuntimeMaterialPayload3D *out) {
    if(!f->count || !(b->world_scale>0))return;
    Vec3 delta=vec3_sub(hit->position,vec3_scale(vec3(b->position[0],b->position[1],b->position[2]),b->world_scale));
    Vec3 axes[3],basis[3];
    double unit=f->unit*b->world_scale,pos[3];
    for(int i=0;i<3;i++) {
        if(fabs(b->scale[i])<1e-12)return;
        basis[i]=vec3_scale(vec3(b->basis[i][0],b->basis[i][1],b->basis[i][2]),1/b->scale[i]);
    }
    for(int i=0;i<3;i++) {
        const double *r=f->frame+4*i;
        axes[i]=vec3_add(vec3_scale(basis[0],r[0]),vec3_add(vec3_scale(basis[1],r[1]),vec3_scale(basis[2],r[2])));
        pos[i]=vec3_dot(delta,axes[i])/unit+r[3];
    }
    Vec3 g=vec3(0,0,0);
    for(int i=0;i<f->count;i++) {
        const ScorePass *p=f->pass+i;
        double gap=1-fabs(pos[2]-p->z)/p->reach;
        if(gap<=0)continue;
        double u=pos[0]-p->x,v=pos[1]-p->y,t=u*p->c+v*p->s;
        if(fabs(t)>=p->half_length)continue;
        double distance=v*p->c-u*p->s;
        if(fabs(distance)>1.6*p->half_width+.04)continue;
        double bend=fmin(.038,.22*p->half_width);
        double x=(distance+bend*sin(1.8*t))/p->half_width;
        double slope=1.8*bend*cos(1.8*t);
        Vec3 across=vec3_add(vec3_scale(axes[0],-p->s+slope*p->c),vec3_scale(axes[1],p->c+slope*p->s));
        double radius=.5*(fabs(vec3_dot(dx,across))+fabs(vec3_dot(dy,across)))/(unit*p->half_width);
        if(!isfinite(radius))continue;
        double step=fmax(.015,radius);
        double derivative=(score_height(x+step,f->lip)-score_height(x-step,f->lip))/(2*step);
        double scale=fmin(.0806,.26*p->half_width)*p->force*gap*fmin(1,p->half_length-fabs(t));
        g=vec3_add(g,vec3_scale(across,derivative*scale/p->half_width));
    }
    if(!(vec3_length(g)>1e-10))return;
    Vec3 n=hit->shadingNormal;
    Vec3 base=out->hasMicrodetailNormal?out->microdetailShadingNormal:n;
    g=vec3_sub(g,vec3_scale(n,vec3_dot(n,g)));
    Vec3 result=vec3_normalize(vec3_sub(base,g));
    if(vec3_dot(result,hit->geometricNormal)>1e-6) {
        out->microdetailShadingNormal=result;
        out->hasMicrodetailNormal=true;
    }
}
