// Where along the neck each finger presses. It goes just behind its own fret, where the string needs the least
// pressure, and only steps back to make room for a finger beside it on the same fret.
static const float behindFret=.59f;     // the middle of a fingertip that touches the wire
static const float besideFinger=.91f;   // what a finger likes to have next to another one
static const float squeezed=.62f;       // and what it can do with
static const float clearOfLast=.35f;    // how far to stay from the fret before

// What finger `i` (0 the index) holds in a shape: its fret, or 0, and the strings from low E.
typedef struct { int fret, first, last; } BLHold;

static BLHold holdOf(const int64_t *frets, const uint8_t *fingers, int i) {
    BLHold h={0,-1,-1};
    for (int s=0;s<6;s++) {
        if (fingers[s]!=i+1 || frets[s]<=0) continue;
        if (h.first<0) h.first=s;
        h.last=s;
        h.fret=(int)frets[s];
    }
    return h;
}

// How far behind its fret each finger presses, `apart` from the next one and no nearer than `least`. False when they don't all fit then.
static BOOL lineUp(const BLHold *hold, const float *least, float apart, float *back) {
    BOOL fits=YES;
    for (int i=3;i>=0;i--) {
        int f=hold[i].fret, beside=0;
        back[i]=behindFret;
        if (!f) continue;
        float room=fret(f)-fret(f-1)-clearOfLast;
        for (int j=0;j<4;j++) beside+=j!=i && hold[j].fret==f;
        // Higher up the neck the frets are closer, and so are the fingers.
        float step=beside ? fminf(apart,(room-behindFret)/beside) : 0;
        back[i]=fmaxf(behindFret,least[i]);
        for (int j=i+1;j<4;j++) if (hold[j].fret==f) back[i]=fmaxf(back[i],back[j]+step);
        if (back[i]>room+1e-3f) fits=NO;
    }
    return fits;
}

// Places both shapes of a change, six strings each. A finger they share gets one spot that suits both, so it can
// stay down. Only when there is no such spot does it have to shift a little.
static void placeFingers(const int64_t *frets, const uint8_t *fingers, float back[2][4]) {
    BLHold hold[2][4];
    float free[4]={0};
    for (int k=0;k<2;k++) for (int i=0;i<4;i++) hold[k][i]=holdOf(frets+6*k,fingers+6*k,i);
    for (float apart=besideFinger;apart>squeezed-.01f;apart-=besideFinger-squeezed) {
        float least[2][4]={{0}};
        BOOL fits=YES;
        for (int k=0;k<2;k++) lineUp(hold[k],free,apart,back[k]);
        // Moving one finger back can push its neighbour, which may be shared too, so go round once for each.
        for (int round=0;round<4;round++) {
            for (int i=0;i<4;i++) {
                BLHold a=hold[0][i], b=hold[1][i];
                if (a.fret && a.fret==b.fret && MAX(a.first,b.first)<=MIN(a.last,b.last))
                    least[0][i]=least[1][i]=fmaxf(back[0][i],back[1][i]);
            }
            fits=YES;
            for (int k=0;k<2;k++) fits&=lineUp(hold[k],least[k],apart,back[k]);
        }
        if (fits) return;
    }
    for (int k=0;k<2;k++) lineUp(hold[k],free,besideFinger,back[k]);
}
