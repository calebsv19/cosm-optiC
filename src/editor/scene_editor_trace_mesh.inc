#include "render/runtime_use_trace.h"
/* Split both incident faces of each selected edge. Corners interpolate per
 * face, so chart seams remain independent while positions share one index. */
typedef struct TraceEdge {int a,b,mid;} TraceEdge;
#include "scene_editor_stock_clearance.h"
static const char *const trace_keys[]={"a","b","c"};
static const char *const trace_axes[]={"x","y","z"};
static Vec3 trace_vec(json_object *v){
    return vec3(stock_number(document_member(v,"x")),stock_number(document_member(v,"y")),stock_number(document_member(v,"z")));
}
static json_object *trace_point(Vec3 v){
    json_object *p=json_object_new_object();
    double x[]={v.x,v.y,v.z};
    for(int i=0;i<3;i++)json_object_object_add(p,trace_axes[i],json_object_new_double(x[i]));
    return p;
}
static json_object *trace_corner(json_object *a,json_object *b){
    json_object *u=document_member(a,"uv"),*v=document_member(b,"uv");
    if(!json_object_is_type(u,json_type_array)||!json_object_is_type(v,json_type_array))return NULL;
    Vec3 n=vec3_add(trace_vec(document_member(a,"normal")),trace_vec(document_member(b,"normal")));
    Vec3 t=vec3_add(trace_vec(document_member(a,"tangent")),trace_vec(document_member(b,"tangent")));
    if(!(vec3_length(n)>1e-7 && vec3_length(t)>1e-7))return NULL;
    n=vec3_normalize(n);t=vec3_sub(t,vec3_scale(n,vec3_dot(t,n)));
    if(!(vec3_length(t)>1e-7))return NULL;
    json_object *out=material_clone(a),*uv=json_object_new_array();
    for(int j=0;j<2;j++){
        double x=.5*(stock_number(json_object_array_get_idx(u,j))+stock_number(json_object_array_get_idx(v,j)));
        if(!isfinite(x)){json_object_put(out);json_object_put(uv);return NULL;}
        json_object_array_add(uv,json_object_new_double(x));
    }
    json_object_object_add(out,"uv",uv);
    json_object_object_add(out,"normal",trace_point(n));
    json_object_object_add(out,"tangent",trace_point(vec3_normalize(t)));
    return out;
}
static bool trace_indices(json_object *face,TraceFace *f,int n){
    for(int j=0;j<3;j++){
        json_object *id=document_member(face,trace_keys[j]);
        if(!json_object_is_type(id,json_type_int))return false;
        int64_t k=json_object_get_int64(id);
        if(k<0 || k>=n)return false;
        f->v[j]=(int)k;
    }
    return true;
}
#include "scene_editor_exposure_chart.inc"
static bool trace_refine(json_object *mesh,const ExposureChart *chart,const TraceLog *log,int levels,int (*parents)[2]){
    json_object *faces=document_member(mesh,"triangles"),*vertices=document_member(mesh,"vertices");
    json_object *corners=document_member(document_member(mesh,"surface_attributes"),"corners");
    if(!json_object_is_type(faces,json_type_array)||!json_object_is_type(corners,json_type_array) ||
       json_object_array_length(faces)>64000 || json_object_array_length(corners)!=3*json_object_array_length(faces))return false;
    int n=(int)json_object_array_length(vertices),m=(int)json_object_array_length(faces);
    TraceEdge *edges=calloc(131072,sizeof *edges);
    if(!edges)return false;
    bool ok=false;
    for(int level=0;level<levels;level++){
        memset(edges,0,131072*sizeof *edges);
        if(chart && m>=3072)break;
        int old=m,added=0;
        for(int i=0;i<old;i++){
            TraceFace f;
            if(!trace_indices(json_object_array_get_idx(faces,i),&f,n))goto done;
            if(chart && !exposure_overlap(chart,corners,i))continue;
            double best=0;int split=-1;
            for(int j=0;j<3;j++){
                Vec3 a=trace_vec(json_object_array_get_idx(vertices,f.v[j]));
                Vec3 b=trace_vec(json_object_array_get_idx(vertices,f.v[(j+1)%3]));
                double len=vec3_length(vec3_sub(a,b));if(len<=best)continue;
                if(chart){best=len;split=j;continue;}
                Vec3 center=vec3_scale(vec3_add(a,b),.5);
                double p[]={center.x,center.y,center.z};
                for(unsigned k=0;k<log->count;k++){
                    const UseTrace *t=log->items+k;
                    if(t->cut*t->load>0 && len>t->radius*.65 &&
                       sqrt(trace_distance2(t,p))*t->radius<t->radius+len*.5){
                        best=len;split=j;
                    }
                }
            }
            if(split<0)continue;
            int a=f.v[split],b=f.v[(split+1)%3];
            if(a>b){int tmp=a;a=b;b=tmp;}
            unsigned h=((unsigned)a*73856093u^(unsigned)b*19349663u)&131071;
            while(edges[h].mid && (edges[h].a!=a||edges[h].b!=b))h=(h+1)&131071;
            if(edges[h].mid)continue;
            if(n>=32000 || ++added>3000)goto done;
            Vec3 mid=vec3_scale(vec3_add(trace_vec(json_object_array_get_idx(vertices,a)),
                                         trace_vec(json_object_array_get_idx(vertices,b))),.5);
            parents[n][0]=a;parents[n][1]=b;
            edges[h]=(TraceEdge){a,b,n++};
            json_object_array_add(vertices,trace_point(mid));
        }
        if(!added)break;
        for(int i=0;i<m;i++){
            json_object *face=json_object_array_get_idx(faces,i);
            TraceFace f;
            if(!trace_indices(face,&f,n))goto done;
            for(int j=0;j<3;j++){
                int k=(j+1)%3,a=f.v[j],b=f.v[k];
                if(a>b){int tmp=a;a=b;b=tmp;}
                unsigned h=((unsigned)a*73856093u^(unsigned)b*19349663u)&131071;
                while(edges[h].mid && (edges[h].a!=a||edges[h].b!=b))h=(h+1)&131071;
                if(!edges[h].mid)continue;
                if(m>=64000)goto done;
                json_object *middle=trace_corner(json_object_array_get_idx(corners,3*i+j),json_object_array_get_idx(corners,3*i+k));
                if(!middle)goto done;
                json_object *child=material_clone(face);
                json_object_object_add(child,trace_keys[j],json_object_new_int(edges[h].mid));
                json_object_object_add(face,trace_keys[k],json_object_new_int(edges[h].mid));
                json_object_array_add(faces,child);
                for(int c=0;c<3;c++)json_object_array_add(corners,json_object_get(c==j?middle:json_object_array_get_idx(corners,3*i+c)));
                json_object_array_put_idx(corners,3*i+k,middle);
                m++;i--;break;
            }
        }
    }
    json_object_object_add(mesh,"vertex_count",json_object_new_int(n));
    json_object_object_add(mesh,"triangle_count",json_object_new_int(m));
    ok=true;
done:
    free(edges);return ok;
}
/* First positive intersection from the original vertex along the inward
 * geometric normal. Exclude the source fan and refuse missing back faces. */
static double trace_thickness(Vec3 *p,TraceFace *faces,int m,int id,Vec3 dir){
    double nearest=INFINITY;
    for(int i=0;i<m;i++){
        int *v=faces[i].v;
        if(v[0]==id||v[1]==id||v[2]==id)continue;
        Vec3 a=p[v[0]],ab=vec3_sub(p[v[1]],a),ac=vec3_sub(p[v[2]],a);
        Vec3 h=vec3_cross(dir,ac);
        double det=vec3_dot(ab,h);
        if(fabs(det)<1e-16)continue;
        Vec3 s=vec3_sub(p[id],a);
        double u=vec3_dot(s,h)/det;
        if(u< -1e-8||u>1.00000001)continue;
        Vec3 cross=vec3_cross(s,ab);
        double v0=vec3_dot(dir,cross)/det;
        if(v0< -1e-8||v0+u>1.00000001)continue;
        double d=vec3_dot(ac,cross)/det;
        if(d>1e-8)nearest=fmin(nearest,d);
    }
    return nearest;
}
static bool trace_cut(json_object *mesh,const TraceLog *log,Vec3 *p,Vec3 *q,int n,const double *mask_depth,double mask_limit,bool interior){
    json_object *tri=document_member(mesh,"triangles"),*verts=document_member(mesh,"vertices");
    int m=(int)json_object_array_length(tri);
    TraceFace *faces=calloc(m,sizeof *faces);
    Vec3 *norm=calloc(n,sizeof *norm);
    bool ok=false;
    if(!faces||!norm)goto done;
    for(int i=0;i<m;i++){
        if(!trace_indices(json_object_array_get_idx(tri,i),faces+i,n))goto done;
        int *v=faces[i].v;
        Vec3 a=p[v[0]],u=vec3_cross(vec3_sub(p[v[1]],a),vec3_sub(p[v[2]],a));
        for(int k=0;k<3;k++)norm[v[k]]=vec3_add(norm[v[k]],u);
    }
    double before=0;
    for(int i=0;i<m;i++){
        int *v=faces[i].v;
        before+=vec3_dot(q[v[0]],vec3_cross(q[v[1]],q[v[2]]));
    }
    size_t tests=0;
    int hits[TRACE_COUNT]={0};
    for(int i=0;i<n;i++){
        double x[]={p[i].x,p[i].y,p[i].z},d=mask_depth?mask_depth[i]:0;
        for(unsigned j=0;j<log->count;j++){
            const UseTrace *t=log->items+j;
            double amount=t->cut*t->load*trace_mask(trace_distance2(t,x));
            /* Accumulate only on exposed stock. Depth already includes the
             * minimum across incident charts, so a closed seam remains pinned. */
            if(interior)amount*=mask_depth[i]/mask_limit;
            if(amount>1e-9)hits[j]++;
            d+=amount;
        }
        if(d<=1e-9)continue;
        if((tests+=m)>32000000 || !(vec3_length(norm[i])>1e-14))goto done;
        Vec3 dir=vec3_scale(vec3_normalize(norm[i]),-1);
        double thickness=trace_thickness(p,faces,m,i,dir);
        if(!isfinite(thickness))goto done;
        double limit=fmin(.004,.18*thickness)-vec3_length(vec3_sub(q[i],p[i]));
        if(!(limit>0) || (mask_depth && d>limit))goto done;
        q[i]=vec3_add(q[i],vec3_scale(dir,fmin(limit,d)));
        json_object_array_put_idx(verts,i,trace_point(q[i]));
    }
    for(unsigned i=0;i<log->count;i++)if(log->items[i].cut*log->items[i].load>0 && !hits[i])goto done;
    double after=0;
    for(int i=0;i<m;i++){
        int *v=faces[i].v;
        after+=vec3_dot(q[v[0]],vec3_cross(q[v[1]],q[v[2]]));
    }
    ok=after>0 && after<before && (!interior || stock_clearance(faces,m,p,q));
done:
    free(faces);free(norm);return ok;
}
