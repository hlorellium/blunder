// How the hand holds a chord. The chord says where fingertips press; every joint angle is then solved so
// the fingertips land exactly, bones keep their length, joints stay within what a hand can do, and
// nothing passes through the neck. Unused fingers rest curled, well above the strings.
typedef struct {
    V tip;                  // where the finger touches, or hovers
    int first, last, fret;  // the strings it presses; fret 0 when it is free
} BLDigit;

typedef struct {
    BLDigit digit[4];
    BLPose pose;
    BLBones bones;
} BLGrip;

// From the wrist toward the player's elbow: down, back, and along the neck to the body.
static const V forearm={.42f,.70f,-.58f};

// The top of a string, under a fingertip.
static V contact(int string, float x) { return xyz(x,stringY(string,x),.22f); }

// Distance to the outside of the neck: flat in front, round behind.
static float outside(V p) {
    float half=2.3f+.0092f*p.x, middle=-1.03f;
    float round=p.z>middle ? .18f : .95f;
    float y=fabsf(p.y)-(half-round), z=fabsf(p.z-middle)-(1.03f-round);
    return hypotf(fmaxf(y,0),fmaxf(z,0))+fminf(0,fmaxf(y,z))-round;
}

static float toSegment(V p, V a, V b) {
    V d=b-a;
    return simd_distance(p,a+d*fminf(1,fmaxf(0,simd_dot(p-a,d)/simd_dot(d,d))));
}

// Everything a good grip wants, as errors to be squared and added up.
enum { MostWishes=420 };
typedef struct { float *v; int n; } Wishes;
static void wish(Wishes *w, float error) { w->v[w->n++]=error; }
static void keep(Wishes *w, float v, float low, float high, float weight) {
    wish(w,weight*(v<low ? v-low : v>high ? v-high : 0));
}

// What a shape asks of the whole hand, each from 0 to 1.
typedef struct { float across, flat; } BLReach;     // how far over the strings it goes, and how much the index lies flat

static BLReach reachOf(const BLDigit *digit) {
    int lowest=5;
    for (int i=0;i<4;i++) if (digit[i].fret) lowest=MIN(lowest,digit[i].first);
    return (BLReach){(5-lowest)/5.f,digit[0].fret ? (digit[0].last-digit[0].first)/5.f : 0};
}
static float mix(float a, float b, float t) { return a+(b-a)*t; }

static int judge(const BLPose *pose, const BLDigit *digit, const BLPose *near, float *errors) {
    const float deg=M_PI/180;
    Wishes w={errors,0};
    BLBones b=bend(pose);
    const float *a=pose->a;
    float middle=0;
    int presses=0;
    for (int i=0;i<4;i++) if (digit[i].fret) { middle+=digit[i].tip.x-(i-1.5f)*1.6f; presses++; }
    middle=presses ? middle/presses : 6.4f;
    BLReach reach=reachOf(digit);
    for (int i=0;i<4;i++) {
        BLDigit d=digit[i];
        const float *q=a+6+4*i;
        V pad=b.pad[i], last=b.joint[bone[i][1]].p, mid=b.joint[bone[i][2]].p, first=b.joint[bone[i][3]].p;
        float r=tipRadius[i];
        BOOL barre=d.fret && d.first!=d.last;
        if (barre) {
            // Lie along the fret: every string under the finger is pressed by whichever bone is over it.
            for (int s=d.first;s<=d.last;s++) {
                V c=contact(s,d.tip.x);
                float gap=fminf(toSegment(c,pad,last)-r,fminf(toSegment(c,last,mid)-.92f*boneRadius[i],toSegment(c,mid,first)-boneRadius[i]));
                wish(&w,(s==d.first || s==d.last ? 10 : 5)*(gap+.04f));
            }
            wish(&w,5*(pad.x-d.tip.x)); wish(&w,3*(last.x-d.tip.x)); wish(&w,2*(mid.x-d.tip.x));
            wish(&w,6*(pad.y-d.tip.y+.12f));
            keep(&w,pad.z,.22f+r-.08f,.22f+r+.12f,8);
            wish(&w,.5f*q[2]);
        } else if (d.fret) {
            wish(&w,6.3f*(pad.x-d.tip.x)); wish(&w,14*(pad.y-d.tip.y)); wish(&w,14*(pad.z-d.tip.z-r+.06f));
            // Come down on the string from above, so its neighbours ring.
            keep(&w,simd_normalize(last-pad).z,.80f,1.1f,5);
            keep(&w,last.z,1.2f,9,3);
            wish(&w,.7f*(q[1]-34*deg)); wish(&w,.4f*(q[2]-58*deg));
        } else {
            // A finger with nothing to do bends along with the ones beside it, a little more open, and waits just
            // above the strings.
            float lean=0, knuckle=0, middle=0, sum=0;
            for (int j=i-1;j<=i+1;j+=2) if (j>=0 && j<4) {
                // The little finger shares tendons with the ring finger. An index that lies flat is no guide.
                float pull=(digit[j].fret ? 1 : .35f)*(j==0 && reach.flat>0 ? .15f : 1);
                lean+=pull*a[6+4*j]; knuckle+=pull*a[7+4*j]; middle+=pull*a[8+4*j]; sum+=pull;
            }
            keep(&w,pad.z-r,1.3f,3.4f,5); keep(&w,pad.y,.7f,3.4f,3);
            wish(&w,2.0f*(q[1]-(knuckle/sum-6*deg))); wish(&w,2.2f*(q[2]-fminf(70*deg,fmaxf(54*deg,.95f*middle/sum)))); wish(&w,2.2f*(q[0]-.9f*lean/sum));
            keep(&w,q[2],42*deg,80*deg,6);
        }
        if (!barre) wish(&w,(d.fret ? .7f : 2)*(q[3]-.55f*q[2]));
        if (d.fret) { wish(&w,.9f*q[0]); keep(&w,q[0],-7*deg,7*deg,3); }
        keep(&w,q[0],-16*deg,16*deg,12);
        keep(&w,q[1],-6*deg,85*deg,14); keep(&w,q[1],14*deg,70*deg,3);
        keep(&w,q[2],barre ? 0 : 4*deg,96*deg,12); keep(&w,q[2],0,80*deg,1.2f);
        keep(&w,q[3],0,62*deg,12); keep(&w,q[3],0,42*deg,2);
        for (int k=1;k<4;k++) for (int m=0;m<3;m++) {
            V c=simd_mix(b.joint[bone[i][k]].p,b.joint[bone[i][k+1]].p,m/3.f);
            keep(&w,outside(c)-(k==3 ? 1.05f : .95f)*boneRadius[i],0,99,7);
        }
        if (i==3) continue;
        // A finger with nothing to do stays on its own side of the ones beside it. Its tip can curl in behind them.
        if (!d.fret || !digit[i+1].fret) {
            keep(&w,b.joint[bone[i+1][2]].p.x-mid.x,.8f,99,4);
            keep(&w,b.pad[i+1].x-pad.x,.3f,99,4);
            // And nowhere does either tip sink into the other finger.
            for (int k=0;k<2;k++) {
                int me=i+k, by=i+1-k;
                V tip=b.pad[me], end=b.joint[bone[me][1]].p;
                V p[4]={b.pad[by],b.joint[bone[by][1]].p,b.joint[bone[by][2]].p,b.joint[bone[by][3]].p};
                for (int m=0;m<3;m++) {
                    keep(&w,toSegment(tip,p[m],p[m+1]),.98f*(tipRadius[me]+boneRadius[by]),99,6);
                    keep(&w,toSegment(end,p[m],p[m+1]),.98f*(boneRadius[me]+boneRadius[by]),99,6);
                }
            }
        }
        // Neighbours bend alike and don't fan out: that is what makes four fingers one hand.
        if (!(i==0 && reach.flat>0)) {
            const float *o=q+4;
            keep(&w,q[1]-o[1],-14*deg,14*deg,2.2f); keep(&w,q[2]-o[2],-20*deg,20*deg,1.6f);
        }
        keep(&w,q[4]-q[0],(digit[i+1].fret ? -3 : -10)*deg,9*deg,3);
        // Neighbours lie side by side, never through each other.
        keep(&w,simd_distance(pad,b.pad[i+1]),.90f*(tipRadius[i]+tipRadius[i+1]),99,5);
        float apart=boneRadius[i]+boneRadius[i+1];
        for (int k=1;k<3;k++) {
            V u=b.joint[bone[i][k]].p, half=simd_mix(u,b.joint[bone[i][k+1]].p,.5f);
            V p=b.joint[bone[i+1][k]].p, up=b.joint[bone[i+1][k+1]].p;
            keep(&w,toSegment(u,p,up),.90f*apart,99,5);
            keep(&w,toSegment(half,p,up),.86f*apart,99,5);
        }
    }
    // Every shape has its own wrist. For a small one the index side of the palm rests by the edge and the hand hangs
    // back. To get over to the low strings the wrist comes forward. For a barre it does too, and the knuckles run
    // along the neck so the index can lie flat.
    V index=b.joint[bone[0][3]].p, little=b.joint[bone[3][3]].p, wrist=b.joint[WristJoint].p;
    wish(&w,.8f*(outside(index)-mix(1.0f,1.3f,reach.flat)*handSize));
    wish(&w,.35f*(outside(little)-mix(2.1f-.7f*reach.across,1.3f,reach.flat)*handSize));
    wish(&w,.35f*((index.x+little.x)*.5f-middle)); wish(&w,.5f*(index.z+.5f)); wish(&w,.35f*(little.z+.6f));
    wish(&w,.45f*(wrist.x-middle-1.3f));
    wish(&w,.35f*(wrist.z-mix(-7.6f+3.4f*reach.across,-3.6f,reach.flat)));
    float bent=acosf(fminf(1,fmaxf(-1,-simd_dot(simd_normalize(b.joint[bone[1][3]].p-wrist),forearm))));
    wish(&w,.25f*bent); keep(&w,bent,0,48*deg,8);
    wish(&w,.2f*a[3]); wish(&w,.5f*a[4]); wish(&w,.5f*a[5]);
    // The thumb pad sits on the back of the neck, behind the index and middle fingers. It is high for a small shape,
    // and comes down to the middle to press against a barre.
    const float *q=a+22;
    V pad=b.pad[Thumb];
    wish(&w,8*(outside(pad)-tipRadius[Thumb]+.05f)); wish(&w,1.2f*(pad.y-mix(-1.1f+.8f*reach.across,.5f,reach.flat))); wish(&w,.8f*(pad.x-middle+1.6f));
    keep(&w,-simd_act(b.joint[bone[Thumb][1]].q,xyz(0,1,0)).z,.75f,2,3);
    keep(&w,pad.z,-9,-2.2f,6);
    wish(&w,.5f*q[0]); wish(&w,.5f*q[1]); wish(&w,.7f*q[2]); wish(&w,.5f*(q[3]-12*deg)); wish(&w,.5f*(q[4]-12*deg));
    keep(&w,q[0],-45*deg,45*deg,10); keep(&w,q[1],-40*deg,40*deg,10); keep(&w,q[2],-35*deg,35*deg,10);
    keep(&w,q[3],-8*deg,55*deg,10); keep(&w,q[4],-22*deg,60*deg,10);
    for (int k=1;k<4;k++) for (int m=k==1;m<3;m++) {
        V c=simd_mix(b.joint[bone[Thumb][k]].p,b.joint[bone[Thumb][k+1]].p,m/3.f);
        keep(&w,outside(c)-.95f*boneRadius[Thumb],0,99,7);
    }
    if (near) for (int i=0;i<HandAngles;i++) wish(&w,(i<3 ? .36f : 1.2f)*(a[i]-near->a[i]));
    return w.n;
}

static float total(const float *v, int n) {
    float sum=0;
    for (int i=0;i<n;i++) sum+=v[i]*v[i];
    return sum;
}

// Damped least squares (Levenberg-Marquardt) over the angles whose bit is set in `loose`.
static float settle(BLPose *pose, const BLDigit *digit, const BLPose *near, unsigned loose, int rounds) {
    static float slope[HandAngles][MostWishes];
    float now[MostWishes], next[MostWishes], damp=.01f;
    int id[HandAngles], count=0;
    for (int i=0;i<HandAngles;i++) if (loose>>i&1) id[count++]=i;
    int n=judge(pose,digit,near,now);
    float best=total(now,n);
    for (int round=0;round<rounds;round++) {
        for (int i=0;i<count;i++) {
            BLPose t=*pose;
            float h=id[i]<3 ? 2e-3f : 1e-3f;
            t.a[id[i]]+=h;
            judge(&t,digit,near,next);
            for (int k=0;k<n;k++) slope[i][k]=(next[k]-now[k])/h;
        }
        double normal[HandAngles][HandAngles+1];
        for (int i=0;i<count;i++) {
            for (int j=i;j<count;j++) {
                float v=0;
                for (int k=0;k<n;k++) v+=slope[i][k]*slope[j][k];
                normal[i][j]=normal[j][i]=v;
            }
            float v=0;
            for (int k=0;k<n;k++) v-=slope[i][k]*now[k];
            normal[i][count]=v;
        }
        BOOL better=NO;
        float gain=0;
        for (int tries=0;tries<7 && !better;tries++) {
            double m[HandAngles][HandAngles+1];
            memcpy(m,normal,sizeof m);
            for (int i=0;i<count;i++) m[i][i]+=damp*(m[i][i]+.05)+1e-6;
            // Symmetric and positive, so plain elimination is safe.
            for (int c=0;c<count;c++) for (int i=0;i<count;i++) if (i!=c) {
                double f=m[i][c]/m[c][c];
                for (int k=c;k<=count;k++) m[i][k]-=f*m[c][k];
            }
            BLPose t=*pose;
            for (int i=0;i<count;i++) t.a[id[i]]+=m[i][count]/m[i][i];
            judge(&t,digit,near,next);
            float e=total(next,n);
            if (e<best) {
                better=YES;
                gain=best-e;
                best=e;
                *pose=t;
                memcpy(now,next,n*sizeof(float));
                damp=fmaxf(1e-5f,.35f*damp);
            } else damp*=5;
        }
        if (!better || gain<1e-5f) break;
    }
    return best;
}

static BOOL sameContact(BLDigit a, BLDigit b) {
    return a.fret && a.fret==b.fret && a.first==b.first && a.last==b.last;
}

// A released string springs back to the open plane until the new finger lands.
// Keep an overlapping barre contact planted even when its span changes.
static BOOL planted(BLDigit a, BLDigit b, int s) {
    return a.fret && a.fret==b.fret && s>=MAX(a.first,b.first) && s<=MIN(a.last,b.last);
}

static void carryTips(BLGrip *g) {
    g->bones=bend(&g->pose);
    for (int i=0;i<4;i++) if (!g->digit[i].fret) g->digit[i].tip=g->bones.pad[i]-xyz(0,0,tipRadius[i]-.06f);
}

// `back` is how far behind its fret each finger presses (placing.h).
static BLGrip grip(const int64_t *frets, const uint8_t *fingers, const float *back) {
    // Solving takes a few hundredths of a second, so remember every shape.
    static struct { int64_t frets[6]; uint8_t fingers[6]; float back[4]; BLGrip grip; } known[32];
    static int kept;
    for (int i=0;i<MIN(kept,32);i++)
        if (!memcmp(known[i].frets,frets,sizeof known[i].frets) && !memcmp(known[i].fingers,fingers,6)
            && !memcmp(known[i].back,back,sizeof known[i].back)) return known[i].grip;
    BLGrip g={0};
    float middle=0;
    int presses=0;
    for (int i=0;i<4;i++) {
        BLHold h=holdOf(frets,fingers,i);
        BLDigit *d=&g.digit[i];
        *d=(BLDigit){.first=h.first,.last=h.last,.fret=h.fret};
        if (!d->fret) continue;
        d->tip=contact(d->first,fret(d->fret)-back[i]);
        middle+=d->tip.x;
        presses++;
    }
    middle=presses ? middle/presses : 6.4f;
    float least=1e9f;
    for (int k=0;k<8;k++) {
        BLPose p={{middle+(k&1 ? 2.2f : .4f),k&2 ? 7 : 5.5f,k&2 ? -5.5f : -7}};
        for (int i=0;i<4;i++) { p.a[7+4*i]=.52f; p.a[8+4*i]=.87f; p.a[9+4*i]=.49f; }
        p.a[25]=p.a[26]=.21f;
        if (k&4) { p.a[14]=.17f; p.a[18]=.26f; }      // ring and little finger leaning toward the body
        float e=settle(&p,g.digit,NULL,~0u,120);
        if (e<least) { least=e; g.pose=p; }
    }
    carryTips(&g);
    int slot=kept++%32;
    memcpy(known[slot].frets,frets,sizeof known[slot].frets);
    memcpy(known[slot].fingers,fingers,6);
    memcpy(known[slot].back,back,sizeof known[slot].back);
    known[slot].grip=g;
    return g;
}

static BLGrip interpolateGrip(BLGrip a, BLGrip b, float t) {
    if (t<=0) return a;
    if (t>=1) return b;
    BLGrip g={0};
    float arc=4*t*(1-t);
    for (int i=0;i<HandAngles;i++) {
        // Lead with the index. The little finger trails the palm by a few frames.
        int f=(i-6)/4;
        float beat=i>=6 && f<4 ? t+(.14f-.105f*f)*arc : t;
        g.pose.a[i]=a.pose.a[i]+(b.pose.a[i]-a.pose.a[i])*beat;
    }
    unsigned loose=0;
    for (int i=0;i<4;i++) {
        BLDigit u=a.digit[i], v=b.digit[i];
        if (sameContact(u,v)) {
            g.digit[i]=u;
            g.digit[i].tip=simd_mix(u.tip,v.tip,xyz(t,t,t));     // the same spot, unless it had to make room
            loose|=0xFu<<(6+4*i);
        } else if ((u.fret || v.fret) && !planted(u,v,MAX(u.first,v.first))) {
            // Lift from the knuckle on the way over.
            g.pose.a[7+4*i]-=.30f*arc;
            g.pose.a[8+4*i]-=.10f*arc;
        }
    }
    if (loose) {
        // Fingers both chords share stay on their string while the palm moves.
        BLPose near=g.pose;
        settle(&g.pose,g.digit,&near,loose,8);
    }
    carryTips(&g);
    return g;
}
