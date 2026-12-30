// What the measurements, the hand and its solver are written in. On the Mac that is Apple's simd. Elsewhere (the browser,
// web/hand) the same few operations are written out here, so there is one solver and not two.
#ifndef BL_PORTABLE
#define BL_PORTABLE
#ifdef __APPLE__
#import <Foundation/Foundation.h>
#import <simd/simd.h>
#else
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "../web/hand/libc.h"
typedef bool BOOL;
#define YES true
#define NO false
#define MAX(a,b) ({ __typeof__(a) a_=(a); __typeof__(b) b_=(b); a_>b_ ? a_ : b_; })
#define MIN(a,b) ({ __typeof__(a) a_=(a); __typeof__(b) b_=(b); a_<b_ ? a_ : b_; })
#define many static inline __attribute__((overloadable))
typedef float simd_float2 __attribute__((ext_vector_type(2)));
typedef float simd_float3 __attribute__((ext_vector_type(3)));
typedef float simd_float4 __attribute__((ext_vector_type(4)));
typedef struct { simd_float4 vector; } simd_quatf;
typedef struct { simd_float3 columns[3]; } simd_float3x3;
many float simd_dot(simd_float3 a, simd_float3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
many float simd_dot(simd_float4 a, simd_float4 b) { return a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w; }
many float simd_length_squared(simd_float3 a) { return simd_dot(a,a); }
many float simd_length(simd_float3 a) { return sqrtf(simd_dot(a,a)); }
many float simd_length(simd_float4 a) { return sqrtf(simd_dot(a,a)); }
many float simd_distance(simd_float3 a, simd_float3 b) { return simd_length(a-b); }
many simd_float3 simd_normalize(simd_float3 a) { return a/simd_length(a); }
many simd_quatf simd_normalize(simd_quatf q) { return (simd_quatf){q.vector/simd_length(q.vector)}; }
many simd_float3 simd_cross(simd_float3 a, simd_float3 b) { return a.yzx*b.zxy-a.zxy*b.yzx; }
many float simd_clamp(float v, float a, float b) { return fminf(fmaxf(v,a),b); }
many simd_float3 simd_mix(simd_float3 a, simd_float3 b, simd_float3 t) { return a+(b-a)*t; }
many simd_float3 simd_mix(simd_float3 a, simd_float3 b, float t) { return a+(b-a)*t; }
many simd_float3x3 simd_matrix(simd_float3 a, simd_float3 b, simd_float3 c) { return (simd_float3x3){{a,b,c}}; }
many simd_quatf simd_quaternion(float x, float y, float z, float w) { return (simd_quatf){{x,y,z,w}}; }
many simd_quatf simd_quaternion(float angle, simd_float3 axis) { float s=sinf(angle*.5f); return (simd_quatf){{axis.x*s,axis.y*s,axis.z*s,cosf(angle*.5f)}}; }
many simd_quatf simd_quaternion(simd_float3x3 m) {
    simd_float3 a=m.columns[0], b=m.columns[1], c=m.columns[2];
    float t=a.x+b.y+c.z;
    if (t>=0) { float r=2*sqrtf(1+t), i=1/r; return (simd_quatf){{i*(b.z-c.y),i*(c.x-a.z),i*(a.y-b.x),r/4}}; }
    if (a.x>=b.y && a.x>=c.z) { float r=2*sqrtf(1-b.y-c.z+a.x), i=1/r; return (simd_quatf){{r/4,i*(a.y+b.x),i*(c.x+a.z),i*(b.z-c.y)}}; }
    if (b.y>=c.z) { float r=2*sqrtf(1-a.x-c.z+b.y), i=1/r; return (simd_quatf){{i*(a.y+b.x),r/4,i*(b.z+c.y),i*(c.x-a.z)}}; }
    float r=2*sqrtf(1-a.x-b.y+c.z), i=1/r; return (simd_quatf){{i*(c.x+a.z),i*(b.z+c.y),r/4,i*(a.y-b.x)}};
}
many simd_quatf simd_mul(simd_quatf p, simd_quatf q) {
    simd_float4 a=p.vector, b=q.vector;
    return (simd_quatf){{a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z}};
}
many simd_quatf simd_conjugate(simd_quatf q) { return (simd_quatf){q.vector*(simd_float4){-1,-1,-1,1}}; }
many simd_quatf simd_inverse(simd_quatf q) { return (simd_quatf){simd_conjugate(q).vector/simd_dot(q.vector,q.vector)}; }
many simd_float3 simd_act(simd_quatf q, simd_float3 v) { simd_float3 t=2*simd_cross(q.vector.xyz,v); return v+q.vector.w*t+simd_cross(q.vector.xyz,t); }
#undef many
#endif
#endif
