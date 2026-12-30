// The hand and its solver from native/, for the browser.
#include "../../native/hand_motion.h"
#include "../../native/hand_skin.h"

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
