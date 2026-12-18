static bool structure_bind(json_object *row,SurfaceSampling *s){
    json_object *nodes=field(field(row,"surface_graph"),"nodes");
    if(!json_object_is_type(nodes,json_type_array)||json_object_array_length(nodes)>CORE_SURFACE_GRAPH_MAX_NODES)return false;
    for(unsigned i=0;i<json_object_array_length(nodes);i++){
        int kind=structure_kind(json_object_get_string(field(json_object_array_get_idx(nodes,i),"kind")));
        if(!kind)continue;
        if((kind<=FIELD_RAY && s->grain.family!=1) || (kind==FIELD_YARN && s->grain.family!=4) ||
           (kind==FIELD_PORE && s->grain.family!=5) || (kind==FIELD_CONTACT && !s->history.stock.radius) ||
           (kind>=FIELD_TRACE && !s->history.traces.count))return false;
        s->generator[i]=(unsigned char)kind;
    }
    return true;
}
static double structure_value(const SurfaceSampling *s,int k,const CoreSurfaceGraphQuery *q){
    const double *x=q->position[0];
    if(k==FIELD_CONTACT){
        double pull[3];return stock_exposure(&s->history.stock,x,pull);
    }
    if(k>=FIELD_TRACE){
        double wear,wet;trace_state(&s->history.traces,x,&wear,&wet);
        return k==FIELD_TRACE?wear:wet;
    }
    const FibreFinish *g=&s->grain;
    double rho=0,weight=0,sum=0;
    for(int i=0;i<3;i++){
        if(!isfinite(x[i])||fabs(x[i])>1e8)return 0;
        rho=fmax(rho,hypot(q->dx[0][i],q->dy[0][i])/g->pitch);
    }
    double keep=q->unbounded?0:1./(1.+16*rho*rho);
    const double mean[]={0,.24609375,.16118,.34,.02417};
    if(!keep)return mean[k];
    for(int i=0;i<3;i++){
        double c=q->normal[0][i],t=0;
        double w=g->family==1?(i==g->axis):c*c*c*c;
        if(!w)continue;
        sum+=w*material_profile(g,x,(i+1)%3,(i+2)%3,&t,k);
        weight+=w;
    }
    return weight>0?mean[k]+keep*(sum/weight-mean[k]):mean[k];
}
