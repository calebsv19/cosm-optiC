#include "../src/editor/scene_editor_stock_clearance.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    const TraceFace faces[]={{{0,1,2}},{{3,4,5}}};
    const Vec3 p[]={{0,0,0},{1,0,0},{0,1,0},{0,0,1},{1,0,1},{0,1,1}};
    Vec3 q[]={{0,0,0},{1,0,0},{0,1,0},{.2,.2,-1},{.2,.2,1},{.4,.2,1}};
    assert(!stock_clearance(faces,2,p,q));
    q[3]=vec3(.2,.2,0); q[4]=vec3(.2,.4,0); q[5]=vec3(.4,.2,0);
    assert(!stock_clearance(faces,2,p,q));
    q[3]=vec3(.6,.6,0); q[4]=vec3(.6,1,0); q[5]=vec3(1,.6,0);
    assert(stock_clearance(faces,2,p,q));
    q[3]=vec3(.5,.5,0);
    assert(!stock_clearance(faces,2,p,q));
    for(int i=3;i<6;i++)q[i].z=1e-6;
    assert(stock_clearance(faces,2,p,q));
    const TraceFace incident[]={{{0,1,2}},{{0,1,3}}};
    assert(stock_clearance(incident,2,p,q));
    q[3]=vec3(.3,.4,0);
    assert(!stock_clearance(incident,2,p,q));
    q[3]=vec3(.3,-.4,0);
    assert(stock_clearance(incident,2,p,q));
    const TraceFace fan[]={{{0,1,2}},{{0,3,4}}};
    q[4]=vec3(.3,.4,0);
    assert(!stock_clearance(fan,2,p,q));
    q[4]=vec3(.4,-.2,0);
    assert(stock_clearance(fan,2,p,q));
    puts("PASS crossing, coplanar overlap, gap, touch, separated layers, shared-edge folds and incident fans");
}
