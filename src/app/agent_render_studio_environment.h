#ifndef AGENT_RENDER_STUDIO_ENVIRONMENT_H
#define AGENT_RENDER_STUDIO_ENVIRONMENT_H
#include "app/agent_render_request_internal.h"

static bool studio_number(json_object *value,double lo,double hi,double *out) {
    if (!json_object_is_type(value,json_type_double) && !json_object_is_type(value,json_type_int)) return false;
    *out=json_object_get_double(value);
    return *out>=lo && *out<=hi;
}

static bool studio_triplet(json_object *owner,const char *key,double limit,Vec3 *rgb) {
    json_object *a=NULL;
    return json_object_object_get_ex(owner,key,&a) && json_object_is_type(a,json_type_array) &&
           json_object_array_length(a)==3 &&
           studio_number(json_object_array_get_idx(a,0),0,limit,&rgb->x) &&
           studio_number(json_object_array_get_idx(a,1),0,limit,&rgb->y) &&
           studio_number(json_object_array_get_idx(a,2),0,limit,&rgb->z);
}

static bool studio_field(json_object *owner,const char *key,double lo,double hi,double *out) {
    json_object *v=NULL;
    return json_object_object_get_ex(owner,key,&v) && studio_number(v,lo,hi,out);
}

/* Compile angular coordinates to world-to-card projection rows once per request. */
static bool studio_card(json_object *o,double rotation,RuntimeStudioCard *card) {
    double az,el,roll,width,height,intensity;
    json_object *shape=NULL;
    if (!json_object_is_type(o,json_type_object) || json_object_object_length(o)!=9 ||
        !json_object_object_get_ex(o,"shape",&shape) || !json_object_is_type(shape,json_type_string) ||
        !studio_field(o,"azimuth",-360,360,&az) || !studio_field(o,"elevation",-90,90,&el) ||
        !studio_field(o,"roll",-360,360,&roll) || !studio_field(o,"width",1,160,&width) ||
        !studio_field(o,"height",1,160,&height) || !studio_field(o,"feather",.01,1,&card->feather) ||
        !studio_field(o,"intensity",0,64,&intensity) || !studio_triplet(o,"color",1,&card->radiance)) return false;
    const char *kind=json_object_get_string(shape);
    if (strlen(kind)!=(size_t)json_object_get_string_len(shape)) return false;
    card->ellipse=!strcmp(kind,"ellipse");
    if (!card->ellipse && strcmp(kind,"rectangle")) return false;
    const double rad=acos(-1)/180;
    az=(az+fmod(rotation,360))*rad;
    el*=rad;
    roll*=rad;
    card->axis=vec3(cos(el)*cos(az),cos(el)*sin(az),sin(el));
    Vec3 u=vec3(-sin(az),cos(az),0),v=vec3_cross(card->axis,u);
    Vec3 x=vec3_add(vec3_scale(u,cos(roll)),vec3_scale(v,sin(roll)));
    Vec3 y=vec3_cross(card->axis,x);
    card->horizontal=vec3_scale(x,1/tan(width*rad*.5));
    card->vertical=vec3_scale(y,1/tan(height*rad*.5));
    card->radiance=vec3_scale(card->radiance,intensity);
    return true;
}

static bool studio_options(json_object *o,RuntimeStudioEnvironment *env,double *rotation) {
    json_object *map=NULL,*angle=NULL;
    int fields=6;
    if (json_object_object_get_ex(o,"rotation_degrees",&angle)) {
        if (!studio_number(angle,-360000,360000,rotation)) return false;
        ++fields;
    }
    if (json_object_object_get_ex(o,"receivers",&map)) {
        if (!json_object_is_type(map,json_type_object) || !json_object_object_length(map) ||
            json_object_object_length(map)>RUNTIME_STUDIO_RECEIVER_LIMIT) return false;
        json_object_object_foreach(map,id,value) {
            int i=env->receiverCount++;
            if (!*id || strlen(id)>=sizeof(env->ids[i]) ||
                !studio_number(value,0,1,&env->weights[i])) return false;
            strcpy(env->ids[i],id);
        }
        ++fields;
    }
    json_object *gain=NULL;
    if (json_object_object_get_ex(o,"receiver_cards",&gain)) {
        if (!env->receiverCount || !studio_number(gain,0,1,&env->receiverCards)) return false;
        ++fields;
    }
    return json_object_object_length(o)==fields;
}

static bool studio_environment(json_object *o,RayTracingAgentRenderRequest *request,char *diag,size_t size) {
    RuntimeStudioEnvironment *env=&request->studio_environment;
    json_object *cards=NULL;
    double rotation=0;
    const char *text=json_object_to_json_string_ext(o,JSON_C_TO_STRING_PLAIN);
    if (request->inspection_preset!=RAY_TRACING_AGENT_RENDER_PRESET_GLASS_STUDIO ||
        !json_object_is_type(o,json_type_object) || !studio_options(o,env,&rotation) ||
        !text || strlen(text)>=sizeof(request->studio_environment_json) ||
        !studio_triplet(o,"lower",8,&env->lower) || !studio_triplet(o,"upper",8,&env->upper) ||
        !studio_triplet(o,"receiver",4,&env->receiver) ||
        !studio_field(o,"reflection",0,8,&env->reflection) ||
        !studio_field(o,"transmission",0,8,&env->transmission) ||
        !json_object_object_get_ex(o,"cards",&cards) || !json_object_is_type(cards,json_type_array) ||
        json_object_array_length(cards)>RUNTIME_STUDIO_CARD_LIMIT) {
        agent_render_request_set_diagf(diag,size,"studio_environment requires glass_studio, lower/upper RGB [0,8], "
            "receiver RGB [0,4], reflection/transmission [0,8] and 0-8 cards, optional rotation_degrees +/-360000 and 1-16 receivers by ID [0,1] with receiver_cards [0,1], under 4096 compact bytes");
        return false;
    }
    env->count=(int)json_object_array_length(cards);
    for (int i=0;i<env->count;++i) {
        if (!studio_card(json_object_array_get_idx(cards,i),rotation,&env->cards[i])) {
            agent_render_request_set_diagf(diag,size,"studio_environment.cards[%d] needs shape rectangle/ellipse, "
                "azimuth and roll +/-360, elevation +/-90, width/height 1-160 degrees, feather 0.01-1, "
                "color RGB [0,1], intensity 0-64 and no extra fields",i);
            return false;
        }
    }
    strcpy(request->studio_environment_json,text);
    env->enabled=true;
    return true;
}
#endif
