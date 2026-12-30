// The music room, the guitar and the hand, drawn like cel animation: flat tones, one hard light from the
// window and real cast shadows. The room is slightly out of focus, so the hand and strings stay in front.
// The light runs from late morning to a summer night.
#include <metal_stdlib>
using namespace metal;

// Same as BLFrame in scene.h.
struct Light { float hour, hit, muddy, paper; };
struct U {
    float2 res, pt;
    float time, calm, cm, size;
    Light light;
    float fresh, elapsed;
    float4 mark[6], shape[6], name[6];
    float2 view, from;
    float4 panel;
    float4 chalk;
    float4 eye[6];              // where we look from now, from the board, and from the corner: x y z lens, yaw pitch roll shift
    float4 face[4];             // the flat thing in the corner: its middle and half its width, right and half its height, up, away
    float lean, pegs;           // how much of the corner shows, and whether a tuning peg takes the colour of its string
    float wipe;                 // 0..1 progress of the board erase-and-write transition
    float focus;                // how far the eye has settled on the chalkboard, to read it
    float settle;               // how much smaller the corner still is than at rest
    int strings, inspection;
    float4 lit;                 // how much the song on its stand, the recorder, the amp and the instrument on the wall are pointed at
    float2 press;               // how much the things that can be pressed show, and how much the diary is pointed at
    float4 guitar;              // how much its headstock, neck and body are pointed at, and how far it is moved aside
    float4 palette[32];
    float4 extra;               // x: hand is present in this frame
    float4 shadowRow[3];        // camera-space (x, y, z, 1) -> directional hand shadow (u, v, depth)
    float4 camProj;             // x: tan(fovY/2)*aspect, y: tan(fovY/2), z: 1/shadowSize, w: 1
};
struct V { float4 pos [[position]]; float2 uv; };

vertex V cover(uint i [[vertex_id]]) {
    float2 p=float2((i<<1)&2,i&2);
    return { float4(p*float2(2,-2)+float2(-1,1),0,1), p };
}

constexpr sampler near(filter::nearest, address::clamp_to_edge);
constexpr sampler smooth(filter::linear, address::clamp_to_edge);

float hash(float n) { return fract(sin(n*127.1)*43758.5453); }
float hash(float2 p) { return fract(sin(dot(p,float2(127.1,311.7)))*43758.5453); }
float noise(float2 p) {
    float2 i=floor(p), f=fract(p); f=f*f*(3-2*f);
    return mix(mix(hash(i),hash(i+float2(1,0)),f.x),mix(hash(i+float2(0,1)),hash(i+1),f.x),f.y);
}
float pulse(float age, float len) { return saturate(1-age/len); }
float line(float d, float w) { return saturate(w-d+.5); }     // d and w in points

// One texel of the guitar or the hand.
struct Part { float id, tone, lum; float3 n; float z; };
float depthAt(texture2d<float> z, float2 uv) { float d=z.sample(near,uv).r; return 350./(350.-d*349.); }
Part partAt(texture2d<float> g, texture2d<float> z, float2 uv) {
    float4 t=g.sample(near,uv);
    Part p;
    p.id=t.a<.1 ? 0 : round(t.z*32);
    float2 xy=t.xy*2-1;
    p.n=float3(xy,sqrt(saturate(1-dot(xy,xy))));
    p.tone=dot(p.n,normalize(float3(-.45,.62,.64)));
    p.lum=saturate((t.a-.2)/.8);
    p.z=depthAt(z,uv);
    return p;
}
// Minimal texel read (id, normal, depth) without tone/lum work, for contour and hand normal smoothing.
struct Surf { float id; float3 n; float z; };
Surf surfAt(texture2d<float> g, texture2d<float> z, float2 uv) {
    float4 t=g.sample(near,uv);
    Surf p;
    p.id=t.a<.1 ? 0 : round(t.z*32);
    float2 xy=t.xy*2-1;
    p.n=float3(xy,sqrt(saturate(1-dot(xy,xy))));
    p.z=p.id>0 ? depthAt(z,uv) : 350.;
    return p;
}
// Contour strength where part, depth or facing changes within `w` points.
// x: silhouettes and part borders, y: creases.
float2 contour(texture2d<float> g, texture2d<float> z, float2 uv, float2 px, float w) {
    const float2 dir[]={float2(1,0),float2(.7071,.7071),float2(0,1),float2(-.7071,.7071),float2(-1,0),float2(-.7071,-.7071),float2(0,-1),float2(.7071,-.7071)};
    Surf c=surfAt(g,z,uv);
    float outer=0, inner=0;
    float2 step_=w*px;
    for (int i=0;i<8;i++) {
        Surf o=surfAt(g,z,uv+dir[i]*step_);
        bool strings=c.id>=10 && c.id<16 && o.id>=10 && o.id<16;
        if (o.id!=c.id && !strings) outer+=1;
        // The hand's own steep slopes are not edges.
        else if (c.id>0 && abs(o.z-c.z)>.45+(c.id==20 ? 1.6*saturate(.55-c.n.z) : 0)) outer+=1;
        else if (c.id>0) inner+=smoothstep(.35,.8,1-dot(o.n,c.n));
    }
    return saturate(float2(outer*.5,inner*.5));
}
float3 rgb(uint c) { return float3((c>>16)&255,(c>>8)&255,c&255)/255; }
float disc(float d) { return saturate(.5-d); }              // d: signed distance in points
float box(float2 p, float2 b, float r) { float2 q=abs(p)-b+r; return length(max(q,0))+min(max(q.x,q.y),0.)-r; }
float mark(texture2d<float> t, int i, float2 p, float size) {
    float2 q=p/size+.5; if (any(q<0)||any(q>1)) return 0;
    return t.sample(smooth,float2((i+q.x)/13,q.y)).r;
}
bool wrong(constant U &u, int s) { return u.mark[s].w==3; }

fragment float4 age(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> gh [[texture(0)]], texture2d<float> was [[texture(1)]],
                    texture2d<float> g [[texture(2)]], texture2d<float> z [[texture(3)]], texture2d<float> zh [[texture(4)]]) {
    if (u.fresh>.5) return float4(9);
    float old=was.sample(near,v.uv).r+u.elapsed;
    // Stamp on twelves, like animation drawn on twos, so the trail is separate drawings and not a smear.
    bool frame=floor(u.time*24)!=floor((u.time-u.elapsed)*24);
    bool seen=gh.sample(near,v.uv).a>.1 && (g.sample(near,v.uv).a<.1 || depthAt(zh,v.uv)<depthAt(z,v.uv)+.05);
    return float4(frame && seen ? 0 : min(old,9.));
}

float cel(float at, float x) { float w=clamp(fwidth(x)*.8,.002,.2); return smoothstep(at-w,at+w,x); }
// Directional 1024x1024 hand shadow map lookup with 9-tap Vogel disk PCF.
float shadowAt(texture2d<float> shMap, constant U &u, float2 P, float z, float3 n, float nOff, float bias, float maxGap, float radius) {
    float2 ndc=P/u.pt*2.-1.;
    float3 cam=float3(ndc.x*u.camProj.x*z,-ndc.y*u.camProj.y*z,-z)+n*nOff;
    float4 c4=float4(cam,1.);
    float3 sh=float3(dot(u.shadowRow[0],c4),dot(u.shadowRow[1],c4),dot(u.shadowRow[2],c4));
    if (sh.x<=.002 || sh.x>=.998 || sh.y<=.002 || sh.y>=.998 || sh.z<=0. || sh.z>=1.) return 0.;
    const float2 disk[]={float2(.236,0.),float2(-.301,.276),float2(.046,-.525),float2(.379,.495),float2(-.696,-.123),float2(.660,-.419),float2(-.223,.820),float2(-.440,-.800),float2(.912,.336)};
    float hit_=0., r=radius*u.camProj.z;
    for (int i=0;i<9;i++) {
        float d=shMap.sample(near,sh.xy+disk[i]*r).r;
        float gap=(sh.z-d)*100.;
        if (gap>bias && gap<maxGap) hit_+=1.-smoothstep(maxGap*.75,maxGap,gap);
    }
    return hit_/9.;
}
// Separable depth-aware skin normal smoothing at half-res (cached when the hand moves; replaces 56 full-res taps/px).
fragment float4 skinBlurH(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> gh [[texture(0)]], texture2d<float> zh [[texture(1)]]) {
    float4 c=gh.sample(near,v.uv);
    if (c.a<.1 || round(c.z*32)!=20.) return float4(0);
    float2 cxy=c.xy*2-1;
    float3 cn=float3(cxy,sqrt(saturate(1-dot(cxy,cxy))));
    float cz=depthAt(zh,v.uv);
    float k=min(u.pt.x/1180,u.pt.y/780);
    float stepX=min(28*k,.48*u.cm)/(6.*u.view.x);
    float3 sum=cn;
    for (int i=-6;i<=6;i++) {
        if (i==0) continue;
        float f=float(i)/6.;
        float2 at=v.uv+float2(float(i)*stepX,0);
        float4 ht=gh.sample(near,at);
        if (ht.a>=.1 && round(ht.z*32)==20.) {
            float2 xy=ht.xy*2-1;
            float3 on_=float3(xy,sqrt(saturate(1-dot(xy,xy))));
            float w=exp(-1.6*f*f)*(1-smoothstep(.3,1.3,abs(depthAt(zh,at)-cz)));
            sum+=on_*w;
        }
    }
    return float4(normalize(sum),cz);
}
fragment float4 skinBlurV(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> tmp [[texture(0)]]) {
    float4 c=tmp.sample(near,v.uv);
    if (c.w<=0.) return float4(0);
    float cz=c.w;
    float k=min(u.pt.x/1180,u.pt.y/780);
    float stepY=min(28*k,.48*u.cm)/(6.*u.view.y);
    float3 sum=c.xyz;
    for (int i=-6;i<=6;i++) {
        if (i==0) continue;
        float f=float(i)/6.;
        float4 ht=tmp.sample(near,v.uv+float2(0,float(i)*stepY));
        if (ht.w>0.) {
            float w=exp(-1.6*f*f)*(1-smoothstep(.3,1.3,abs(ht.w-cz)));
            sum+=ht.xyz*w;
        }
    }
    return float4(normalize(sum),1.);
}
// Is any of the hand near this pixel in front of the neck? Lines around the hidden thumb must not show.
bool inFront(texture2d<float> gh, texture2d<float> zh, float2 uv, float2 px, float w, float z) {
    const float2 dir[]={float2(1,0),float2(.7071,.7071),float2(0,1),float2(-.7071,.7071),float2(-1,0),float2(-.7071,-.7071),float2(0,-1),float2(.7071,-.7071),float2(0,0)};
    float2 step_=w*px;
    for (int i=0;i<9;i++) {
        float2 at=uv+dir[i]*step_;
        if (gh.sample(near,at).a>.1 && depthAt(zh,at)<z+.05) return true;
    }
    return false;
}
// String names, finger numbers, and marks for open and muted strings. They look the same in every light.
float3 guide(float3 c, float3 ink, float2 P, constant U &u, texture2d<float> marks) {
    if (u.size<=0) return c;
    const float3 white=rgb(0xfff8ea), red=rgb(0xff3b2e);
    const float3 paint[]={rgb(0xffdd66),rgb(0xffdd66),rgb(0x9fe58c),red,rgb(0x88fbe7)};
    const int ukeNames[]={7,12,4,5}; // G C E A in the shared glyph atlas
    float still=1-u.calm, k=u.size/12;
    for (int s=0;s<u.strings;s++) {
        int tint=clamp(int(u.mark[s].w+.5),0,4);
        float3 own=paint[tint];
        float2 h=(P-u.mark[s].xy)/k, name=(P-u.name[s].xy)/k;
        float f=u.shape[s].x;
        c=mix(c,ink,disc((length(name)-12)*k));
        c=mix(c,tint>0 && tint<4 ? own : white,mark(marks,u.strings==4 ? ukeNames[s] : 4+s,name,17));
        // An open ring for the heard pitch and a short arrow towards the target.
        if (u.shape[s].w>0 && u.mark[s].z>0) {
            float2 q=(P-u.name[s].zw)/k;
            float2 delta=(u.mark[s].xy-u.name[s].zw)/k;
            float span=length(delta);
            float2 axis=delta/max(1.,span);
            float2 a=float2(dot(q,axis),abs(dot(q,float2(-axis.y,axis.x))));
            float tip=min(50.,span-25.);
            float d=abs(length(q)-11.);
            if (tip>25.) {
                d=min(d,length(float2(a.x-clamp(a.x,14.,tip),a.y)));
                float t=clamp(dot(float2(tip-a.x,a.y),float2(.8,.6)),0.,11.);
                d=min(d,length(float2(tip-a.x,a.y)-t*float2(.8,.6)));
            }
            c=mix(c,ink,line(d*k,3.2*k));
            c=mix(c,white,line(d*k,1.7*k));
        }
        float3 was=c;
        if (f>0) {
            // A finger lying across several strings gets one long mark, numbered at its tip. It takes the colour of
            // the string that needs the most attention, and is only green when they all ring.
            const int urgent[]={1,3,0,4,2};
            int last=s; bool drawn=false;
            for (int j=0;j<u.strings && u.shape[s].y>0;j++) if (j!=s && u.shape[j].x==f && u.shape[j].y==u.shape[s].y) {
                if (j<s) { drawn=true; break; }
                last=j;
                int other=clamp(int(u.mark[j].w+.5),0,4);
                if (urgent[other]>urgent[tint]) tint=other;
            }
            if (drawn) continue;
            own=paint[tint];
            float2 along=(u.mark[last].xy-u.mark[s].xy)/k;
            float off=length(h-along*saturate(dot(h,along)/max(1e-3,dot(along,along))));
            // The string to play or to fix wears a white collar.
            bool called=tint==1 || tint==3;
            if (called) c=mix(mix(c,ink,disc((off-22)*k)),white,disc((off-20)*k));
            else c=mix(c,ink,disc((off-17)*k));
            c=mix(c,own,disc((off-15.5)*k));
            c=mix(c,ink,mark(marks,int(u.shape[s].y)-1,h,22));
            if (tint==3) c=mix(c,white,line(abs(off-24-10*fract(u.time*.8*still))*k,1.6)*(1-fract(u.time*.8)*still));
        } else {
            c=mix(c,ink,disc((length(h)-10)*k));
            c=mix(c,tint>0 && tint<4 ? own : white,mark(marks,f<0?10:11,h,21));
        }
        c=mix(was,c,saturate(u.mark[s].z));
    }
    return c;
}

float3 hour(float3 a, float3 b, float3 c, float3 d, float w) {
    float t=w*3; float3 v=t<1 ? mix(a,b,t) : t<2 ? mix(b,c,t-1) : mix(c,d,t-2);
    return v;
}
// One summer day. Built from how real summer-interior frames are lit (The Girl Who Leapt
// Through Time, Everlasting Summer): the window is one flat colour, and only it and the sun patches are
// pale. Shade is soft and always a real colour, never grey or black. Red is left out of the room's light, so it
// can only mean a mistake. Night is staying late: dusk blue outside, and a wide warm pool from the desk lamp.
struct Hour { float3 window, sunlit, beam, veil, dark, wall, half_, ink, rim, skin, shade, deep, accent; };
Hour hourAt(float w) {     //   late morning         after school         low sun              summer night
    Hour h;
    h.window=hour(rgb(0xf9fcf4),rgb(0xfff6dc),rgb(0xffd2ae),rgb(0x485a88),w);
    h.sunlit=hour(rgb(0xfff4c8),rgb(0xffe6ac),rgb(0xffc48c),rgb(0x7f93bd),w);
    h.beam=hour(float3(1.13,1.08,.95),float3(1.16,1.05,.84),float3(1.14,.93,.74),float3(.62,.66,.86),w);
    h.veil=hour(float3(.475,.480,.500),float3(.485,.430,.450),float3(.400,.385,.500),float3(.33,.34,.47),w);
    h.dark=hour(rgb(0x4a4a50),rgb(0x6a4a40),rgb(0x4a2c40),rgb(0x1a1c30),w);
    h.wall=hour(rgb(0x7f8c90),rgb(0x8a6a68),rgb(0x76607c),rgb(0x34405f),w);
    h.half_=hour(rgb(0xcfdad6),rgb(0xcfc4bc),rgb(0xd0a09c),rgb(0x6a7598),w);
    h.ink=hour(rgb(0x332a34),rgb(0x42242a),rgb(0x38202c),rgb(0x1c1626),w);
    h.rim=hour(rgb(0xfffdf0),rgb(0xfff8e6),rgb(0xffe0b4),rgb(0x9cc4ff),w);
    h.skin=hour(rgb(0xf9d2b8),rgb(0xf8cfb0),rgb(0xf4b98e),rgb(0xe6b596),w);
    h.shade=hour(rgb(0xd09a86),rgb(0xd8977c),rgb(0xc67c66),rgb(0xb07a70),w);
    h.deep=hour(rgb(0xa87068),rgb(0xb0705f),rgb(0x965560),rgb(0x84565c),w);
    h.accent=hour(rgb(0xffd75e),rgb(0xffc64a),rgb(0xffc052),rgb(0xffc676),w);
    // Peach to blue mixes to grey on the way, so the sun sets through rose and violet instead.
    float set=saturate(1-abs(w-.83)/.165); set=set*set*(3-2*set);
    h.window=mix(h.window,rgb(0xe6a8a0),set*.80);
    h.sunlit=mix(h.sunlit,rgb(0xe08c88),set*.75);
    h.beam=mix(h.beam,float3(1.04,.90,.82),set*.8);
    h.veil=mix(h.veil,float3(.38,.37,.50),set*.6);
    h.wall=mix(h.wall,rgb(0x5e4a6c),set*.6);
    h.half_=mix(h.half_,rgb(0xa484a4),set*.6);
    h.rim=mix(h.rim,rgb(0xffd0c0),set*.8);
    return h;
}
// The direction from the eye through a point of the room picture. Same camera as room/room.c, in metres.
float3 lookInto(float2 at) {
    float2 s=float2((at.x*2-1)*1.5,1-at.y*2); float a=-.030;
    return float3(s.x*cos(a)-s.y*sin(a),s.x*sin(a)+s.y*cos(a)-.33,2.14);
}
// The way from an eye through a point of its picture, and the point of its picture where a place in the room is.
// Same as look_through in room/stations.h. z of the second is how far in front of the eye it is.
float3 lookFrom(float4 e, float4 r, float2 at) {
    float2 s=float2((at.x*2-1)*1.5,1-at.y*2); float a=r.z;
    float X=s.x*cos(a)-s.y*sin(a), Y=s.x*sin(a)+s.y*cos(a)+r.w;
    float up=Y*cos(r.y)-e.w*sin(r.y), in_=Y*sin(r.y)+e.w*cos(r.y);
    return float3(X*cos(r.x)+in_*sin(r.x),up,in_*cos(r.x)-X*sin(r.x));
}
float3 seenFrom(float4 e, float4 r, float3 place) {
    float3 d=place-e.xyz;
    float X=d.x*cos(r.x)-d.z*sin(r.x), in_=d.x*sin(r.x)+d.z*cos(r.x);
    float Y=d.y*cos(r.y)+in_*sin(r.y), far_=in_*cos(r.y)-d.y*sin(r.y), k=e.w/max(far_,.02);
    X*=k; Y=Y*k-r.w;
    return float3(((X*cos(r.z)+Y*sin(r.z))/1.5+1)*.5,(1-(Y*cos(r.z)-X*sin(r.z)))*.5,far_);
}
// Where a line of sight ends, in a room of plain planes. A step towards a corner reads the board's picture from there.
float3 land(float3 o, float3 d, constant float4 *face) {
    float3 to=mix(float3(-4.3,0,-3),float3(2.6,3.25,5),step(0.,d)), t=(to-o)/select(d,float3(1e-5),abs(d)<1e-5);
    float far_=min(t.x,min(t.y,t.z));
    float b=(2.54-o.z)/d.z; float2 p=o.xy+d.xy*b;
    if (b>0 && b<far_ && p.x>-1.72 && p.x<-.55 && p.y>.375 && p.y<2.06) far_=b;             // the chalkboard
    float s=dot(face[0].xyz-o,face[3].xyz)/dot(d,face[3].xyz); float3 c=o+d*s-face[0].xyz;    // what is in the corner
    if (s>0 && s<far_ && abs(dot(c,face[1].xyz))<face[0].w && abs(dot(c,face[2].xyz))<face[1].w) far_=s;
    return o+d*far_;
}
// What the chalkboard hides from the board's place comes into sight on the way to a corner, and no picture has it. The bare
// wall to the left of the board stands in for it.
float3 behindBoard(float3 eye, float3 place) {
    float3 d=place-eye; float b=(2.54-eye.z)/d.z; float2 p=eye.xy+d.xy*b;
    if (d.z<=0 || b<=0 || b>.995 || p.x<-1.74 || p.x>-.53 || p.y<.355 || p.y>2.08) return place;
    return float3(eye.x+(-1.755-eye.x)/b,place.yz);
}
// One tied-back curtain in a slow draught. x: how much it covers, y: its drawn edge, z: how light the fold is.
float3 curtain(float2 p, float x0, float x1, float side, float soft_, float time, float seed) {
    if (p.y<.76 || p.y>2.90 || p.x<x0-.12 || p.x>x1+.12) return 0;
    float wide=x1-x0, below=max(1.42-p.y,0.), above=saturate((p.y-1.42)/1.44);
    float tie=exp2(-pow((p.y-1.42)/.42,2))*.46, low=.16*(1-exp(-below*3));
    // The cloth hangs from the rod and is held at the tie, so it can only fill between them and swing below.
    float air=.55*sin(time*.42+seed)+.45*sin(time*.67+seed*2.3);
    float push=sin(3.1416*above)*.028*(1+air)+sin(time*.55+seed-p.y*2.6)*.014*sin(3.1416*above)+below*.13*sin(time*.61+seed-1.1);
    float a=x0, b=x1;
    if (side<0) { b+=push-wide*(tie-low); a+=below*.05*sin(time*.61+seed-1.1); } else { a+=wide*(tie-low)-push; b-=below*.05*sin(time*.61+seed-1.1); }
    float in_=min(min(p.x-a,b-p.x),min(p.y-.80,2.86-p.y));
    float u=(p.x-a)/(b-a), drift=.55*sin(time*.42+seed-p.y*1.8)*sin(3.1416*above);
    float f=sin(u*21+.5*sin(p.y*2.3)+drift)+.45*sin(u*47+1.3+drift*1.6);
    float fold=mix(mix(.74,.90,smoothstep(-.75,-.35,f)),1.06,smoothstep(.15,.55,f));
    return float3(smoothstep(-soft_,soft_,in_),1-smoothstep(soft_*.2,soft_*1.3,abs(in_)),fold);
}
struct Cloth { float cover, edge; float3 own; float lamp; };
Cloth cloths(float2 at, float2 front, float time) {
    Cloth o={0,0,0,0};
    float3 d=lookInto(at);
    float t=4.86/d.z; float2 p=float2(d.x*t,1.40+d.y*t);
    float3 k=curtain(p,.28,.78,-1,.014,time,0.); if (k.x<.01) k=curtain(p,1.62,1.98,1,.014,time,1.7);
    k.xy*=1-front.x; float3 w=float3(p,4.86);
    if (d.x>.6) {
        float r=2.50/d.x; float2 q=float2(d.z*r,1.40+d.y*r);
        float3 n=curtain(q,4.55,4.90,1,.022,time,.8); if (n.x<.01) n=curtain(q,3.32,3.66,-1,.016,time,2.6);
        if (n.x*(1-front.y)>k.x) { k=n; k.xy*=1-front.y; p=q; w=float3(2.50,q.y,q.x); }
    }
    o.cover=k.x; o.edge=k.y;
    o.own=mix(rgb(0xeed19a)*k.z,rgb(0xb8683e),1-smoothstep(.014,.030,abs(p.y-1.42)));
    float3 l=float3(1.50,1.66,4.30)-w; o.lamp=exp(-dot(l,l)/1.5)*(1-.9*smoothstep(1.55,1.95,w.y));      // the shade keeps the lamp low
    return o;
}
// The shadow of a branch outside the window, on the far wall's patch of sun. 0 to 1.
float branch(float2 p, float time) {
    if (p.x<-2.9 || p.x>.5 || p.y<.85 || p.y>2.35) return 0;
    const float2 root[]={float2(-.02,1.80),float2(-.62,2.02),float2(-1.22,2.06)};
    const float way[]={3.56,3.80,4.05}, len[]={1.10,1.20,1.10};
    float d=9;
    for (int i=0;i<3;i++) {
        float a=way[i]+.050*sin(time*.47+i*1.9)+.022*sin(time*.89+i*3.1);
        float2 dir=float2(cos(a),sin(a)), over=float2(-dir.y,dir.x), v=p-root[i];
        float s=dot(v,dir), bow=.10*sin(s*2.6);
        if (s>0 && s<len[i]) d=min(d,abs(dot(v,over)-bow)-.007);
        for (int j=0;j<8;j++) {
            float at=.10+j*(len[i]-.08)/7.5, side=j%2 ? 1. : -1.;
            float b=a+side*.85+.13*sin(time*.71+j*1.3+i*2.);
            float2 ax=float2(cos(b),sin(b)), c=root[i]+dir*at+over*.10*sin(at*2.6)+ax*.105, e=p-c;
            float along=dot(e,ax)/.108, wide=.041*max(0.,1-along*along);
            float l=abs(along)<1 ? abs(dot(e,float2(-ax.y,ax.x)))-wide : 9;
            d=min(d,l);
        }
    }
    return 1-smoothstep(-.012,.016,d);
}
// At night the desk lamp lies over a corner from the top right, and the far corner is left to the dusk. 0 to 1.
float lampPool(float2 at) { float2 d=(at-float2(.80,.16))/float2(.78,.92); return exp(-dot(d,d)*1.15); }
// How much of a point of the board's picture is the chalkboard, with its frame, tray and legs. 0 to 1.
float onBoard(float2 at) {
    float3 d=lookInto(at); float2 p=float2(0,1.40)+d.xy*2.54/d.z;
    float2 a=smoothstep(float2(-1.755,.335),float2(-1.735,.350),p), b=1-smoothstep(float2(-.540,2.062),float2(-.520,2.078),p);
    float leg=1-smoothstep(.028,.040,min(abs(p.x+1.67),abs(p.x+.60)));
    return max(a.x*a.y*b.x*b.y,leg*step(.0,p.y)*step(p.y,.42));
}
// What can be pressed in the room (native/things.png) stands out from the rest: it is sharp, with a pale line round it. What
// is pointed at gets a thicker one and some light. How much of a point is such a thing, and how much it is pointed at.
float thingAt(texture2d<float> things, float2 at, int strings) { float2 t=things.sample(smooth,at).rg; return strings==6 ? t.g : t.r; }
float litAt(float2 at, constant U &u) {
    if (at.x>.70) return at.y>.45 ? u.lit.z : u.lit.w;
    return at.y>.84 ? u.lit.y : at.x>.535 && at.y<.371 ? u.press.y : u.lit.x;
}
// The guitar in the player's hands is three things to press. Where a point is along it, from the middle of the headstock, and
// across it, as parts of the picture's height.
float2 onGuitar(float2 crop) { float2 d=(crop-float2(.5557,.0763))*float2(1.5,1), axis=float2(.485,.875); return float2(dot(d,axis),d.x*axis.y-d.y*axis.x); }
float guitarLit(float2 at, constant U &u) {
    float neck=step(at.x,.500), board=step(abs(at.y),.041)*step(at.x,.640);
    return at.x<.097 ? u.guitar.x : max(neck,board)>0 ? u.guitar.y : u.guitar.z;
}
float3 outlined(float3 c, float ring, float lit, float night) {
    return mix(c,mix(float3(1.,.965,.87),float3(1.,.86,.47),lit)*mix(1.,.78,night),ring*mix(.90,1.,lit));
}
// The music room (room/room.c): local colour, where the sun lands at each hour, line and contact shade, lamp.
// Static blurred & lit room layers are baked into `roomLit` by `roomBake` (cached while room state is unchanged),
// while animated curtains, swaying branch shadows, floating dust motes, tea steam and amp glow run live in `paint`.
float3 music(texture2d<float> room, float2 at, float2 q, Hour h, float w, float time, float playing, bool close, int taps, float focus, float thing, bool liveAnim, thread float &open) {
    float y=clamp(at.y,.002,.998); float3 L[4];
    float low=close ? 0. : smoothstep(110.,190.,q.y);                                          // the floor, under the neck
    // To read the board the eye settles on it: the board is sharp, and the room behind goes a little softer.
    float board=focus>0 ? onBoard(at)*focus : 0., wide=mix(1+.45*focus,.12,max(board,thing));
    float3 here=lookInto(at); here=here*2.54/here.z+float3(0,1.40,0);
    bool rim=focus>0 && board<.99 && here.x>-1.79 && here.x<-.48 && here.y>-.04 && here.y<2.12;
    bool skipLamp=close && w<.62;
    float2 vogel[12];
    bool needBlur=wide*(close ? 2.6 : playing>0 ? 3.2 : 2.0)>=.45;
    if (needBlur) {
        for (int j=0;j<taps;j++) {
            float a=j*2.39996, d=sqrt((j+.5)/taps);
            vogel[j]=float2(cos(a)*d,sin(a)*d);
        }
    }
    for (int i=0;i<4;i++) {
        if (i==3 && skipLamp) { L[3]=float3(0); continue; }
        float r=wide*(close ? (i==1 ? 2.6 : .8) : playing>0 ? 3.2 : i==1 ? 1.4 : 2.0);
        if (r<.45) {
            L[i]=room.sample(smooth,float2(at.x,(y+i)/4)).rgb;
            continue;
        }
        float2 o=r/float2(1180,780);
        L[i]=float3(0); float all=0;
        for (int j=0;j<taps;j++) {
            float2 to=float2(at.x+vogel[j].x*o.x,y+vogel[j].y*o.y);
            float part=rim ? 1.001-focus*saturate(onBoard(to)-board) : 1.;              // a sharp edge doesn't bleed into the blur
            L[i]+=room.sample(smooth,float2(to.x,(clamp(to.y,.002,.998)+i)/4)).rgb*part; all+=part;
        }
        L[i]/=all;
    }
    L[1]*=1-.08*low;
    Cloth hung={0,0,0,0}; if (!close && liveAnim) hung=cloths(at,L[3].gb,time);
    L[0]=mix(L[0],hung.own,hung.cover); L[1]*=1-hung.cover; L[2]=mix(L[2],float3(0,.92,.5),hung.cover); L[3].r=mix(L[3].r,hung.lamp,hung.cover);
    L[2].r=max(L[2].r,hung.edge*.62);
    float3 far_=lookInto(at)*(5/2.14);
    if (!close && liveAnim && (L[1].r+L[1].g+L[1].b)>.005) L[1]*=1-.46*branch(float2(far_.x,1.40+far_.y),time);
    float t=w*3, sun=t<1 ? mix(L[1].r,L[1].g,t) : t<2 ? mix(L[1].g,L[1].b,t-1) : mix(L[1].b,L[1].g*.60,t-2), night=smoothstep(.72,1.,w);
    float3 v=L[0]*h.veil*mix(.85,1.55,L[2].g)+h.wall*.12*L[2].g;
    v*=mix(.94,1.04,smoothstep(-600.,120.,q.x));                                  // the room falls away from the window
    float cloth=hung.cover;
    v=mix(v,mix(L[0]*h.beam,L[0]*h.veil*1.9+h.wall*.35,night),cloth*.9);                             // daylight glows through the curtains
    float3 sunny=mix(L[0]*h.beam*1.10,h.sunlit,.22); float top=max(sunny.r,max(sunny.g,sunny.b));
    if (top>.98) sunny=mix(sunny*.98/top,float3(.98,.93,.80),saturate((top-.98)*1.6)*.6);  // pale things stay cream: cut off one by one, the colours turn lime
    v=mix(v,sunny,sun);
    v=mix(v,L[0]*float3(1.38,1.10,.76)+.03,L[3].r*smoothstep(.62,.97,w));         // someone left a lamp on
    if (close) v=mix(v,L[0]*float3(1.30,1.0,.66),lampPool(at)*.55*night*L[2].g);
    float2 desk=(q-float2(330,-190))/float2(620,430);                             // and it warms half the room
    v=mix(v,L[0]*float3(1.16,.80,.50)+float3(.03,.015,0),exp(-dot(desk,desk)*1.5)*night*.80);
    v=mix(v,h.half_,mix(.13,.05,night)*(1-sun)*(close ? .3 : 1.));                                  // air between us and the far wall
    float3 own=v*v*mix(1.05,.8,night)+h.wall*.10;                                 // a deeper version of the same colour
    v=mix(v,own,saturate(L[2].r*1.25)*mix(.66,.36,low));
    v*=1-.10*low*smoothstep(120.,390.,q.y);
    if (playing>0) v=mix(v,mix(float3(dot(v,float3(.3,.55,.15))),v,.74),low*(1-night)); // the sunny floor sits back while you play
    open=close ? 0. : smoothstep(.72,.96,L[2].b);
    return mix(v,h.window,open);
}
// Floating sunlit dust motes drifting lazily in the window shafts (3 depth layers).
float dustMotes(float2 q, float time) {
    float v=0.;
    for (int layer=0;layer<3;layer++) {
        float sc=layer==0 ? 64. : layer==1 ? 104. : 162.;
        float spd=layer==0 ? 7.5 : layer==1 ? 4.8 : 2.9;
        float2 drift=float2(-time*spd*.55+sin(time*.27+layer*2.1)*9.,-time*spd);
        float2 p=(q+drift)/sc;
        float2 cell=floor(p), f=fract(p);
        float h1=hash(cell+float2(layer*37.,11.)), h2=hash(cell+float2(19.,layer*53.));
        float2 center=float2(.2+.6*h1,.2+.6*h2)+float2(sin(time*.42+h1*6.28),cos(time*.36+h2*6.28))*.11;
        float d=length((f-center)*sc);
        float rad=layer==0 ? 2.1 : layer==1 ? 1.55 : 1.15;
        float glint=.55+.45*sin(time*(.9+h1*1.4)+h2*6.28);
        v+=smoothstep(rad,rad*.15,d)*glint*(layer==0 ? .55 : layer==1 ? .42 : .30);
    }
    return saturate(v);
}
// Delicate rising tea steam wisps above the club teacup (both on Home and on the Songs table corner).
float teaSteam(float2 crop, float2 cup, float2 scale_, float time) {
    float2 d=(crop-cup)/scale_;
    if (abs(d.x)>1.2 || d.y<-1.0 || d.y>.15) return 0.;
    float h_=saturate(-d.y);
    float v=0.;
    for (int i=0;i<3;i++) {
        float fi=float(i);
        float xOff=(fi-1.)*.34+.26*sin(h_*5.2-time*(.75+.16*fi)+fi*2.1);
        float w_=.14+.22*h_;
        float wisp=exp(-pow((d.x-xOff)/w_,2.))*smoothstep(0.,.18,h_)*(1.-smoothstep(.55,1.,h_));
        v+=wisp*(.65+.35*sin(h_*3.8-time*(1.1+.2*fi)+fi));
    }
    return saturate(v*.45);
}
// A point of the corner's picture while it comes to rest. The strip that is missing at the edges is folded over.
float2 settled(float2 at, constant U &u) {
    float2 mid=u.pt*.5/max(u.pt.x/1.5,u.pt.y)/float2(1.5,1);
    at=abs(mid+(at-mid)/(1-u.settle));
    return 1-abs(1-at);
}
// Cached full-frame static room backdrop pass (48-tap bokeh blur + lighting + hover outlines, run only when room state changes).
fragment float4 roomBake(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> room [[texture(0)]],
                         texture2d<float> next [[texture(1)]], texture2d<float> things [[texture(2)]], texture2d<float> g [[texture(3)]]) {
    float2 uv=v.uv, P=uv*u.view+u.from;
    float k=min(u.pt.x/1180,u.pt.y/780);
    float2 px=1/u.view;
    float w=saturate(u.light.hour), night=smoothstep(.72,1.,w);
    Hour h=hourAt(w);
    float2 crop=P/max(u.pt.x/1.5,u.pt.y)/float2(1.5,1);
    float2 inRoom=(crop-.5)*float2(1180,786.7);
    float playing=step(.01,u.size), sky_=0.;
    float shown=u.lean<=0 && all(u.eye[0]==u.eye[2]) ? u.press.x : 0., thing=shown>0 ? thingAt(things,crop,u.strings)*shown : 0.;
    float3 c=float3(0);
    if (u.lean<=0 && all(u.eye[0]==u.eye[2])) {
        c=music(room,crop,inRoom,h,w,0.,playing,false,12,u.focus,thing,false,sky_);
    } else {
        if (u.lean<1) {
            float3 place=land(u.eye[0].xyz,lookFrom(u.eye[0],u.eye[1],crop),u.face);
            c=music(room,saturate(seenFrom(u.eye[2],u.eye[3],behindBoard(u.eye[2].xyz,place)).xy),(seenFrom(u.eye[2],u.eye[3],place).xy-.5)*float2(1180,786.7),h,w,0.,0,false,8,u.focus,0,true,sky_);
        }
        if (u.lean>0) {
            crop=settled(crop,u);
            float3 place=land(u.eye[4].xyz,lookFrom(u.eye[4],u.eye[5],crop),u.face);
            float shut; c=mix(c,music(next,crop,(seenFrom(u.eye[2],u.eye[3],place).xy-.5)*float2(1180,786.7),h,w,0.,0,true,u.lean<1 ? 8 : 12,0,0,false,shut),u.lean);
        }
        sky_*=1-u.lean;
    }
    if (shown>0) {
        float lit=litAt(crop,u), near_=0, head=0;
        c=mix(c,min(c*float3(1.34,1.24,1.08)+float3(.05,.030,.010),1.),thing*lit);
        float2 gu=onGuitar(crop+float2(u.guitar.w/1.5,0)); float held=guitarLit(gu,u), part=shown*step(-.14,gu.x)*step(abs(gu.y),.42);
        bool needThing=thing<.999;
        if (needThing || part>0) {
            float2 tStep=mix(2.3,4.4,lit)/float2(1180,786.7), gStep=mix(3.6,5.6,held)*k*px;
            for (int i=0;i<24;i++) {
                float a=i*.785398, far_=i<8 ? 1. : i<16 ? .66 : .33; float2 to=float2(cos(a+far_),sin(a+far_))*far_;
                if (needThing && near_<1.) near_=max(near_,thingAt(things,crop+to*tStep,u.strings));
                if (part>0 && head<1.) head=max(head,step(.1,g.sample(near,uv+to*gStep).a));
                if ((!needThing || near_>=1.) && (part<=0 || head>=1.)) break;
            }
        }
        c=outlined(c,saturate(near_*shown-thing),lit,night);
        c=outlined(c,head*part,held,night);
    }
    return float4(c,sky_);
}
// The light as it lies on whatever is laid down in a corner: a thin dark layer where the sun or the lamp doesn't reach.
// Paper is drawn in its own colours by the app and this goes over it, so it always shares the room's light.
float4 shadeOn(texture2d<float> above, float2 at, Hour h, float w) {
    float3 s=0; float y=clamp(at.y,.004,.996);
    for (int j=0;j<8;j++) { float a=j*2.39996, d=sqrt((j+.5)/8.)*3.; float2 o=float2(cos(a),sin(a))*d/float2(1180,780), p=float2(at.x+o.x,clamp(y+o.y,.002,.998));
        s+=above.sample(smooth,float2(p.x,(p.y+1)/4)).rgb/8; }
    float t=w*3, sun=t<1 ? mix(s.r,s.g,t) : t<2 ? mix(s.g,s.b,t-1) : s.b*(3-t), night=smoothstep(.72,1.,w);
    float pool=lampPool(at);
    float a=mix(.20*(1-sun),mix(.46,.20,pool),night);
    float3 dusk=mix(rgb(0x3a2c4a),rgb(0xffa850),smoothstep(.25,.85,pool));
    return float4(mix(h.deep*.55,dusk,night),a);
}
// Sun through the window: a few soft shafts, leaning down and into the room.
float shafts(float2 q, float time) {
    float s=q.x*.60+q.y*.80, d=q.x*-.80+q.y*.60, v=0;
    float3 mid=float3(-190,-20,150), wide=float3(62,74,50);
    for (int i=0;i<3;i++) v+=(1-smoothstep(wide[i]*.72,wide[i],abs(s-mid[i])))*(.85+.15*sin(time*.35+i*2.1));
    return v*smoothstep(-640.,-240.,d)*(1-smoothstep(-80.,620.,d));
}
fragment float4 paint(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> g [[texture(0)]], texture2d<float> gh [[texture(1)]],
                      texture2d<float> z [[texture(2)]], texture2d<float> zh [[texture(3)]], texture2d<float> marks [[texture(4)]],
                      texture2d<float> room [[texture(5)]], texture2d<float> trail [[texture(6)]], texture2d<float> next [[texture(7)]],
                      texture2d<float> things [[texture(8)]], texture2d<float> shadow [[texture(9)]], texture2d<float> smoothN [[texture(10)]],
                      texture2d<float> roomLit [[texture(11)]]) {
    float2 uv=v.uv, P=uv*u.view+u.from;
    float k=min(u.pt.x/1180,u.pt.y/780), cm=u.cm;
    float2 q=(P-u.pt*.5)/k, px=1/u.view;
    float w=saturate(u.light.hour), still=1-u.calm, time=u.time*still, night=smoothstep(.72,1.,w);
    Hour h=hourAt(w);
    float3 ink=h.ink, white=rgb(0xfffaf0), accent=h.accent, back=ink;
    h.skin*=u.palette[20].rgb/rgb(0xf8cfb0);
    float3 wood=u.palette[1].rgb, surf=u.palette[6].rgb, shirt=u.palette[21].rgb, steel=u.palette[7].rgb;
    float3 spruce=u.palette[8].rgb, rosewood=u.palette[5].rgb, cream=u.palette[18].rgb, shell=u.palette[17].rgb, dark=u.palette[16].rgb, plastic=u.palette[30].rgb;
    float3 soft=mix(h.veil,float3(dot(h.veil,float3(.3,.55,.15))),.12);          // shade on pale things: tinted, not dyed
    float hit=pulse(u.light.hit,.65)*still, bad=pulse(u.light.muddy,.55);
    float along=(q.x+q.y*.55)/1500+.5, b=u.light.hit/.42*1.35-along, bar=0;
    if (u.light.hit<.7 && still>0) bar=step(0,b)*step(b,.20)+step(.235,b)*step(b,.262)+step(.285,b)*step(b,.295);

    float2 crop=P/max(u.pt.x/1.5,u.pt.y)/float2(1.5,1);                       // hangs from the top left, so the board always shows
    float2 inRoom=(crop-.5)*float2(1180,786.7);
    float sky_;
    float haze=exp(-length(q-float2(380,-300))/300);
    Part p=partAt(g,z,uv), m=partAt(gh,zh,uv);
    if (u.inspection>0) {
        Part part=m.id>0 && (p.id<1 || m.z<p.z) ? m : p;
        if (part.id<1) return float4(.10,.12,.15,1);
        float4 mat=u.palette[clamp(int(part.id),0,31)];
        if (u.inspection==2) return float4(mat.rgb,1);
        if (u.inspection==3) return float4(.5+.5*part.n,1);
        float3 lamp=normalize(float3(-.5,.75,.9));
        float highlight=pow(saturate(dot(part.n,normalize(lamp+float3(0,0,1)))),mix(140.,8.,mat.a));
        return float4(mat.rgb*(.34+.68*saturate(dot(part.n,lamp)))+highlight*(1-mat.a)*.55,1);
    }
    float3 c=0; sky_=0;
    if (p.id<1 && m.id<1) {
        float playing=step(.01,u.size);
        float4 rb=roomLit.sample(near,uv);
        c=rb.rgb; sky_=rb.a;
        // Live 60 FPS room animation over the cached static room backdrop: curtains, branch shadow, tea steam, amp jewel glow.
        if (u.lean<=0 && all(u.eye[0]==u.eye[2])) {
            float y_=clamp(crop.y,.002,.998);
            // Swaying outdoor branch shadow on sunlit far wall patch (1 fetch only inside sunlit wall region).
            if (crop.x<.62 && crop.y<.72) {
                float3 L1=room.sample(smooth,float2(crop.x,(y_+1)/4)).rgb;
                if ((L1.r+L1.g+L1.b)>.005) {
                    float t_=w*3, sun_=t_<1 ? mix(L1.r,L1.g,t_) : t_<2 ? mix(L1.g,L1.b,t_-1) : mix(L1.b,L1.g*.60,t_-2);
                    float3 far_=lookInto(crop)*(5/2.14);
                    float br=branch(float2(far_.x,1.40+far_.y),time)*sun_;
                    if (br>.002) c=mix(c,c*mix(float3(.76,.74,.78),float3(.88,.86,.92),night),br*.46);
                }
            }
            // Gently swaying window curtains (1 fetch only inside right-side window bounding box).
            if (crop.x>.50 && crop.y<.85) {
                float2 front=room.sample(smooth,float2(crop.x,(y_+3)/4)).gb;
                Cloth hung=cloths(crop,front,time);
                if (hung.cover>.001 || hung.edge>.001) {
                    float3 cv=hung.own*h.veil*mix(.85,1.55,.92)+h.wall*.12*.92;
                    cv*=mix(.94,1.04,smoothstep(-600.,120.,inRoom.x));
                    cv=mix(cv,mix(hung.own*h.beam,hung.own*h.veil*1.9+h.wall*.35,night),.9);
                    cv=mix(cv,hung.own*float3(1.38,1.10,.76)+.03,hung.lamp*smoothstep(.62,.97,w));
                    float3 cOwn=cv*cv*mix(1.05,.8,night)+h.wall*.10;
                    cv=mix(cv,cOwn,saturate(hung.edge*.62*1.25)*.66);
                    c=mix(c,cv,hung.cover);
                    sky_*=1.-hung.cover;
                }
            }
            // Warm amp pilot jewel lamp glow (subtle warm pulse at dusk/night).
            float2 ampJ=(crop-float2(.868,.648))/float2(.024,.032);
            float ampG=exp(-dot(ampJ,ampJ))*(.10+.22*smoothstep(.45,1.,w))*(.90+.10*sin(time*1.9));
            c+=rgb(0xffb454)*ampG;
            // Delicate tea steam rising above the table's teacup in the club room.
            float st=teaSteam(crop,float2(.428,.558),float2(.018,.048),time);
            c=mix(c,mix(h.sunlit,white,.35),st*.16*(1.-.45*night));
        } else if (u.lean>=.99 && u.face[0].x<-.1) {
            // Table corner (Songs/Skills/Path/Diary): gentle warm steam rising from the bottom-left teacup.
            float2 cr=settled(crop,u);
            float st=teaSteam(cr,float2(.108,.812),float2(.042,.095),time);
            c=mix(c,mix(h.sunlit,white,.45),st*.18*(1.-.4*night));
        }
        float3 quiet=mix(float3(dot(c,float3(.3,.55,.15))),c,1.06)*mix(float3(.90,.84,.80),float3(.86,.86,.9),night)+float3(.015,.01,.012);
        c=mix(c,quiet,playing*(1-sky_*.88));                                      // the room steps back behind the hand
    }
    float inRoom_=1-u.lean; haze*=inRoom_;
    c=mix(c,h.window,(1-sky_)*haze*mix(.34,.16,night));                            // the light eats the window frame
    float glow=sky_*mix(.24,.16,night)*(1+.8*hit);
    c=mix(c,mix(c,accent,.45),bar*.55);

    bool hasHand=u.extra.x>.5;
    if (p.id>0 && m.z>p.z+.05) m.id=0;
    float3 sun=normalize(float3(.62,.58,.40));
    if (p.id>0 && m.id==0) {
        glow=0;
        float2 t=float2(q.x,q.y+.14*q.x);
        float blaze=t.x*.73-t.y*.52+120*w;
        float pane=cel(-250.,blaze)*(1-cel(-70.,blaze))+cel(-48.,blaze)*(1-cel(190.,blaze))+cel(212.,blaze)*(1-cel(420.,blaze))+cel(441.,blaze)*(1-cel(700.,blaze));
        float patch=p.id==6 ? cel(-640.,blaze)*(1-cel(-505.,blaze))+cel(-485.,blaze)*(1-cel(-390.,blaze)) : 0.;
        // Only sample the directional hand shadow map when a hand is present and this pixel's material actually uses `cast`.
        bool needCast=hasHand && p.id!=9 && !(p.id>=24 && p.id<30) && (p.id==2 || p.id==7 || p.id==19 || (p.id>=10 && p.id<16) || pane>0 || (p.id==1 && bar>0) || patch>0);
        float cast=needCast ? shadowAt(shadow,u,P,p.z,p.n,.05,.08,7.,2.) : 0.;
        float lit=pane*(1-cast);
        float lamp=(1-smoothstep(.15,1.,length((q-float2(430,80))/float2(400,210))))*smoothstep(.62,.97,w);
        float a=dot(p.n,normalize(float3(.65,.71,.44)))+.11*sin(q.x*.021-q.y*.011);
        // Polished metal mirrors the room: the window above, a dark line where wall meets floor, the sunny floor below.
        float up=dot(p.n,normalize(float3(.38,.86,.20)));
        float side=dot(p.n,normalize(float3(.80,-.30,.10)));
        float3 above=mix(steel*mix(h.veil,float3(1),.35),h.rim,.35), below=mix(steel*h.veil*.80,h.sunlit*float3(.95,.72,.55),.45*(1-night));
        float3 chrome=mix(below*.78,below,cel(-.66,up));
        chrome=mix(chrome,mix(ink,h.wall,.30),cel(-.30,up)); chrome=mix(chrome,steel*h.veil*.92,cel(-.13,up));
        chrome=mix(chrome,above,cel(.16,up)); chrome=mix(chrome,mix(h.rim,float3(1),.5),cel(.70,up)*(1-cel(.93,up)));
        chrome=mix(chrome,h.window,.75*cel(.52,side)*(1-night));
        chrome=mix(chrome,rgb(0xffd79a),.85*cel(.42,side)*smoothstep(.62,.97,w));      // the lamp, at night
        float grain=noise(t*float2(.007,1.05));
        int s=int(p.id)-(p.id>=24 ? 24 : 10);
        if (p.id==1) {
            float3 under=mix(wood*float3(.68,.56,.56),mix(wood*h.veil,h.wall*.62,.12)*1.12,night)*(.95+.08*step(.55,grain));
            c=mix(under,wood*h.beam*(.95+.09*step(.55,grain)),lit);
            c=mix(c,wood*float3(1.22,1.10,.92)*(.95+.09*step(.55,grain))*mix(.55,1.,lit),lamp*.80);
            c+=bar*accent*.14*(1-cast);
        } else if (p.id==2) c=mix(u.palette[2].rgb*h.veil*1.3,u.palette[2].rgb*mix(float3(1),h.beam,.5),max(cel(.05,p.tone)*(1-cast),.0));
        else if (p.id==3) c=mix(mix(u.palette[3].rgb*h.veil*1.05,h.rim,lit),rgb(0xffe2b0)*mix(.6,1.,lit),lamp*.85);
        else if (p.id==4) c=mix(mix(u.palette[4].rgb*h.veil*1.25,h.rim,lit),rgb(0xffe2b0)*mix(.6,1.,lit),lamp*.85);
        else if (p.id==9) c=ink;
        else if (p.id>=10 && p.id<16) {
            bool used=u.shape[s].x>=0; float e=max(saturate(u.shape[s].z),hit); int tint=int(u.mark[s].w+.5);
            c=used ? mix(white*u.palette[10].rgb/rgb(0xe9e4d8),h.rim,e) : mix(h.half_,rgb(0xa89a94),.55)*.9;
            if (tint==1) c=mix(c,accent,.85);
            if (tint==2) c=mix(c,rgb(0x9fe58c),.55);
            if (tint==3) c=rgb(0xf5362c);
            else c*=mix(1.,.80,cast);
            glow=used ? e*.5 : 0;
        } else if (p.id==7 || p.id==19) c=chrome*mix(1.,.72,cast);
        else if (p.id>=24 && p.id<30) {                                       // tuning pegs
            int tint=u.pegs>0 ? int(u.mark[s].w+.5) : 0; c=chrome;
            if (tint==1) { c=mix(accent*.72,accent,cel(.12,a)); glow=.25; }
            if (tint==2) c=mix(rgb(0x3f8f5c),rgb(0x9fe58c),cel(.12,a));
        } else if (p.id==8) {                                                 // the top, with its grain and the sun on it
            // The strings' names lie across the neck, which says how the grain runs from any side.
            float2 over=normalize(u.name[max(0,u.strings-1)].xy-u.name[0].xy+1e-3), at=(P-u.name[0].xy)/cm;
            float line_=noise(float2(dot(at,float2(-over.y,over.x))*.05,dot(at,over)*2.4));
            c=mix(spruce*h.veil*1.12,spruce*h.beam*.98,lit)*(.97+.05*step(.58,line_)); c=mix(c,spruce*float3(1.18,1.05,.85),lamp*.6); c+=bar*accent*.12;
        } else if (p.id==5 || p.id==17 || p.id==18 || p.id==16 || p.id>=30) {
            float3 own=p.id==5 ? rosewood : p.id==17 ? shell : p.id==18 ? cream : p.id==16 ? dark : plastic;
            c=mix(own*soft*(p.id==5 ? .95 : 1.25),own*h.beam,lit*cel(.2,p.tone));
            if (p.id==30) c=mix(plastic*.72,plastic*1.08,cel(.3,p.tone));
            if (p.id==31) c=mix(c,h.half_,.65);
        } else {
            float vein=step(.75,p.lum), band=step(.25,p.lum)*(1-vein), sunny=patch*(1-cast);
            float3 shadeWood=mix(mix(surf*h.veil*1.30,surf*float3(.62,.50,.46),night),h.wall*.62,.22), sunWood=surf*mix(h.beam,float3(1),.25)*.95;
            c=mix(shadeWood,sunWood,sunny);
            c*=1-.12*band-.34*vein;
            c=mix(c,surf*float3(1.35,1.10,.80)*(1-.12*band-.34*vein),lamp*.7); c+=bar*accent*.10;
        }
    }
    if (m.id==0 && (p.id<10 || p.id>15)) {
        float2 border=contour(g,z,uv,px,.75);
        c=mix(c,ink,border.x*.85);
    }
    // A string to fix gets a pale edge, so red stands off the wood.
    if (m.id==0 && p.id==1) for (int i=0;i<2;i++) { Part e=partAt(g,z,uv+float2(0,i?-2.2:2.2)*k*px); if (e.id>=10 && e.id<16 && wrong(u,int(e.id)-10)) c=mix(c,rgb(0xfff1dc),.9); }
    // The sun just catches the top edge of the neck.
    if (p.id==1 && m.id==0) { float2 o=float2(-.10,-1)*2.6*px; if (g.sample(near,uv+o).a<.1) c=mix(c,h.rim,.9); }

    if (m.id==0 && still>0 && !(p.id>=10 && p.id<16)) {
        float a=trail.sample(near,uv).r;
        if (a<.15) { int s=int(a/.05); float3 gh_=s<1 ? h.window : s<2 ? accent : s<3 ? h.half_ : h.wall; c=mix(c,gh_,.31*(1-a/.15)); glow=.04; }
    }
    float2 toWindow=normalize(float2(.80,-.60));
    float edgeLit=0;
    if (m.id>0) {
        // How far to the edge of the hand, going toward the window: a drawn band of light, thick where the form turns.
        float band=mix(4.2,7.0,saturate(m.n.x*.7+m.n.y*.5))*k;
        for (int i=1;i<=5;i++) {
            float2 at=uv+toWindow*band*(i/5.)*px;
            if (gh.sample(near,at).a<.1 || depthAt(zh,at)<m.z-1.5 || depthAt(zh,at)>m.z+1.1) { edgeLit=1; break; }
        }
        edgeLit*=cel(-.05,m.n.x*.80+m.n.y*.60);
        float d=dot(m.n,sun);
        float lampOn=smoothstep(.62,.97,w)*(1-smoothstep(.35,1.,length((q-float2(270,-150))/float2(520,420))));
        float3 s=float3(0);
        if (m.id==20) {
            float cast=shadowAt(shadow,u,P,m.z,m.n,.14,.14,4.5,1.6);
            // The back of the hand is broad and nearly flat, so lean the light by where a plane sits, not only by how it faces.
            float2 on=q-float2(120,-150);
            float4 sn=smoothN.sample(smooth,uv);
            float3 broad=sn.w>.01 ? normalize(mix(m.n,normalize(sn.xyz),.72)) : m.n;
            float key=dot(broad,normalize(float3(.84,.30,.45)))+clamp((on.x*.95-on.y*.25)/620,-.24,.24);
            float lit=mix(cel(.40,key),smoothstep(.06,.72,key),.44)*(1-cast);
            float3 open_=mix(h.shade,h.skin,.22);
            float3 shadow=mix(mix(h.deep,h.shade,.88),open_,cel(-.12,key));
            s=mix(shadow,mix(h.skin,h.rim,.16),lit);
            float lampLit=lampOn*lit;
            // Moonlight is dim and blue, so at night the shaded planes go cool and the lamp does the rest.
            s=mix(s,s*float3(.88,.77,.74),night*.80);
            float turn=saturate(1.4-abs(key-.40)/max(fwidth(key)*2.6,1e-4))*(1-cast), glare=cel(.80,key);
            // Warm the creases and darken the gaps between neighbouring fingers.
            float occlusion=0;
            for (int i=0;i<12;i++) {
                float a=i*2.39996, r=(.18+.055*i)*cm;
                float2 at=uv+float2(cos(a),sin(a))*r*px;
                float4 ht=gh.sample(near,at);
                if (ht.a>=.1 && round(ht.z*32)==20.) {
                    float dz=m.z-depthAt(zh,at);
                    occlusion+=smoothstep(.2,.8,dz)*(1-smoothstep(1.6,3.,dz));
                }
            }
            s=mix(s,h.deep,.048*occlusion);
            // Light bleeds red through skin where it turns into shade.
            s=mix(s,rgb(0xf0a48e),turn*.45*(1-night));
            s=mix(s,mix(rgb(0xeda56e),rgb(0xffca8c),glare),lampLit*.92);
            // Reserve glints for the nails. Small warm planes mark the joints.
            if (m.lum<.24) s=mix(s,h.deep,.55);
            else if (m.lum<.4) s=mix(s,h.shade,.35);
            else if (m.lum>.70) {
                float3 bed=mix(mix(h.shade,h.skin,.42+.48*lit),rgb(0xeb9990),.32*(1-night));
                s=m.lum>.93 ? mix(bed,h.rim,.68) : bed;
            }
            s=mix(s,mix(mix(h.skin,h.rim,.80)*1.06,rgb(0xffd79a),lampOn),.95*edgeLit);
        } else {
            // A diagonal cast by the top rail runs across the cuff and metacarpals.
            float rail=cel(-208.,q.y-.37*q.x+42*w);
            float lit=smoothstep(.06,.72,d);
            float lampLit=lampOn*lit;
            if (m.id==21) {
                float fold=sin(q.x*.072+q.y*.025+m.n.x*4.);
                s=mix(mix(soft,shirt,.65),mix(soft,shirt,.92),cel(-.05,d+fold*.14));
                s=mix(s,shirt*mix(float3(1),h.beam,.22),cel(.34,d+.25*fold)*rail);
            }
            if (m.id==22) s=mix(mix(soft,shirt,.7),shirt,cel(.45,d));
            if (m.id==23) s=mix(rgb(0x2f5f7d),rgb(0x4a8cac)*mix(float3(1),h.beam,.6),cel(.02,d));
            s=mix(s,s*float3(.70,.76,1.0),night*.6); s=mix(s,rgb(0xffd9a4),lampLit*.75);
            s=mix(s,mix(h.rim,rgb(0xffe0ae),lampOn),.9*edgeLit);
        }
        c=mix(s,s*.6+accent*.40,bar*.35); glow=edgeLit*mix(.42,.30,night);
    }
    if (hasHand) {
        float2 edge=contour(gh,zh,uv,px,.95-(m.id>0 ? .3*cel(.4,m.n.x) : 0));
        if (p.id<1 || inFront(gh,zh,uv,px,1.6,p.z)) {
            // On the window side the line burns to a warm brown instead of ink.
            float3 out_=mix(ink,mix(rgb(0x9a3f2c),rgb(0x7a3a30),night),m.id>0 ? .75*edgeLit : 0.);
            c=mix(c,out_,saturate(edge.x+.38*edge.y)*.92);
        }
    }

    // The part of the guitar that is pointed at.
    if (p.id>0 && m.id==0 && u.press.x>0 && u.lean<=0) c=mix(c,min(c*float3(1.17,1.09,1.06)+float3(.055,.040,.035),1.),u.press.x*guitarLit(onGuitar(crop+float2(u.guitar.w/1.5,0)),u));
    // The window is so bright that it eats into the edges in front of it.
    float spill=0;
    if (u.lean<1. && (m.id>0 || p.id>0)) {
        for (int i=0;i<10;i++) {
            float a=i*2.39996, f=sqrt((i+.5)/10.);
            float2 at=P+(float2(cos(a),sin(a))*f*15+toWindow*11)*k, st=at/u.view-u.from/u.view;
            if (g.sample(near,st).a>=.1 || gh.sample(near,st).a>.1) continue;
            float2 cr=(at-u.pt*.5)/max(u.pt.x/1.5,u.pt.y)/float2(1.5,1)+.5;
            float sky=smoothstep(.72,.96,room.sample(smooth,float2(cr.x,(clamp(cr.y,.002,.998)+2)/4)).b);
            if (sky>0) spill+=sky*(1-cloths(cr,0,time).cover)*.1;
        }
        c=mix(c,h.window,min(.55,spill*spill*1.1)*(1-.75*night)*(m.id>0 ? 1. : .6));
    }
    // Sun in the air: shafts, floating sunlit dust motes, and a soft bloom out of the window.
    bool red=p.id>=10 && p.id<16 && m.id==0 && wrong(u,int(p.id)-10);
    float beam=shafts(q,time);
    float air=beam*.10*(1+.5*hit)*(m.id>0 ? .22 : p.id>0 ? .55 : 1.)*(red ? 0. : 1.)*inRoom_;
    c=mix(c,h.sunlit,air);
    if (beam>.04 && !red && inRoom_>.01 && night<.95) {
        float motes=dustMotes(q,time)*beam*(1.-night)*inRoom_*(m.id>0 ? .20 : p.id>0 ? .35 : .85);
        c=mix(c,mix(h.sunlit,white,.35),motes*.34);
    }
    c=mix(c,h.window,haze*haze*mix(.16,.08,night)*(red ? 0. : m.id>0 ? .25 : 1.));
    // A muddy strum: a cloud passes over the sun. The wrong string stays bright.
    if (bad>.02 && !red) { float lum=dot(c,float3(.3,.55,.15)); c=mix(c,mix(h.dark*.75,h.half_*.85,lum),(m.id>0 ? .35 : .75)*bad); glow*=1-bad; }
    return float4(guide(c,rgb(0x3a2a34),P,u,marks),glow);
}

fragment float4 bright(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> hdr [[texture(0)]]) {
    float3 s=0; float2 t=1/u.res;
    for (int i=0;i<4;i++) { float4 c=hdr.sample(smooth,v.uv+t*float2(i&1 ? 1 : -1,i&2 ? 1 : -1)); s+=c.rgb*c.a; }
    return float4(s*.25,1);
}

// Quarter-res downsample of full HDR color for smooth separable Gaussian film halation (replaces 16 full-res taps/px).
fragment float4 haloDown(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> hdr [[texture(0)]]) {
    float3 s=float3(0); float2 t=1/u.res;
    for (int i=0;i<4;i++) { s+=hdr.sample(smooth,v.uv+t*float2((i&1)!=0 ? 1 : -1,(i&2)!=0 ? 1 : -1)).rgb; }
    return float4(s*.25,1);
}

float3 tidy(texture2d<float> t, float2 uv, float2 px) {      // FXAA 3.11 quality (long-edge span search for strings & ink)
    float3 L(.3,.59,.11), m=t.sample(smooth,uv).rgb;
    float lM=dot(m,L);
    float lN=dot(t.sample(smooth,uv+float2(0,-px.y)).rgb,L), lS=dot(t.sample(smooth,uv+float2(0,px.y)).rgb,L);
    float lW=dot(t.sample(smooth,uv+float2(-px.x,0)).rgb,L), lE=dot(t.sample(smooth,uv+float2(px.x,0)).rgb,L);
    float lo=min(lM,min(min(lN,lS),min(lW,lE))), hi=max(lM,max(max(lN,lS),max(lW,lE))), range=hi-lo;
    if (range<max(.0312,.125*hi)) return m;
    float lNW=dot(t.sample(smooth,uv+float2(-px.x,-px.y)).rgb,L), lNE=dot(t.sample(smooth,uv+float2(px.x,-px.y)).rgb,L);
    float lSW=dot(t.sample(smooth,uv+float2(-px.x,px.y)).rgb,L), lSE=dot(t.sample(smooth,uv+float2(px.x,px.y)).rgb,L);
    float lNS=lN+lS, lWE=lW+lE;
    float edgeH=abs(-2*lW+lNW+lSW)+abs(-2*lM+lNS)*2+abs(-2*lE+lNE+lSE);
    float edgeV=abs(-2*lN+lNW+lNE)+abs(-2*lM+lWE)*2+abs(-2*lS+lSW+lSE);
    bool horiz=edgeH>=edgeV;
    float l1=horiz ? lN : lW, l2=horiz ? lS : lE;
    float g1=abs(l1-lM), g2=abs(l2-lM);
    float stepLen=horiz ? px.y : px.x;
    float lLocal=g1>=g2 ? .5*(l1+lM) : .5*(l2+lM), gScaled=.25*max(g1,g2);
    if (g1>=g2) stepLen=-stepLen;
    float2 cur=uv;
    if (horiz) cur.y+=stepLen*.5; else cur.x+=stepLen*.5;
    float2 off=horiz ? float2(px.x,0) : float2(0,px.y);
    float2 uv1=cur-off, uv2=cur+off;
    float e1=dot(t.sample(smooth,uv1).rgb,L)-lLocal, e2=dot(t.sample(smooth,uv2).rgb,L)-lLocal;
    bool d1=abs(e1)>=gScaled, d2=abs(e2)>=gScaled;
    const float qStep[]={1.,1.5,2.,2.,2.,4.,8.};
    for (int i=0;i<7 && (!d1 || !d2);i++) {
        if (!d1) { uv1-=off*qStep[i]; e1=dot(t.sample(smooth,uv1).rgb,L)-lLocal; d1=abs(e1)>=gScaled; }
        if (!d2) { uv2+=off*qStep[i]; e2=dot(t.sample(smooth,uv2).rgb,L)-lLocal; d2=abs(e2)>=gScaled; }
    }
    float dist1=horiz ? uv.x-uv1.x : uv.y-uv1.y, dist2=horiz ? uv2.x-uv.x : uv2.y-uv.y;
    bool near1=dist1<dist2;
    float distMin=min(dist1,dist2), span=max(dist1+dist2,1e-5);
    float edgeOff=.5-distMin/span;
    bool goodSpan=((near1 ? e1 : e2)<0.)!=(lM<lLocal);
    float sub=saturate(abs((2*(lNS+lWE)+lNW+lNE+lSW+lSE)/12.-lM)/range);
    sub=sub*sub*(3-2*sub); sub=sub*sub*.75;
    float finalOff=max(goodSpan ? edgeOff : 0.,sub);
    float2 finalUv=uv;
    if (horiz) finalUv.y+=finalOff*stepLen; else finalUv.x+=finalOff*stepLen;
    return t.sample(smooth,finalUv).rgb;
}

// Like a frame of film: light spreads a little, darks go a touch cool, brights warm, corners fall off.
float3 film(float3 c, float3 b, float2 uv, float night) {
    c=1-(1-saturate(c))*(1-b*b*mix(.26,.20,night));
    c=pow(saturate(c),float3(1.14)); c=mix(c,c*c*(3-2*c),.42);
    float l=dot(c,float3(.3,.59,.11));
    c=mix(c,c*float3(.90,1.0,1.06)+float3(.018,.018,.032),(1-smoothstep(0.,.42,l))*.8);
    c=mix(c,c*float3(1.03,1.0,.92),smoothstep(.45,.9,l)*(1-night));
    return c*(1-.28*dot(uv-.5,uv-.5));
}

float3 finished(float2 uv, constant U &u, texture2d<float> hdr, texture2d<float> blur, texture2d<float> halo) {
    float2 px=1/u.res;
    float3 c=tidy(hdr,uv,px);
    c+=blur.sample(smooth,uv).rgb*.55;
    c=film(c,halo.sample(smooth,uv).rgb,uv,smoothstep(.72,1.,saturate(u.light.hour)));
    return c+(noise(uv*u.res/1.3)+noise(uv*u.res/.8+31)-1)*.022;
}

// Lies over the words on the board. Chalk only catches on the high spots of a board, so the board itself is drawn
// again wherever the chalk missed it. Subtle felt-eraser sweep sheen, tray-edge dust, time-of-day light and the
// erase-then-write transition all live here in board coordinates.
float4 chalkOver(float2 uv, constant U &u, float3 roomC, texture2d<float> g, texture2d<float> gh) {
    if (g.sample(near,uv).a>=.1 || gh.sample(near,uv).a>=.1) return float4(0);     // words in front of the guitar stay whole
    // Where the writing starts and how big it is, as `board_place` in board.blood has it.
    float2 P=uv*u.pt; float k=max(u.pt.x/1180,u.pt.y/786.7), big=max(1.,min(u.pt.x/1180,u.pt.y/780)), size=clamp(min((u.pt.y-90*big-74*k)/512,u.pt.x/850),.5,k);
    if (any(u.eye[0]!=u.eye[2])) {                                                // a step away, the writing is where the board is
        float2 full=max(u.pt.x/1.5,u.pt.y)*float2(1.5,1); float3 d=lookFrom(u.eye[0],u.eye[1],P/full);
        P=seenFrom(u.eye[2],u.eye[3],u.eye[0].xyz+d*(2.54-u.eye[0].z)/d.z).xy*full;
    }
    float2 d=P-float2(40,74)*k, q=float2(d.x*.99955-d.y*.03002,d.x*.03002+d.y*.99955)/size;
    float2 room=float2(350*k/size,u.chalk.x)-q;
    float in_=smoothstep(-16.,-10.,q.x)*smoothstep(-16.,-10.,q.y)*smoothstep(0.,6.,room.x)*smoothstep(0.,12.,room.y)*smoothstep(0.,4.,u.pt.y-94*big-P.y);
    if (in_<=0) return float4(0);

    // Height-field chalk thresholding: slate micro-pits, 35-degree stick drag and gentle hand pressure.
    float bold=smoothstep(-6.,6.,q.y-u.chalk.y)*smoothstep(-6.,6.,u.chalk.z-q.y)*smoothstep(-8.,8.,u.chalk.w-q.x);
    float2 s=float2(q.x*.80+q.y*.60,q.y*.80-q.x*.60);
    float pits=noise(q*2.55)*.52+noise(q*1.32+17)*.34+noise(q*.62+41)*.14;
    float drag=noise(s*float2(.11,1.02)+5), press=noise(q*.08+40);
    float thin=smoothstep(.28,.86,drag*.56+press*.44);
    float gone=mix(.05,.07,bold)+thin*mix(.14,.26,bold)+smoothstep(mix(.63,.56,bold),.86,pits+thin*.11)*mix(.50,.74,bold);

    // Broad, overlapping diagonal felt-eraser sweeps and gentle gravity-settled dust near the lower tray.
    float2 arc=float2(q.x*.88+q.y*.47,q.y*.88-q.x*.47);
    float sweep=noise(arc*float2(.0065,.026)+float2(2.4,1.1))*.62+noise(arc*float2(.014,.058)+7.3)*.38;
    float sheen=smoothstep(.46,.90,sweep)*.046;
    float tray=smoothstep(370.,512.,q.y)*(.022+.028*noise(q*float2(.025,.055)+13));
    float dust=sheen+tray;

    // Board erase-and-write transition (u.wipe in [0, 1], inactive when calm or settled at 1).
    float w=u.calm>.5 ? 1. : saturate(u.wipe);
    float smear=0.;
    if (w<.999) {
        // Phase 1 (0..0.38): diagonal felt-eraser sweep leaves a powdery wipe cloud.
        float diag=(q.x/350.*.52+q.y/max(120.,u.chalk.x)*.48);
        float e1=w/.38;
        float trail=exp(-pow((diag-e1*1.18)*4.8,2.))*smoothstep(0.,.08,w)*(1.-smoothstep(.26,.48,w));
        float streak=noise(arc*float2(.012,.14)+float2(w*3.,9.));
        smear=trail*(.14+.16*streak);
        // Phase 2 (0.16..1.0), right behind the eraser: staggered line-by-line chalk reveal from left to right with grainy tip.
        float row=clamp(q.y/max(120.,u.chalk.x),0.,1.);
        float col=clamp(q.x/350.,0.,1.);
        float start=.16+row*.52+col*.22;
        float reveal=smoothstep(start-.05,start+.06,w+(pits-.5)*.055);
        gone=mix(1.,gone,reveal);
    }

    gone=saturate(gone);
    // Warm the chalk dust slightly at sunset and soften it at night so it sits inside the room's light.
    float h=saturate(u.light.hour);
    float sunset=smoothstep(.42,.68,h)*(1.-smoothstep(.74,.96,h));
    float night=smoothstep(.72,1.,h);
    float3 chalkTint=mix(float3(.93,.95,.88),float3(1.0,.90,.78),sunset*.55);
    chalkTint=mix(chalkTint,float3(.82,.88,.92),night*.35);
    float filmDust=saturate(dust+smear);
    float a=gone+(1.-gone)*filmDust;
    return float4(roomC*gone+chalkTint*filmDust,a)*in_*(1-u.lean);
}
fragment float4 chalk(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> hdr [[texture(0)]], texture2d<float> blur [[texture(1)]],
                      texture2d<float> g [[texture(2)]], texture2d<float> gh [[texture(3)]], texture2d<float> halo [[texture(4)]]) {
    return chalkOver(v.uv,u,saturate(finished(v.uv,u,hdr,blur,halo)),g,gh);
}

// What `light` lays over a point of the window: its colour and how much of it.
float4 over(float2 uv, constant U &u, texture2d<float> above) {
    if (u.light.paper<=0 || u.lean<=0) return 0;
    float2 crop=uv*u.pt/max(u.pt.x/1.5,u.pt.y)/float2(1.5,1); float w=saturate(u.light.hour);
    crop=settled(crop,u);
    float4 s=shadeOn(above,crop,hourAt(w),w);
    s.a*=u.light.paper*smoothstep(.6,1.,u.lean);
    return s;
}
// Lies over the paper in a corner. `finish` takes the same out of the picture below, so only the paper changes.
fragment float4 light(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> above [[texture(0)]]) {
    float4 s=over(v.uv,u,above);
    return float4(s.rgb*s.a,s.a);
}
fragment float4 finish(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> hdr [[texture(0)]], texture2d<float> blur [[texture(1)]],
                       texture2d<float> above [[texture(2)]], texture2d<float> halo [[texture(3)]]) {
    float2 uv=v.uv;
    if (u.inspection>0) return float4(hdr.sample(smooth,uv).rgb,1);
    float3 c=finished(uv,u,hdr,blur,halo);
    float4 s=over(uv,u,above); if (s.a>0) c=saturate((c-s.rgb*s.a)/(1-s.a));
    if (u.panel.z<=0) return float4(c,1);
    // The panel for what comes next: quieter than the one to play, behind a slanted gutter.
    float d=uv.x*u.view.x+u.from.x-u.panel.x-u.panel.y*(1-2*uv.y), g=u.panel.z*.5;
    c=mix(float3(dot(c,float3(.3,.59,.11))),c,.84)*.80;
    c=mix(mix(rgb(0xfff4dc),hourAt(saturate(u.light.hour)).rim,.35),c,saturate(d-g+.5));
    float a=saturate(d+g+.5);
    return float4(c*a,a);
}

// Unified single-pass Web composite: combines finished room/guitar/hand, UI paper (`uiBack`),
// UI typography (`uiInk`), exact corner paper-lighting (`over`), chalkboard height-field dust (`chalkOver`),
// and subtle shared sun-shaft warmth + film halation with zero cross-canvas copies.
fragment float4 compose(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> hdr [[texture(0)]], texture2d<float> blur [[texture(1)]],
                        texture2d<float> above [[texture(2)]], texture2d<float> halo [[texture(3)]], texture2d<float> g [[texture(4)]],
                        texture2d<float> gh [[texture(5)]], texture2d<float> uiBack [[texture(6)]], texture2d<float> uiInk [[texture(7)]]) {
    float2 uv=v.uv;
    if (u.inspection>0) return float4(hdr.sample(smooth,uv).rgb,1);
    float3 roomC=saturate(finished(uv,u,hdr,blur,halo));
    float4 bk=uiBack.sample(smooth,uv), tx=uiInk.sample(smooth,uv);
    float4 ui=float4(tx.rgb+bk.rgb*(1.-tx.a),tx.a+bk.a*(1.-tx.a));
    if (u.light.paper>0. && u.lean>0. && ui.a>.001) {
        float4 s=over(uv,u,above);
        ui.rgb=ui.rgb*(1.-s.a)+s.rgb*(s.a*ui.a);
    }
    float3 c=ui.rgb+roomC*(1.-ui.a);
    if (u.chalk.x>0. && u.lean<1.) {
        float4 ch=chalkOver(uv,u,roomC,g,gh);
        c=ch.rgb+c*(1.-ch.a);
    }
    // Shared room atmosphere: window sun shafts & soft film halation gently bridge onto paper slips in the room.
    if (u.lean<1. && ui.a>.01) {
        float w=saturate(u.light.hour), night=smoothstep(.72,1.,w), still=1.-u.calm;
        float k=min(u.pt.x/1180,u.pt.y/780);
        float2 q=(uv*u.view+u.from-u.pt*.5)/k;
        float3 hl=halo.sample(smooth,uv).rgb;
        c+=hl*hl*(.035*(1.-.5*night)*ui.a*(1.-u.lean));
        float sh=shafts(q,u.time*still)*(1.-night)*(1.-u.lean);
        if (sh>.02) c=mix(c,hourAt(w).sunlit,sh*.028*ui.a);
    }
    return float4(saturate(c),1);
}
// Unified composite over a pre-finished room texture (for split next-chord panel or 1-tap cached corner settle).
fragment float4 composeFlat(V v [[stage_in]], constant U &u [[buffer(0)]], texture2d<float> base [[texture(0)]], texture2d<float> above [[texture(1)]],
                            texture2d<float> g [[texture(2)]], texture2d<float> gh [[texture(3)]], texture2d<float> uiBack [[texture(4)]], texture2d<float> uiInk [[texture(5)]]) {
    float2 uv=v.uv;
    float2 roomUv=uv;
    if (u.settle>0.) {
        float2 p=abs(float2(.5)+(uv-.5)/max(.5,1.-u.settle));
        roomUv=1.-abs(1.-p);
    }
    float3 roomC=base.sample(smooth,roomUv).rgb;
    float4 bk=uiBack.sample(smooth,uv), tx=uiInk.sample(smooth,uv);
    float4 ui=float4(tx.rgb+bk.rgb*(1.-tx.a),tx.a+bk.a*(1.-tx.a));
    if (u.light.paper>0. && u.lean>0. && ui.a>.001) {
        float4 s=over(uv,u,above);
        ui.rgb=ui.rgb*(1.-s.a)+s.rgb*(s.a*ui.a);
    }
    float3 c=ui.rgb+roomC*(1.-ui.a);
    if (u.chalk.x>0. && u.lean<1.) {
        float4 ch=chalkOver(uv,u,roomC,g,gh);
        c=ch.rgb+c*(1.-ch.a);
    }
    return float4(saturate(c),1);
}
