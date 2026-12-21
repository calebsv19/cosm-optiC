#pragma once
#include "runtime_spectral_glass.h"
#include "runtime_spectral_surface_map_internal.h"
#include <stdlib.h>
#include <string.h>

/* Scene triangle indices are stable for the lifetime of a map. Connect only
 * oppositely traversed, exactly shared edges of the same coplanar receiver. */


typedef struct {
    Vec3 a,b;
    int primitive,face,side;
    bool reversed;
} ReceiverEdge;

static int receiver_point_cmp(Vec3 a,Vec3 b) {
    if (a.x!=b.x) return a.x<b.x?-1:1;
    if (a.y!=b.y) return a.y<b.y?-1:1;
    return (a.z>b.z)-(a.z<b.z);
}

static int receiver_edge_cmp(const void *left,const void *right) {
    const ReceiverEdge *a=left,*b=right;
    if (a->primitive!=b->primitive) return a->primitive<b->primitive?-1:1;
    int c=receiver_point_cmp(a->a,b->a);
    return c ? c : receiver_point_cmp(a->b,b->b);
}

static int receiver_root(SpectralMeshPatch *p,int i) {
    while (p[i].root!=i) {
        p[i].root=p[p[i].root].root;
        i=p[i].root;
    }
    return i;
}

static const RuntimeSpectralPathMaterial *receiver_row(const RuntimeSpectralPencil *p,const char *id) {
    for (int k=0;k<p->surface_path.material_count;++k) {
        const RuntimeSpectralPathMaterial *row=&p->surface_path.materials[k];
        if (spectral_receiver(row) && !strcmp(row->object_id,id)) return row;
    }
    return NULL;
}

static bool receiver_patches(RuntimeSpectralSurfaceMap *m,const RuntimeSpectralPencil *p,
                             const RuntimeScene3D *scene) {
    if (!p->surface_path.enabled) return true;
    int count=scene->triangleMesh.triangleCount;
    size_t faces=0;
    for (int i=0;i<scene->primitiveCount;++i) {
        const RuntimePrimitive3D *prim=&scene->primitives[i];
        if (prim->kind!=RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH ||
            !receiver_row(p,prim->source.objectId)) continue;
        size_t before=faces;
        for (int j=0;j<count;++j) if (RUNTIME_FACE_AT(&scene->triangleMesh,j)->primitiveIndex==i) ++faces;
        if (before==faces) return false;
    }
    if (!faces) return true;
    SpectralMeshPatch *patch=m->patches=calloc((size_t)count,sizeof(*patch));
    if (!patch) return false;
    ReceiverEdge *edges=calloc(3*faces,sizeof(*edges));
    if (!edges) return false;
    size_t n=0;
    for (int i=0;i<count;++i) {
        const RuntimeTriangle3D *t=RUNTIME_FACE_AT(&scene->triangleMesh,i);
        int k=t->primitiveIndex;
        if (k<0 || k>=scene->primitiveCount ||
            scene->primitives[k].kind!=RUNTIME_PRIMITIVE_3D_KIND_TRIANGLE_MESH ||
            !receiver_row(p,scene->primitives[k].source.objectId)) continue;
        Vec3 v[]={t->p0,t->p1,t->p2};
        patch[i]=(SpectralMeshPatch){i,-1,-1,7};
        for (int j=0;j<3;++j) {
            Vec3 a=v[j],b=v[(j+1)%3];
            bool reverse=receiver_point_cmp(a,b)>0;
            edges[n++]=(ReceiverEdge){reverse?b:a,reverse?a:b,k,i,j,reverse};
        }
    }
    qsort(edges,n,sizeof(*edges),receiver_edge_cmp);
    for (size_t i=0,j;i<n;i=j) {
        for (j=i+1;j<n && !receiver_edge_cmp(edges+i,edges+j);++j) {}
        if (j-i!=2) continue;
        ReceiverEdge a=edges[i],b=edges[i+1];
        if (a.reversed==b.reversed ||
            vec3_length(vec3_sub(RUNTIME_FACE_AT(&scene->triangleMesh,a.face)->normal,RUNTIME_FACE_AT(&scene->triangleMesh,b.face)->normal))>1e-10) continue;
        int x=receiver_root(patch,a.face),y=receiver_root(patch,b.face);
        if (x!=y) patch[x>y?x:y].root=x<y?x:y;
        patch[a.face].boundary &= ~(1u<<a.side);
        patch[b.face].boundary &= ~(1u<<b.side);
    }
    for (size_t i=0;i<n;++i) {
        if (edges[i].side) continue;
        int f=edges[i].face,r=receiver_root(patch,f);
        patch[f].root=r;
        if (patch[f].boundary) {
            patch[f].next=patch[r].first;
            patch[r].first=f;
        }
    }
    free(edges);
    return true;
}

/* Integrate the normalized quadratic kernel over a planar patch by Green's
 * theorem. In unit-radius coordinates the radial flux field is
 * x(1-|x|²/2)/pi inside the disk and x/(2 pi |x|²) outside. Split each
 * oriented boundary segment at the circle. Interior diagonals cancel. */
static double receiver_edge_mass(Vec3 a,Vec3 b,Vec3 normal) {
    Vec3 d=vec3_sub(b,a);
    double dd=vec3_dot(d,d);
    if (!(dd>0)) return 0;
    double mid=-vec3_dot(a,d)/dd;
    Vec3 nearest=vec3_add(a,vec3_scale(d,mid));
    double span=sqrt(fmax(0,1-vec3_dot(nearest,nearest))/dd);
    double cuts[]={0,fmin(1,fmax(0,mid-span)),fmin(1,fmax(0,mid+span)),1};
    double total=0;
    for (int k=0;k<3;++k) {
        if (cuts[k+1]<=cuts[k]) continue;
        Vec3 u=vec3_add(a,vec3_scale(d,cuts[k]));
        Vec3 v=vec3_add(a,vec3_scale(d,cuts[k+1]));
        double cross=vec3_dot(normal,vec3_cross(u,v)),dot=vec3_dot(u,v);
        total+=k==1 ? cross*(1-(vec3_dot(u,u)+dot+vec3_dot(v,v))/6) : .5*atan2(cross,dot);
    }
    return total/M_PI;
}

static double receiver_mass(const RuntimeSpectralSurfaceMap *m,const RuntimeScene3D *scene,
                            int root,Vec3 center,double radius) {
    double mass=0;
    for (int i=m->patches[root].first;i>=0;i=m->patches[i].next) {
        const RuntimeTriangle3D *face=RUNTIME_FACE_AT(&scene->triangleMesh,i);
        Vec3 v[]={face->p0,face->p1,face->p2};
        for (int k=0;k<3;++k) if (m->patches[i].boundary & (1u<<k))
            mass+=receiver_edge_mass(vec3_scale(vec3_sub(v[k],center),1/radius),
                                    vec3_scale(vec3_sub(v[(k+1)%3],center),1/radius),RUNTIME_FACE_AT(&scene->triangleMesh,root)->normal);
    }
    return mass;
}

static int receiver_frame(const RuntimeSpectralSurfaceMap *m,const RuntimeScene3D *s,
                          const RuntimeSpectralPathReadout *hit,RuntimePlane3D *frame) {
    int i=hit->receiver_triangle;
    if (!m->patches || i<0 || i>=s->triangleMesh.triangleCount ||
        RUNTIME_FACE_AT(&s->triangleMesh, i)->primitiveIndex!=hit->primitive) return -1;
    int root=m->patches[i].root;
    const RuntimeTriangle3D *t=RUNTIME_FACE_AT(&s->triangleMesh,root);
    frame->origin=t->p0;
    frame->axisU=vec3_normalize(vec3_sub(t->p1,t->p0));
    frame->axisV=vec3_cross(t->normal,frame->axisU);
    frame->normal=t->normal;
    return root;
}
