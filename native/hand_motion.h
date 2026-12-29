// One clock for bones, fingertips and string stops. A negative phase follows live
// changes, otherwise the caller can scrub between two six-slot chord shapes.
#import "instrument_layout.h"
#import "placing.h"
#import "hand.h"
#import "fingering.h"

typedef struct {
    const BLLayout *layout;
    int64_t frets[12];
    uint8_t fingers[12];
    float back[2][4];
    BLGrip from, to, shown;
    double started;
    float t;
    BOOL preview, visible, snapped;
} BLHandMotion;

static BOOL sampleHand(BLHandMotion *m, const BLLayout *l, const int64_t *frets, const uint8_t *fingers,
                       float phase, BOOL visible, BOOL reduced, double now) {
    BOOL preview=phase>=0;
    BOOL cut=m->layout!=l || !m->visible || !m->shown.valid;
    BOOL changed=m->layout!=l || m->preview!=preview || m->visible!=visible ||
        memcmp(m->frets,frets,sizeof m->frets) || memcmp(m->fingers,fingers,sizeof m->fingers);
    if (changed) {
        memcpy(m->frets,frets,sizeof m->frets);
        memcpy(m->fingers,fingers,sizeof m->fingers);
        placeFingers(l,frets,fingers,m->back);
        m->layout=l;
        m->preview=preview;
        m->visible=visible;
        if (visible) {
            BLGrip first=grip(l,frets,fingers,m->back[0]);
            // Retarget from the displayed pose even when leaving a paused preview.
            m->from=preview || cut ? first : m->shown;
            m->to=preview ? grip(l,frets+6,fingers+6,m->back[1]) : first;
            m->started=cut || reduced ? now-1 : now;
        }
    }
    float t=preview ? phase : reduced ? 1 : band(0,.32f,now-m->started);
    if (!changed && t==m->t) return NO;
    m->t=t;
    if (visible) {
        m->shown=interpolateGrip(l,m->from,m->to,t);
        // If only the path failed, cut between the verified poses. An
        // unreachable chord itself gets labels only, never a guessed grip.
        m->snapped=!m->shown.valid && m->from.valid && m->to.valid;
        if (m->snapped)
            m->shown=preview && t<.5f ? m->from : m->to;
    }
    return YES;
}

typedef struct {
    V at;
    float opacity;
    int fret, finger, stop;
} BLStringContact;

static BLStringContact handContact(const BLHandMotion *m, int s) {
    const BLLayout *l=m->layout;
    int shape=m->preview && m->t>=.5f, slot=6*shape+s;
    int f=(int)m->frets[slot], i=m->fingers[slot]-1;
    BLStringContact c={.fret=f,.finger=i+1,.stop=f,.opacity=1};
    c.at=f>0 ? contact(l,s,fret(l,f)-m->back[shape][i>=0 && i<4 ? i : 0]) : xyz(.52f,stringY(l,s,.52f),.22f);
    if (!m->visible || !m->shown.valid || i<0 || i>=4 || f<=0) return c;
    BLDigit start=m->from.digit[i], end=m->to.digit[i];
    float t=m->snapped ? (float)(!m->preview || shape) : m->t;
    if (planted(start,end,s)) {
        c.at=contact(l,s,m->shown.digit[i].tip.x);
    } else {
        // A single number travels with the fingertip. A barre fades in place.
        if (start.first==start.last && end.first==end.last) {
            c.at=m->shown.digit[i].tip;
            if (!start.fret) c.opacity=t;
            if (!end.fret) c.opacity=1-t;
        } else c.opacity=m->preview ? fabsf(2*t-1) : t;
        if (t>.025f && t<.975f) c.stop=0;
    }
    return c;
}
