// The fretting hand: a sculpted mesh over a real skeleton (hand/bake.py writes hand.bin).
// Bones never change length. A pose is only where the wrist is and how far each joint bends.
enum { HandJoints=25, HandAngles=27, WristJoint=24, Thumb=4 };
static const float handSize=.84f;    // of the scanned adult hand

typedef struct { V p; simd_quatf q; } Frame;
static V place(Frame f, V v) { return f.p+simd_act(f.q,v); }
static Frame within(Frame a, Frame b) { return (Frame){place(a,b.p),simd_mul(a.q,b.q)}; }
static Frame undo(Frame f) { simd_quatf q=simd_inverse(f.q); return (Frame){-simd_act(q,f.p),q}; }

// 0-2 where the wrist is, 3-5 how it is turned, then four angles a finger: spread, knuckle, middle, last.
// The thumb has five: spread, swing, twist, middle, last.
typedef struct { float a[HandAngles]; } BLPose;
typedef struct { Frame joint[HandJoints]; V pad[5]; } BLBones;   // pad: centre of the round fingertip

// Tip, last, middle and first bone, then the one inside the palm.
static const int bone[5][5]={{15,16,17,18,19},{10,11,12,13,14},{5,6,7,8,9},{0,1,2,3,4},{20,21,22,23,WristJoint}};
static const float tipLength[5]={2.12f*handSize,2.34f*handSize,2.22f*handSize,2.04f*handSize,2.42f*handSize};
static const float tipRadius[5]={.62f*handSize,.64f*handSize,.62f*handSize,.55f*handSize,.80f*handSize};
static const float boneRadius[5]={.80f*handSize,.82f*handSize,.78f*handSize,.68f*handSize,1.0f*handSize};

typedef struct { V position, normal; simd_float2 uv; } HandVertex;
typedef struct { float at[3]; int joint[4]; float weight[4]; } HandPoint;
typedef struct { int point; float uv[2]; } HandCorner;
static struct {
    int points, corners, triangles;
    Frame rest[HandJoints], away[HandJoints], local[HandJoints];
    const HandPoint *point;
    const HandCorner *corner;
    NSData *file, *index;
} handModel;

static V unitOr(V v, V fallback) {
    return simd_length_squared(v)>1e-10f ? simd_normalize(v) : fallback;
}

// False when the file is missing, and then there is no hand to draw.
static BOOL loadHand(void) {
    static dispatch_once_t once;
    dispatch_once(&once,^{
        NSURL *url=[NSBundle.mainBundle URLForResource:@"hand" withExtension:@"bin"];
        NSData *file=[NSData dataWithContentsOfURL:url ?: [NSURL fileURLWithPath:@"native/hand.bin"]];
        const int *head=file.bytes;
        if (file.length<16 || head[3]!=HandJoints || file.length!=16+HandJoints*28+(size_t)head[0]*sizeof(HandPoint)
            +(size_t)head[1]*sizeof(HandCorner)+(size_t)head[2]*12) { NSLog(@"hand: hand.bin is missing"); return; }
        const float *f=(const float *)(head+4);
        for (int i=0;i<HandJoints;i++,f+=7) {
            handModel.rest[i]=(Frame){xyz(f[0],f[1],f[2])*handSize,simd_normalize(simd_quaternion(f[3],f[4],f[5],f[6]))};
            handModel.away[i]=undo(handModel.rest[i]);
        }
        for (int i=0;i<5;i++) {
            int up=WristJoint;
            for (int k=i==Thumb ? 3 : 4;k>=0;k--) {
                int b=bone[i][k];
                handModel.local[b]=within(handModel.away[up],handModel.rest[b]);
                up=b;
            }
        }
        handModel.point=(const HandPoint *)f;
        handModel.corner=(const HandCorner *)(handModel.point+head[0]);
        handModel.index=[NSData dataWithBytes:handModel.corner+head[1] length:head[2]*12];
        handModel.points=head[0]; handModel.corners=head[1]; handModel.triangles=head[2];
        handModel.file=file;
    });
    return handModel.file!=nil;
}

static BLBones bend(const BLPose *pose) {
    BLBones o;
    const float *a=pose->a;
    const V X=xyz(1,0,0), Y=xyz(0,1,0), Z=xyz(0,0,1);
    // The scan points its fingers along -y with the back of the hand to -x. On the neck they point at
    // the viewer and a little over the edge.
    V ahead=simd_normalize(xyz(0,-.42f,.90f)), back=simd_normalize(xyz(0,.90f,.42f));
    simd_quatf upright=simd_quaternion(simd_matrix(-back,-ahead,-simd_cross(ahead,back)));
    V turn=xyz(a[3],a[4],a[5]);
    float angle=simd_length(turn);
    simd_quatf turned=simd_quaternion(angle,angle>1e-6f ? turn/angle : X);
    o.joint[WristJoint]=(Frame){xyz(a[0],a[1],a[2]),simd_mul(turned,simd_mul(upright,handModel.rest[WristJoint].q))};
    for (int i=0;i<5;i++) {
        const float *q=a+6+4*i;
        BOOL thumb=i==Thumb;
        simd_quatf root=simd_mul(simd_quaternion(q[0],Y),simd_quaternion(-q[1],X));
        simd_quatf joint[5]={simd_quaternion(0.f,X),simd_quaternion(-q[thumb ? 4 : 3],X),simd_quaternion(-q[thumb ? 3 : 2],X),
                             thumb ? simd_mul(root,simd_quaternion(q[2],Z)) : root,simd_quaternion(0.f,X)};
        int up=WristJoint;
        for (int k=thumb ? 3 : 4;k>=0;k--) {
            int b=bone[i][k];
            Frame f=handModel.local[b];
            f.q=simd_mul(f.q,joint[k]);
            o.joint[b]=within(o.joint[up],f);
            up=b;
        }
        V last=o.joint[bone[i][1]].p;
        o.pad[i]=last+simd_normalize(o.joint[bone[i][0]].p-last)*(tipLength[i]-tipRadius[i]);
    }
    return o;
}

static SCNGeometry *handSurface(const BLBones *bones, SCNMaterial *skin) {
    simd_quatf turn[HandJoints];
    V move[HandJoints];
    for (int i=0;i<HandJoints;i++) {
        Frame f=within(bones->joint[i],handModel.away[i]);
        turn[i]=f.q;
        move[i]=f.p;
    }
    NSMutableData *room=[NSMutableData dataWithLength:2*handModel.points*sizeof(V)];
    V *at=room.mutableBytes, *normal=at+handModel.points;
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
        at[i]=simd_act(q,xyz(p->at[0],p->at[1],p->at[2])*handSize)+2*simd_mul(d,simd_conjugate(q)).vector.xyz;
    }
    const int *index=handModel.index.bytes;
    for (int i=0;i<3*handModel.triangles;i+=3) {
        int a=handModel.corner[index[i]].point, b=handModel.corner[index[i+1]].point, c=handModel.corner[index[i+2]].point;
        V n=simd_cross(at[b]-at[a],at[c]-at[a]);
        normal[a]+=n; normal[b]+=n; normal[c]+=n;
    }
    NSMutableData *mesh=[NSMutableData dataWithLength:handModel.corners*sizeof(HandVertex)];
    HandVertex *v=mesh.mutableBytes;
    for (int i=0;i<handModel.corners;i++) {
        const HandCorner *c=&handModel.corner[i];
        // Slimmer than the sculpted hand: a millimetre and a half off all round.
        simd_float3 out=unitOr(normal[c->point],xyz(0,0,1));
        v[i]=(HandVertex){at[c->point]-out*.15f,out,{c->uv[0],c->uv[1]}};
    }
    SCNGeometrySource *(^stream)(SCNGeometrySourceSemantic,NSInteger,NSInteger)=
        ^SCNGeometrySource *(SCNGeometrySourceSemantic kind, NSInteger size, NSInteger offset) {
            return [SCNGeometrySource geometrySourceWithData:mesh semantic:kind vectorCount:handModel.corners
                floatComponents:YES componentsPerVector:size bytesPerComponent:sizeof(float)
                dataOffset:offset dataStride:sizeof(HandVertex)];
        };
    SCNGeometryElement *el=[SCNGeometryElement geometryElementWithData:handModel.index
        primitiveType:SCNGeometryPrimitiveTypeTriangles primitiveCount:handModel.triangles bytesPerIndex:sizeof(int)];
    SCNGeometry *surface=[SCNGeometry geometryWithSources:@[
        stream(SCNGeometrySourceSemanticVertex,3,offsetof(HandVertex,position)),
        stream(SCNGeometrySourceSemanticNormal,3,offsetof(HandVertex,normal)),
        stream(SCNGeometrySourceSemanticTexcoord,2,offsetof(HandVertex,uv))] elements:@[el]];
    surface.firstMaterial=skin;
    return surface;
}
