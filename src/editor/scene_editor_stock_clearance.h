#pragma once
#include "math/vec3.h"
#include <stdbool.h>
#include <stdlib.h>
typedef struct TraceFace {int v[3];} TraceFace;
/* Triangle separating-axis test. Include in-plane edge normals for
 * coplanar pairs. Touching disjoint faces are conservatively rejected. */
static bool stock_separated(const Vec3 a[3],const Vec3 b[3],Vec3 axis){
    double len=vec3_length(axis);
    if(!(len>1e-22))return false;
    double lo=INFINITY,hi=-INFINITY,low=INFINITY,high=-INFINITY;
    for(int k=0;k<3;k++){
        double x=vec3_dot(a[k],axis),y=vec3_dot(b[k],axis);
        lo=fmin(lo,x);hi=fmax(hi,x);low=fmin(low,y);high=fmax(high,y);
    }
    return hi+len*1e-11<low || high+len*1e-11<lo;
}
static bool stock_disjoint(const Vec3 a[3],const Vec3 b[3]){
    Vec3 u[3],v[3];
    for(int j=0;j<3;j++){
        u[j]=vec3_sub(a[(j+1)%3],a[j]);
        v[j]=vec3_sub(b[(j+1)%3],b[j]);
    }
    Vec3 n=vec3_cross(u[0],u[1]),m=vec3_cross(v[0],v[1]);
    if(stock_separated(a,b,n)||stock_separated(a,b,m))return true;
    for(int j=0;j<3;j++){
        if(stock_separated(a,b,vec3_cross(n,u[j])) || stock_separated(a,b,vec3_cross(m,v[j])))return true;
        for(int k=0;k<3;k++)if(stock_separated(a,b,vec3_cross(u[j],v[k])))return true;
    }
    return false;
}
typedef struct StockBox {double lo[3],hi[3];bool moved;} StockBox;
static bool stock_clearance(const TraceFace *faces,int count,const Vec3 *p,const Vec3 *q){
    StockBox *box=calloc(count,sizeof *box);
    if(!box)return false;
    for(int i=0;i<count;i++)for(int j=0;j<3;j++){
        int k=faces[i].v[j];
        double xyz[]={q[k].x,q[k].y,q[k].z};
        if(vec3_length(vec3_sub(p[k],q[k]))>1e-12)box[i].moved=true;
        for(int t=0;t<3;t++){
            if(!j || xyz[t]<box[i].lo[t])box[i].lo[t]=xyz[t];
            if(!j || xyz[t]>box[i].hi[t])box[i].hi[t]=xyz[t];
        }
    }
    bool valid=true;
    size_t budget=32000000;
    for(int i=0;i<count && valid;i++)if(box[i].moved)for(int j=0;j<count;j++){
        if(j==i || (j<i && box[j].moved))continue;
        if(!budget--){valid=false;break;}
        bool skip=false;
        for(int k=0;k<3;k++)
            if(box[i].hi[k]<box[j].lo[k] || box[j].hi[k]<box[i].lo[k]){skip=true;break;}
        if(skip)continue;
        Vec3 a[3],b[3];
        for(int k=0;k<3;k++){
            a[k]=q[faces[i].v[k]];b[k]=q[faces[j].v[k]];
            for(int t=0;t<3;t++)if(faces[i].v[k]==faces[j].v[t])skip=true;
        }
        if(!skip && !stock_disjoint(a,b)){valid=false;break;}
    }
    free(box);
    return valid;
}
