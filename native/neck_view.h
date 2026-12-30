// What the guitar's picture shows, without drawing it: where the camera stands and how it gets there, the strings, the pick,
// the marks on the strings, and every number scene.metal reads. The Mac (neck_mac.m, scene.h) and the browser (web/hand)
// both draw from this, so they can't drift apart. Points are the window's, from its top left. Coordinates are centimetres, with
// the nut at x=0, treble strings at +y and the fingerboard face at z=0.
#include "portable.h"
#include "../room/stations.h"
#include "hand_motion.h"

typedef enum { BLHand, BLStudio, BLPegs, BLFrets, BLStrum, BLAway, BLAmp } BLCamera;
typedef struct { float width, height; } BLSize;

// The room's picture is this high in a window: it always fills it, and hangs from the top left.
static float roomHeight(BLSize win) { return fmaxf(win.width/1.5f,win.height); }
// How far the guitar in front of the room moves to the left in a narrow window, to stay in sight. station.blood has the same.
static float guitarAside(BLSize win) { return fmaxf(0,roomHeight(win)*1.248f-win.width*.88f); }

// Where the camera stands. `at` is the point of the window the focus lands on, from 0 to 1.
typedef struct { V focus; float yaw, pitch, roll, distance, cm; simd_float2 at; } BLShot;
typedef struct { V at; simd_quatf turn; float tall; } BLEye;           // `tall`: how much it sees from top to bottom, as an angle
typedef struct { V at, size; simd_quatf turn; BOOL hidden; } BLSpan;  // a rod of length and radius 1 along y, put in its place
typedef struct { V at, heard; int fret, finger, tint; float shown; BOOL correcting; } BLMark;

typedef struct {
    const BLLayout *layout;
    BLSize win;
    float slot[4];              // left, top, width, height
    BOOL still;                 // the next chord's panel, where nothing moves by itself
    int mode;
    BOOL full;
    uint64_t reset;
    float yaw, pitch;
    BLShot shot, fromShot;
    double moved;
    BLEye eye;
    float aside, asideWas;      // how far the guitar moved over to keep the hand in the picture, in centimetres
    double asideAt;
    float low, high;            // where along the neck the fingers land, in both panels' chords
    // The next chord's panel comes in from the right: how far in it is, and where its edge lies.
    float in, inFrom, inTo, split, edge, seen;
    double turned;
    BOOL walking;               // between two places
    BOOL moving, alone;         // the camera moves; the guitar is out of the picture
    BLHandMotion motion;
    BOOL showHand, handMoved;
    BLSpan wire[6][4];
    V pickAt, pickTurn;         // turned round x, then z
    BOOL pickRests, pickHidden;
    BLMark marks[6];
    uint8_t status[6];
    float energy[6], lastAmp;
} BLNeck;

static void neckBorn(BLNeck *n, BOOL still) {
    memset(n,0,sizeof *n);
    n->layout=&guitar; n->mode=-1; n->reset=UINT64_MAX; n->still=still;
}
static BOOL fretting(const BLNeck *n) { return n->mode==BLHand || n->mode==BLFrets || n->mode==BLAmp; }

static BLShot mixShot(BLShot a, BLShot b, float t) {
    #define MIX(f) a.f+=(b.f-a.f)*t
    MIX(focus); MIX(yaw); MIX(pitch); MIX(roll); MIX(distance); MIX(at);
    #undef MIX
    a.cm=a.cm*powf(b.cm/a.cm,t);
    return a;
}

static BLShot shotFor(const BLNeck *n) {
    BLSize win=n->win;
    float w=fmaxf(1,n->slot[2]), h=fmaxf(1,n->slot[3]), bottom=n->slot[1]+n->slot[3];
    BOOL uke=n->layout==&concert;
    BLShot s={.yaw=n->yaw,.pitch=n->pitch,.at={(n->slot[0]+n->slot[2]*.5f)/win.width,(n->slot[1]+n->slot[3]*.5f)/win.height}};
    if (n->mode==BLStudio || n->mode==BLAway) {
        // It hangs on the room's picture, so what is behind it and the labels on it stay where they are in any window.
        float unit=roomHeight(win), aside=guitarAside(win);
        if (uke) {
            s.focus=xyz(35,0,-1.2f); s.roll=1.16f; s.distance=85;
            s.cm=unit*.01907f;
            s.at=(simd_float2){n->mode==BLAway ? 1.9f : (unit*1.200f-aside)/win.width,unit*.793f/win.height};
        } else {
            // Compose around the bridge, with room for the practice menu at left.
            s.focus=xyz(61,0,-2); s.roll=1.16f; s.distance=113;
            s.cm=unit*.01322f;
            // Away is off to the right, for what lies in front of the room.
            s.at=(simd_float2){n->mode==BLAway ? 1.9f : (unit*1.248f-aside)/win.width,unit*.837f/win.height};
        }
    } else if (n->mode==BLPegs) {
        if (uke) {
            s.focus=xyz(-5.3f,0,-.6f); s.roll=1.38f; s.distance=35; s.cm=fminf(h/18,w/15);
        } else {
            s.focus=xyz(-6.7f,0,-.6f); s.roll=1.38f; s.distance=40; s.cm=fminf(h/22,w/16);
        }
    } else if (n->mode==BLStrum) {
        // The strings run down to the right, as they do for the player, and the strip of music lies below the soundhole.
        if (uke) {
            s.focus=xyz(30.5f,0,0); s.roll=(float)M_PI+.156f; s.distance=40; s.cm=fmaxf(h/14.5f,w/22.0f);
        } else {
            s.focus=xyz(53,0,0); s.roll=(float)M_PI+.156f; s.distance=52; s.cm=fmaxf(h/18.8f,w/28.4f);
        }
        s.at=(simd_float2){.565f,.475f};
    } else if (n->full) {
        // The hand is the picture, and the words fit around it.
        if (uke) {
            s.focus=xyz(3.8f,.95f,.18f); s.roll=-.176f; s.distance=28;
            s.cm=fminf(win.width,win.height*1.52f)/18.0f;
        } else {
            s.focus=xyz(5.65f,1.18f,.18f); s.roll=-.176f; s.distance=30;
            s.cm=fminf(win.width,win.height*1.52f)/23.2f;
        }
        // Paper lies below the slot. A song with words has more of it than a lesson.
        float under=fmaxf(191*fmaxf(1,fminf(win.width/1180,win.height/780)),win.height-bottom);
        // The slot starts where the board's writing ends. The pegs stay below that and the low E above the paper,
        // so the instrument gets smaller where there is less room between them.
        if (n->mode!=BLAmp && !n->still) s.cm*=fmaxf(.7f,fminf(1,(win.height-under-n->slot[1])/7.6f/s.cm));
        float below=4.1f*s.cm;
        // Every finger has to fit in its panel, and the hand stays put through the whole drill.
        float across=.5f, reach=1.06f*s.cm/win.width;
        across-=n->aside*reach;
        if (n->in>0) across+=n->in*(fminf(.58f*n->split,n->split-.055f-(n->high-s.focus.x)*reach)-.5f);
        if (n->still) {
            s.cm*=fminf(.84f,(1-n->split-.13f)/fmaxf(.01f,(n->high-n->low)*reach));
            across=.5f+.01f-((n->low+n->high)*.5f-s.focus.x)*1.06f*s.cm/win.width;
        }
        s.at=(simd_float2){across,fminf(.5f,fmaxf(.42f,(win.height-under-below)/win.height))};
        // In front of the amp the neck lies lower and smaller, and the sleeve goes up between the knobs.
        if (n->mode==BLAmp) { s.cm*=.79f; s.at=(simd_float2){.605f,.572f}; }
    } else if (n->mode==BLHand) {
        s.focus=xyz(6.2f,2.1f,.18f); s.roll=-.14f; s.distance=32;
        s.cm=fminf(h/11.9f,w/22.4f);
    } else {
        s.focus=xyz(6.5f,1.7f,.18f); s.roll=-.07f; s.distance=33; s.cm=fminf(h/10.4f,w/17.9f);
    }
    return s;
}

// A chord high up the neck would run out of the picture, so the guitar moves over by as much as that takes.
static void stepAside(BLNeck *n, BOOL calm, double now) {
    float cm=fmaxf(1,n->shot.cm), edge=5.65f+.5f*n->win.width/(1.06f*cm);
    float want=n->full && n->in<=0 && !n->still && n->mode==BLFrets ? fmaxf(0,n->high+1.6f-edge) : 0;
    float part=calm || n->asideAt==0 || n->walking ? 1 : 1-expf(-9*(float)(now-n->asideAt));
    n->aside+=(want-n->aside)*part;
    if (fabsf(want-n->aside)<.004f) n->aside=want;
    n->asideAt=now;
}

static void aim(BLNeck *n, BOOL calm, double now) {
    BLSize win=n->win;
    if (win.width<8 || win.height<8) return;
    stepAside(n,calm,now);
    float t=calm ? 1 : (float)fmin(1,(now-n->moved)/.62);
    BLShot s=shotFor(n);
    if (t<1) {
        // Pull back a little on long moves so the neck stays in shot during the turn.
        float travel=simd_distance(n->fromShot.focus,s.focus);
        float ease=t*t*t*(10+t*(6*t-15));
        s=mixShot(n->fromShot,s,ease);
        s.cm/=1+.36f*fminf(1,travel/48)*ease*(1-ease);
    }
    n->moving=t<1 || n->aside!=n->asideWas || n->in!=n->inTo || n->walking;
    n->asideWas=n->aside;
    n->alone=n->mode==BLAway && t>=1;
    n->shot=s;
    V back=xyz(sinf(s.yaw)*cosf(s.pitch),-sinf(s.pitch),cosf(s.yaw)*cosf(s.pitch));
    V right=simd_normalize(simd_cross(xyz(0,1,0),back));
    simd_quatf turn=simd_mul(simd_quaternion(simd_matrix(right,simd_cross(back,right),back)),simd_quaternion(s.roll,xyz(0,0,1)));
    n->eye=(BLEye){s.focus+s.distance*back+simd_act(turn,xyz((.5f-s.at.x)*win.width/s.cm,(s.at.y-.5f)*win.height/s.cm,0)),turn,
                   2*atanf(.5f*win.height/s.cm/s.distance)};
}

static void useLayout(BLNeck *n, const BLLayout *layout) {
    if (n->layout==layout) return;
    n->layout=layout;
    n->motion.layout=NULL;
    n->mode=-1;
    n->moved=0;
}

static void chooseCamera(BLNeck *n, int mode, BOOL full, uint64_t reset, double now) {
    if (n->mode==mode && n->full==full && n->reset==reset) return;
    // On the way to another place the guitar is out of sight when this changes, so it is just put there.
    if (n->mode!=-1) { n->fromShot=n->shot; n->moved=n->walking ? 0 : now; }
    if (n->mode!=mode) n->motion.layout=NULL;
    n->mode=mode; n->full=full; n->reset=reset;
    // Keep the palm visible behind the fingers in both lesson and live views.
    n->yaw=mode==BLPegs ? .07f : mode==BLStudio || mode==BLAway ? .2f : mode==BLStrum ? .12f : full ? -.20f : -.17f;
    n->pitch=mode==BLPegs ? .14f : mode==BLStudio || mode==BLAway ? .29f : mode==BLStrum ? .45f : full ? .29f : .25f;
    if (mode==BLFrets || mode==BLHand) { n->pitch=.15f; n->yaw=-.035f; }
    n->pickHidden=mode!=BLStrum;
}
static void turnNeck(BLNeck *n, float right, float up) {
    if (!fretting(n)) return;
    n->yaw=fminf(.52f,fmaxf(-.62f,n->yaw-right*.004f));
    n->pitch=fminf(.88f,fmaxf(-.15f,n->pitch-up*.005f));
}

// Measures how far along the neck these chords reach.
static void fitFrets(BLNeck *n, const int64_t *frets, const uint8_t *fingers, int count) {
    n->low=1e3f; n->high=-1e3f;
    for (int i=0;i<count;i++) if (frets[i]>0) {
        float x=fret(n->layout,(int)frets[i])-n->motion.back[i/6][MIN(3,MAX(0,fingers[i]-1))];
        n->low=fminf(n->low,x); n->high=fmaxf(n->high,x);
    }
    if (n->low>n->high) { n->low=0; n->high=12; }
}

static V post(const BLLayout *l, int s) {
    int pair=MIN(s,l->strings-1-s);
    if (l==&concert) return xyz(-3.1f-3.85f*pair,(s<2 ? -1 : 1)*(1.43f-.25f*pair),.23f);
    return xyz(-3.1f-4.25f*pair,(s<3 ? -1 : 1)*(1.95f-.17f*pair),.23f);
}

// Which string a point of the window lies on, including the gaps as generous hit targets so the unwound strings are easy to
// pick. On the headstock it finds the pegs. -1 when there is nothing there.
static int stringAt(const BLNeck *n, float px, float py) {
    BLSize win=n->win; const BLLayout *l=n->layout;
    float tall=tanf(n->eye.tall*.5f);
    V a=n->eye.at;
    V dir=simd_act(n->eye.turn,xyz((2*px/win.width-1)*tall*win.width/win.height,(1-2*py/win.height)*tall,-1));
    V hit=a+dir*((.22f-a.z)/dir.z);
    if (n->mode==BLPegs) {
        V back=a+dir*((-1.2f-a.z)/dir.z);
        for (int s=0;s<l->strings;s++) {
            V d=hit-post(l,s);
            V offset=back-xyz(post(l,s).x,copysignf(5.4f*l->head,post(l,s).y),-1.2f);
            if (hypotf(d.x,d.y)<1.4f || hypotf(offset.x,offset.y)<1.45f) return s;
        }
        return -1;
    }
    if (hit.x<-1.2f || hit.x>(l==&concert ? l->scale : 25)) return -1;
    int s=(int)lroundf(hit.y/spacing(l,hit.x)+(l->strings-1)*.5f);
    return s>=0 && s<l->strings ? s : -1;
}
// The same for a click, which only counts where nothing lies over the guitar.
static int pressed(const BLNeck *n, float px, float py) {
    if ((n->in>0 && px>n->edge) || (!fretting(n) && n->mode!=BLPegs)) return -1;
    if (px<n->slot[0] || px>n->slot[0]+n->slot[2] || py<n->slot[1] || py>n->slot[1]+n->slot[3]) return -1;
    return stringAt(n,px,py);
}

static BLSpan spanOf(V start, V end, float radius) {
    V delta=end-start, y=xyz(0,1,0), way=simd_normalize(delta);
    if (way.y<-.99999f) return (BLSpan){(end+start)*.5f,xyz(radius,simd_length(delta),radius),{(simd_float4){1,0,0,0}},NO};   // straight down: half a turn
    V half=simd_normalize(y+way), c=simd_cross(y,half);
    return (BLSpan){(end+start)*.5f,xyz(radius,simd_length(delta),radius),{(simd_float4){c.x,c.y,c.z,simd_dot(y,half)}},NO};
}
// One string, in four rods: from its post to the nut, to where it is pressed, a little further, and to the bridge. Shared by the
// lesson view and the model viewer. Strings stay in physical coordinates, so imported parts and built ones touch alike.
static void wireSpans(BLSpan *wire, const BLLayout *l, int s, int f, float wave) {
    float r=gauge(l,s), x=f>0 ? fret(l,f) : 0;
    V nut=xyz(0,stringY(l,s,0),.245f);
    V stop=xyz(x,stringY(l,s,x),f>0 ? .12f+r : .245f);
    V mid=xyz(x+8,stringY(l,s,x+8)+wave,.245f);
    wire[0]=spanOf(post(l,s),nut,r);
    if (f>0) wire[1]=spanOf(nut,stop,r);
    wire[1].hidden=f<=0;
    wire[2]=spanOf(stop,mid,r);
    wire[3]=spanOf(mid,xyz(l->scale,stringY(l,s,l->scale),.55f),r);
}

// Moves the hand, the pick and the strings on. Says whether any of them did.
static BOOL updatePose(BLNeck *n, float pose, float pulse, float phase, int stroke, BOOL hand, const int64_t *shapes, const uint8_t *numbers,
                       const uint8_t *tint, const float *energy, BOOL calm, double now) {
    const BLLayout *l=n->layout;
    hand=hand && handModel.loaded;
    BOOL moved=sampleHand(&n->motion,l,shapes,numbers,pose,hand,calm,now);
    float amp=pulse;
    BOOL changed=n->mode==BLStrum;
    for (int s=0;s<l->strings;s++) {
        if (n->status[s]!=tint[s] || n->energy[s]!=energy[s]) changed=YES;
        n->status[s]=tint[s];
        n->energy[s]=energy[s];
        amp=fmaxf(amp,energy[s]);
    }
    n->showHand=hand && n->motion.shown.valid;
    n->handMoved=n->showHand && moved;
    if (!changed && !moved && n->lastAmp==0 && amp==0) return NO;
    n->lastAmp=amp;
    if (n->mode==BLStrum) {
        float swing=stroke<0 ? -1 : sinf(phase*2*(float)M_PI);
        n->pickRests=stroke==0;
        n->pickAt=xyz(51+1.1f*swing*swing,4.25f*swing,stroke==0 ? 2.1f : 1.2f);
        n->pickTurn=xyz(.15f,0,.25f*swing);
    }
    for (int s=0;s<l->strings;s++) {
        BLStringContact c=handContact(&n->motion,s);
        n->marks[s]=(BLMark){.fret=c.fret,.finger=c.finger,.tint=tint[s],.shown=fretting(n) ? c.opacity : 0,.at=c.at};
        float strength=fmaxf(fretting(n) ? pulse : 0,energy[s]);
        float wave=.085f*strength*sinf(phase*(n->mode==BLStrum ? 42 : 1.35f)+s);
        wireSpans(n->wire[s],l,s,c.stop,wave);
    }
    return YES;
}

// The heard fret stays on the string while the hand shows the target.
static void heardFrets(BLNeck *n, const int64_t *heard) {
    for (int s=0;s<n->layout->strings;s++) {
        int f=(int)heard[s];
        n->marks[s].correcting=f>=0 && f<=7 && f!=n->marks[s].fret;
        if (n->marks[s].correcting) {
            float x=f>0 ? fret(n->layout,f)-.85f : .52f;
            n->marks[s].heard=xyz(x,stringY(n->layout,s,x),.22f);
        }
    }
}

// How far a panel's edge leans to either side of its middle, in points.
static float panelLean(const BLNeck *n) { return 28*n->win.height/780; }

// Slides the next chord's panel in or out. `split` is where its edge ends up, from 0 to 1, or 0 for no panel.
static void turnTo(BLNeck *n, float split, BOOL calm, double now) {
    float to=split>0;
    if (split>0) n->split=split;
    if (to!=n->inTo) { n->inFrom=n->in; n->inTo=to; n->turned=n->shot.cm>0 ? now : 0; }
    float t=calm ? 1 : (float)fmin(1,(now-n->turned)/.5), rest=1-t;
    n->in=t<1 ? n->inFrom+(n->inTo-n->inFrom)*(1-rest*rest*rest) : n->inTo;
    float width=n->win.width, out=1+(panelLean(n)+8)/fmaxf(1,width);
    n->edge=width*(out+n->in*(n->split-out));
    n->seen=n->in>0 ? n->edge+panelLean(n)+2 : 0;
}

// Sets up the still picture of the chord that comes next, beside the one before it, so a finger that stays is in the same spot
// in both pictures.
static void holdStill(BLNeck *n, const int64_t *frets, const uint8_t *fingers, const int64_t *was, const uint8_t *by, const uint8_t *tint, BOOL hand,
                      float yaw, float pitch, BOOL calm, double now) {
    float none[6]={0};
    int64_t shapes[12]={0};
    uint8_t numbers[12]={0};
    memcpy(shapes,frets,6*sizeof *shapes);
    memcpy(numbers,fingers,6);
    memcpy(shapes+6,was,6*sizeof *shapes);
    memcpy(numbers+6,by,6);
    n->motion.layout=NULL;        // a cut, not a move
    chooseCamera(n,BLFrets,YES,0,now);
    n->moved=0; n->yaw=yaw; n->pitch=pitch;
    updatePose(n,-1,0,0,-1,hand,shapes,numbers,tint,none,calm,now);
    fitFrets(n,frets,fingers,6);
    aim(n,calm,now);
}

// How big the strings' names are, and where. 0: none.
static float nameSize(const BLNeck *n) { return n->mode==BLPegs ? .52f*n->shot.cm : fretting(n) ? 12*fminf(1.1f,fmaxf(.66f,n->shot.cm/52.2f)) : 0; }
static V nameAt(const BLNeck *n, int s) { return n->mode==BLPegs ? post(n->layout,s)+xyz(0,0,.4f) : xyz(-.82f,stringY(n->layout,s,0),.24f); }

// What the app tells the picture. Same order as `Light` in neck.blood.
typedef struct {
    float hour;            // 0 late morning, 1/3 after school, 2/3 low sun, 1 night
    float hit, muddy;      // seconds since a clean change and since a muddy strum
    float paper;           // how much of the light lies on the paper
} BLLight;

// What scene.metal reads: `U` there. Laid out as std140 too, for the browser.
typedef struct {
    simd_float2 res, pt;
    float time, calm, cm, size;     // cm: points to a centimetre, size: radius of a string's name
    BLLight light;
    float fresh, elapsed;           // the trail starts over, seconds since the last frame
    simd_float4 mark[6];            // x, y, how visible, tint
    simd_float4 shape[6];           // fret, finger, ringing, correcting
    simd_float4 name[6];            // string name x, y and heard position x, y
    simd_float2 view, from;         // which part of the whole picture is drawn, in points
    simd_float4 panel;              // a panel's slanted left edge: x halfway down, lean, gutter. No gutter: no panel
    simd_float4 chalk;              // how far down the board is written on, then where the big letters are: top, bottom, right
    simd_float4 eye[6];             // where we look from now, from the board, and from the corner: x y z lens, yaw pitch roll shift
    simd_float4 face[4];            // the flat thing in the corner: its middle and half its width, then right, up and away. Half its height is in face[1].w
    float lean, pegs;               // how much of the corner shows, and whether a tuning peg takes the colour of its string
    float wipe;                     // 0..1 progress of the board erase-and-write transition
    float focus;                    // how far the eye has settled on the chalkboard, to read it
    float settle;                   // how much smaller the corner still is than at rest
    int strings, inspection;
    simd_float4 lit;
    simd_float2 press;
    simd_float4 guitar;
    simd_float4 palette[32];
    simd_float4 extra;              // x: hand is present in this frame
    simd_float4 shadowRow[3];       // camera-space (x, y, z, 1) -> directional hand shadow (u, v, depth)
    simd_float4 camProj;            // x: tan(fovY/2)*aspect, y: tan(fovY/2), z: 1/shadowSize, w: 1
} BLFrame;

// Orthographic sun camera tightly framed around the active neck/hand plane (shared by Mac SceneKit and WebGL).
typedef struct { V at; simd_quatf turn; float halfExtent; } BLShadowEye;
static BLShadowEye shadowViewFor(const BLEye *eye, float cm, BLSize pt, simd_float4 shadowRow[3], simd_float4 *camProj) {
    float halfTan=tanf(fmaxf(1e-3f,eye->tall*.5f));
    float aspect=pt.width/fmaxf(1.f,pt.height);
    float dist=pt.height*.5f/(fmaxf(1.f,cm)*halfTan);
    float R=fminf(42.f,fmaxf(16.f,.5f*hypotf(pt.width,pt.height)/fmaxf(1.f,cm)+6.f));
    V sBackC=simd_normalize(xyz(.62f,.58f,.40f));
    V sRightC=simd_normalize(simd_cross(xyz(0,1,0),sBackC));
    V sUpC=simd_cross(sBackC,sRightC);
    simd_quatf qCamToSun=simd_quaternion(simd_matrix(sRightC,sUpC,sBackC));
    V sunAtC=xyz(0,0,-dist)+50.f*sBackC;
    BLShadowEye sh={eye->at+simd_act(eye->turn,sunAtC),simd_mul(eye->turn,qCamToSun),R};
    if (shadowRow) {
        float inv2R=.5f/R;
        shadowRow[0]=(simd_float4){sRightC.x*inv2R,sRightC.y*inv2R,sRightC.z*inv2R,.5f-simd_dot(sRightC,sunAtC)*inv2R};
        shadowRow[1]=(simd_float4){-sUpC.x*inv2R,-sUpC.y*inv2R,-sUpC.z*inv2R,.5f+simd_dot(sUpC,sunAtC)*inv2R};
        shadowRow[2]=(simd_float4){-sBackC.x*.01f,-sBackC.y*.01f,-sBackC.z*.01f,(simd_dot(sBackC,sunAtC)-1.f)*.01f};
    }
    if (camProj) *camProj=(simd_float4){halfTan*aspect,halfTan,1.f/1024.f,1.f};
    return sh;
}

// What the picture remembers from one frame to the next, and what it is told about the room.
typedef struct {
    double born, drawn;
    float focus, shown, lit[8];
    BOOL still, moving, stale, pegs, open, hasHand;      // `open`: what can be pressed in the room shows
    int pointed, corner, strings, inspection;   // what is pointed at, in the order of `Thing` in home_view.blood
    float lean, step, settle, wipe;
    simd_float4 panel, chalk;
} BLStage;

// Goes to a corner of the room or back: a small step that way, a cut in the middle of it, and the other place comes to
// rest. How near it is runs evenly in time. Calm leaves only the cut.
static void walkTo(BLStage *t, int corner, float near, BOOL calm) {
    t->corner=MAX(0,MIN(STATION_COUNT-1,corner));
    BOOL there=near>=.5f; float step=2*near, left=2-2*near;
    t->lean=there;
    t->step=calm || there ? 0 : step*step;
    t->settle=calm || !there ? 0 : SETTLES*left*left;
}

// `there`: the corner's picture is loaded. `things`: so is the one of what can be pressed. `res`, `view` and `from` are the
// part that is drawn: in pixels, in points, and where it starts. The palette is the caller's.
static BLFrame sceneFrame(BLStage *t, const BLEye *eye, float cm, BLSize pt, BLSize view, BLSize res, float from, BLLight light, const BLMark *marks,
                          const V *names, float size, const uint8_t *tint, const float *energy, BOOL there, BOOL things, BOOL calm, double now) {
    BOOL first=t->drawn<=0;
    float passed=first ? 0 : (float)fmin(.1,now-t->drawn), lean=there ? t->lean : 0;
    // There is writing on the board: the eye settles on it, and lets go when there is none.
    float settle=t->still || first || calm ? 1 : passed/.3f;
    t->focus=t->chalk.x>0 ? fminf(1,t->focus+settle) : fmaxf(0,t->focus-settle);
    BLFrame u;
    memset(&u,0,sizeof u);
    u.res=(simd_float2){res.width,res.height}; u.pt=(simd_float2){pt.width,pt.height};
    u.time=t->still ? 12 : (float)(now-t->born); u.calm=calm; u.cm=cm; u.size=size; u.light=light;
    u.fresh=t->stale || t->moving || t->still; u.elapsed=passed;
    u.view=(simd_float2){view.width,view.height}; u.from=(simd_float2){from,0};
    u.panel=t->panel; u.chalk=t->chalk; u.lean=lean; u.pegs=t->pegs; u.strings=t->strings; u.inspection=t->inspection;
    u.settle=there ? t->settle : 0; u.wipe=t->still ? 1 : t->wipe; u.focus=t->focus*t->focus*(3-2*t->focus);
    float quick=t->still || first || calm ? 1 : passed/.13f;
    t->shown=t->open ? fminf(1,t->shown+quick*.5f) : fmaxf(0,t->shown-quick);
    // Skills (9) is the neck and the body together.
    for (int i=0;i<8;i++) t->lit[i]=t->open && (t->pointed==i+1 || (t->pointed==9 && (i==5 || i==6))) ? fminf(1,t->lit[i]+quick) : fmaxf(0,t->lit[i]-quick);
    u.lit=(simd_float4){t->lit[0],t->lit[1],t->lit[2],t->lit[3]};
    u.press=(simd_float2){things ? t->shown : 0,t->lit[7]};
    u.guitar=(simd_float4){t->lit[4],t->lit[5],t->lit[6],guitarAside(pt)/roomHeight(pt)};
    u.extra=(simd_float4){t->hasHand ? 1.f : 0.f,0,0,0};
    shadowViewFor(eye,cm,pt,u.shadowRow,&u.camProj);
    Station a=stations[AT_BOARD], b=stations[t->corner], all[3]={step_towards(&a,&b,there ? t->step : 0),a,b};
    float right[3], up[3], away[3]; axes(&b,right,up,away);
    u.face[0]=(simd_float4){b.at[0],b.at[1],b.at[2],b.half[0]};
    u.face[1]=(simd_float4){right[0],right[1],right[2],b.half[1]};
    u.face[2]=(simd_float4){up[0],up[1],up[2],0};
    u.face[3]=(simd_float4){away[0],away[1],away[2],0};
    for (int i=0;i<3;i++) {
        u.eye[2*i]=(simd_float4){all[i].x,all[i].y,all[i].z,all[i].lens};
        u.eye[2*i+1]=(simd_float4){all[i].yaw,all[i].pitch,all[i].roll,all[i].shift};
    }
    t->stale=NO; t->drawn=now;
    float zoom=pt.height*.5f/tanf(eye->tall*.5f);
    simd_quatf to=simd_inverse(eye->turn);
    #define SEEN(p) ({ V c_=simd_act(to,(p)-eye->at); (simd_float2){pt.width*.5f-c_.x/c_.z*zoom,pt.height*.5f+c_.y/c_.z*zoom}; })
    for (int s=0;s<t->strings;s++) {
        simd_float2 at=SEEN(marks[s].at), name=SEEN(names[s]), heard=marks[s].correcting ? SEEN(marks[s].heard) : name;
        u.mark[s]=(simd_float4){at.x,at.y,marks[s].shown,tint[s]};
        u.shape[s]=(simd_float4){marks[s].fret,marks[s].finger,energy[s],marks[s].correcting};
        u.name[s]=(simd_float4){name.x,name.y,heard.x,heard.y};
    }
    #undef SEEN
    return u;
}
