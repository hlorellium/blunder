// Where along the neck each finger presses. It goes just behind its own fret, where the string needs the least
// pressure, and only steps back to make room for a finger beside it on an adjacent string of the same fret.
static const float behindFret=.48f;     // the middle of a fingertip right behind the fret wire
static const float fingerSpan=1.04f;    // preferred 2D centre-to-centre room between fingertips on one fret
static const float fingerTight=.90f;    // minimum 2D centre-to-centre room when frets are tight
static const float clearOfLast=.35f;    // how far to stay from the fret before

// What finger `i` (0 the index) holds in a shape: its fret, or 0, and the strings in downstroke order.
typedef struct { int fret, first, last; } BLHold;

static BLHold holdOf(const BLLayout *l, const int64_t *frets, const uint8_t *fingers, int i) {
    BLHold h={0,-1,-1};
    for (int s=0;s<l->strings;s++) {
        if (fingers[s]!=i+1 || frets[s]<=0) continue;
        if (h.first<0) h.first=s;
        h.last=s;
        h.fret=(int)frets[s];
    }
    return h;
}

// Along-neck offset needed so fingers `a` and `b` on the same fret don't crowd each other.
// Fingers separated by one or more strings have lateral room to stay right near the wire,
// with only a small (~2 mm) step along the natural knuckle slant.
static float fretStagger(const BLLayout *l, BLHold a, BLHold b, float apart) {
    int gap=MAX(a.first-b.last,b.first-a.last);
    if (gap<=0) return apart;
    float dy=gap*spacing(l,fret(l,a.fret)-behindFret);
    return fmaxf(.25f,dy<apart ? sqrtf(apart*apart-dy*dy) : 0);
}

// How far behind its fret each finger presses, `apart` from neighbours and no nearer than `least`. False when they don't all fit then.
static BOOL lineUp(const BLLayout *l, const BLHold *hold, const float *least, float apart, float *back) {
    BOOL fits=YES;
    for (int i=3;i>=0;i--) {
        int f=hold[i].fret;
        back[i]=behindFret;
        if (!f) continue;
        back[i]=fmaxf(behindFret,least[i]);
        for (int j=i+1;j<4;j++) if (hold[j].fret==f) {
            float step=fretStagger(l,hold[i],hold[j],apart);
            if (step>0) back[i]=fmaxf(back[i],back[j]+step);
        }
    }
    // Higher up the neck frets are narrower; compress only the staggered fingers on any fret that overflows.
    for (int i=0;i<4;i++) {
        int f=hold[i].fret;
        if (!f) continue;
        float room=fret(l,f)-fret(l,f-1)-clearOfLast;
        float farthest=behindFret;
        for (int j=0;j<4;j++) if (hold[j].fret==f) farthest=fmaxf(farthest,back[j]);
        if (farthest>room+1e-3f) {
            fits=NO;
            if (farthest>behindFret+1e-4f && room>behindFret) {
                float s=(room-behindFret)/(farthest-behindFret);
                for (int j=0;j<4;j++) if (hold[j].fret==f && back[j]>behindFret)
                    back[j]=fmaxf(least[j],behindFret+(back[j]-behindFret)*s);
            }
        }
    }
    return fits;
}

// Places both shapes of a change, six slots each. A finger they share gets one spot that suits both, so it can
// stay down. Only when there is no such spot does it have to shift a little.
static void placeFingers(const BLLayout *l, const int64_t *frets, const uint8_t *fingers, float back[2][4]) {
    BLHold hold[2][4];
    float free[4]={0};
    for (int k=0;k<2;k++) for (int i=0;i<4;i++) hold[k][i]=holdOf(l,frets+6*k,fingers+6*k,i);
    for (float apart=fingerSpan;apart>fingerTight-.01f;apart-=fingerSpan-fingerTight) {
        float least[2][4]={{0}};
        BOOL fits=YES;
        for (int k=0;k<2;k++) lineUp(l,hold[k],free,apart,back[k]);
        // Moving one finger back can push its neighbour, which may be shared too, so go round once for each.
        for (int round=0;round<4;round++) {
            for (int i=0;i<4;i++) {
                BLHold a=hold[0][i], b=hold[1][i];
                if (a.fret && a.fret==b.fret && MAX(a.first,b.first)<=MIN(a.last,b.last))
                    least[0][i]=least[1][i]=fmaxf(back[0][i],back[1][i]);
            }
            fits=YES;
            for (int k=0;k<2;k++) fits&=lineUp(l,hold[k],least[k],apart,back[k]);
        }
        if (fits) return;
    }
    for (int k=0;k<2;k++) lineUp(l,hold[k],free,fingerSpan,back[k]);
}
