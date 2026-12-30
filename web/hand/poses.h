// What the page hands over: the hand-tuned poses of assets/models.json, and the Mac's finished hand for every shape of the
// chord book (web/hand/bake.mjs), in every place its fingers can stand. The search for a good hand is so close between some
// that another rounding finds another one, and people copy this hand, so it isn't searched again. Only shapes that are
// not in the book are solved here.
#include "../../native/instrument_layout.h"
static struct { const BLLayout *layout; char key[14]; float a[28]; } poses[64];
typedef struct { int strings; int8_t fret[6], finger[6]; float back[4]; int valid; float a[28]; } Solved;
static const Solved *solved;
static int poseCount, solvedCount;
static const int modelRevision;
static void needModels(void) {}
static BOOL knownPose(const BLLayout *l, const char *key, float *to, int n) {
    for (int i=0;i<poseCount;i++) if (poses[i].layout==l && !memcmp(poses[i].key,key,2*l->strings+1)) {
        memcpy(to,poses[i].a,n*sizeof *to);
        return n==28;
    }
    return NO;
}
// 1 when it is known how the hand holds this, 0 when it is known that it can't, -1 when it has to be solved.
static int solvedPose(const BLLayout *l, const int64_t *frets, const uint8_t *fingers, const float *back, float *to, int n) {
    for (int i=0;i<solvedCount;i++) {
        const Solved *k=&solved[i];
        BOOL same=k->strings==l->strings && n==28;
        for (int s=0;same && s<l->strings;s++) same=k->fret[s]==MAX(0,frets[s]) && k->finger[s]==fingers[s];
        for (int j=0;same && j<4;j++) same=fabsf(k->back[j]-back[j])<1e-4f;
        if (!same) continue;
        if (k->valid) memcpy(to,k->a,n*sizeof *to);
        return k->valid;
    }
    return -1;
}
