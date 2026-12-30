// The hand, its solver, the camera and the strings from native/, for the browser. web/js/neck.js draws what this works out.
#include "../../native/neck_view.h"
#include "../../native/hand_skin.h"
#include "../../native/paints.h"

#define out(name) __attribute__((export_name(#name)))
extern unsigned char __heap_base;
static unsigned char *top;
// Room that is never given back.
out(room) void *room(size_t n) {
    if (!top) top=&__heap_base;
    unsigned char *at=(unsigned char *)(((size_t)top+15)&~(size_t)15);
    top=at+n;
    size_t have=__builtin_wasm_memory_size(0)*65536;
    if ((size_t)top>have) __builtin_wasm_memory_grow(0,((size_t)top-have+65535)/65536);
    return at;
}
void *calloc(size_t n, size_t size) { return memset(room(n*size),0,n*size); }
__attribute__((no_builtin)) void *memcpy(void *to, const void *from, size_t n) { unsigned char *a=to; const unsigned char *b=from; while (n--) *a++=*b++; return to; }
__attribute__((no_builtin)) void *memset(void *to, int v, size_t n) { unsigned char *a=to; while (n--) *a++=(unsigned char)v; return to; }
__attribute__((no_builtin)) int memcmp(const void *a, const void *b, size_t n) { const unsigned char *p=a, *q=b; for (;n--;p++,q++) if (*p!=*q) return *p-*q; return 0; }

out(hand_load) int hand_load(const void *file, size_t n) { return readHand(file,n); }
out(hand_pose) void hand_pose(int strings, const char *key, const float *a) {
    if (poseCount>=64) return;
    poses[poseCount].layout=strings==4 ? &concert : &guitar;
    memcpy(poses[poseCount].key,key,2*strings+1);
    memcpy(poses[poseCount++].a,a,28*sizeof *a);
}
// `count` of them, which have to stay where they are.
out(hand_solved) int hand_solved(const Solved *list, int count) { solved=list; solvedCount=count; return sizeof(Solved); }
static BLHandMotion motion;
static float shown[HandAngles+2];
// The angles of the hand somewhere between two shapes, then whether it holds and whether it is a hand-tuned pose. For web/hand/compare.sh.
out(hand_angles) float *hand_angles(int strings, const int64_t *frets, const uint8_t *fingers, float phase) {
    sampleHand(&motion,strings==4 ? &concert : &guitar,frets,fingers,phase,YES,NO,0);
    memcpy(shown,motion.shown.pose.a,sizeof motion.shown.pose.a);
    shown[HandAngles]=motion.shown.valid; shown[HandAngles+1]=motion.snapped;
    return shown;
}

// One picture: the numbers for the shader, then where everything is. neck.js reads it by these places.
typedef struct {
    BLFrame frame;
    float eye[8];                   // where, how it is turned, how much it sees
    float wire[24][11];             // where, how big, how it is turned, whether it is hidden
    float pick[7], sleeve[7], shadowEye[8];
    int pickRests, pickHidden, hand, handMoved, alone, rests, shown, drawn;
    float left, width, seen;        // where the picture lies in the window, and how much of it the next one leaves
} Picture;
static simd_float4 surfacePalette[2][32];   // the guitar's paints and the ukulele's
static BLNeck necks[2];
static BLStage stages[2];
static Picture pictures[2];
static struct { int frets[6], was[6]; uint8_t fingers[6], by[6], tint[6]; int hand, strings; float yaw, pitch, hour, edge, w, h, scale; } still;
static int covered_, picked=-1;
static BOOL drags; static float downAt[2], lastAt[2];

static void put(float *to, V at, simd_quatf q) { to[0]=at.x; to[1]=at.y; to[2]=at.z; to[3]=q.vector.x; to[4]=q.vector.y; to[5]=q.vector.z; to[6]=q.vector.w; }
static void fill(Picture *p, const BLNeck *n) {
    put(p->eye,n->eye.at,n->eye.turn); p->eye[7]=n->eye.tall;
    BLShadowEye sh=shadowViewFor(&n->eye,n->shot.cm,n->win,NULL,NULL);
    put(p->shadowEye,sh.at,sh.turn); p->shadowEye[7]=sh.halfExtent;
    for (int s=0;s<6;s++) for (int i=0;i<4;i++) {
        const BLSpan *w=&n->wire[s][i]; float *to=p->wire[4*s+i];
        to[0]=w->at.x; to[1]=w->at.y; to[2]=w->at.z; to[3]=w->size.x; to[4]=w->size.y; to[5]=w->size.z;
        to[6]=w->turn.vector.x; to[7]=w->turn.vector.y; to[8]=w->turn.vector.z; to[9]=w->turn.vector.w;
        to[10]=w->hidden || s>=n->layout->strings;
    }
    put(p->pick,n->pickAt,simd_mul(simd_quaternion(n->pickTurn.z,xyz(0,0,1)),simd_quaternion(n->pickTurn.x,xyz(1,0,0))));
    p->pickRests=n->pickRests; p->pickHidden=n->pickHidden; p->hand=n->showHand; p->alone=n->alone; p->seen=n->seen;
    if (n->showHand) {
        BLSpan way=spanOf(xyz(0,0,0),forearm,1);
        put(p->sleeve,n->motion.shown.bones.joint[WristJoint].p+.75f*forearm,way.turn);
    }
}
static BLFrame framed(int i, BLSize view, BLSize res, float from, BLLight light, float size, BOOL there, BOOL things, BOOL quiet, double now) {
    BLNeck *n=&necks[i]; V names[6];
    for (int s=0;s<n->layout->strings;s++) names[s]=nameAt(n,s);
    stages[i].strings=n->layout->strings;
    stages[i].pegs=n->mode!=BLAmp;
    stages[i].hasHand=n->showHand;
    BLFrame u=sceneFrame(&stages[i],&n->eye,n->shot.cm,n->win,view,res,from,light,n->marks,names,size,n->status,n->energy,there,things,quiet,now);
    memcpy(u.palette,surfacePalette[n->layout==&concert],sizeof u.palette);
    return u;
}

out(neck_sizes) int neck_sizes(int which) { return which==0 ? sizeof(BLFrame) : which==1 ? sizeof(Picture) : which==2 ? handModel.corners : handModel.triangles*3; }
out(neck_palette) void *neck_palette(void) { return surfacePalette; }
out(neck_wall) const int *neck_wall(void) { return wallPatch; }
out(neck_start) void neck_start(double now) {
    for (int i=0;i<2;i++) { neckBorn(&necks[i],i); stages[i].still=i; stages[i].born=now; stages[i].wipe=1; stages[i].stale=YES; }
}
// The window changed, or a picture of the room arrived.
out(neck_stale) void neck_stale(void) { stages[0].stale=stages[1].stale=YES; memset(&still,0,sizeof still); }

// What blunder_neck_show gets, then the window, how many pixels a point is, and what is loaded.
out(neck_show) Picture *neck_show(const float *frame, const float *light, const float *chalk, const int64_t *shapes, const uint8_t *fingers, const uint8_t *tint,
        const float *energy, const int64_t *heard, int mode, int strings, int corner, float near, float pose, float pulse, float phase, int stroke, int hand,
        int full, int focus, int covered, uint64_t reset, float split, float wide, float high, float scale, int there, int things, int quiet, double now) {
    BLNeck *n=&necks[0]; BLStage *t=&stages[0]; Picture *p=&pictures[0], *q=&pictures[1];
    const BLLight *l=(const BLLight *)light;
    n->win=(BLSize){wide,high};
    for (int i=0;i<4;i++) n->slot[i]=frame[i];
    covered_=covered;
    walkTo(t,corner,near,quiet);
    n->walking=near>0 && near<1;
    useLayout(n,strings==4 ? &concert : &guitar);
    chooseCamera(n,mode,full,reset,now);
    updatePose(n,pose,pulse,phase,stroke,hand,shapes,fingers,tint,energy,quiet,now);
    heardFrets(n,heard);
    turnTo(n,split,quiet,now);
    fitFrets(n,shapes,fingers,split>0 ? 12 : 6);
    t->chalk=(simd_float4){chalk[0],chalk[1],chalk[2],chalk[3]};
    t->wipe=chalk[4]; t->open=chalk[5]>0; t->pointed=(int)chalk[6];
    aim(n,quiet,now);
    t->moving=n->moving;
    BLSize view={wide,high};
    p->rests=there && corner!=AT_BOARD && t->lean>=1 && t->settle<=0 && n->alone && !t->stale && l->hit>1 && l->muddy>1;
    p->frame=framed(0,view,(BLSize){roundf(wide*scale),roundf(high*scale)},0,*l,focus ? 0 : nameSize(n),there && corner!=AT_BOARD,things,quiet,now);
    fill(p,n);
    p->handMoved=n->handMoved; n->handMoved=NO;
    p->shown=1; p->drawn=1; p->left=0; p->width=wide;

    // The next chord's panel: the middle of a whole picture, with the hand halfway across it. Only drawn when it changes.
    q->shown=n->in>0; q->drawn=0;
    if (!q->shown) return pictures;
    float lean=panelLean(n), inside=wide*n->split*.5f, from=floorf(inside-lean-8), hour=roundf(l->hour*400)/400;
    q->left=n->edge-inside+from; q->width=ceilf(wide-inside-from)+1;
    __typeof__(still) want;
    memset(&want,0,sizeof want);
    for (int s=0;s<strings;s++) { want.frets[s]=(int)shapes[6+s]; want.was[s]=(int)shapes[s]; want.fingers[s]=fingers[6+s]; want.by[s]=fingers[s]; want.tint[s]=tint[6+s]; }
    want.hand=hand; want.strings=strings; want.yaw=n->yaw; want.pitch=n->pitch; want.hour=hour; want.edge=inside; want.w=wide; want.h=high; want.scale=scale;
    if (!memcmp(&want,&still,sizeof want)) return pictures;
    still=want;
    BLNeck *m=&necks[1];
    m->win=n->win; m->split=n->split;
    useLayout(m,n->layout);
    holdStill(m,shapes+6,fingers+6,shapes,fingers,tint+6,hand,n->yaw,n->pitch,quiet,now);
    stages[1].panel=(simd_float4){inside,lean,8,0};
    BLLight calm_={hour,60,60,0};
    BLSize part={q->width,high};
    q->frame=framed(1,part,(BLSize){roundf(part.width*scale),roundf(high*scale)},from,calm_,nameSize(m),NO,NO,quiet,now);
    fill(q,m);
    q->handMoved=m->showHand; q->drawn=1;
    return pictures;
}

// The hand's skin in a picture: a place and a direction for every corner.
out(hand_mesh) float *hand_mesh(int i) {
    static V *at; static float *corners[2];
    if (!at) at=calloc(2*handModel.points,sizeof(V));
    if (!corners[i]) corners[i]=calloc(handModel.corners*6,sizeof(float));
    V *normal=at+handModel.points;
    deformHand(&necks[i].motion.shown.bones,at,normal);
    float *to=corners[i];
    for (int k=0;k<handModel.corners;k++,to+=6) {
        int j=handModel.corner[k].point;
        V n=simd_length_squared(normal[j])>1e-10f ? simd_normalize(normal[j]) : xyz(0,0,1);
        to[0]=at[j].x; to[1]=at[j].y; to[2]=at[j].z; to[3]=n.x; to[4]=n.y; to[5]=n.z;
    }
    return corners[i];
}
out(hand_uv) float *hand_uv(void) {
    float *uv=calloc(handModel.corners*2,sizeof(float));
    for (int k=0;k<handModel.corners;k++) { uv[2*k]=handCornerU(&handModel.corner[k]); uv[2*k+1]=handCornerV(&handModel.corner[k]); }
    return uv;
}
out(hand_index) const uint16_t *hand_index(void) { return handModel.index; }
out(paint_name) const char *paint_name(int i) { return paintNames[i]; }

// The pointer. Whether a press is the guitar's, and what it does with it.
out(neck_down) int neck_down(float x, float y) {
    if (covered_ || pressed(&necks[0],x,y)<0) return 0;
    drags=NO; downAt[0]=lastAt[0]=x; downAt[1]=lastAt[1]=y;
    return 1;
}
out(neck_drag) void neck_drag(float x, float y) {
    if (!fretting(&necks[0]) || (!drags && hypotf(x-downAt[0],y-downAt[1])<3)) return;
    drags=YES;
    turnNeck(&necks[0],x-lastAt[0],lastAt[1]-y);
    lastAt[0]=x; lastAt[1]=y;
}
out(neck_up) void neck_up(float x, float y) { if (!drags) picked=stringAt(&necks[0],x,y); }
out(neck_picked) int neck_picked(void) { int s=picked; picked=-1; return s; }

out(neck_place) int neck_place(int strings, const int64_t *frets, const uint8_t *fingers, float *at, float *wire, int count) {
    const BLLayout *l=strings==4 ? &concert : &guitar;
    float back[2][4];
    placeFingers(l,frets,fingers,back);
    for (int i=0;i<12;i++) at[i]=frets[i]>0 && fingers[i]>0 ? fret(l,(int)frets[i])-back[i/6][fingers[i]-1] : -1;
    for (int i=0;i<count;i++) wire[i]=fret(l,i);
    return 0;
}
