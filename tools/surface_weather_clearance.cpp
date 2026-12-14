// Local bake helper. Limit signed offsets against nonincident source triangles
// along each vertex's motion. Input/output are native arrays from the Python host.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>
#include <numeric>
#include <cstring>
#include <limits>

namespace {
using V = std::array<double,3>;
using Face = std::array<int64_t,3>;
V sub(V a,V b) {return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
V cross(V a,V b) {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
double dot(V a,V b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
struct Node {
    V lo,hi;
    int begin,end,left=-1,right=-1;
};
struct Tree {
    std::vector<V> points;
    std::vector<Face> faces;
    std::vector<Node> nodes;

    int build(int begin,int end) {
        int idx=static_cast<int>(nodes.size());
        V p=points[faces[begin][0]];
        Node n{p,p,begin,end};
        for (int i=begin;i<end;i++) for(auto id:faces[i]) for(int k=0;k<3;k++) {
            n.lo[k]=std::min(n.lo[k],points[id][k]);
            n.hi[k]=std::max(n.hi[k],points[id][k]);
        }
        nodes.push_back(n);
        if (end-begin>8) {
            V size=sub(n.hi,n.lo);
            int k=std::max_element(size.begin(),size.end())-size.begin();
            auto sum=[&](Face f){return points[f[0]][k]+points[f[1]][k]+points[f[2]][k];};
            int mid=(begin+end)/2;
            std::nth_element(faces.begin()+begin,faces.begin()+mid,faces.begin()+end,
                             [&](Face a,Face b){return sum(a)<sum(b);});
            n.left=build(begin,mid);
            n.right=build(mid,end);
            nodes[idx]=n;
        }
        return idx;
    }
    void limit(int idx,int id,V dir,double &distance) const {
        const Node &n=nodes[idx];
        V p=points[id];
        double near=0,far=distance;
        for (int k=0;k<3;k++) {
            if (dir[k]==0) {
                if (p[k]<n.lo[k] || p[k]>n.hi[k]) return;
                continue;
            }
            double a=(n.lo[k]-p[k])/dir[k],b=(n.hi[k]-p[k])/dir[k];
            near=std::max(near,std::min(a,b));
            far=std::min(far,std::max(a,b));
            if (far<near) return;
        }
        if (n.left>=0) {
            limit(n.left,id,dir,distance);
            limit(n.right,id,dir,distance);
            return;
        }
        for(int j=n.begin;j<n.end;j++) {
            Face f=faces[j];
            if (f[0]==id || f[1]==id || f[2]==id) continue;
            V a=points[f[0]],e=sub(points[f[1]],a),g=sub(points[f[2]],a);
            V h=cross(dir,g),s=sub(p,a),q=cross(s,e);
            double det=dot(e,h);
            if(std::abs(det)<=1e-13*std::sqrt(dot(e,e)*dot(g,g))) continue;
            double u=dot(s,h)/det,v=dot(dir,q)/det,t=dot(g,q)/det;
            if(u>=-1e-10 && v>=-1e-10 && u+v<=1+1e-10 && t>=0)
                distance=std::min(distance,t);
        }
    }
};
template<class T> bool read(std::vector<T> &a) {
    return fread(a.data(),sizeof(T),a.size(),stdin)==a.size();
}
}
int main(int argc,char **argv) {
    const bool thickness=argc==2 && !std::strcmp(argv[1],"--thickness");
    if (argc!=1 && !thickness) return 1;
    int64_t nv,nf;
    if (fread(&nv,8,1,stdin)!=1 || fread(&nf,8,1,stdin)!=1 ||
        nv<4 || nv>2000000 || nf<4 || nf>1000000) return 1;
    Tree tree;
    tree.points.resize(nv);
    tree.faces.resize(nf);
    std::vector<V> directions(nv);
    std::vector<double> heights(nv);
    if (!read(tree.points) || !read(tree.faces) || !read(directions) || !read(heights)) return 1;
    for (auto f:tree.faces) for(auto k:f) if (k<0 || k>=nv) return 1;
    tree.build(0,nf);
    // Opposite walls each retain more than half their separation.
    constexpr double fraction=.35;
    for(int i=0;i<nv;i++) {
        double &h=heights[i];
        if (thickness) {
            V inward=directions[i];
            for(double &v:inward) v=-v;
            h=std::numeric_limits<double>::infinity();
            tree.limit(0,i,inward,h);
            continue;
        }
        if(h==0) continue;
        V dir=directions[i];
        if (h<0) for(double &v:dir) v=-v;
        double dist=std::abs(h)/fraction;
        tree.limit(0,i,dir,dist);
        if(dist<std::abs(h)/fraction) h=std::copysign(dist*fraction,h);
    }
    return fwrite(heights.data(),sizeof(double),nv,stdout)==size_t(nv)?0:1;
}
