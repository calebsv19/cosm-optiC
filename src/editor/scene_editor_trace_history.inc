#include "render/runtime_use_trace.h"
static bool trace_preset(json_object *object,json_object *h,const char *name,bool optical_only){
    const char *keys[]={"from_x","from_y","from_z","to_x","to_y","to_z","trace_radius","trace_load","moisture","cut_mm"};
    if(!strcmp(name,"finish_trace")){
        if(document_member(h,"trace_radius"))return false;
        json_object *line=document_member(document_member(object,"extensions"),"line_drawing");
        json_object *b=document_member(line,"local_bounds");
        if(!b)return false;
        for(int j=0;j<3;j++){
            const char *axis=(const char *[]){"x","y","z"}[j];
            double lo=json_object_get_double(document_member(document_member(b,"min"),axis));
            double hi=json_object_get_double(document_member(document_member(b,"max"),axis));
            if(!(hi>lo))return false;
            double u=j==2?hi:(lo+hi)*.5,d=j?0:.15*(hi-lo);
            json_object_object_add(h,keys[j],json_object_new_double(u-d));
            json_object_object_add(h,keys[j+3],json_object_new_double(u+d));
        }
        json_object_object_add(h,"trace_radius",json_object_new_double(.012));
        json_object_object_add(h,"trace_load",json_object_new_double(.6));
        json_object_object_add(h,"moisture",json_object_new_double(.2));
        if(optical_only || document_member(h,"loss_mm"))json_object_object_add(h,"cut_mm",json_object_new_double(0));
        else if(family_stock(object,h)){
            json_object_object_add(h,"loss_mm",json_object_new_double(0));
            json_object_object_add(h,"cut_mm",json_object_new_double(0));
        }else return false;
        return true;
    }
    TraceLog log={0};
    if(!trace_read(h,&log)||!log.count)return false;
    json_object *saved=document_member(h,"trace_log");
    if(!strcmp(name,"finish_recall")){
        if(log.count<2 || log.items[log.count-1].load || log.items[log.count-1].water)return false;
        json_object *row=json_object_array_get_idx(saved,log.count-2);
        for(int i=0;i<10;i++)json_object_object_add(h,keys[i],json_object_get(document_member(row,keys[i])));
        if(document_member(row,"contact_source"))json_object_object_add(h,"contact_source",json_object_get(document_member(row,"contact_source")));
        else json_object_object_del(h,"contact_source");
        return !json_object_array_del_idx(saved,log.count-2,1);
    }
    if(log.count>=TRACE_COUNT || (!log.items[log.count-1].load && !log.items[log.count-1].water))return false;
    if(!saved){saved=json_object_new_array();json_object_object_add(h,"trace_log",saved);}
    json_object *entry=json_object_new_object();
    for(int i=0;i<10;i++)json_object_object_add(entry,keys[i],json_object_get(document_member(h,keys[i])));
    if(document_member(h,"contact_source")){
        json_object_object_add(entry,"contact_source",json_object_get(document_member(h,"contact_source")));
        json_object_object_del(h,"contact_source");
    }
    json_object_array_add(saved,entry);
    for(int i=7;i<10;i++)json_object_object_add(h,keys[i],json_object_new_double(0));
    return true;
}
