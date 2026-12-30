// The music room: a small ray-traced set, drawn once. It writes four layers stacked in one picture, and
// the Backlight shader lights them for the hour:
//   1 local colour   2 sun masks (late morning, after school, low sun)   3 line, contact shade, glow   4 lamp
// Build and run:  sh room/build.sh
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef W
#define W 2160
#endif
#define H (W*2/3)
#define SS 2
#include "stations.h"
typedef struct { float x,y,z; } V;
static V v(float x,float y,float z){ return (V){x,y,z}; }
static V add(V a,V b){ return v(a.x+b.x,a.y+b.y,a.z+b.z); }
static V sub(V a,V b){ return v(a.x-b.x,a.y-b.y,a.z-b.z); }
static V mul(V a,float s){ return v(a.x*s,a.y*s,a.z*s); }
static float dot(V a,V b){ return a.x*b.x+a.y*b.y+a.z*b.z; }
static V norm(V a){ return mul(a,1/sqrtf(dot(a,a))); }
static V cross(V a,V b){ return v(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x); }
static V hex(unsigned c){ return v(((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f); }
static float fract(float x){ return x-floorf(x); }
static float hash(float x,float y){ return fract(sinf(x*127.1f+y*311.7f)*43758.545f); }
static float clampf(float x,float a,float b){ return x<a?a:x>b?b:x; }
static float mixf(float a,float b,float t){ return a+(b-a)*t; }
static float noise(float x,float y){ float i=floorf(x),j=floorf(y),f=x-i,g=y-j; f=f*f*(3-2*f); g=g*g*(3-2*g);
    return mixf(mixf(hash(i,j),hash(i+1,j),f),mixf(hash(i,j+1),hash(i+1,j+1),f),g); }

// Smooth noise that is the same on both sides of a cell's edge, whatever the compiler does to the numbers.
static float speck(int i,int j){ unsigned h=(unsigned)i*374761393u+(unsigned)j*668265263u; h=(h^(h>>13))*1274126177u; return ((h^(h>>16))&0xffff)/65535.f; }
static float swell(float x,float y){ int i=(int)floorf(x),j=(int)floorf(y); float f=x-i,g=y-j; f=f*f*(3-2*f); g=g*g*(3-2*g);
    return mixf(mixf(speck(i,j),speck(i+1,j),f),mixf(speck(i,j+1),speck(i+1,j+1),f),g); }

#define BACK 5.0f
#define RIGHT 2.6f
typedef struct { float t; int id; V n, c; float glow; } Hit;

// Solid things: boxes turned about y (kind 0), round bars between two points (1), and soft things inside a box (2; skin says which).
typedef struct { int kind,id; V a,b; float r; V c; int skin; } Prim;
static Prim P[1024]; static int NP=0;
static void box(int id,V lo,V hi,float turn,unsigned c,int skin){ P[NP++]=(Prim){0,id,mul(add(lo,hi),.5f),mul(sub(hi,lo),.5f),turn,hex(c),skin}; }
static void bar(int id,V a,V b,float r,unsigned c){ P[NP++]=(Prim){1,id,a,b,r,hex(c),0}; }

static void soft(int id,int which,V at,V half,float turn){ P[NP++]=(Prim){2,id,v(at.x,half.y,at.z),half,turn,v(0,0,0),which}; }
static void onTop(int id,int which,V at,V half,float turn){ P[NP++]=(Prim){2,id,v(at.x,at.y+half.y,at.z),half,turn,v(at.y,0,0),which}; }
static V turned(V at,float turn,float x,float y,float z){ float s=sinf(turn),c=cosf(turn); return v(at.x+c*x+s*z,y,at.z-s*x+c*z); }

static int in(float x,float a,float b){ return x>a && x<b; }
static int hole(int wall,float s,float y){            // where daylight comes through
    if (wall==0) return in(s,.62f,1.80f) && in(y,.95f,2.78f);
    return (in(s,3.62f,4.72f)||in(s,2.2f,3.3f)||in(s,.8f,1.9f)) && in(y,.45f,2.86f);
}
// Flat cut-outs that stand in the room: only the moving curtains cast their shadow here (scene.metal draws them).
// All former 2D props (wall guitar, plants, clock) are now true 3D geometry.
static int curtain(float x,float y,float x0,float x1,int side,V*c){
    if (y<.80f||y>2.86f) return 0;
    float w=x1-x0, tie=exp2f(-powf((y-1.42f)/.42f,2))*.46f, low=y<1.42f?.16f*(1-expf(-(1.42f-y)*3)):0;
    float a=x0,b=x1; if (side<0) b-=w*(tie-low); else a+=w*(tie-low);
    if (x<a||x>b) return 0;
    float u=(x-a)/(b-a), f=sinf(u*21+sinf(y*2.3f)*.5f)+.45f*sinf(u*47+1.3f);
    *c=mul(hex(0xeeb04a),f>.35f?1.06f:f>-.55f?.90f:.74f);
    if (fabsf(y-1.42f)<.022f) *c=hex(0xb4503a);
    return 1;
}
static int flats(V o,V d,float far_,Hit*h,int shadow){
    if (!shadow) return 0;
    int got=0; V c;
    #define ZP(Z) float t=((Z)-o.z)/d.z; if (t>1e-3f && t<far_) { float x=o.x+d.x*t, y=o.y+d.y*t;
    { ZP(4.86f) if (in(x,.28f,.78f)&&curtain(x,y,.28f,.78f,-1,&c)) { got=1; far_=t; }
                else if (in(x,1.62f,1.98f)&&curtain(x,y,1.62f,1.98f,1,&c)) { got=1; far_=t; } } }
    { float t=(2.50f-o.x)/d.x; if (t>1e-3f&&t<far_) { float z=o.z+d.z*t,y=o.y+d.y*t;
        if ((in(z,4.55f,4.90f)&&curtain(z,y,4.55f,4.90f,1,&c))||(in(z,3.32f,3.66f)&&curtain(z,y,3.32f,3.66f,-1,&c))) { got=1; far_=t; } } }
    return got;
}
static int solid(const Prim*p,V o,V d,float far_,float*T,V*N);
// Soft things, found by walking along the ray: 0 jacket, 1 school bag, 2 the fan's foot. y is height above the floor.
static float roundbox(V p,V h,float r){ float x=fabsf(p.x)-h.x+r,y=fabsf(p.y)-h.y+r,z=fabsf(p.z)-h.z+r; float X=fmaxf(x,0),Y=fmaxf(y,0),Z=fmaxf(z,0); return sqrtf(X*X+Y*Y+Z*Z)+fminf(fmaxf(x,fmaxf(y,z)),0)-r; }
static float limb(V p,V a,V b,float r0,float r1){ V q=sub(p,a),e=sub(b,a); float t=clampf(dot(q,e)/dot(e,e),0,1); V k=sub(q,mul(e,t)); return sqrtf(dot(k,k))-mixf(r0,r1,t); }
static float melt(float a,float b,float k){ float h=fmaxf(k-fabsf(a-b),0)/k; return fminf(a,b)-h*h*k*.25f; }
#define UKE .62f
static int UKULELE;                                    // whether that hangs on the wall instead of the guitar
static float shape(int kind,V p,int*part){
    float d=1e9f,e; *part=0;
    #define PART(E,N) e=(E); if (e<d) { d=e; *part=N; }
    if (kind==0) {                                    // a varsity jacket over the chair back, seen from behind
        float ax=fabsf(p.x), hang=clampf((.78f-p.y)*2.6f,0,1), pull=fmaxf(0,1-ax/.20f);
        float fold=hang*(.0075f*sinf(p.x*34+2.2f*sinf(p.y*5)+.6f)+.004f*sinf(p.x*71-p.y*8))+.005f*sinf((p.y+ax*.9f)*44)*(1-hang)*pull;
        float top=.835f-.55f*ax*ax-.16f*ax, low=.385f+.012f*sinf(p.x*11+.8f)+.02f*p.x;
        V b=v(p.x/(.93f+.13f*hang),p.y,p.z+.012f*hang);
        float body=roundbox(sub(b,v(0,.60f,0)),v(.200f,.40f,.030f+.016f*hang),.028f)+fold; body=fmaxf(body,fmaxf(p.y-top,low-p.y)*.9f);
        PART(body,0) if (p.y<low+.062f) *part=2;
        V m=v(ax,p.y,p.z); float k=p.x>0?.025f:-.02f;    // empty sleeves, hanging straight down
        V e0=v(.176f,.745f,-.012f), e1=v(.232f,.60f,-.030f), e2=v(.236f+k*.5f,.375f+k,-.034f);
        m.z*=1.25f; float arm=melt(limb(m,e0,e1,.046f,.050f),limb(m,e1,e2,.050f,.040f),.04f)+.0032f*sinf(p.y*41+p.x*30)+.002f*sinf(p.y*83);
        PART(arm,1) if (e<=d && p.y<.402f+k) *part=2;
        V c=v(p.x,p.y-(.832f-.9f*p.x*p.x),p.z+.004f); PART(roundbox(c,v(.098f,.030f,.040f),.018f),2)     // ribbed collar, folded flat
        return d*.72f;
    }
    if (kind==1) {                                    // a canvas rucksack, leaning
        float a=.17f; V q=v(p.x,p.y*cosf(a)-p.z*sinf(a),p.y*sinf(a)+p.z*cosf(a)); q.x*=1+.10f*(q.y-.2f)/.2f;
        float sag=.008f*sinf(q.y*26+q.x*11);
        PART(roundbox(sub(q,v(0,.200f,0)),v(.160f,.200f,.085f),.062f)+sag,0)
        PART(roundbox(sub(q,v(0,.115f,-.095f)),v(.112f,.088f,.034f),.030f)+sag*.5f,1)
        float lid=roundbox(sub(q,v(0,.345f,-.022f)),v(.156f,.070f,.092f),.050f)+sag*.5f; PART(lid,2)
        for (int s=-1;s<=1;s+=2) { PART(roundbox(sub(q,v(s*.066f,.250f,-.118f)),v(.013f,.075f,.012f),.006f),3) PART(roundbox(sub(q,v(s*.066f,.205f,-.130f)),v(.020f,.014f,.007f),.004f),4) }
        V h=v(q.x,q.y-.405f,q.z-.03f); PART(hypotf(hypotf(h.x,h.y)-.040f,h.z)-.009f,3)
        PART(limb(q,v(.150f,.33f,.03f),v(.215f,.17f,-.01f),.016f,.014f),3) PART(limb(q,v(.215f,.17f,-.01f),v(.235f,.045f,-.07f),.014f,.014f),3)
        return d*.80f;
    }
    if (kind==3) {                                    // teapot
        V b=v(p.x,(p.y-.085f)*1.12f,p.z); PART(sqrtf(dot(b,b))-.088f,0) PART(limb(p,v(.07f,.07f,0),v(.155f,.150f,0),.020f,.011f),0)
        V h=v(p.x+.105f,p.y-.095f,p.z); PART(hypotf(hypotf(h.x,h.y)-.046f,h.z)-.010f,0)
        V l=v(p.x,p.y-.172f,p.z); PART(sqrtf(dot(l,l))-.017f,1) if (e>.01f&&d<.01f&&*part==0&&in(p.y,.135f,.146f)) *part=1; return d*.8f; }
    if (kind==4) {                                    // cup and saucer, with a spoon
        p=mul(p,1/.92f);
        float R=hypotf(p.x,p.z), lift=.0045f+.16f*fmaxf(R-.040f,0);
        PART(fmaxf(fabsf(p.y-lift)-.0028f,R-.072f),0) if (e<=d&&in(R,.0615f,.0650f)&&p.y>lift) *part=1;
        float wall=.027f+.019f*powf(clampf((p.y-.008f)/.056f,0,1),.6f);
        PART(fmaxf(fabsf(R-wall)-.0022f,fabsf(p.y-.036f)-.028f),0) if (e<=d&&*part==0&&R>wall&&in(p.y,.050f,.055f)) *part=1;
        PART(fmaxf(R-wall,fabsf(p.y-.052f)-.002f),2)
        V h=v(p.x-.055f,(p.y-.038f)*.9f,p.z); PART(hypotf(hypotf(h.x,h.y)-.015f,h.z)-.0038f,0)
        V q=v(p.x*.98f+p.z*.20f,p.y-.0115f,-p.x*.20f+p.z*.98f-.057f); PART(limb(q,v(-.022f,0,0),v(.058f,.005f,0),.0021f,.0032f),3)
        V bowl=v((q.x+.032f)*.66f,(q.y+.001f)*2.4f,q.z); PART((sqrtf(dot(bowl,bowl))-.0098f)*.5f,3) return d*.7f*.92f; }
    if (kind==6) {                                    // a pencil, lying along x with its point to the right
        float ang=atan2f(p.z,p.y-.0040f), R=hypotf(p.z,p.y-.0040f), six=R*cosf(fmodf(ang+6.2832f,1.0472f)-.5236f);
        float cone=.0040f*clampf((.075f-p.x)/.019f,0,1);
        PART(fmaxf(six-fminf(.0038f,cone),fabsf(p.x)-.075f),0) if (e<=d) *part=p.x>.0705f?3:p.x>.0565f+.0012f*cosf(ang*6)?2:in(p.x,-.0700f,-.0665f)?1:0; return d*.6f; }
    if (kind==8) {                                    // a tuning fork, lying along x with its two prongs to the left
        float z=fabsf(p.z), bend=hypotf(p.x-.014f,z); V q=v(p.x,p.y-.0032f,p.z);
        PART(roundbox(v(p.x+.026f,q.y,z-.0085f),v(.040f,.0030f,.0022f),.0010f),0)                       // prongs
        PART(fmaxf(fmaxf(fabsf(bend-.0085f)-.0022f,.014f-p.x),fabsf(q.y)-.0030f),0)                     // where they join
        PART(limb(q,v(.024f,0,0),v(.050f,0,0),.0026f,.0022f),0) PART(sqrtf((p.x-.0535f)*(p.x-.0535f)+dot(v(0,q.y,q.z),v(0,q.y,q.z)))-.0040f,0) return d*.7f; }
    if (kind==9) {                                    // an amp's knob, facing -z: a skirt, a ribbed cap and a metal top
        float X=p.x,Y=p.y-.028f,R=hypotf(X,Y),out=-p.z,ang=atan2f(X,Y);
        PART(fmaxf(R-.0245f+.18f*out,fabsf(out-.0025f)-.0030f),0)
        PART(fmaxf(R-.0178f+.12f*out+.0006f*cosf(ang*26),fabsf(out-.0105f)-.0105f),0) if (e<=d&&R<.0118f&&out>.0195f) *part=1; return d*.7f; }
    if (kind==10) {                                   // a switch's nut (its lever is drawn by the app) and, 38 mm to its right, a lamp
        float Y=p.y-.028f,X=p.x+.019f,R=hypotf(X,Y),out=-p.z, six=fmaxf(fabsf(X)*.866f+fabsf(Y)*.5f,fabsf(Y));
        PART(fmaxf(six-.0100f,fabsf(out-.002f)-.0025f),0) PART(fmaxf(R-.0062f,fabsf(out-.004f)-.0040f),0) if (e<=d&&R<.0042f&&out>.006f) *part=1;
        X=p.x-.019f; R=hypotf(X,Y); PART(fmaxf(R-.0118f,fabsf(out-.002f)-.0025f),0) V b=v(X,Y,(out-.003f)*1.1f); PART(sqrtf(dot(b,b))-.0088f,2) return d*.7f; }
    if (kind==7) {                                    // a pick: a triangle with bowed sides, its point towards -z
        float X=fabsf(p.x), far1=hypotf(X+.0205f,p.z-.0085f)-.0335f, far2=hypotf(p.x,p.z+.0290f)-.0400f, m=melt(-far1,-far2,.007f);
        PART(fmaxf(-m,fabsf(p.y-.0012f)-.0009f),0) return d*.7f; }
    if (kind==5) {                                    // strawberry shortcake on a plate
        float R=hypotf(p.x,p.z); PART(fmaxf(fabsf(p.y-.008f-.10f*fmaxf(R-.06f,0))-.005f,R-.092f),0)
        float wedge=fmaxf(fmaxf(-p.z-.050f,p.z*.40f+fabsf(p.x)*.92f-.040f),fabsf(p.y-.050f)-.038f); PART(wedge-.004f,1) if (e<=d&&*part==1&&(in(p.y,.044f,.053f))) *part=2; if (*part==1&&p.y<.080f&&p.y>.014f&&(p.y<.040f||p.y>.057f)) *part=4;
        V b=v(p.x,(p.y-.108f)*.85f,p.z+.018f); PART(sqrtf(dot(b,b))-.019f,3) return d*.7f; }
    if (kind==11) {                                   // 3D potted ficus / broadleaf plant (terracotta pot + soil + 3D arching leaves)
        float R=hypotf(p.x,p.z);
        float potR=.105f+.038f*clampf(p.y/.24f,0,1);
        PART(fmaxf(R-potR,fabsf(p.y-.12f)-.12f),0)                                                     // tapered terracotta pot
        PART(fmaxf(R-.152f,fabsf(p.y-.225f)-.022f),1)                                                  // pot rim
        PART(fmaxf(R-.132f,fabsf(p.y-.220f)-.008f),2)                                                  // dark soil
        // Main woody stem + 3 branches
        PART(limb(p,v(0,.22f,0),v(.015f,.52f,-.01f),.015f,.009f),2)
        PART(limb(p,v(.01f,.38f,0),v(-.14f,.58f,-.06f),.009f,.005f),2)
        PART(limb(p,v(.01f,.42f,0),v(.15f,.62f,.05f),.009f,.005f),2)
        // 11 sculpted 3D curved leaves radiating in 360 degrees
        static const float LF[11][5]={
            {-.18f,.62f,-.08f,-.55f,.115f}, {.19f,.66f,.06f,.50f,.120f}, {.02f,.70f,-.03f,.08f,.110f},
            {-.12f,.49f,.13f,-.45f,.105f}, {.13f,.52f,-.13f,.48f,.110f}, {-.22f,.44f,-.02f,-.75f,.100f},
            {.21f,.47f,.03f,.70f,.105f}, {-.05f,.57f,-.16f,-.20f,.105f}, {.06f,.58f,.16f,.25f,.100f},
            {-.14f,.35f,-.11f,-.65f,.095f}, {.14f,.36f,.10f,.60f,.095f}
        };
        for (int i=0;i<11;i++) {
            V c=v(LF[i][0],LF[i][1],LF[i][2]);
            float ca=cosf(LF[i][3]), sa=sinf(LF[i][3]), rad=LF[i][4];
            V q=sub(p,c);
            V r=v(ca*q.x-sa*q.y, sa*q.x+ca*q.y, q.z);
            float arch=r.x*r.x*1.8f+r.z*r.z*2.2f;
            V ell=v(r.x/rad, (r.y+arch)/.022f, r.z/(rad*.62f));
            PART((sqrtf(dot(ell,ell))-1.0f)*.022f, 3+(i&1))
        }
        return d*.70f;
    }
    if (kind==12) {                                   // 3D acoustic wall guitar (body, waist, soundhole, bridge, neck, headstock, hanger)
        // Local y=0 is bottom of body; shift so body center is at y=0.30
        V g=v(p.x,p.y-.30f,p.z);
        float low=hypotf(g.x/.185f,(g.y+.11f)/.165f)-1.0f;
        float up=hypotf(g.x/.140f,(g.y-.13f)/.125f)-1.0f;
        float body2d=melt(low,up,.16f)*.15f;
        float depth=.046f;
        float body=fmaxf(body2d,fabsf(g.z)-depth)-.007f;
        PART(body,0)
        // Dark pickguard + bridge on front (-z)
        if (g.z<-depth+.012f && body2d<-.010f) {
            if (hypotf(g.x,g.y-.045f)<.052f) *part=2;                                                  // soundhole
            else if (hypotf(g.x,g.y-.045f)<.060f) *part=3;                                             // rosette
            else if (in(g.y,-.16f,-.13f)&&fabsf(g.x)<.072f) *part=4;                                   // bridge
            else if (hypotf(g.x-.075f,g.y-.01f)<.060f && g.x>.035f) *part=4;                           // pickguard
        } else if (fabsf(g.z)<depth-.006f && body2d>-.012f) *part=1;                                   // mahogany sides
        // 3D neck & fretboard
        PART(roundbox(sub(g,v(0,.52f,-.016f)),v(.026f,.30f,.015f),.005f),4)
        // 3D headstock + tuning pegs + wall hanger
        PART(roundbox(sub(g,v(0,.88f,-.014f)),v(.038f,.085f,.011f),.005f),1)
        for (int s=-1;s<=1;s+=2) for (int k=0;k<3;k++)
            PART(limb(g,v(s*.036f,.83f+k*.046f,-.014f),v(s*.060f,.83f+k*.046f,-.014f),.008f,.010f),3)
        PART(roundbox(sub(g,v(0,.80f,.032f)),v(.046f,.032f,.022f),.006f),1)                            // wooden wall mount
        return d*.75f;
    }
    if (kind==15) return shape(12,mul(p,1/UKE),part)*UKE;    // a ukulele is a small one, with a tie of its own colours
    if (kind==13) {                                   // 3D round wooden wall clock (turned bezel, recessed cream dial, brass pin, hands)
        V q=v(p.x,p.y-.17f,p.z);
        float R=hypotf(q.x,q.y);
        PART(fmaxf(fmaxf(R-.155f,.132f-R),fabsf(q.z)-.024f)-.005f,0)                                   // turned wood bezel
        PART(fmaxf(R-.142f,fabsf(q.z-.010f)-.008f),1)                                                  // recessed cream face
        PART(limb(q,v(0,0,-.006f),v(.055f,.045f,-.006f),.005f,.004f),2)                                // hour hand
        PART(limb(q,v(0,0,-.009f),v(-.022f,.095f,-.009f),.0035f,.0028f),2)                             // minute hand
        PART(sqrtf(dot(sub(q,v(0,0,-.011f)),sub(q,v(0,0,-.011f))))-.010f,3)                            // brass center cap
        return d*.75f;
    }
    if (kind==14) {                                   // 3D pyramid wooden metronome
        float w=.052f-.024f*clampf(p.y/.20f,0,1);
        PART(roundbox(sub(p,v(0,.10f,0)),v(w,.10f,w*.85f),.007f),0)
        PART(roundbox(sub(p,v(0,.105f,-w*.80f)),v(w*.45f,.075f,.004f),.002f),1)
        PART(limb(p,v(0,.04f,-w*.86f),v(.014f,.17f,-w*.86f),.0025f,.0025f),2)
        return d*.75f;
    }
    PART(fmaxf(hypotf(p.x,p.z)-.165f+p.y*.8f,fabsf(p.y-.02f)-.02f),0)
    return d*.8f;
}
static V local(const Prim*p,V q){ V r=sub(q,p->a); float s=sinf(p->r),c=cosf(p->r); return v(c*r.x-s*r.z,q.y-(p->kind==2?p->c.x:0),s*r.x+c*r.z); }
static int softly(const Prim*p,V o,V d,float far_,float*T,V*N,int*part){
    Prim b=*p; b.kind=0; float t; V n;
    V r=local(p,o); r.y-=p->a.y-p->c.x; int inside=fabsf(r.x)<p->b.x&&fabsf(r.y)<p->b.y&&fabsf(r.z)<p->b.z;
    if (inside) t=2e-3f; else if (!solid(&b,o,d,far_,&t,&n)) return 0;
    float end=fminf(far_,t+2*sqrtf(dot(p->b,p->b)));
    for (int i=0;i<110&&t<end;i++) { float k=shape(p->skin,local(p,add(o,mul(d,t))),part); if (k<4e-4f) {
            V q=local(p,add(o,mul(d,t))); int z; float e=1.2e-3f;
            V g=norm(v(shape(p->skin,v(q.x+e,q.y,q.z),&z)-shape(p->skin,v(q.x-e,q.y,q.z),&z),shape(p->skin,v(q.x,q.y+e,q.z),&z)-shape(p->skin,v(q.x,q.y-e,q.z),&z),shape(p->skin,v(q.x,q.y,q.z+e),&z)-shape(p->skin,v(q.x,q.y,q.z-e),&z)));
            float s=sinf(p->r),c=cosf(p->r); *N=v(c*g.x+s*g.z,g.y,-s*g.x+c*g.z); *T=t; return t>1e-3f; }
        t+=fmaxf(k,3e-4f); }
    return 0;
}
static V dyed(int kind,int part,V p){                  // their colours
    if (kind==0) { static const unsigned c[]={0xb53a32,0xefdcb4,0xb53a32}; V k=hex(c[part]);
        if (part==2) { float u=p.y>.7f?(p.y+.9f*p.x*p.x-.832f)/.012f:fract((p.y-.38f)/.034f)*3-1.5f; if (fabsf(u)<.55f) k=hex(0xf3e2ba); }
        return k; }
    if (kind==1) { static const unsigned c[]={0x66743a,0x707f40,0x707f40,0xa8652f,0xf2d489}; return hex(c[part]); }
    if (kind==3) { static const unsigned c[]={0xfbf5ea,0xe88f9a}; return hex(c[part]); }
    if (kind==4) { static const unsigned c[]={0xfbe8e2,0x3f74aa,0xb8622a,0xaab6bc}; V k=hex(c[part]); p=mul(p,1/.92f);
        if (part==2) {                                // deeper in the middle, with the window in it
            float R=hypotf(p.x,p.z)/.045f; k=R>.80f?hex(0xd98a45):k;
            float u=(p.x*.94f+p.z*.34f+.010f)/.0125f, t=(-p.x*.34f+p.z*.94f-.012f)/.0150f;
            if (fabsf(u)<1&&fabsf(t)<1&&fabsf(u)>.10f&&fabsf(t)>.09f) k=hex(0xf0b777); }
        if (part==3) { V q=v(p.x*.98f+p.z*.20f,0,-p.x*.20f+p.z*.98f-.057f); if (hypotf((q.x+.035f)*.7f,q.z-.0025f)<.0034f||(q.x>-.014f&&q.z>.0004f)) k=hex(0xfffdf4); }
        return k; }
    if (kind==6) { static const unsigned c[]={0x2f4470,0xe2b04a,0xefcf9c,0x3a3038}; return hex(c[part]); }
    if (kind==9) { float X=p.x,Y=p.y-.028f; return part?mul(hex(0xc9ced0),fabsf(fract(atan2f(X,Y)/3.1416f+.18f)-.5f)<.10f?1.18f:1):hex(0x342e3a); }
    if (kind==10) { static const unsigned c[]={0xb9c3c6,0x342e3a,0xf2a23c}; V k=hex(c[part]); if (part==2&&hypotf(p.x-.0165f,p.y-.0315f)<.0024f) k=hex(0xffe9b8); return k; }
    if (kind==8) { float z=fabsf(p.z)-.0085f; return hex(p.x<.014f&&fabsf(z)<.0007f?0xf4f7f4:p.x>.020f&&p.x<.049f&&in(p.z,.0004f,.0013f)?0xf4f7f4:0xa3b2ba); }   // steel, with a glint along it
    if (kind==7) { float k=swell(p.x*130+9,p.z*105+4); return hex(k>.66f?0x96502a:k>.42f?0x74341f:0x55241e); }   // tortoiseshell
    if (kind==5) { static const unsigned c[]={0xfbf5ea,0xfffaf0,0xe4606a,0xe2404a,0xf4d08a}; return hex(c[part]); }
    if (kind==11) { static const unsigned c[]={0xc96844,0xd67752,0x4a3126,0x5a944a,0x73ac59}; return hex(c[part]); }
    if (kind==12) { static const unsigned c[]={0xe69b48,0x7c3e26,0x2e1a18,0xf2dfba,0x4a261e}; V k=hex(c[part]);
        if (part==4 && p.y>.54f && p.y<1.10f) { float fr=fract((p.y-.54f)/.048f); if (fr<.09f) k=hex(0xd8c494); }
        return k; }
    if (kind==15) { static const unsigned c[]={0xb8623a,0x6e3422,0x2e1a18,0xf2dfba,0x4a261e}; V k=hex(c[part]);
        if (part==4 && p.y>.54f*UKE && p.y<1.10f*UKE) { float fr=fract((p.y/UKE-.54f)/.066f); if (fr<.11f) k=hex(0xd8c494); }
        return k; }
    if (kind==13) {
        if (part==1) { float qy=p.y-.17f; float a=atan2f(p.x,qy), R=hypotf(p.x,qy)/.132f; if (fabsf(fract(a/6.2832f*12+.5f)-.5f)<.06f && R>.74f && R<.90f) return hex(0x4a3a36); return hex(0xf8f0dc); }
        static const unsigned c[]={0x7a4228,0xf8f0dc,0x342c34,0xd8a848}; return hex(c[part]);
    }
    if (kind==14) { static const unsigned c[]={0x8a482c,0xeedfb8,0xd6a648}; return hex(c[part]); }
    return hex(0xe8dcc0);
}
static int solid(const Prim*p,V o,V d,float far_,float*T,V*N){
    if (p->kind==2) { int part; return softly(p,o,d,far_,T,N,&part); }
    if (p->kind==0) {
        float s=sinf(p->r),c=cosf(p->r); V q=sub(o,p->a); V O=v(c*q.x-s*q.z,q.y,s*q.x+c*q.z), D=v(c*d.x-s*d.z,d.y,s*d.x+c*d.z);
        float a=-1e9f,b=1e9f; int ax=0; float sg=1; float oo[3]={O.x,O.y,O.z},dd[3]={D.x,D.y,D.z},hh[3]={p->b.x,p->b.y,p->b.z};
        for (int i=0;i<3;i++){ float iv=1/(fabsf(dd[i])<1e-7f?1e-7f:dd[i]); float t0=(-hh[i]-oo[i])*iv,t1=(hh[i]-oo[i])*iv; float s_=-1; if (t0>t1){ float k=t0;t0=t1;t1=k; s_=1; } if (t0>a){a=t0;ax=i;sg=s_;} if (t1<b)b=t1; }
        if (a>b||a<1e-3f||a>far_) return 0; *T=a; V n=v(ax==0?sg:0,ax==1?sg:0,ax==2?sg:0); *N=v(c*n.x+s*n.z,n.y,-s*n.x+c*n.z); return 1;
    }
    V ba=sub(p->b,p->a), oa=sub(o,p->a); float bb=dot(ba,ba),bd=dot(ba,d),bo=dot(ba,oa),dO=dot(d,oa),OO=dot(oa,oa);
    float a=bb-bd*bd,b=bb*dO-bo*bd,c=bb*OO-bo*bo-p->r*p->r*bb,h=b*b-a*c; if (h<0) return 0;
    float t=(-b-sqrtf(h))/a,y=bo+t*bd; if (y>0&&y<bb) { if (t<1e-3f||t>far_) return 0; *T=t; *N=mul(sub(add(oa,mul(d,t)),mul(ba,y/bb)),1/p->r); return 1; }
    V oc=y<=0?oa:sub(o,p->b); b=dot(d,oc); c=dot(oc,oc)-p->r*p->r; h=b*b-c; if (h<0) return 0; t=-b-sqrtf(h); if (t<1e-3f||t>far_) return 0; *T=t; *N=mul(add(oc,mul(d,t)),1/p->r); return 1;
}
// The club table's top: five boards along it, each with its own tone and grain. `x` along the boards, `z` across them.
// It lies under a lot of paper, so the grain stays thin and close to the wood's own colour.
static float rings(int row,float x,float z){          // a grain line runs wherever this is a whole number
    float u=(z+.25f)/.10f-row-.5f, bend=(swell(x*3.1f+row*9,z*8+row*3)-.5f)*1.3f+(swell(x*9+row*5,z*30)-.5f)*.22f;
    if (row==1||row==3) { float mid=row==1?.10f:-.14f, X=(x-(row==1?-.10f:.22f))*(row==1?1:-1); return (u-mid)*(u-mid)*17+X*7.5f+bend; }   // arches
    return u*7.5f+x*(row==2?1.1f:-.8f)+bend;                                                                                                // straight
}
static V planks(float x,float z){
    static const unsigned tone[5]={0xcd9257,0xd9a066,0xc98a50,0xd59b5f,0xcf9459};
    float at=(z+.25f)/.10f; int row=(int)clampf(floorf(at),0,4); float u=at-row-.5f;
    V c=hex(tone[row]); const float e=.0006f;
    float f=rings(row,x,z), gx=(rings(row,x+e,z)-rings(row,x-e,z))/(2*e), gz=(rings(row,x,z+e)-rings(row,x,z-e))/(2*e);
    float away=fabsf(f-roundf(f))/fmaxf(hypotf(gx,gz),6);                    // metres to the nearest line
    float thick=.00030f+.00085f*swell(x*6+row*3,roundf(f)*3.7f);            // it swells and thins as a brush does
    c=mul(c,1-.15f*clampf((thick-away)/.0004f+.5f,0,1)); c=mul(c,.985f+.03f*swell(x*2.4f+row*7,z*6));
    float gap=(.5f-fabsf(u))*.10f; if (gap<.0009f&&fabsf(z)<.249f) c=mul(c,.70f); else if (gap<.0021f&&u<0) c=mul(c,1.06f);
    return c;
}
// The floor from close by: the same boards as from afar, with thin gaps and the grain drawn in.
static int AT=0;                                      // which station is being drawn
static float floorRings(float row,float x,float z){ int i=(int)row; float u=x/.135f-row-.5f, bend=(swell(z*2.6f+i*7,x*7+i*3)-.5f)*1.6f+(swell(z*8+i*5,x*26)-.5f)*.25f;
    return (i&1) ? u*8.5f+z*.9f+bend : (u-.08f)*(u-.08f)*19+z*5.2f*((i&2)?1:-1)+bend; }
static V boards(float x,float z){
    float row=floorf(x/.135f), len=z/1.5f+hash(row,3), end=fract(len), tone=hash(row,floorf(len)), g=fract(x/.135f), gap=fminf(g,1-g)*.135f, cut=fminf(end,1-end)*1.5f; const float e=.0006f;
    V c=mul(hex(0xb9793f),.90f+.17f*tone);
    float f=floorRings(row,x,z), gx=(floorRings(row,x+e,z)-floorRings(row,x-e,z))/(2*e), gz=(floorRings(row,x,z+e)-floorRings(row,x,z-e))/(2*e);
    float away=fabsf(f-roundf(f))/fmaxf(hypotf(gx,gz),6), thick=.00035f+.00090f*swell(z*5+row*3,roundf(f)*3.7f);
    c=mul(c,1-.15f*clampf((thick-away)/.0004f+.5f,0,1)); c=mul(c,.985f+.03f*swell(z*2.2f+row*5,x*7));
    if (fminf(gap,cut)<.0011f) c=mul(c,.60f); else if (g<.5f&&gap<.0026f) c=mul(c,1.07f);
    if (cut>.012f&&cut<.0205f&&hypotf(cut-.0165f,gap-.026f)<.0032f) c=mul(c,.62f);                         // nails
    return c;
}
static V paint(const Prim*p,V q,V n){                 // details drawn on the solid things
    V c=p->c; V r=sub(q,p->a); float s=sinf(p->r),k=cosf(p->r); float x=k*r.x-s*r.z,y=r.y; int front=n.z<-.5f;
    if (p->skin==1) c=mul(c,.965f+.05f*swell(x*150+y*40,y*150+r.z*150));            // the amp's leathercloth
    if (p->skin==13 && front) {                       // its control panel: a plate with a line round it and four screws
        float X=p->b.x-fabsf(x),Y=p->b.y-fabsf(y);
        if (in(fminf(X,Y),.0055f,.0070f)) c=hex(0x3f6f8c);
        float R=hypotf(X-.0135f,Y-.0135f); if (R<.0040f) c=hex(R>.0031f?0x8a7a5c:0xd9cfb4); if (R<.0031f&&fabsf((X-.0135f)-(Y-.0135f))<.0009f) c=hex(0x7a6c50);
    }
    if (p->skin==11 && front) {                       // speaker cloth, a round shape just showing through, and stickers
        c=mul(hex(0xc7a56c),fract((x+y)*88)<.5f?(fract((x-y)*88)<.5f?1.025f:.99f):(fract((x-y)*88)<.5f?.99f:.965f));
        float cone=hypotf(x,y); if (cone<.158f) c=mul(c,.955f); if (cone<.052f) c=mul(c,.965f);
        float X=x-.205f,Y=y+.10f,A=atan2f(X,Y),Q=hypotf(X,Y); if (Q<.052f*(.72f+.28f*cosf(5*A))) c=hex(0xffd65c);
        X=x+.215f; Y=y+.085f; float hh=hypotf(X,Y-.55f*sqrtf(fabsf(X)*.05f)); if (hh<.038f) c=hex(0xf08a96);
        X=x-.10f; Y=y+.155f; Q=hypotf(X,Y); if (Q<.034f) { c=hex(0xfffaf0); if (Q>.029f||hypotf(fabsf(X)-.011f,Y-.008f)<.0045f||(fabsf(hypotf(X,Y-.001f)-.018f)<.003f&&Y<-.006f)) c=hex(0x5a4038); }
    }
    if (p->skin==14 && n.y>.5f) {                     // the recorder's top, seen from above: speaker, tape window, a dial
        float Z=s*r.x+k*r.z, X=p->b.x-fabsf(x), Y=p->b.z-fabsf(Z);
        if (in(fminf(X,Y),.0050f,.0062f)) c=mul(c,.80f);
        if (in(Z,.034f,.112f)&&fabsf(x)<.056f) { float row=fract((Z-.034f)/.0078f); c=hex(row<.52f?0x3a3440:0xd8ccb2); if (fabsf(x)>.0535f) c=hex(0xd8ccb2); }
        if (in(Z,-.052f,.020f)&&fabsf(x)<.060f) {     // the lid and the tape behind it
            c=hex(0x3a3440); float wx=fabsf(x),wz=Z+.016f;
            if (wx<.051f&&fabsf(wz)<.028f) { c=hex(0xf3e4c0); if (wz>.010f&&wz<.022f) c=hex(0xe8944a); if (wz>.0145f&&wz<.0165f) c=hex(0xf3e4c0);
                float q2=hypotf(wx-.0212f,wz+.0060f); if (wx<.036f&&fabsf(wz+.006f)<.0115f) { c=hex(0x4a3f48); float left=x<0?.0205f:.0125f; if (hypotf(wx-.0212f,wz+.006f)<left) c=hex(0x6e4632); if (q2<.0088f) c=hex(0xf7efdc); if (q2<.0050f) c=hex(0x3a3440); }
                if (fabsf(wz+.022f)<.003f&&wx<.030f) c=hex(0xd9c79c); }
            if (fabsf(x*.8f+Z*.6f+.010f)<.0045f||fabsf(x*.8f+Z*.6f-.004f)<.0018f) c=mul(add(c,v(.32f,.32f,.30f)),.90f);         // light on the lid
        }
        if (in(Z,-.080f,-.062f)&&fabsf(x)<.060f) { c=mul(hex(0xe9dfc8),.94f); if (hypotf(x-.050f,Z+.071f)<.0045f) c=hex(0xf2a23c); if (in(x,-.056f,.010f)&&fabsf(Z+.071f)<.0030f) c=hex(0xc9b993); }
    }
    if (p->skin==15 && n.y>.5f) { float Z=s*r.x+k*r.z; if (Z>p->b.z-.0045f) c=mul(c,1.35f); if (Z<-p->b.z+.004f) c=mul(c,.72f); }  // its keys
    if (p->skin==2) {
        float grain=noise(q.x*3,q.y*28+q.z*28);
        c=mul(c,.90f+.15f*grain);
        // Chipped varnish on exposed wooden lips.
        if (front && p->b.y-y<.009f && noise(q.x*24,q.y*18)>.57f) c=hex(0xf4bb74);
    }
    if (p->skin==10 && n.y>.5f) c=planks(x,s*r.x+k*r.z);
    if (p->skin==6 && (front || n.y>.5f)) {          // 52 white keys, groups of two and three
        float key=(x+p->b.x)*26/p->b.x;
        int octave=((int)floorf(key+.5f)+5)%7;
        if (fract(key)<.055f) c=hex(0x56352f);
        if (!front && r.z>-.023f && octave!=0 && octave!=3 && fabsf(key-roundf(key))<.29f) c=hex(0x211c29);
    }
    if (p->skin==7 && front) {                        // annotated sheet music
        float u=x/p->b.x, t=(y+.01f*u)/p->b.y;
        float staff=fract(t*2.7f);
        if (fabsf(u)<.86f && fabsf(t)<.78f && staff<.54f) {
            if (fract(staff*8)<.14f || (fract(u*5)<.2f && hash(floorf(u*5),floorf(t*2.7f))<.62f)) c=hex(0x624444);
        }
        if (t>.83f && t<.92f && fabsf(u)<.45f) c=hex(0xaa4934);
    }
    if (p->skin==8 && front) {                        // record jacket
        float u=x/p->b.x,t=y/p->b.y;
        if (hypotf(u-.26f,t+.2f)<.78f) c=hex(0x283249);
        if (hypotf(u-.26f,t+.2f)<.23f) c=hex(0xffcb58);
        if (t>.58f && t<.8f && u<.48f && u>-.9f && fract(u*6)>.18f) c=hex(0xffedd5);
    }                  // wood
    if (p->skin==3 && front) {                        // chalkboard
        c=mul(c,.95f+.10f*noise(q.x*2.2f+q.y,q.y*3.5f));
    }
    if (p->skin==4 && front) {                        // a poster: sea, sun, one sail
        float X=x/p->b.x,Y=y/p->b.y; c=hex(0xf6e7c4); if (fabsf(X)<.86f&&fabsf(Y)<.88f){ c=Y>.02f?hex(0xf59a6a):hex(0x2f8f9c); if (hypotf(X-.1f,(Y-.12f)*1.35f)<.42f&&Y>.02f) c=hex(0xffe08a);
            if (Y<.02f&&fabsf(X-.1f)<.34f*(1+Y)&&fract(Y*9)<.4f) c=hex(0xffd98c); if (in(Y,-.12f,.42f)&&X>-.52f&&X<-.52f+.30f*(1-(Y+.12f)/.54f)) c=hex(0xfff6e2); }
    }
    if (p->skin==12 && front) { float X=x/p->b.x,Y=y/p->b.y; if (fabsf(X)<.7f&&fabsf(Y)<.7f&&fract(Y*2.4f)<.18f) c=mul(c,.70f); if (hypotf(X-.45f,Y+.45f)<.26f) c=hex(0xe0606c); }
    if (p->skin==9 && n.y>.5f) {                      // a sheet of music lying down
        float u=x/p->b.x,t=(s*r.x+k*r.z)/p->b.z,row=(t+.80f)*3.1f,st=fract(row);
        if (fabsf(u)<.82f&&in(t,-.80f,.80f)&&st<.52f) { if (fract(st*9.6f)<.20f) c=hex(0xa89a8c); if (hash(floorf(u*7),floorf(row))<.55f&&fract(u*7)<.26f&&hash(floorf(u*7),floorf(st*9.6f))<.5f) c=hex(0x4a3a44); }
        if (in(t,.86f,.92f)&&fabsf(u)<.4f) c=hex(0xaa4934);
    }
    if (p->skin==5 && front) { float a=atan2f(x,y),R=hypotf(x,y)/p->b.x; if (fabsf(fract(a/6.2832f*12+.5f)-.5f)<.07f&&R>.70f&&R<.86f) c=hex(0x3a3440); }
    return c;
}
static V wallpaint(float s,float y){
    V c=hex(0xf2e4c4);
    if (y<1.12f) { float b=fract(s/.115f); c=mul(hex(0xa3643b),.93f+.12f*hash(floorf(s/.115f),4)); if (b<.065f) c=mul(c,.74f); else if (b<.11f) c=mul(c,1.04f); }
    if (in(y,1.12f,1.15f)) c=hex(0x6d3b22);                                                           // lower chair-rail shadow
    if (in(y,1.15f,1.20f)) c=hex(0x8c5030);                                                           // beveled chair-rail molding
    if (y<.14f) c=hex(0x663723);                                                                      // baseboard
    if (in(y,.14f,.16f)) c=hex(0x884c2e);                                                             // baseboard lip
    return mul(c,.97f+.05f*noise(s*1.5f,y*1.9f));
}
// Warm woven kilim clubroom rug on the floor, grounding the open center between tea nook and piano.
static int rugAt(float x,float z,V*out){
    float rx=x-.22f, rz=z-3.56f;
    if (fabsf(rx)>1.04f || fabsf(rz)>.66f) return 0;
    float edge=fminf(1.04f-fabsf(rx),.66f-fabsf(rz));
    float weave=.96f+.08f*(fract((rx*52+rz*52))<.5f ? 1 : 0);
    V c=hex(0xc4604a);                                                                                // warm terracotta base
    if (edge<.095f) c=hex(0x3a646e);                                                                  // deep teal border
    if (edge<.025f) c=hex(0xe8d4a8);                                                                  // cream binding
    if (in(edge,.095f,.135f)) c=hex(0xecd49a);                                                        // warm ochre inner trim
    if (edge>.135f) {                                                                                 // subtle woven diamonds
        float gx=fract(rx*4.2f)-.5f, gz=fract(rz*4.2f)-.5f;
        float dia=fabsf(gx)+fabsf(gz);
        if (dia<.26f) c=hex(0xd68c52);
        if (dia<.12f) c=hex(0xefe0ba);
    }
    *out=mul(c,weave*(.96f+.06f*noise(rx*18,rz*18)));
    return 1;
}
static Hit trace(V o,V d){
    Hit h={1e9f,0,v(0,0,-1),v(0,0,0),0}; float t;
    #define TRY(T,ID,NX,NY,NZ,COL,GL) if ((T)>1e-3f&&(T)<h.t) { V C_=COL; h=(Hit){(T),ID,v(NX,NY,NZ),C_,GL}; }
    t=-o.y/d.y; if (t>1e-3f) { float x=o.x+d.x*t,z=o.z+d.z*t; float row=floorf(x/.135f),joint=fract(z/1.5f+hash(row,3)),tone=hash(row,floorf(z/1.5f+hash(row,3)));
        V c=mul(hex(0xb9793f),.88f+.20f*tone); c=mul(c,.96f+.08f*noise(x*34,z*2.2f)); float g=fract(x/.135f); int fid=1;
        if (AT==AT_TAPES) c=boards(x,z);
        else { V rc; if (rugAt(x,z,&rc)) { c=rc; fid=19; } else if (g<.045f||joint<.006f) c=mul(c,.62f); }
        TRY(t,fid,0,1,0,c,0) }
    t=(3.25f-o.y)/d.y; TRY(t,2,0,-1,0,hex(0xb8805a),0)
    t=(BACK-o.z)/d.z; if (t>1e-3f&&t<h.t) { float x=o.x+d.x*t,y=o.y+d.y*t; if (hole(0,x,y)) { TRY(t,9,0,0,-1,v(1,1,1),1) } else TRY(t,3,0,0,-1,wallpaint(x,y),0) }
    t=(RIGHT-o.x)/d.x; if (t>1e-3f&&t<h.t) { float z=o.z+d.z*t,y=o.y+d.y*t; if (hole(1,z,y)) { TRY(t,9,-1,0,0,v(1,1,1),1) } else TRY(t,4,-1,0,0,wallpaint(z,y),0) }
    t=(-4.3f-o.x)/d.x; if (t>1e-3f&&t<h.t) TRY(t,5,1,0,0,wallpaint(o.z+d.z*t,o.y+d.y*t),0)
    for (int i=0;i<NP;i++){ V n; if (solid(&P[i],o,d,h.t,&t,&n)) { V q=add(o,mul(d,t)); int k=0; V c; if (P[i].kind==2) { V l=local(&P[i],q); shape(P[i].skin,l,&k); c=dyed(P[i].skin,k,l); } else c=paint(&P[i],q,n); h=(Hit){t,P[i].id+k,n,c,0}; } }
    Hit f; if (flats(o,d,h.t,&f,0)) h=f;
    return h;
}
static int blocked(V o,V d,float far_){ float t; V n; for (int i=0;i<NP;i++) if (solid(&P[i],o,d,far_,&t,&n)) return 1; Hit h; return flats(o,d,far_,&h,1); }
static float sunlight(V p,V n,V L){
    if (dot(n,L)<=.02f) return 0; V o=add(p,mul(n,.004f)); float tb=L.z>0?(BACK-o.z)/L.z:1e9f, tr=L.x>0?(RIGHT-o.x)/L.x:1e9f, t=fminf(tb,tr); if (t>1e8f) return 0;
    V q=add(o,mul(L,t)); if (!(tb<tr?hole(0,q.x,q.y):hole(1,q.z,q.y))) return 0; return blocked(o,L,t-.002f)?0:1;
}
// Sun on the far wall and the board: the tall windows again, thrown long and slanted.
static float thrown(V p,int hour){
    if (p.z<4.8f||p.x>.25f) return 0; static const float X[3]={-1.86f,-2.10f,-2.46f},Y[3]={1.02f,1.10f,1.18f},SK[3]={.62f,.52f,.40f},HT[3]={.62f,.70f,.80f};
    float x=p.x-X[hour]-SK[hour]*(p.y-Y[hour]), y=p.y-Y[hour]-.10f*x; if (y<0||y>HT[hour]) return 0; if (fabsf(y-HT[hour]*.52f)<.020f) return 0;
    for (int i=0;i<4;i++) if (in(x,i*.39f,i*.39f+.345f)) return 1; return 0;
}
// The amp stands with its back to the light, so its face gets a slanted patch of window of its own.
static const V AMP={1.70f,0,3.04f};
static float acrossAmp(V p,int hour){
    float s=sinf(.30f),c=cosf(.30f); V r=sub(p,AMP); float x=c*r.x-s*r.z; if (fabsf(x)>.36f||p.y>.66f||s*r.x+c*r.z>-.12f) return 0;
    static const float X[3]={.10f,-.02f,-.17f},LEAN[3]={.20f,.42f,.62f},LOW[3]={.33f,.17f,.05f};
    float u=x-X[hour]-LEAN[hour]*(p.y-.40f); if (p.y<LOW[hour]+.12f*u) return 0;
    if (fabsf(p.y-.10f*u-.375f)<.0060f) return 0; int pane=in(u,0,.150f)||in(u,.164f,.314f); if (!pane) return 0;
    V F=norm(turned(v(0,0,0),.30f,.42f+.12f*hour,.60f-.16f*hour,-.62f)); return blocked(add(p,mul(F,.004f)),F,.12f)?0:1;
}
static float *A,*B,*C,*D; static int *ID; static float *Z; static V *N_;
static const V LAMP={1.50f,1.66f,4.30f};
static V sunDir[3];
// The things on Home that can be pressed (native/things.png): the table with what is on it, the recorder, the amp, and the
// instrument on the wall. The app keeps these sharp, draws a line round them and lights them up.
static int thing(int id){
    static const int from[6]={96,180,160,50,150,62}, to[6]={98,203,168,58,158,66};
    for (int i=0;i<6;i++) if (id>=from[i]&&id<=to[i]) return 1;
    return 0;
}
static void* find(void*arg){
    int k=(int)(long)arg, w=W*SS, hh=H*SS;
    for (int j=k%8;j<hh;j+=8) for (int i=0;i<w;i++) {
        float ray[3]; look_through(&stations[AT],(i+.5f)/w,(j+.5f)/hh,ray);
        int id=trace(v(stations[AT].x,stations[AT].y,stations[AT].z),norm(v(ray[0],ray[1],ray[2]))).id;
        A[(j*(size_t)w+i)*3+k/8]=(thing(id)&&!(i<w*.345f)&&!(i<w*.5f&&j<hh*.5f)&&!(i>w*.4475f&&i<w*.5f&&j>hh*.65f))||(id==159&&i>w*.815f&&j>hh*.6f&&j<hh*.8f);      // the lead hangs in front of the amp
    }
    return 0;
}
static void* work(void*arg){
    int k=(int)(long)arg, w=W*SS, hh=H*SS;
    for (int j=k;j<hh;j+=8) for (int i=0;i<w;i++) {
        float ray[3]; look_through(&stations[AT],(i+.5f)/w,(j+.5f)/hh,ray);
        V o=v(stations[AT].x,stations[AT].y,stations[AT].z), d=norm(v(ray[0],ray[1],ray[2])); Hit h=trace(o,d); int q=j*w+i; V p=add(o,mul(d,h.t));
        ID[q]=h.id; Z[q]=h.t; N_[q]=h.n; A[q*3]=h.c.x; A[q*3+1]=h.c.y; A[q*3+2]=h.c.z;
        for (int s=0;s<3;s++) { float L=0; if (h.glow<.9f) { V n=h.n; L=sunlight(p,n,sunDir[s]); if (dot(n,v(0,0,-1))>.9f) L=fmaxf(L,thrown(p,s)); if (h.id>=50&&h.id<=58&&n.z<-.2f) L=fmaxf(L,acrossAmp(p,s)); } B[q*3+s]=L; }
        float ao=0; if (h.glow<.9f) { V n=h.n,t1=norm(cross(fabsf(n.y)<.9f?v(0,1,0):v(1,0,0),n)),t2=cross(n,t1); V o2=add(p,mul(n,.004f));
            for (int s=0;s<6;s++){ float r1=hash(i*.731f+s*17.3f,j*.517f),r2=hash(j*.913f+s*7.7f,i*.377f+5); float r=sqrtf(r1),ph=6.2832f*r2; V dir=norm(add(add(mul(t1,r*cosf(ph)),mul(t2,r*sinf(ph))),mul(n,sqrtf(1-r1)))); if (dir.y<-.01f&&o2.y/-dir.y<.55f&&n.y<.5f) { ao+=o2.y/-dir.y/.55f; continue; } ao+=blocked(o2,dir,.55f)?0:1; } ao/=6; }
        V l=sub(LAMP,p); float dl=sqrtf(dot(l,l)); l=mul(l,1/dl); float la=0; float face=h.glow>.4f&&h.glow<.6f?.6f:dot(h.n,l); if (face>0&&h.glow<.9f&&!blocked(add(p,mul(h.n,.004f)),l,dl-.09f)) la=clampf(face*1.5f+.25f,0,1)*expf(-dl*dl/1.5f)*(l.y>-.35f?1:.55f);
        if (h.id==40) la=1;
        C[q*3]=0; C[q*3+1]=ao; C[q*3+2]=h.glow; D[q*3]=la; D[q*3+1]=h.t<4.86f/d.z-.002f; D[q*3+2]=d.x>0&&h.t<2.50f/d.x-.002f;   // what stands in front of the curtains
    }
    return 0;
}
int main(int argc,char**argv){
    if (argc<2) { for (int i=0;i<STATION_COUNT;i++) puts(stations[i].name); return 0; }
    if (argc>2) AT=atoi(argv[2]);
    int THINGS=argc>3&&!strcmp(argv[3],"things"), hangs=0; UKULELE=argc>3&&!THINGS;                                   // then only the patch of the wall is written
    // window frames, back wall
    for (int i=0;i<3;i++) box(20,v(.60f+i*.585f,.95f,4.93f),v(.655f+i*.585f,2.80f,5.02f),0,0xf3ead2,0);
    float hy[4]={.92f,1.62f,2.22f,2.76f}; for (int i=0;i<4;i++) box(20,v(.60f,hy[i],4.94f),v(1.82f,hy[i]+(i==0||i==3?.06f:.035f),5.01f),0,0xf3ead2,0);
    // tall windows, right wall
    for (int w=0;w<3;w++) { float z0=3.60f-w*1.42f; for (int i=0;i<3;i++) box(21,v(2.55f,.42f,z0+i*.545f),v(2.62f,2.90f,z0+.05f+i*.545f),0,0xfaf3e2,0); float ry[5]={.40f,1.02f,1.64f,2.26f,2.84f}; for (int i=0;i<5;i++) box(21,v(2.56f,ry[i],z0),v(2.61f,ry[i]+.045f,z0+1.14f),0,0xfaf3e2,0); }
    box(22,v(.52f,.88f,4.78f),v(1.90f,.93f,5),0,0xf3ead2,0);
    box(23,v(-4.3f,2.98f,4.88f),v(2.6f,3.25f,5),0,0xa86a42,2); box(24,v(2.48f,2.98f,0),v(2.6f,3.25f,5),0,0xa86a42,2);
    bar(25,v(.20f,2.885f,4.86f),v(2.04f,2.885f,4.86f),.014f,0x5a3a30); bar(26,v(2.50f,2.92f,3.2f),v(2.50f,2.92f,4.93f),.014f,0x5a3a30);
    // The club's chalkboard, on wheels, near enough to read.
    { box(30,v(-1.72f,.40f,2.54f),v(-.55f,2.06f,2.58f),0,0xb9794a,2); box(31,v(-1.685f,.435f,2.53f),v(-.585f,2.025f,2.56f),0,0x2c604d,3); box(32,v(-1.70f,.375f,2.47f),v(-.57f,.402f,2.57f),0,0xc98a58,2);
      box(33,v(-1.45f,.402f,2.485f),v(-1.38f,.416f,2.500f),.1f,0xfffaf0,0); box(33,v(-1.33f,.402f,2.49f),v(-1.27f,.416f,2.504f),-.2f,0xf08a96,0); box(35,v(-.86f,.402f,2.485f),v(-.72f,.442f,2.53f),.05f,0x6f8fc0,0);
      for (int i=0;i<2;i++) { float x=i?-.60f:-1.67f; bar(29,v(x,.06f,2.58f),v(x,.42f,2.58f),.020f,0xb9794a); bar(29,v(x,.07f,2.36f),v(x,.07f,2.84f),.020f,0xb9794a); bar(28,v(x,.03f,2.37f),v(x+.004f,.03f,2.37f),.03f,0x5a4a48); bar(28,v(x,.03f,2.83f),v(x+.004f,.03f,2.83f),.03f,0x5a4a48); } }
    // Back-left wall: framed sunset poster with 3D wood frame, pinned rehearsal notes, and 3D round wooden wall clock
    box(173,v(-.38f,2.22f,4.98f),v(-.24f,2.38f,4.99f),0,0xf0e2c4,12); box(174,v(-.36f,1.98f,4.98f),v(-.24f,2.09f,4.99f),0,0xe8c878,12); box(175,v(-.36f,1.74f,4.98f),v(-.21f,1.87f,4.99f),0,0xf0e2c4,12);
    // 3D picture frame around the poster
    box(170,v(-1.09f,1.69f,4.955f),v(-.45f,1.73f,4.995f),0,0x7e4628,2); box(170,v(-1.09f,2.55f,4.955f),v(-.45f,2.59f,4.995f),0,0x7e4628,2);
    box(170,v(-1.09f,1.69f,4.955f),v(-1.05f,2.59f,4.995f),0,0x7e4628,2); box(170,v(-.49f,1.69f,4.955f),v(-.45f,2.59f,4.995f),0,0x7e4628,2);
    box(34,v(-1.06f,1.72f,4.975f),v(-.48f,2.56f,5),0,0xf6e7c4,4);
    onTop(27,13,v(-.02f,2.33f,4.945f),v(.17f,.17f,.04f),0);                                           // 3D round wooden wall clock

    // Back-left bookcase & vinyl cabinet (opens up the left side of the room and houses records/books)
    { float x0=-1.68f, x1=-.26f, z0=4.56f, z1=4.96f;
      box(176,v(x0,0,z0),v(x1,.07f,z1),0,0x6e3a24,2);                                                 // plinth
      box(176,v(x0,.07f,z0),v(x0+.04f,1.34f,z1),0,0x8c4f30,2);                                        // left stile
      box(176,v(x1-.04f,.07f,z0),v(x1,1.34f,z1),0,0x8c4f30,2);                                        // right stile
      box(176,v(-.99f,.07f,z0+.02f),v(-.95f,1.34f,z1),0,0x7e4528,2);                                  // center divider
      box(176,v(x0,.07f,z1-.03f),v(x1,1.34f,z1),0,0x603220,2);                                        // back panel
      box(177,v(x0-.03f,1.34f,z0-.03f),v(x1+.03f,1.39f,z1+.01f),0,0xa05e38,2);                        // beveled top cap
      float sy[3]={.44f,.86f,1.34f};
      for (int s=0;s<2;s++) box(176,v(x0+.04f,sy[s],z0+.01f),v(x1-.04f,sy[s]+.03f,z1-.02f),0,0x8e5030,2);
      unsigned covers[]={0xd9a850,0xb04a38,0x3f7274,0xe8d4a8,0x293345,0xc26c42,0x5a7f5e};
      // Bottom-right bay: row of vinyl LPs + propped album sleeve
      for (int i=0;i<14;i++) { float x=-.93f+.042f*i; box(100,v(x,.07f,z0+.04f),v(x+.034f,.38f+.03f*hash(i,8),z1-.05f),0,covers[i%7],0); }
      // Middle bay: music books & binders
      for (int i=0;i<16;i++) { float x=-.93f+.038f*i; if (i==7) continue; box(102,v(x,.47f,z0+.06f),v(x+.032f,.74f+.07f*hash(i,3),z1-.06f),0,covers[(i+2)%7],0); }
      // Upper bay: sheet music folders & stacked songbooks
      for (int i=0;i<11;i++) { float x=-.92f+.052f*i; box(103,v(x,.89f,z0+.05f),v(x+.042f,1.18f+.06f*hash(i,5),z1-.05f),0,covers[(i+4)%7],0); }
      // Propped vinyl jacket on top of the bookcase + wooden metronome
      box(101,v(-.68f,1.39f,4.78f),v(-.36f,1.71f,4.798f),-.18f,0xb8503a,8);
      onTop(178,14,v(-.86f,1.39f,4.70f),v(.06f,.11f,.06f),.22f); }

    // Sculpted upright piano under the back window (console legs, recessed panels, brass pedals, bench)
    { // Main cabinet + recessed upper/lower front panels with dark walnut frame
      box(37,v(.30f,.06f,4.34f),v(1.92f,1.33f,4.76f),0,0x522a22,2);                                   // core body
      box(37,v(.30f,0,4.28f),v(.39f,.08f,4.74f),0,0x45221c,2); box(37,v(1.83f,0,4.28f),v(1.92f,.08f,4.74f),0,0x45221c,2); // toe blocks
      // Recessed panel framing stiles on upper & lower front
      box(37,v(.30f,.86f,4.30f),v(.40f,1.33f,4.35f),0,0x643428,2); box(37,v(1.82f,.86f,4.30f),v(1.92f,1.33f,4.35f),0,0x643428,2);
      box(37,v(.40f,1.25f,4.30f),v(1.82f,1.33f,4.35f),0,0x643428,2);
      box(37,v(.30f,.08f,4.30f),v(.40f,.69f,4.35f),0,0x643428,2); box(37,v(1.82f,.08f,4.30f),v(1.92f,.69f,4.35f),0,0x643428,2);
      // Console legs supporting the keybed
      bar(37,v(.36f,.08f,4.09f),v(.36f,.69f,4.09f),.026f,0x5e3026); bar(37,v(1.86f,.08f,4.09f),v(1.86f,.69f,4.09f),.026f,0x5e3026);
      // Three brass foot pedals at the base
      box(37,v(.98f,.02f,4.30f),v(1.24f,.12f,4.35f),0,0x341a16,0);
      for (int i=-1;i<=1;i++) bar(47,v(1.11f+i*.065f,.055f,4.24f),v(1.11f+i*.065f,.075f,4.33f),.010f,0xe0b65a);
      // Beveled top lid with lip molding
      box(38,v(.26f,1.33f,4.25f),v(1.96f,1.375f,4.78f),0,0x86402c,2);
      box(38,v(.28f,1.375f,4.27f),v(1.94f,1.40f,4.77f),0,0x984c34,2);
      // Keybed, cheek blocks, 52 keys, fallboard, brass music rail, and open score
      box(90,v(.29f,.69f,4.04f),v(1.93f,.77f,4.34f),0,0x562c24,2);
      box(90,v(.29f,.77f,4.04f),v(.37f,.84f,4.32f),0,0x68352a,2); box(90,v(1.85f,.77f,4.04f),v(1.93f,.84f,4.32f),0,0x68352a,2);
      box(91,v(.37f,.77f,4.055f),v(1.85f,.81f,4.26f),0,0xffedc9,6);
      box(92,v(.30f,.82f,4.23f),v(1.92f,.87f,4.32f),0,0xa85032,2);
      box(93,v(.88f,1.07f,4.28f),v(1.34f,1.095f,4.31f),0,0xe5b258,0);
      for (int i=0;i<2;i++) { float x=.80f+i*.239f; box(94+i,v(x,.87f,4.18f),v(x+.24f,1.19f,4.194f),i?-.22f:.22f,0xffebbe,7); }
      // Books & desk lamp on top of the piano
      box(41,v(.54f,1.40f,4.42f),v(.82f,1.43f,4.64f),.14f,0xf2e6c6,0); box(42,v(.56f,1.43f,4.44f),v(.80f,1.465f,4.62f),-.08f,0x2f8f9c,0); box(43,v(.55f,1.465f,4.44f),v(.78f,1.49f,4.61f),.20f,0xf0b548,0);
      bar(44,v(1.68f,1.415f,4.45f),v(1.68f,1.42f,4.45f),.070f,0x2c7f86); bar(45,v(1.68f,1.415f,4.45f),v(1.74f,1.67f,4.45f),.011f,0x2c7f86); bar(45,v(1.74f,1.67f,4.45f),v(1.56f,1.85f,4.42f),.011f,0x2c7f86); bar(46,v(1.56f,1.85f,4.42f),v(1.51f,1.78f,4.38f),.050f,0x2c7f86); bar(40,v(1.495f,1.745f,4.37f),v(1.49f,1.74f,4.365f),.040f,0xfff0c0);
      // Matching padded wooden piano bench
      V b=v(1.06f,0,3.84f); float ba=-.07f;
      box(48,v(b.x-.34f,.45f,b.z-.16f),v(b.x+.34f,.49f,b.z+.16f),ba,0x643428,2);                      // wood apron
      box(49,v(b.x-.33f,.49f,b.z-.15f),v(b.x+.33f,.535f,b.z+.15f),ba,0x405c5e,1);                     // dark teal fabric cushion
      for (int i=0;i<4;i++) { V l=turned(b,ba,(i&1)?.29f:-.29f,0,(i&2)?.12f:-.12f); bar(48,v(l.x,.01f,l.z),v(l.x,.46f,l.z),.017f,0x582c22); } }

    // Sunlit back-right corner: true 3D acoustic wall guitar + lush 3D potted ficus on a wooden plant stand
    hangs=NP;
    if (UKULELE) onTop(62,15,v(2.24f,1.74f,4.90f),v(.24f*UKE,.66f*UKE,.08f*UKE),0);
    else onTop(62,12,v(2.24f,1.48f,4.88f),v(.24f,.66f,.08f),0);                                            // 3D wall-mounted acoustic guitar
    { V ps=v(2.22f,0,4.52f);
      bar(136,v(ps.x,0.22f,ps.z),v(ps.x,.25f,ps.z),.145f,0x9e5e38);                                   // round wooden plant stand top
      for (int i=0;i<3;i++) { float a=i*2.0944f+.4f; bar(136,v(ps.x+cosf(a)*.12f,.01f,ps.z+sinf(a)*.12f),v(ps.x+cosf(a)*.09f,.23f,ps.z+sinf(a)*.09f),.014f,0x824828); }
      onTop(70,11,v(ps.x,.25f,ps.z),v(.30f,.42f,.26f),.35f); }                                        // 3D potted ficus

    // The club table (shifted left into the songwriting nook so the center piano sightline opens up)
    { V t=v(-.58f,0,3.22f); box(96,v(t.x-.38f,.66f,t.z-.25f),v(t.x+.38f,.69f,t.z+.25f),.10f,0xcf955a,10);
      box(97,v(t.x-.34f,.605f,t.z-.21f),v(t.x+.34f,.66f,t.z+.21f),.10f,0xa6693d,2);                   // wooden table apron
      for (int i=0;i<4;i++) { V l=turned(t,.10f,(i&1)?.33f:-.33f,0,(i&2)?.20f:-.20f); bar(98,v(l.x,.01f,l.z),v(l.x,.64f,l.z),.019f,0x8e5430); }
      if (AT==AT_TABLE) {                             // seen from above, the tea makes room for the paper
        V q=turned(t,.10f,-.272f,.69f,-.150f); onTop(184,4,q,v(.10f,.05f,.10f),.75f);
        q=turned(t,.10f,-.300f,.69f,-.030f); onTop(204,6,q,v(.078f,.006f,.006f),-.24f);
        q=turned(t,.10f,-.207f,.69f,-.050f); onTop(210,7,q,v(.020f,.004f,.020f),.75f);
        q=turned(t,.10f,-.281f,.69f,.024f); onTop(214,8,q,v(.070f,.006f,.014f),.24f);
      } else {
      V q=turned(t,.10f,-.22f,.69f,.06f); onTop(180,3,q,v(.19f,.11f,.11f),-.35f);
      q=turned(t,.10f,-.02f,.69f,-.10f); onTop(184,4,q,v(.10f,.06f,.10f),.4f); q=turned(t,.10f,.27f,.69f,.08f); onTop(188,4,q,v(.10f,.06f,.10f),-.5f);
      q=turned(t,.10f,.17f,.69f,-.11f); onTop(192,5,q,v(.10f,.07f,.10f),.5f); q=turned(t,.10f,.06f,.69f,.13f); onTop(198,5,q,v(.10f,.07f,.10f),-.4f); } }

    // Varsity-jacket chair angled gracefully by the tea table (completely clearing the piano & center rug!)
    { V at=v(-.14f,0,3.62f); float a=-.62f; unsigned wood=0x8c5230, ply=0xd49250;
      for (int i=-1;i<=1;i+=2) {
        bar(110,turned(at,a,i*.175f,.01f,-.19f),turned(at,a,i*.176f,.845f,-.165f),.014f,wood);
        bar(110,turned(at,a,i*.175f,.01f,.20f),turned(at,a,i*.165f,.43f,.17f),.014f,wood);
        bar(110,turned(at,a,i*.170f,.42f,-.17f),turned(at,a,i*.170f,.42f,.17f),.012f,wood); }
      V c=turned(at,a,0,0,.01f); box(111,v(c.x-.20f,.435f,c.z-.19f),v(c.x+.20f,.460f,c.z+.19f),a,ply,2);
      c=turned(at,a,0,0,-.165f); box(112,v(c.x-.205f,.70f,c.z-.012f),v(c.x+.205f,.868f,c.z+.012f),a,ply,2);
      soft(120,0,c,v(.36f,.48f,.16f),a); }
    soft(126,1,v(-.84f,0,3.68f),v(.30f,.25f,.20f),.40f);
    box(133,v(-.18f,.002f,2.60f),v(.03f,.006f,2.89f),-.52f,0xeadbb8,9);                               // a sheet of music on the sunlit floor
    // amplifier, positioned cleanly in the right midground by the window (uncovering piano bench & ficus!)
    { float a=.30f; 
      #define FACE(ID,X,Y,OUT,HX,HY,HZ,COL,SKIN) { V q=turned(AMP,a,X,Y,-.145f-(OUT)); box(ID,v(q.x-(HX),q.y-(HY),q.z-(HZ)),v(q.x+(HX),q.y+(HY),q.z+(HZ)),a,COL,SKIN); }
      box(50,v(AMP.x-.31f,.04f,AMP.z-.145f),v(AMP.x+.31f,.60f,AMP.z+.145f),a,0x3f6f8c,1);
      FACE(51,0,.262f,.001f,.286f,.200f,.004f,0xf0e4c4,0) FACE(52,0,.262f,.002f,.281f,.195f,.0045f,0xc7a56c,11)     // cloth in its piping
      FACE(53,0,.525f,.002f,.286f,.050f,.004f,0xefe3c2,13)
      static const float at[2]={-.066f,.226f}; for (int i=0;i<2;i++) { V q=turned(AMP,a,at[i],.497f,-.1512f); onTop(54+i*2,9,v(q.x,q.y,q.z),v(.028f,.028f,.024f),a); }
      { V q=turned(AMP,a,-.160f,.497f,-.1512f); onTop(150,10,v(q.x,q.y,q.z),v(.034f,.016f+.012f,.014f),a); }
      for (int i=0;i<4;i++) { V q=turned(AMP,a,i&1?.296f:-.296f,i&2?.586f:.054f,-.134f); box(58,v(q.x-.016f,q.y-.016f,q.z-.014f),v(q.x+.016f,q.y+.016f,q.z+.014f),a,0xc3cbcc,0); }   // metal corners
      for (int i=0;i<4;i++) { V q=turned(AMP,a,i&1?.25f:-.25f,.02f,i&2?.10f:-.10f); bar(58,v(q.x,0,q.z),v(q.x,.04f,q.z),.018f,0x342e3a); }                                        // rubber feet
      bar(155,turned(AMP,a,-.105f,.622f,0),turned(AMP,a,.105f,.622f,0),.0115f,0x5a3626);                                                                                         // handle
      for (int i=-1;i<=1;i+=2) { V q=turned(AMP,a,i*.112f,.612f,0); box(156,v(q.x-.018f,.600f,q.z-.013f),v(q.x+.018f,.628f,q.z+.013f),a,0xc3cbcc,0); }
      bar(157,turned(AMP,a,-.250f,.525f,-.150f),turned(AMP,a,-.250f,.525f,-.158f),.0130f,0xb9c3c6); bar(158,turned(AMP,a,-.250f,.525f,-.160f),turned(AMP,a,-.250f,.525f,-.205f),.0085f,0x342e3a);   // the lead, plugged in
      V k[6]={turned(AMP,a,-.250f,.525f,-.205f),turned(AMP,a,-.252f,.505f,-.238f),turned(AMP,a,-.262f,.42f,-.252f),turned(AMP,a,-.292f,.24f,-.225f),turned(AMP,a,-.330f,.07f,-.180f),v(1.28f,.014f,2.92f)};
      for (int i=0;i<5;i++) for (int m=0;m<4;m++) { V A0=k[i?i-1:0],A1=k[i],A2=k[i+1],A3=k[i<4?i+2:5]; V e[2]; for (int j=0;j<2;j++) { float t=(m+j)/4.f,t2=t*t,t3=t2*t; e[j]=mul(add(add(mul(A1,2),mul(sub(A2,A0),t)),add(mul(add(sub(mul(A0,2),mul(A1,5)),sub(mul(A2,4),A3)),t2),mul(add(sub(mul(A1,3),A0),sub(A3,mul(A2,3))),t3))),.5f); } bar(159,e[0],e[1],.0055f,0x5a3c34); }
    }
    // the club's tape recorder, in the sunlit foreground
    { V t=v(.340f,0,2.520f); float a=.05f;
      #define ON(ID,X,Y,Z,HX,HY,HZ,COL,SKIN) { V q=turned(t,a,X,Y,Z); box(ID,v(q.x-(HX),q.y-(HY),q.z-(HZ)),v(q.x+(HX),q.y+(HY),q.z+(HZ)),a,COL,SKIN); }
      ON(160,0,.024f,0,.075f,.022f,.128f,0xe9dfc8,14) ON(161,0,.010f,0,.077f,.008f,.130f,0x5a4a48,0)
      for (int i=0;i<3;i++) ON(162+i,-.041f+.041f*i,.048f,-.104f,.0185f,.0055f,.0155f,i==1?0xe8944a:0x4a4350,15)
      bar(166,turned(t,a,-.058f,.040f,.126f),turned(t,a,-.058f,.036f,.156f),.0052f,0x5a4a48); bar(166,turned(t,a,.058f,.040f,.126f),turned(t,a,.058f,.036f,.156f),.0052f,0x5a4a48); bar(166,turned(t,a,-.058f,.036f,.156f),turned(t,a,.058f,.036f,.156f),.0068f,0x5a4a48);
      bar(167,turned(t,a,.079f,.030f,.060f),turned(t,a,.083f,.030f,.060f),.0130f,0x4a4350); }
    V cab[9]={{1.28f,.014f,2.92f},{1.14f,.012f,2.84f},{.90f,.012f,2.86f},{.74f,.012f,3.02f},{.82f,.012f,3.18f},{1.02f,.012f,3.12f},{.98f,.012f,2.94f},{.72f,.012f,2.80f},{.56f,.012f,2.74f}}; V last=cab[0]; for (int i=0;i<8;i++) for (int k=1;k<=6;k++) {      // a smooth curve through the points
        V a=cab[i?i-1:0],b=cab[i],c=cab[i+1],d=cab[i<7?i+2:8]; float t=k/6.f,t2=t*t,t3=t2*t;
        V q=mul(add(add(mul(b,2),mul(sub(c,a),t)),add(mul(add(sub(mul(a,2),mul(b,5)),sub(mul(c,4),d)),t2),mul(add(sub(mul(b,3),a),sub(d,mul(c,3))),t3))),.5f); q.y=fmaxf(q.y,.012f); bar(159,last,q,.0075f,0x5a3c34); last=q; }
    { V k[8]={{.72f,.012f,2.80f},{.56f,.012f,2.74f},{.535f,.012f,2.675f},{.605f,.012f,2.645f},{.625f,.014f,2.710f},{.545f,.020f,2.720f},{.480f,.018f,2.635f},{.435f,.024f,2.587f}};      // it thins, makes a loop and goes into the recorder
      for (int i=1;i<7;i++) for (int m=0;m<7;m++) { V A0=k[i-1],A1=k[i],A2=k[i+1],A3=k[i<6?i+2:7],e[2]; for (int j=0;j<2;j++) { float t=(m+j)/7.f,t2=t*t,t3=t2*t; e[j]=mul(add(add(mul(A1,2),mul(sub(A2,A0),t)),add(mul(add(sub(mul(A0,2),mul(A1,5)),sub(mul(A2,4),A3)),t2),mul(add(sub(mul(A1,3),A0),sub(A3,mul(A2,3))),t3))),.5f); } bar(159,e[0],e[1],AT==AT_TAPES?.0038f:.0060f,0x5a3c34); }
      bar(168,v(.435f,.024f,2.587f),v(.422f,.026f,2.581f),.0062f,0x342e3a); }
    if (NP>1024) return 1;
    sunDir[0]=norm(v(.34f,1.f,.92f)); sunDir[1]=norm(v(1.f,.66f,.36f)); sunDir[2]=norm(v(1.f,.34f,.14f));
    size_t n=(size_t)W*H*SS*SS; A=malloc(n*12);B=malloc(n*12);C=malloc(n*12);D=malloc(n*12);ID=malloc(n*4);Z=malloc(n*4);N_=malloc(n*sizeof(V));
    pthread_t th[8]; memset(A,0,n*12);
    if (THINGS) for (int uke=0;uke<2;uke++) {              // red with the guitar on the wall, green with the ukulele
        if (uke) { int all=NP; NP=hangs; onTop(62,15,v(2.24f,1.74f,4.90f),v(.24f*UKE,.66f*UKE,.08f*UKE),0); NP=all; }
        for (long i=0;i<8;i++) pthread_create(&th[i],0,find,(void*)(i+8*uke)); for (int i=0;i<8;i++) pthread_join(th[i],0);
    }
    else { for (long i=0;i<8;i++) pthread_create(&th[i],0,work,(void*)i); for (int i=0;i<8;i++) pthread_join(th[i],0); }
    int w=W*SS,hh=H*SS; float R=W/1080.f*1.0f*SS*.62f; int r=(int)ceilf(R);
    if (!THINGS) for (int j=0;j<hh;j++) for (int i=0;i<w;i++) { int q=j*w+i; float e=0; for (int a=-1;a<=1;a++) for (int b=-1;b<=1;b++) { if (!a&&!b) continue; int x=i+a*r,y=j+b*r; if (x<0||y<0||x>=w||y>=hh) continue; int m=y*w+x;
            if (ID[m]!=ID[q]) { float s=(ID[m]==9&&ID[q]>=20&&ID[q]<22)||(ID[q]==9&&ID[m]>=20&&ID[m]<22)?.35f:1; if (s>e) e=s; } else if (dot(N_[m],N_[q])<.6f||fabsf(Z[m]-Z[q])>.10f*fmaxf(1,Z[q]*.3f)*(ID[q]==1?9:1)) e=fmaxf(e,.8f); }
        C[q*3]=e; }
    // smooth the contact shade inside each object
    float*T=malloc(n*4); int br=(int)(W/1080.f*9*SS); for (int pass=0;pass<4&&!THINGS;pass++) { int st=pass%2?w:1; for (int j=0;j<hh;j++) for (int i=0;i<w;i++) { int q=j*w+i; float s=0,c=0; for (int a=-br;a<=br;a+=2) { int x=st==1?i+a:i,y=st==1?j:j+a; if (x<0||y<0||x>=w||y>=hh) continue; int m=y*w+x; if (ID[m]!=ID[q]||dot(N_[m],N_[q])<.8f) continue; s+=C[m*3+1]; c++; } T[q]=s/fmaxf(c,1); } for (size_t q=0;q<n;q++) C[q*3+1]=T[q]; }
    FILE*f=fopen(argc>1?argv[1]:"room.bmp","wb"); int px=UKULELE?wallPatch[0]*W/2160:0, py=UKULELE?wallPatch[1]*W/2160:0, PW=UKULELE?wallPatch[2]*W/2160:W, PH=UKULELE?wallPatch[3]*W/2160:H; int OH=PH*(THINGS?1:4),row=(PW*3+3)/4*4; unsigned sz=54+row*OH; unsigned char hd[54]={'B','M'}; *(unsigned*)(hd+2)=sz;*(unsigned*)(hd+10)=54;*(unsigned*)(hd+14)=40;*(int*)(hd+18)=PW;*(int*)(hd+22)=OH;*(short*)(hd+26)=1;*(short*)(hd+28)=24; fwrite(hd,1,54,f);
    unsigned char*ln=calloc(1,row); float*lay[4]={A,B,C,D}; for (int J=OH-1;J>=0;J--) { float*S=lay[J/PH]; int j=J%PH+py; for (int i=0;i<PW;i++) for (int c=0;c<3;c++) { float s=0; for (int a=0;a<SS;a++) for (int b=0;b<SS;b++) s+=S[((j*SS+a)*(size_t)w+(i+px)*SS+b)*3+c]; ln[i*3+2-c]=(unsigned char)(clampf(s/(SS*SS),0,1)*255+.5f); } fwrite(ln,1,row,f); }
    fclose(f); return 0;
}
