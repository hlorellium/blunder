#import "instrument_layout.h"

// The fretting hand: a sculpted mesh over a real skeleton (hand/bake.py writes hand.bin).
// Bones never change length. A pose is only where the wrist is and how far each joint bends.
enum { HandJoints=25, PalmCup=27, HandAngles=28, WristJoint=24, Thumb=4 };
static const float handSize=.84f;    // of the scanned adult hand

typedef struct { V p; simd_quatf q; } Frame;
static V place(Frame f, V v) { return f.p+simd_act(f.q,v); }
static Frame within(Frame a, Frame b) { return (Frame){place(a,b.p),simd_mul(a.q,b.q)}; }
static Frame undo(Frame f) { simd_quatf q=simd_inverse(f.q); return (Frame){-simd_act(q,f.p),q}; }

// 0-2 where the wrist is, 3-5 how it is turned, then four angles a finger: spread, knuckle, middle, last.
// The thumb has five: spread, swing, twist, middle, last. The final angle cups the palm.
typedef struct { float a[HandAngles]; } BLPose;
typedef struct { Frame joint[HandJoints]; V pad[5]; } BLBones;   // pad: centre of the round fingertip

// Tip, last, middle and first bone, then the one inside the palm.
static const int bone[5][5]={{15,16,17,18,19},{10,11,12,13,14},{5,6,7,8,9},{0,1,2,3,4},{20,21,22,23,WristJoint}};
static const float tipLength[5]={2.42f*handSize,2.45f*handSize,2.85f*handSize,1.90f*handSize,2.68f*handSize};
static const float tipRadius[5]={.52f*handSize,.52f*handSize,.49f*handSize,.46f*handSize,.56f*handSize};
static const float boneRadius[5]={.66f*handSize,.66f*handSize,.62f*handSize,.56f*handSize,.86f*handSize};

typedef struct { float at[3]; uint8_t joint[4]; uint16_t weight[4]; } HandPoint;
typedef struct { uint16_t point, u, v; } HandCorner;
_Static_assert(sizeof(HandPoint)==24 && sizeof(HandCorner)==6, "packed hand.bin layout");
static struct {
    int points, corners, triangles;
    Frame rest[HandJoints], away[HandJoints], local[HandJoints];
    V cupAxis[4];
    const HandPoint *point;
    const HandCorner *corner;
    const uint16_t *index;
    BOOL loaded;
} handModel;

static inline float handCornerU(const HandCorner *c) { return c->u*(1.f/32767.f); }
static inline float handCornerV(const HandCorner *c) { return c->v*(1.f/65535.f); }

// Reads hand.bin, whose `bytes` have to stay where they are.
static BOOL readHand(const void *bytes, size_t length) {
    const int *head=bytes;
    if (length<16 || head[3]!=HandJoints || length!=16+HandJoints*28+(size_t)head[0]*sizeof(HandPoint)
        +(size_t)head[1]*sizeof(HandCorner)+(size_t)head[2]*3*sizeof(uint16_t)) return NO;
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
    // In the unposed left hand the fingers extend along -Y. Cupping rotates
    // the outer metacarpals towards the palm (+X) and the thumb (-Z).
    for (int i=0;i<4;i++) {
        V axis=simd_normalize(xyz(.46f,0,1));
        handModel.cupAxis[i]=simd_act(handModel.away[bone[i][4]].q,axis);
    }
    handModel.point=(const HandPoint *)f;
    handModel.corner=(const HandCorner *)(handModel.point+head[0]);
    handModel.index=(const uint16_t *)(handModel.corner+head[1]);
    handModel.points=head[0]; handModel.corners=head[1]; handModel.triangles=head[2];
    return handModel.loaded=YES;
}

#ifdef __APPLE__
// A missing model still allows the neck and labels to render.
static BOOL loadHand(void) {
    static NSData *file;
    static BOOL tried;
    if (tried) return handModel.loaded;
    tried=YES;
    NSURL *url=[NSBundle.mainBundle URLForResource:@"hand" withExtension:@"bin"];
    file=[NSData dataWithContentsOfURL:url ?: [NSURL fileURLWithPath:@"native/hand.bin"]];
    if (!readHand(file.bytes,file.length)) NSLog(@"hand: hand.bin is missing");
    return handModel.loaded;
}
#endif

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
        if (!thumb) {
            static const float share[]={0,.08f,.50f,1};
            joint[4]=simd_quaternion(share[i]*a[PalmCup],handModel.cupAxis[i]);
        }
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
