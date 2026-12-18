#pragma once
#include <json-c/json.h>
#include <math.h>
/* Ordered strokes in local metres, persisted independently of any camera. */
enum { TRACE_COUNT=8 };
typedef struct UseTrace {double a[3],b[3],radius,load,water,cut;int print;} UseTrace;
typedef struct TraceLog {UseTrace items[TRACE_COUNT];unsigned count;} TraceLog;
static inline int trace_read_one(json_object *row,UseTrace *t){
    const char *keys[]={"from_x","from_y","from_z","to_x","to_y","to_z","trace_radius","trace_load","moisture","cut_mm"};
    double x[10];
    for(int i=0;i<10;i++){
        json_object *v=NULL;
        if(!json_object_object_get_ex(row,keys[i],&v) ||
           !(json_object_is_type(v,json_type_int)||json_object_is_type(v,json_type_double)))return 0;
        x[i]=json_object_get_double(v);
        if(!isfinite(x[i]) || fabs(x[i])>1000)return 0;
    }
    if(x[6]<.0001 || x[6]>1 || x[7]<0 || x[7]>1 || x[8]<0 || x[8]>1 || x[9]<0 || x[9]>4)return 0;
    for(int i=0;i<3;i++){t->a[i]=x[i];t->b[i]=x[i+3];}
    json_object *src=NULL;
    t->print=json_object_object_get_ex(row,"contact_source",&src);
    if(t->print && (!json_object_is_type(src,json_type_string)||x[9]!=0))return 0;
    t->radius=x[6];t->load=x[7];t->water=x[8];t->cut=x[9]*.001;
    return 1;
}
static inline int trace_read(json_object *h,TraceLog *log){
    json_object *saved=NULL,*v=NULL;
    log->count=0;
    if(json_object_object_get_ex(h,"trace_log",&saved)){
        if(!json_object_is_type(saved,json_type_array)||json_object_array_length(saved)>=TRACE_COUNT)return 0;
        for(unsigned i=0;i<json_object_array_length(saved);i++)
            if(!trace_read_one(json_object_array_get_idx(saved,i),&log->items[log->count++]))return 0;
    }
    if(!json_object_object_get_ex(h,"trace_radius",&v))return !log->count;
    return trace_read_one(h,&log->items[log->count++]);
}
static inline double trace_distance2(const UseTrace *t,const double x[3]){
    double num=0,den=0,d=0;
    for(int j=0;j<3;j++){
        double a=t->b[j]-t->a[j];num+=a*(x[j]-t->a[j]);den+=a*a;
    }
    double u=den>1e-18?fmin(1.,fmax(0.,num/den)):0;
    for(int j=0;j<3;j++){
        double v=x[j]-t->a[j]-u*(t->b[j]-t->a[j]);d+=v*v;
    }
    return d/(t->radius*t->radius);
}
static inline double trace_mask(double d){
    double t=fmax(0.,1.-d);
    return t*t;
}
static inline void trace_state(const TraceLog *log,const double x[3],double *wear,double *wet){
    *wear=*wet=0;
    for(unsigned i=0;i<log->count;i++){
        const UseTrace *t=log->items+i;
        double d=trace_distance2(t,x),a=t->load*trace_mask(d);
        if(t->print && fabs(x[2]-t->a[2])>.0005)continue;
        *wear+=(1.-*wear)*a;
        *wet*=1.-a;
        double deposit=trace_mask(.25*d)*(.42+.58*(*wear));
        if(t->print){
            double ring=(sqrt(d)-.96)*8;
            deposit=(.24*trace_mask(d)+.85*exp(-ring*ring))*trace_mask(.3*d);

        }
        *wet+=(1.-*wet)*t->water*deposit;
    }
}
