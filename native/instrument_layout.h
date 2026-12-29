#import <Foundation/Foundation.h>
#import <simd/simd.h>

typedef simd_float3 V;
static V xyz(float x, float y, float z) { return (V){x,y,z}; }
// A single set of measurements drives the meshes, contacts, string picking and animation.
// The two shapes in a frame always have a six-slot stride, regardless of the number of strings.
typedef struct {
    int strings, frets;
    float scale, halfNut, flare, spacing, spread, boardEnd, joint, depth, head;
} BLLayout;
static const BLLayout guitar={6,20,64.8f,2.45f,.0092f,.717f,.0055f,44.6f,35.5f,7.6f,1};
static const BLLayout concert={4,18,37.62f,1.825f,.019f,.92f,.009f,24.65f,21.5f,4.35f,.75f};
static float fret(const BLLayout *l, int n) { return l->scale * (1 - exp2f(-n / 12.f)); }
static float spacing(const BLLayout *l, float x) { return l->spacing+l->spread*x; }
static float stringY(const BLLayout *l, int s, float x) { return (s-(l->strings-1)*.5f)*spacing(l,x); }
static float boardHalf(const BLLayout *l, float x) { return l->halfNut+l->flare*x; }
static float gauge(const BLLayout *l, int s) {
    static const float nylon[]={.032f,.048f,.039f,.028f};
    return l==&concert ? nylon[s] : .065f-.009f*s;
}
static const float neckBackZ=-2.02f;

static float band(float a, float b, float x) {
    float t=fminf(1,fmaxf(0,(x-a)/(b-a)));
    return t*t*(3-2*t);
}
