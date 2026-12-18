/* Called under detail_guard. Rank per frame, never by arrival order.
 * A continuous score cutoff fades expensive upgrades to their base before
 * crossing. The guard band permits prefetch at zero visible weight. */
typedef struct DetailBid {
    int index;
    double score;
    size_t bytes, slots;
} DetailBid;
static DetailBid detail_bids[MAX_OBJECTS];
static size_t sampling_unique_bytes(const SurfaceSampling *samples);
static int detail_compare(const void *a,const void *b) {
    const DetailBid *x=a,*y=b;
    return x->score==y->score ? x->index-y->index : (x->score>y->score ? -1:1);
}
static int detail_admit(Vec3 eye,double zoom,double pixels,int lane, const RuntimeCameraProjector3D *view) {
    int n=0;
    size_t available=sampling_budget(),slots=SAMPLING_CACHE_MAX_ENTRIES;
    size_t used=sampling_unique_bytes(sampling);
    available=available>used?available-used:0;
    for(int i=0;i<MAX_OBJECTS;i++) {
        SurfaceSampling *s=sampling+i;
        if(slots && s->material_resource)slots--;
        for(int c=0;c<4;c++)if(slots && s->image_resources[c])slots--;
        CameraDetail *d=s->camera;
        if(!d)continue;
        const Binding *b=bindings+i;
        Vec3 at=vec3_scale(vec3(b->position[0],b->position[1],b->position[2]),b->world_scale);
        double range=lane?450.*b->world_scale/fmax(.001,pixels):
            fmax(0.,vec3_length(vec3_sub(at,eye))-d->reach_m)/zoom;
        /* Keep a soft peripheral margin for indirect paths. A bound that
         * straddles an edge is still fully eligible. */
        if(view) {
            Vec3 offset=vec3_sub(at,eye);
            double z=vec3_dot(offset,view->forward);
            double margin=fmax(0.,-z-d->reach_m);
            margin=fmax(margin,fabs(vec3_dot(offset,view->right))-d->reach_m-fmax(0.,z)*view->tanHalfFovX);
            margin=fmax(margin,fabs(vec3_dot(offset,view->up))-d->reach_m-fmax(0.,z)*view->tanHalfFovY);
            range+=margin;
        } else if(lane) {
            double gap=fmax(0.,vec3_length(vec3_sub(at,eye))-d->reach_m);
            range+=.45*fmax(0.,gap-range);
        }
        double guard=d->far_m*(lane?1.45:1.12);
        double score=sqrt(d->priority)*fmax(0.,guard-range);
        DetailBid bid={i,score,0,0};
        for(int c=0;c<4;c++)if(d->images[c]){
            unsigned shift=s->resident_mip-d->finest;
            bid.bytes+=sampling_pyramid_bytes(s->images[c].width<<shift,s->images[c].height<<shift,4);
            bid.slots++;
        }
        d->blend[lane]=range>=guard?-1.:detail_weight(range,d->near_m,d->far_m);
        if(d->blend[1-lane]>=0) {
            available=available>=bid.bytes?available-bid.bytes:0;
            slots=slots>=bid.slots?slots-bid.slots:0;
            bid.bytes=bid.slots=0;
        }
        detail_bids[n++]=bid;
    }
    qsort(detail_bids,n,sizeof(DetailBid),detail_compare);
    double cutoff=0;
    for(int k=0;k<n;k++){
        DetailBid b=detail_bids[k];
        CameraDetail *d=sampling[b.index].camera;
        if(d->blend[lane]<0)continue;
        if(cutoff || b.bytes>available || b.slots>slots){
            if(!cutoff)cutoff=b.score;
            d->blend[lane]=-1;
        }else {available-=b.bytes;slots-=b.slots;}
    }
    for(int k=0;k<n;k++){
        DetailBid b=detail_bids[k];
        CameraDetail *d=sampling[b.index].camera;
        if(d->blend[lane]>0)d->blend[lane]*=detail_weight(cutoff-b.score,-1.25,0.);
    }
    return n;
}
