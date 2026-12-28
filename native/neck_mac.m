// The shared guitar for Blunder: its model, the hand on it, and where we look from. Coordinates are
// centimetres, with the nut at x=0, treble strings at +y and the fingerboard face at z=0.
// scene.h turns it into the picture behind every screen.
#import <AppKit/AppKit.h>
#import <SceneKit/SceneKit.h>
#import <QuartzCore/QuartzCore.h>
#import <simd/simd.h>

extern void *blood_mac_nswindow(uint64_t host);

typedef simd_float3 V;
static V xyz(float x, float y, float z) { return (V){x,y,z}; }
static float fret(int n) { return 64.8f * (1 - exp2f(-n / 12.f)); }
static float stringY(int s, float x) { return (s - 2.5f) * (.717f + .0055f*x); }
static const float neckBackZ=-2.02f;

static float band(float a, float b, float x) {
    float t=fminf(1,fmaxf(0,(x-a)/(b-a)));
    return t*t*(3-2*t);
}

// What each surface is made of. scene.metal decides the colour. String and Peg take the string's number.
enum { Board=1, Bone, Fret, Pearl, Side, Lacquer, Metal, Top, Binding, String=10, Dark=16, Guard, Cream, Cap,
       Skin=20, Sleeve, Cuff, CuffBand, Peg=24, Pick=30, RestingPick };

// SceneKit only writes down what is where: the surface's direction, its paint, and the hand's drawn lines.
static NSString *const writeSurface=@"#pragma arguments\nfloat blId;\n#pragma body\n"
    "float3 n=normalize(_surface.normal);\n"
    "float mark=.8;\n"
    "if (blId==20.) {\n"
    "float2 uv=_surface.diffuseTexcoord; float f=uv.y*4.; float a=(fract(uv.x)-.5)*6.283;\n"
    "float2 nail=float2((a+.06*(f-.5))/.77,(f-.45)/.31); float2 b=nail*nail;\n"
    "float cut=dot(b,b)+.35*dot(b,float2(1));\n"
    "float j=round(f); float u=a+(j<1.5?.14:-.09);\n"
    "float fold=f-j+.062*u*u+.035*u;\n"
    "float stroke=abs(fold)+.017*u*u;\n"
    "float nick=abs(fold-.068+.032*u)+.030*(u-.21)*(u-.21);\n"
    "mark=.6; if(f>.72 && f<2.22) {\n"
    "  if(stroke<.014 || nick<.008) mark=.31;\n"
    "  else if(fold>0 && fold<.095-.22*u*u) mark=.48;\n"
    "}\n"
    "if(cut<1.12) mark=cut>.89?.27:(nail.y<-.55 || (nail.x>.36 && nail.x<.61 && abs(nail.y+.21)<.28)?.99:.83);\n"
    "}\n"
    // The headstock's grain belongs to the wood, so it is written here, in centimetres: 0 plain, .5 a band, 1 a line.
    "if (blId==6.) {\n"
    "float2 at=(scn_node.inverseModelViewTransform*float4(_surface.position,1)).xy;\n"
    "float sway=.16*sin(at.x*.52+.9*sin(at.y*.8))+.05*sin(at.x*1.7+at.y*2.1);\n"
    "float2 ring=float2((at.y-.55+sway)*1.05,(at.x+17.5)*.125);\n"
    "float r=length(ring)*2.7+.12*sin(at.x*.9+at.y*3.);\n"
    "float f=fract(r), odd=fract(sin(floor(r)*12.99)*43758.5);\n"
    "float w=max(fwidth(r),1e-4);\n"
    "float vein=1-smoothstep(.035+.05*odd,.035+.05*odd+w,min(f,1-f));\n"
    "float band=smoothstep(.48,.48+w,f)*step(.35,odd);\n"
    "mark=.8*max(vein,.5*band)+.2;\n"
    "}\n"
    // Polished caps and buttons are slightly domed, so what they mirror bends across them.
    "if (blId==19. || (blId>=24. && blId<30.)) {\n"
    "float2 at=(scn_node.inverseModelViewTransform*float4(_surface.position,1)).xy;\n"
    "float3 lean=(scn_node.modelViewTransform*float4(at*(blId==19. ? 1.25 : float2(.55,1.05)),0,0)).xyz;\n"
    "n=normalize(n+lean);\n"
    "}\n"
    "_output.color=float4(n.x*.5+.5,n.y*.5+.5,blId/32.,mark);\n";

static SCNMaterial *pigment(int paint) {
    static SCNMaterial *cache[32];
    if (!cache[paint]) {
        SCNMaterial *m=[SCNMaterial material];
        m.lightingModelName=SCNLightingModelConstant;
        m.shaderModifiers=@{SCNShaderModifierEntryPointFragment:writeSurface};
        [m setValue:@(paint) forKey:@"blId"];
        m.doubleSided=YES;
        cache[paint]=m;
    }
    return cache[paint];
}

static SCNNode *part(SCNNode *parent, SCNGeometry *g, SCNMaterial *m, V pos) {
    g.firstMaterial=m;
    SCNNode *n=[SCNNode nodeWithGeometry:g];
    n.simdPosition=pos;
    [parent addChildNode:n];
    return n;
}

static SCNNode *block(SCNNode *parent, V size, V pos, float bevel, SCNMaterial *mat) {
    SCNBox *b=[SCNBox boxWithWidth:size.x height:size.y length:size.z chamferRadius:bevel];
    b.chamferSegmentCount=5;
    return part(parent,b,mat,pos);
}

static void span(SCNNode *node, V start, V end, float radius) {
    V delta=end-start;
    node.simdPosition=(end+start)*.5f;
    node.simdScale=xyz(radius,simd_length(delta),radius);
    node.simdOrientation=simd_quaternion(xyz(0,1,0),simd_normalize(delta));
}

static SCNNode *rod(SCNNode *parent, V start, V end, float radius, SCNMaterial *m) {
    SCNCylinder *c=[SCNCylinder cylinderWithRadius:1 height:1];
    c.radialSegmentCount=32;
    SCNNode *n=part(parent,c,m,start);
    span(n,start,end,radius);
    return n;
}

#include "acoustic.h"

typedef NS_ENUM(int32_t, BLCamera) {
    BLHand, BLStudio, BLPegs, BLFrets, BLStrum, BLAway, BLAmp
};

// The board widens with the strings, leaving an even margin outside both E strings.
static float boardHalf(float x) { return 2.45f+.0092f*x; }

static NSBezierPath *boardOutline(float grow) {
    const float end=44.6f;
    NSBezierPath *path=[NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(0,-boardHalf(0)-grow)];
    [path lineToPoint:NSMakePoint(end,-boardHalf(end)-grow)];
    [path lineToPoint:NSMakePoint(end,boardHalf(end)+grow)];
    [path lineToPoint:NSMakePoint(0,boardHalf(0)+grow)];
    [path closePath];
    return path;
}

// A rounded D section that flares into the heel where it meets the body.
static V neckAt(float x, float angle) {
    float heel=band(29.5f,35.5f,x);
    float half=boardHalf(x)-.02f;
    float depth=-neckBackZ-.5f+.10f*x/30+7.6f*heel*heel;
    float squeeze=1-.34f*heel*sinf(angle);
    return xyz(x,half*squeeze*cosf(angle),-.5f-depth*powf(sinf(angle),.82f));
}

static SCNGeometry *neckBack(void) {
    enum { Rows=60, Sides=28, Stride=Sides+1 };
    NSMutableData *points=[NSMutableData dataWithLength:Rows*Stride*sizeof(SCNVector3)];
    NSMutableData *normals=[NSMutableData dataWithLength:points.length];
    NSMutableData *uvs=[NSMutableData dataWithLength:Rows*Stride*sizeof(CGPoint)];
    NSMutableData *indices=[NSMutableData data];
    SCNVector3 *p=points.mutableBytes, *n=normals.mutableBytes;
    CGPoint *uv=uvs.mutableBytes;
    for (int r=0;r<Rows;r++) for (int k=0;k<Stride;k++) {
        float x=36.f*r/(Rows-1), a=.004f+(M_PI-.008f)*k/Sides;
        V along=neckAt(x+.05f,a)-neckAt(x-.05f,a), around=neckAt(x,a+.004f)-neckAt(x,a-.004f);
        int at=r*Stride+k;
        p[at]=SCNVector3FromFloat3(neckAt(x,a));
        n[at]=SCNVector3FromFloat3(simd_normalize(simd_cross(around,along)));
        uv[at]=CGPointMake(x/36,(float)k/Sides);
        if (r+1<Rows && k<Sides) {
            uint16_t q[]={at,at+1,at+Stride,at+1,at+Stride+1,at+Stride};
            [indices appendBytes:q length:sizeof(q)];
        }
    }
    return [SCNGeometry geometryWithSources:@[
        [SCNGeometrySource geometrySourceWithVertices:p count:Rows*Stride],
        [SCNGeometrySource geometrySourceWithNormals:n count:Rows*Stride],
        [SCNGeometrySource geometrySourceWithTextureCoordinates:uv count:Rows*Stride]]
        elements:@[[SCNGeometryElement geometryElementWithData:indices
            primitiveType:SCNGeometryPrimitiveTypeTriangles
            primitiveCount:indices.length/6 bytesPerIndex:2]]];
}

static void buildBoard(SCNNode *world) {
    SCNMaterial *bone=pigment(Bone);
    part(world,neckBack(),pigment(Side),xyz(0,0,0));
    profile(world,boardOutline(-.01f),-.42f,.2f,.03f,pigment(Binding));
    profile(world,boardOutline(0),0,.44f,.06f,pigment(Board));

    block(world,xyz(.39,4.9,.76),xyz(-.17,0,-.145),.09,bone);
    for (int f=1; f<=20; f++) {
        float x=fret(f), half=boardHalf(x)-.07f;
        rod(world,xyz(x,-half,.018),xyz(x,half,.018),.099,pigment(Fret));
        if (f==3 || f==5 || f==7 || f==9 || f==12 || f==15 || f==17 || f==19) {
            float mid=(fret(f-1)+x)/2;
            for (int side=-1; side<=1; side+=2) {
                // The octave carries a pair of dots, as on a real board.
                float y=f==12 ? side*1.36f : 0;
                if (f!=12 && side>0) break;
                SCNCylinder *disc=[SCNCylinder cylinderWithRadius:.24 height:.01];
                disc.radialSegmentCount=48;
                SCNNode *dot=part(world,disc,pigment(Pearl),xyz(mid,y,.001));
                dot.eulerAngles=SCNVector3Make(M_PI_2,0,0);
            }
            SCNNode *mark=part(world,[SCNSphere sphereWithRadius:.07],bone,xyz(mid,-boardHalf(mid),-.22));
            mark.scale=SCNVector3Make(1,.22,1);
        }
    }
}

// Whether the player asked the Mac for less motion.
static BOOL calm(void) { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }

#include "placing.h"
#include "hand.h"
#include "fingering.h"
#include "scene.h"

// Where the camera stands. `at` is the point of the window the focus lands on, from 0 to 1.
typedef struct { V focus; float yaw, pitch, roll, distance, cm; simd_float2 at; } BLShot;

static BLShot mixShot(BLShot a, BLShot b, float t) {
    #define MIX(f) a.f+=(b.f-a.f)*t
    MIX(focus); MIX(yaw); MIX(pitch); MIX(roll); MIX(distance); MIX(at);
    #undef MIX
    a.cm=a.cm*powf(b.cm/a.cm,t);
    return a;
}

// Everything a still picture depends on.
typedef struct { int frets[6], now[6]; uint8_t fingers[6], by[6], tint[6]; int hand; float yaw, pitch, hour, edge, w, h, scale; } BLStill;

// Lies over the guitar without drawing anything, to pluck strings and turn the neck.
@interface BLNeckView : NSView {
    SCNScene *_stage;
    SCNNode *_camera, *_wires[6][4], *_hand, *_pick, *_sleeve;
    BLScene *_scene;
    BLCamera _mode;
    BLShot _shot, _fromShot;
    CFTimeInterval _moved, _started;
    BLMark _marks[6];
    uint8_t _status[6], _fingers[6];
    float _energy[6], _yaw, _pitch, _lastPose, _lastAmp;
    int _frets[6], _picked;
    float _aside, _asideWas;    // how far the guitar moved over to keep the hand in the picture, in centimetres
    CFTimeInterval _asideAt;
    float _back[2][4];  // how far behind its fret each finger presses, in this shape and in the one after it
    BLGrip _from, _to, _shown;
    BOOL _hasGrip, _dragged, _full, _bare;
    NSPoint _down, _previous;
    NSRect _slot;
    uint64_t _reset;
    __weak NSView *_root;
    // The next chord's panel comes in from the right: how far in it is, and where its edge lies.
    BLNeckView *_ahead;
    float _low, _high;          // where along the neck the fingers land, in both panels' chords
    float _in, _inFrom, _inTo, _split, _edge;
    BOOL _covered;      // a slip of paper lies on the guitar
    BOOL _walking;      // between two places
    BOOL _emptied;      // nothing lay over the words in the last frame either
    CFTimeInterval _turned;
    BLStill _drawn;
}
@end

@implementation BLNeckView

- (instancetype)initIn:(NSView *)root ahead:(BLNeckView *)now {
    self=[super initWithFrame:NSZeroRect];
    if (!self) return nil;
    _root=root;
    _mode=-1;
    _picked=-1;
    _lastPose=-1;
    _reset=UINT64_MAX;
    _stage=[SCNScene scene];
    SCNNode *world=_stage.rootNode;
    _camera=[SCNNode node];
    _camera.camera=[SCNCamera camera];
    buildBoard(world);
    buildHead(world);
    buildBody(world);
    NSBezierPath *path=[NSBezierPath bezierPath];
    path.flatness=.02;
    [path moveToPoint:NSMakePoint(0,-1.6)];
    [path curveToPoint:NSMakePoint(0,1.4) controlPoint1:NSMakePoint(-.35,-1.6) controlPoint2:NSMakePoint(-2.66,1.4)];
    [path curveToPoint:NSMakePoint(0,-1.6) controlPoint1:NSMakePoint(2.66,1.4) controlPoint2:NSMakePoint(.35,-1.6)];
    _pick=profile(world,path,1.05,.13,.04,pigment(Pick));
    for (int s=0; s<6; s++) for (int i=0; i<4; i++)
        _wires[s][i]=rod(world,xyz(0,0,0),xyz(1,0,0),.04,pigment(String+s));
    _scene=[[BLScene alloc] initWithGuitar:_stage like:now ? now->_scene : nil];
    SCNNode *arm=_scene.handScene.rootNode;
    _hand=[SCNNode node];
    [arm addChildNode:_hand];
    _sleeve=[SCNNode node];
    [arm addChildNode:_sleeve];
    part(_sleeve,[SCNCone coneWithTopRadius:6.2 bottomRadius:2.62 height:44],pigment(Sleeve),xyz(0,22,0));
    for (int i=0;i<3;i++) {
        SCNCylinder *cuff=[SCNCylinder cylinderWithRadius:2.68+.08*i height:i==1 ? .40 : .12];
        part(_sleeve,cuff,pigment(i==1 ? CuffBand : Cuff),xyz(0,.14+i*.44,0));
    }
    if (now) {
        _scene.still=YES;
        [root addSubview:_scene.view positioned:NSWindowAbove relativeTo:now->_scene.view];
        return self;
    }
    // Blood draws the words and buttons into the last view, which is clear elsewhere. The picture goes
    // right below it, in front of the window's own background.
    [root addSubview:_scene.view positioned:NSWindowBelow relativeTo:root.subviews.lastObject];
    if (_scene.dust) [root addSubview:_scene.dust];
    [root addSubview:self];
    return self;
}

- (void)leave {
    [_ahead leave];
    [_scene.view removeFromSuperview];
    [_scene.dust removeFromSuperview];
    [self removeFromSuperview];
}

- (BLShot)shotFor:(NSSize)win {
    BLShot s={.yaw=_yaw,.pitch=_pitch,.at=(simd_float2){NSMidX(_slot)/win.width,NSMidY(_slot)/win.height}};
    float w=MAX(1,_slot.size.width), h=MAX(1,_slot.size.height);
    if (_mode==BLStudio || _mode==BLAway) {
        // Compose around the bridge, with room for the practice menu at left.
        s.focus=xyz(61,0,-2); s.roll=1.16; s.distance=113;
        s.cm=MIN(win.height/75,win.width/99);
        // Away is off to the right, for what lies in front of the room.
        s.at=(simd_float2){_mode==BLAway ? 1.9f : .832f,.844f};
    } else if (_mode==BLPegs) {
        s.focus=xyz(-6.7f,0,-.6f); s.roll=1.38f; s.distance=40; s.cm=MIN(h/22,w/16);
    } else if (_mode==BLStrum) {
        // The strings run down to the right, as they do for the player, and the strip of music lies below the soundhole.
        s.focus=xyz(53,0,0); s.roll=M_PI+.156f; s.distance=52; s.cm=MAX(h/18.8f,w/28.4f);
        s.at=(simd_float2){.565f,.475f};
    } else if (_full) {
        // The hand is the picture, and the words fit around it.
        s.focus=xyz(5.65f,1.18f,.18f); s.roll=-.176f; s.distance=30;
        // Paper lies below the slot. A song with words has more of it than a lesson.
        float under=fmaxf(191*fmaxf(1,fminf(win.width/1180,win.height/780)),win.height-NSMaxY(_slot));
        s.cm=MIN(win.width,win.height*1.52f)/23.2f;
        // The slot starts where the board's writing ends. The pegs stay below that and the low E above the paper,
        // so the guitar gets smaller where there is less room between them.
        if (_mode!=BLAmp && !_scene.still) s.cm*=fmaxf(.7f,fminf(1,(win.height-under-NSMinY(_slot))/7.6f/s.cm));
        float below=4.1f*s.cm;
        // Every finger has to fit in its panel, and the hand stays put through the whole drill.
        float across=.5f, reach=1.06f*s.cm/win.width;
        across-=_aside*reach;
        if (_in>0) across+=_in*(fminf(.58f*_split,_split-.055f-(_high-s.focus.x)*reach)-.5f);
        if (_scene.still) {
            s.cm*=fminf(.84f,(1-_split-.13f)/fmaxf(.01f,(_high-_low)*reach));
            across=.5f+.01f-((_low+_high)*.5f-s.focus.x)*1.06f*s.cm/win.width;
        }
        s.at=(simd_float2){across, fminf(.5f, fmaxf(.42f, (win.height-under-below)/win.height))};
        // In front of the amp the neck lies lower and smaller, and the sleeve goes up between the knobs.
        if (_mode==BLAmp) { s.cm*=.79f; s.at=(simd_float2){.605f,.572f}; }
    } else if (_mode==BLHand) {
        s.focus=xyz(6.2f,2.1f,.18f); s.roll=-.14f; s.distance=32;
        s.cm=MIN(h/11.9f,w/22.4f);
    } else {
        s.focus=xyz(6.5f,1.7f,.18f); s.roll=-.07f; s.distance=33; s.cm=MIN(h/10.4f,w/17.9f);
    }
    return s;
}

// A chord high up the neck would run out of the picture, so the guitar moves over by as much as that takes.
- (void)stepAside:(float)width {
    CFTimeInterval now=CACurrentMediaTime();
    float cm=fmaxf(1,_shot.cm), edge=5.65f+.5f*width/(1.06f*cm);
    float want=_full && _in<=0 && !_scene.still && _mode==BLFrets ? fmaxf(0,_high+1.6f-edge) : 0;
    float part=calm() || !_asideAt || _walking ? 1 : 1-expf(-9*(now-_asideAt));
    _aside+=(want-_aside)*part;
    if (fabsf(want-_aside)<.004f) _aside=want;
    _asideAt=now;
}

- (void)aim {
    NSSize win=_root.bounds.size;
    if (win.width<8 || win.height<8) return;
    [self stepAside:win.width];
    float t=calm() ? 1 : fminf(1,(CACurrentMediaTime()-_moved)/.62);
    BLShot s=[self shotFor:win];
    if (t<1) {
        // Pull back a little on long moves so the neck stays in shot during the turn.
        float travel=simd_distance(_fromShot.focus,s.focus);
        float ease=t*t*t*(10+t*(6*t-15));
        s=mixShot(_fromShot,s,ease);
        s.cm/=1+.36f*fminf(1,travel/48)*ease*(1-ease);
    }
    _scene.moving=t<1 || _aside!=_asideWas || _in!=_inTo || _walking;
    _asideWas=_aside;
    _scene.alone=_mode==BLAway && t>=1;
    _shot=s;
    _camera.camera.fieldOfView=2*atanf(.5f*win.height/s.cm/s.distance)*180/M_PI;
    _camera.simdPosition=s.focus+s.distance*xyz(sinf(s.yaw)*cosf(s.pitch),-sinf(s.pitch),cosf(s.yaw)*cosf(s.pitch));
    [_camera simdLookAt:s.focus up:xyz(0,1,0) localFront:xyz(0,0,-1)];
    _camera.simdOrientation=simd_mul(_camera.simdOrientation,simd_quaternion(s.roll,xyz(0,0,1)));
    _camera.simdPosition+=simd_act(_camera.simdOrientation,xyz((.5f-s.at.x)*win.width/s.cm,(s.at.y-.5f)*win.height/s.cm,0));
}

// Goes to a corner of the room or back: a small step that way, a cut in the middle of it, and the other place comes to
// rest. How near it is runs evenly in time. Calm leaves only the cut.
- (void)walkTo:(int)corner near:(float)near {
    _scene.corner=MAX(0,MIN(STATION_COUNT-1,corner));
    BOOL there=near>=.5f; float step=2*near, left=2-2*near;
    _scene.lean=there;
    _scene.step=calm() || there ? 0 : step*step;
    _scene.settle=calm() || !there ? 0 : SETTLES*left*left;
    _walking=near>0 && near<1;
}

- (BOOL)has:(int)corner { return [_scene has:corner]; }

- (void)chooseCamera:(BLCamera)mode full:(BOOL)full reset:(uint64_t)reset {
    if (_mode==mode && _full==full && _reset==reset) return;
    // On the way to another place the guitar is out of sight when this changes, so it is just put there.
    if (_mode!=-1) { _fromShot=_shot; _moved=_walking ? 0 : CACurrentMediaTime(); }
    if (_mode!=mode) { _hasGrip=NO; _lastPose=-1; }
    _mode=mode;
    _full=full;
    _reset=reset;
    // Keep the palm visible behind the fingers in both lesson and live views.
    _yaw=mode==BLPegs ? .07 : mode==BLStudio || mode==BLAway ? .2 : mode==BLStrum ? .12 : full ? -.20 : -.17;
    _pitch=mode==BLPegs ? .14 : mode==BLStudio || mode==BLAway ? .29 : mode==BLStrum ? .45 : full ? .29 : .25;
    _picked=-1;
    _pick.hidden=mode!=BLStrum;
    _pick.simdScale=simd_make_float3(.86f,.86f,.86f);
}

// Measures how far along the neck these chords reach.
- (void)fit:(const int64_t *)frets fingers:(const uint8_t *)fingers count:(int)n {
    _low=1e3; _high=-1e3;
    for (int i=0;i<n;i++) if (frets[i]>0) {
        float x=fret((int)frets[i])-_back[i/6][MAX(0,fingers[i]-1)];
        _low=fminf(_low,x); _high=fmaxf(_high,x);
    }
    if (_low>_high) { _low=0; _high=12; }
}

- (BOOL)fretting { return _mode==BLHand || _mode==BLFrets || _mode==BLAmp; }

// This view lies over the words. It takes only the clicks meant for the guitar, so the buttons get theirs.
- (NSView *)hitTest:(NSPoint)p {
    if (_covered || (_in>0 && p.x>_edge)) return nil;
    if (![self fretting] && _mode!=BLPegs) return nil;
    // Its box also reaches under the last words on the board and the notes in the corner.
    return [self stringAt:[_scene.view convertPoint:p fromView:self.superview]]<0 ? nil : [super hitTest:p];
}

- (void)mouseDown:(NSEvent *)event {
    _previous=_down=event.locationInWindow;
    _dragged=NO;
}

- (void)mouseDragged:(NSEvent *)event {
    if (![self fretting]) return;
    NSPoint pos=event.locationInWindow;
    if (!_dragged && hypot(pos.x-_down.x,pos.y-_down.y)<3) return;
    _dragged=YES;
    _yaw=fminf(.52,fmaxf(-.62,_yaw-(pos.x-_previous.x)*.004));
    _pitch=fminf(.88,fmaxf(-.15,_pitch-(pos.y-_previous.y)*.005));
    _previous=pos;
}

- (void)mouseUp:(NSEvent *)event {
    if (_dragged) return;
    int s=[self stringAt:[_scene.view convertPoint:event.locationInWindow fromView:nil]];
    if (s>=0) _picked=s;
}

// Follows a point onto the string plane, including the gaps as generous hit targets so the unwound strings are
// easy to pick. On the headstock it finds the pegs. -1 when there is nothing there.
- (int)stringAt:(NSPoint)p {
    NSSize win=_scene.view.bounds.size;
    float tall=tanf(_camera.camera.fieldOfView*M_PI/360);
    V a=_camera.simdPosition;
    V dir=simd_act(_camera.simdOrientation,xyz((2*p.x/win.width-1)*tall*win.width/win.height,(1-2*p.y/win.height)*tall,-1));
    V hit=a+dir*((.22f-a.z)/dir.z);
    if (_mode==BLPegs) {
        V back=a+dir*((-1.2f-a.z)/dir.z);
        for (int s=0;s<6;s++) {
            V d=hit-post(s);
            V offset=back-xyz(post(s).x,s<3 ? -5.4f : 5.4f,-1.2f);
            if (hypotf(d.x,d.y)<1.4 || hypotf(offset.x,offset.y)<1.45) return s;
        }
        return -1;
    }
    if (hit.x < -1.2 || hit.x > 25) return -1;
    int s=lroundf(hit.y/(.717f+.0055f*hit.x)+2.5f);
    return s>=0 && s<=5 ? s : -1;
}

- (void)drawGrip:(BLGrip)g {
    _shown=g;
    _hand.geometry=handSurface(&g.bones,pigment(Skin));
    _sleeve.simdPosition=g.bones.joint[WristJoint].p+.75f*forearm;
    _sleeve.simdOrientation=simd_quaternion(xyz(0,1,0),simd_normalize(forearm));
}

- (int)updatePose:(float)pose pulse:(float)pulse phase:(float)phase stroke:(int)stroke hand:(BOOL)showHand
           frets:(const int64_t *)shapes fingers:(const uint8_t *)numbers
            tint:(const uint8_t *)tint energy:(const float *)energy {
    BOOL preview=pose>=0, fretting=[self fretting];
    int offset=pose>=.5f ? 6 : 0;
    const int64_t *frets=shapes+offset;
    const uint8_t *fingers=numbers+offset;
    showHand=showHand && loadHand();
    float was[4];
    memcpy(was,_back[0],sizeof was);
    placeFingers(shapes,numbers,_back);
    const float *back=_back[offset/6];
    int result=_picked;
    _picked=-1;
    float amp=pulse;
    BOOL retarget=!preview && memcmp(was,_back[0],sizeof was)!=0, changed=_mode==BLStrum;
    for (int s=0;s<6;s++) {
        if (_frets[s]!=frets[s] || _fingers[s]!=fingers[s]) retarget=YES;
        if (_status[s]!=tint[s] || _energy[s]!=energy[s]) changed=YES;
        _frets[s]=(int)frets[s];
        _fingers[s]=fingers[s];
        _status[s]=tint[s];
        _energy[s]=energy[s];
        amp=fmaxf(amp,energy[s]);
    }
    _hand.hidden=_sleeve.hidden=!showHand;
    float t=1;
    if (showHand) {
        if (preview) {
            _from=grip(shapes,numbers,_back[0]);
            _to=grip(shapes+6,numbers+6,_back[1]);
            t=pose;
        } else {
            CFTimeInterval now=CACurrentMediaTime();
            if (!_hasGrip || retarget) {
                _to=grip(frets,fingers,back);
                _from=_hasGrip ? _shown : _to;
                _started=_hasGrip && !calm() ? now : now-1;
            }
            float u=fminf(1,(now-_started)/.32);
            t=u*u*(3-2*u);
        }
        if (!_hasGrip || retarget || t!=_lastPose) [self drawGrip:interpolateGrip(_from,_to,t)];
    }
    if (!changed && !retarget && _hasGrip==showHand && t==_lastPose && _lastAmp==0 && amp==0) return result;
    _hasGrip=showHand;
    _lastPose=t;
    _lastAmp=amp;
    if (_mode==BLStrum) {
        float swing=stroke<0 ? -1 : sinf(phase*2*M_PI);
        _pick.geometry.firstMaterial=pigment(stroke==0 ? RestingPick : Pick);
        _pick.simdPosition=xyz(51+1.1*swing*swing,4.25*swing,stroke==0 ? 2.1 : 1.2);
        _pick.eulerAngles=SCNVector3Make(.15,0,.25*swing);
    }
    for (int s=0;s<6;s++) {
        int f=(int)frets[s], i=(int)fingers[s]-1;
        BLMark mark={.fret=f,.finger=fingers[s],.tint=tint[s],.shown=fretting,
                     .at=f>0 ? contact(s,fret(f)-back[MAX(0,i)]) : xyz(.52f,stringY(s,.52f),.22f)};
        if (i>=0 && i<4 && f>0 && showHand && !planted(_from.digit[i],_to.digit[i],s)) {
            BLDigit start=_from.digit[i], end=_to.digit[i];
            // Carry the number on the travelling fingertip. A barre's mark
            // lies across the strings, so it fades there instead.
            if (start.first==start.last && end.first==end.last) {
                mark.at=_shown.digit[i].tip;
                if (!start.fret) mark.shown=t;
                if (!end.fret) mark.shown=1-t;
            } else mark.shown=preview ? fabsf(2*t-1) : t;
            if (t>.025f && t<.975f) f=0;
        } else if (i>=0 && i<4 && f>0 && showHand) mark.at=contact(s,_shown.digit[i].tip.x);
        if (!fretting) mark.shown=0;
        _marks[s]=mark;
        float strength=fmaxf(fretting ? pulse : 0,energy[s]);
        float wave=.085f*strength*sinf(phase*(_mode==BLStrum ? 42 : 1.35)+s);
        float r=.065f-.009f*s;
        float x=f>0 ? fret(f) : 0;
        V nut=xyz(0,stringY(s,0),.245);
        V stop=xyz(x,stringY(s,x),f>0 ? .12+r : .245);
        V mid=xyz(x+8,stringY(s,x+8)+wave,.245);
        span(_wires[s][0],post(s),nut,r);
        _wires[s][1].hidden=f<=0;
        if (f>0) span(_wires[s][1],nut,stop,r);
        span(_wires[s][2],stop,mid,r);
        span(_wires[s][3],mid,xyz(64.8,stringY(s,64.8),.55),r);
    }
    return result;
}

// The heard fret stays on the string while the hand shows the target.
- (void)heardFrets:(const int64_t *)heard {
    for (int s=0; s<6; s++) {
        int f=(int)heard[s];
        _marks[s].correcting=f>=0 && f<=7 && f!=_marks[s].fret;
        if (_marks[s].correcting) {
            float x=f>0 ? fret(f)-.85f : .52f;
            _marks[s].heard=xyz(x,stringY(s,x),.22f);
        }
    }
}

// How far a panel's edge leans to either side of its middle, in points.
- (float)lean { return 28*_root.bounds.size.height/780; }

// Slides the next chord's panel in or out. `split` is where its edge ends up, from 0 to 1, or 0 for no panel.
- (void)turnTo:(float)split {
    float to=split>0;
    CFTimeInterval now=CACurrentMediaTime();
    if (split>0) _split=split;
    if (to!=_inTo) { _inFrom=_in; _inTo=to; _turned=_shot.cm>0 ? now : 0; }
    float t=calm() ? 1 : fminf(1,(now-_turned)/.5), rest=1-t;
    _in=t<1 ? _inFrom+(_inTo-_inFrom)*(1-rest*rest*rest) : _inTo;
    float width=_root.bounds.size.width, out=1+([self lean]+8)/fmaxf(1,width);
    _edge=width*(out+_in*(_split-out));
    _scene.seen=_in>0 ? _edge+[self lean]+2 : 0;
}

// The next chord, held still. `now` and `by` are the frets and fingers of the chord before it. It's only drawn again when something about it changes.
- (void)showNext:(const int64_t *)frets fingers:(const uint8_t *)fingers after:(const int64_t *)now held:(const uint8_t *)by tint:(const uint8_t *)tint hand:(BOOL)hand hour:(float)hour {
    if (_in<=0) { if (_ahead) _ahead->_scene.view.hidden=YES; return; }
    if (!_ahead) _ahead=[[BLNeckView alloc] initIn:_root ahead:self];
    NSSize win=_root.bounds.size;
    // The panel shows the middle of a whole picture, with the hand halfway across it.
    float lean=[self lean], inside=win.width*_split*.5f, from=floorf(inside-lean-8);
    NSView *v=_ahead->_scene.view;
    NSRect at=NSMakeRect(_edge-inside+from,0,ceilf(win.width-inside-from)+1,win.height);
    if (!NSEqualRects(v.frame,at)) v.frame=at;
    v.hidden=NO;
    [_ahead showStill:frets fingers:fingers after:now held:by tint:tint hand:hand yaw:_yaw pitch:_pitch from:from
                panel:(simd_float4){inside,lean,8,0} hour:roundf(hour*400)/400];
}

- (void)showStill:(const int64_t *)frets fingers:(const uint8_t *)fingers after:(const int64_t *)now held:(const uint8_t *)by tint:(const uint8_t *)tint hand:(BOOL)hand
              yaw:(float)yaw pitch:(float)pitch from:(float)from panel:(simd_float4)panel hour:(float)hour {
    NSSize win=_root.bounds.size;
    BLStill want;
    memset(&want,0,sizeof want);
    for (int s=0;s<6;s++) {
        want.frets[s]=(int)frets[s]; want.fingers[s]=fingers[s]; want.tint[s]=tint[s];
        want.now[s]=(int)now[s]; want.by[s]=by[s];
    }
    want.hand=hand; want.yaw=yaw; want.pitch=pitch; want.hour=hour; want.edge=panel.x;
    want.w=win.width; want.h=win.height; want.scale=_root.window.backingScaleFactor;
    if (!memcmp(&want,&_drawn,sizeof want)) return;
    float none[6]={0};
    int64_t shapes[12]={0};
    uint8_t numbers[12]={0};
    memcpy(shapes,frets,6*sizeof *shapes);
    memcpy(numbers,fingers,6);
    // Beside the chord before it, so a finger that stays is in the same spot in both pictures.
    memcpy(shapes+6,now,6*sizeof *shapes);
    memcpy(numbers+6,by,6);
    _hasGrip=NO;        // a cut, not a move
    _lastPose=-1;
    [self chooseCamera:BLFrets full:YES reset:0];
    _moved=0; _yaw=yaw; _pitch=pitch;
    [self updatePose:-1 pulse:0 phase:0 stroke:-1 hand:hand frets:shapes fingers:numbers tint:tint energy:none];
    _scene.panel=panel;
    [self fit:frets fingers:fingers count:6];
    [self aim];
    BLLight light={.hour=hour,.hit=60,.muddy=60};
    if ([self drawFrom:from light:light]) _drawn=want;
}

- (BOOL)drawFrom:(float)from light:(BLLight)light {
    V names[6];
    float size=_mode==BLPegs ? .52f*_shot.cm : [self fretting] ? 12*fminf(1.1f,fmaxf(.66f,_shot.cm/52.2f)) : 0;
    for (int s=0;s<6;s++) names[s]=_mode==BLPegs ? post(s)+xyz(0,0,.4f) : xyz(-.82f,stringY(s,0),.24f);
    _scene.pegs=_mode!=BLAmp;
    return [_scene drawFrom:_camera cm:_shot.cm size:_root.bounds.size from:from light:light marks:_marks
                      names:names size:(_bare ? 0 : size) tint:_status energy:_energy];
}

- (void)showIn:(NSRect)slot light:(BLLight)light chalk:(simd_float4)chalk wipe:(float)wipe focus:(BOOL)focus covered:(BOOL)covered {
    if (!NSEqualRects(_scene.view.frame,_root.bounds)) _scene.view.frame=_root.bounds;
    if (!NSEqualRects(_scene.dust.frame,_root.bounds)) _scene.dust.frame=_root.bounds;
    _scene.chalk=chalk;
    _scene.wipe=wipe;
    // The last thing it drew would show for a moment longer than the board, so it is drawn empty before it is hidden.
    BOOL none=chalk.x<=0 && (light.paper<=.01f || !_scene.lean);
    _scene.dust.hidden=none && _emptied;
    _emptied=none;
    NSRect over=slot;
    if (!_root.isFlipped) over.origin.y=NSHeight(_root.bounds)-NSMaxY(slot);
    if (!NSEqualRects(self.frame,over)) self.frame=over;
    _slot=slot;
    [self aim];
    _bare=focus;
    _covered=covered;
    // The rehearsal spans both edges. Keep the actual hit area inside the controls.
    [self drawFrom:0 light:light];
}
@end

static BLNeckView *view;

void blunder_neck_close(void) {
    [view leave];
    view=nil;
}

// Where the hand presses each string of two shapes, in centimetres from the nut, and -1 where it doesn't. `wire`
// gets how far each fret is, starting with the nut.
int32_t blunder_neck_place(const int64_t *frets, size_t n, const uint8_t *fingers, size_t nf, float *at, size_t na, float *wire, size_t nw) {
    if (n!=12 || nf!=12 || na!=12) return -1;
    float back[2][4];
    placeFingers(frets,fingers,back);
    for (int i=0;i<12;i++) at[i]=frets[i]>0 && fingers[i]>0 ? fret((int)frets[i])-back[i/6][fingers[i]-1] : -1;
    for (size_t i=0;i<nw;i++) wire[i]=fret((int)i);
    return 0;
}

int32_t blunder_neck_calm(void) { return calm(); }

// Whether the picture of that corner is loaded.
int32_t blunder_neck_ready(int32_t corner) { return !view || corner==AT_BOARD || [view has:corner]; }

int32_t blunder_neck_show(uint64_t host, const float *frame, size_t n, const float *light, size_t nl, const float *chalk, size_t nc,
                          const int64_t *shapes, size_t count, int32_t mode, int32_t corner, float near,
                          const uint8_t *fingers, size_t nf, const uint8_t *tint, size_t nt,
                          const float *energy, size_t ne, float pose, float pulse,
                          float phase, int32_t stroke, int32_t hand, int32_t full, int32_t focus, int32_t covered, uint64_t reset, float split, const int64_t *heard, size_t nh) {
    @autoreleasepool {
        NSWindow *window=(__bridge NSWindow *)blood_mac_nswindow(host);
        NSView *root=window.contentView;
        if (!root || nh!=6 || n!=4 || nl!=sizeof(BLLight)/sizeof(float) || (nc!=4 && nc!=5) || count!=12 || nf!=12 || nt!=12 || ne!=6) return -1;
        if (view.superview!=root) {
            blunder_neck_close();
            view=[[BLNeckView alloc] initIn:root ahead:nil];
        }
        [view walkTo:corner near:near];          // first: across a cut the guitar is just put there
        [view chooseCamera:mode full:full reset:reset];
        int picked=[view updatePose:pose pulse:pulse phase:phase stroke:stroke hand:hand frets:shapes
                            fingers:fingers tint:tint energy:energy];
        [view heardFrets:heard];
        const BLLight *now=(const BLLight *)light;
        [view turnTo:split];
        [view fit:shapes fingers:fingers count:split>0 ? 12 : 6];
        float wipe=nc>=5 ? chalk[4] : 1.0f;
        [view showIn:NSMakeRect(frame[0],frame[1],frame[2],frame[3]) light:*now chalk:(simd_float4){chalk[0],chalk[1],chalk[2],chalk[3]} wipe:wipe focus:focus covered:covered];
        [view showNext:shapes+6 fingers:fingers+6 after:shapes held:fingers tint:tint+6 hand:hand hour:now->hour];
        return picked;
    }
}
