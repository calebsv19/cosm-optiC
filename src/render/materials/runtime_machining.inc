/* Opt-in steel over a filtered surface history. Direction lives in rest space,
 * independently of UV chart rotation, vertex density and normal smoothing. */
typedef struct Machining {
    double steel,strength,finish,f0,pitch,center[3];
    bool turned;
    Vec3 axis;
} Machining;

static bool machining_read(json_object *o,Machining *m) {
    double az,el,unit,turned;
    if (!json_object_is_type(o,json_type_object) ||
        !json_object_is_type(field(o,"version"),json_type_int) ||
        json_object_get_int(field(o,"version"))!=1 ||
        !number(field(o,"steel"),&m->steel) || m->steel<0 || m->steel>1 ||
        !number(field(o,"strength"),&m->strength) || m->strength<0 || m->strength>1 ||
        !number(field(o,"azimuth"),&az) || fabs(az)>360 ||
        !number(field(o,"elevation"),&el) || fabs(el)>90 ||
        !number(field(o,"turned"),&turned) || turned<0 || turned>1 ||
        !number(field(o,"finish"),&m->finish) || m->finish<.08 || m->finish>1 ||
        !number(field(o,"f0"),&m->f0) || m->f0<.01 || m->f0>.98 ||
        !number(field(o,"unit"),&unit) || unit<=0 || unit>10000 ||
        !number(field(o,"pitch"),&m->pitch) || fabs(m->pitch)>1000 ||
        !vector(o,"center",m->center,3)) return false;
    az*=.017453292519943295; el*=.017453292519943295;
    m->axis=vec3(cos(az)*cos(el),sin(az)*cos(el),sin(el));
    m->turned=turned>=.5;
    m->pitch*=unit/6.283185307179586;
    return true;
}
static void machining_apply(const Machining *m,const Binding *b,const HitInfo3D *hit,
                            const double moments[2],RuntimeMaterialPayload3D *out) {
    if (!(m->steel>0)) return;
    out->machined=true;
    out->steelArea=m->steel*fmin(1,fmax(0,moments[0]));
    double fresh=moments[0]>1e-8 ? fmin(1,fmax(0,moments[1]/moments[0])) : 0;
    out->steelRoughness=fmax(.08,m->finish*(1-.45*fresh));
    out->steelF0=m->f0;
    out->brushStrength=0;
    if (!(m->strength>0 && out->steelArea>0 && b->world_scale>0)) return;
    Vec3 basis[3];
    double coord[3];
    Vec3 delta=vec3_sub(vec3_scale(hit->position,1/b->world_scale),
                        vec3(b->position[0],b->position[1],b->position[2]));
    for(int i=0;i<3;i++) {
        if (!(fabs(b->scale[i])>1e-12)) return;
        basis[i]=vec3(b->basis[i][0],b->basis[i][1],b->basis[i][2]);
        coord[i]=vec3_dot(delta,basis[i])/b->scale[i]-m->center[i];
    }
    Vec3 t=m->axis;
    if (m->turned) {
        Vec3 around=vec3_cross(t,vec3(coord[0],coord[1],coord[2]));
        if (!(vec3_length(around)>1e-10)) return;
        t=vec3_add(around,vec3_scale(t,m->pitch));
    }
    Vec3 world=vec3_add(vec3_scale(basis[0],t.x*b->scale[0]),
        vec3_add(vec3_scale(basis[1],t.y*b->scale[1]),vec3_scale(basis[2],t.z*b->scale[2])));
    if (!(vec3_length(world)>1e-12)) return;
    out->machiningDirection=vec3_normalize(world);
    out->brushStrength=m->strength;
}
