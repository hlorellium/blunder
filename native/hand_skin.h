#import "hand.h"

// Rest-space adjustments before skinning. The web and fingertip stay anchored.
// The back and sides of each knuckle round out as the finger closes.
typedef struct { V taper, bend; int joint; } BLContour;

static float fingerTaper=1;

static const BLContour *handContours(void) {
    static NSMutableData *storage;
    static dispatch_once_t once;
    dispatch_once(&once,^{
        storage=[NSMutableData dataWithLength:handModel.points*sizeof(BLContour)];
        BLContour *shape=storage.mutableBytes;
        for (int i=0;i<handModel.points;i++) {
            const HandPoint *p=&handModel.point[i];
            int j=p->joint[0];
            if (j>=20 || j%5==4) continue;
            const int *chain=bone[3-j/5];
            V v=xyz(p->at[0],p->at[1],p->at[2])*handSize;
            float best=INFINITY;
            for (int k=1;k<=3;k++) {
                V root=handModel.rest[chain[k]].p;
                V axis=handModel.rest[chain[k-1]].p-root;
                float t=simd_dot(v-root,axis)/simd_length_squared(axis);
                V radial=v-root-axis*fminf(1,fmaxf(0,t));
                float dist=simd_length_squared(radial);
                if (dist>=best) continue;
                best=dist;
                float along=k-t;
                float mask=band(.28f,1,along)*(1-band(2.35f,3,along));
                V side=radial*xyz(-.035f,-.015f,-.045f);
                int joint=t>.5f && k>1 ? k-1 : k;
                float near=1-band(0,.5f,fabsf(along-joint));
                V bulge=xyz(fminf(0,radial.x)*.04f,0,radial.z*.04f);
                shape[i]=(BLContour){mask*side,mask*near*bulge,chain[joint]};
            }
        }
    });
    return storage.bytes;
}

static void handFlex(const BLBones *bones, float *flex) {
    // The projected width across a flexed joint changes with the bend.
    memset(flex,0,HandJoints*sizeof(float));
    for (int i=0;i<4;i++) for (int k=1;k<=3;k++) {
        const int *chain=bone[i];
        V c=bones->joint[chain[k]].p;
        V a=simd_normalize(bones->joint[chain[k-1]].p-c);
        V b=simd_normalize(c-bones->joint[chain[k+1]].p);
        flex[chain[k]]=band(.06f,.95f,1-simd_dot(a,b));
    }
}

// Both buffers have one entry per point. Normals are area weighted.
static void deformHand(const BLBones *bones, V *at, V *normal) {
    memset(normal,0,handModel.points*sizeof(V));
    simd_quatf turn[HandJoints];
    V move[HandJoints];
    for (int i=0;i<HandJoints;i++) {
        Frame f=within(bones->joint[i],handModel.away[i]);
        turn[i]=f.q;
        move[i]=f.p;
    }
    float flex[HandJoints];
    handFlex(bones,flex);
    const BLContour *shape=handContours();
    for (int i=0;i<handModel.points;i++) {
        // Blend turns and moves together (dual quaternions), so bent joints keep their thickness.
        const HandPoint *p=&handModel.point[i];
        simd_float4 a=0, b=0, lead=turn[p->joint[0]].vector;
        for (int k=0;k<4 && p->weight[k]>0;k++) {
            simd_quatf q=turn[p->joint[k]];
            if (simd_dot(q.vector,lead)<0) q.vector=-q.vector;
            V m=move[p->joint[k]];
            a+=p->weight[k]*q.vector;
            b+=p->weight[k]*.5f*simd_mul(simd_quaternion(m.x,m.y,m.z,0.f),q).vector;
        }
        float size=simd_length(a);
        simd_quatf q={a/size}, d={b/size};
        V rest=xyz(p->at[0],p->at[1],p->at[2])*handSize;
        rest+=fingerTaper*shape[i].taper+flex[shape[i].joint]*shape[i].bend;
        at[i]=simd_act(q,rest)+2*simd_mul(d,simd_conjugate(q)).vector.xyz;
    }
    const int *index=handModel.index.bytes;
    for (int i=0;i<3*handModel.triangles;i+=3) {
        int a=handModel.corner[index[i]].point, b=handModel.corner[index[i+1]].point, c=handModel.corner[index[i+2]].point;
        V n=simd_cross(at[b]-at[a],at[c]-at[a]);
        normal[a]+=n; normal[b]+=n; normal[c]+=n;
    }
}
