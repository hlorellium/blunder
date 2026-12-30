// The shared guitar for Blunder: its model, the hand on it, and where we look from. Coordinates are
// centimetres, with the nut at x=0, treble strings at +y and the fingerboard face at z=0.
// scene.h turns it into the picture behind every screen.
#import <AppKit/AppKit.h>
#import <SceneKit/SceneKit.h>
#import <QuartzCore/QuartzCore.h>
#import <simd/simd.h>

extern void *blood_mac_nswindow(uint64_t host);

#import "instrument_layout.h"

#import "model_kit.h"

// Whether the player asked the Mac for less motion.
static BOOL calm(void) { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }

#include "scene.h"

// Everything a still picture depends on.
typedef struct { int frets[6], now[6]; uint8_t fingers[6], by[6], tint[6]; int hand; float yaw, pitch, hour, edge, w, h, scale; } BLStill;

// Lies over the guitar without drawing anything, to pluck strings and turn the neck. What is where is worked out in neck_view.h.
@interface BLNeckView : NSView {
@public
    BLNeck _n;
    SCNScene *_stage;
    SCNNode *_guitar, *_ukulele;
    BLArm *_arm;
    SCNNode *_camera, *_wires[6][4], *_pick;
    BLScene *_scene;
    int _picked;
    BOOL _dragged, _bare;
    NSPoint _down, _previous;
    __weak NSView *_root;
    BLNeckView *_ahead;
    BOOL _covered;      // a slip of paper lies on the guitar
    BOOL _emptied;      // nothing lay over the words in the last frame either
    BOOL _lastShowHand;
    BLStill _drawn;
}
@end

@implementation BLNeckView

- (instancetype)initIn:(NSView *)root ahead:(BLNeckView *)now {
    self=[super initWithFrame:NSZeroRect];
    if (!self) return nil;
    _root=root;
    neckBorn(&_n,now!=nil);
    _picked=-1;
    _stage=[SCNScene scene];
    SCNNode *world=_stage.rootNode;
    _camera=[SCNNode node];
    _camera.camera=[SCNCamera camera];
    _guitar=buildInstrument(world,_n.layout);
    _pick=profile(world,pickOutline(),1.05,.13,.04,pigment(Pick));
    _pick.simdScale=xyz(.86f,.86f,.86f);
    for (int s=0; s<6; s++) for (int i=0; i<4; i++)
        _wires[s][i]=rod(world,xyz(0,0,0),xyz(1,0,0),.04,pigment(String+s));
    _scene=[[BLScene alloc] initWithGuitar:_stage like:now ? now->_scene : nil];
    _scene->cacheGeometry=YES;
    _scene->sceneDirty=_scene->armDirty=YES;
    _arm=[[BLArm alloc] initIn:_scene.handScene.rootNode];
    if (now) {
        _scene->stage.still=YES;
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

- (void)useLayout:(const BLLayout *)layout {
    if (_n.layout==layout) return;
    useLayout(&_n,layout);
    if (!_ukulele) _ukulele=buildInstrument(_stage.rootNode,&concert);
    _ukulele.hidden=layout!=&concert;
    _guitar.hidden=layout!=&guitar;
    _scene->sceneDirty=_scene->armDirty=YES;
}

// This view lies over the words. It takes only the clicks meant for the guitar, so the buttons get theirs: its box also
// reaches under the last words on the board and the notes in the corner.
- (NSView *)hitTest:(NSPoint)p {
    if (_covered) return nil;
    NSPoint at=[_scene.view convertPoint:p fromView:self.superview];
    return pressed(&_n,at.x,at.y)<0 ? nil : [super hitTest:p];
}

- (void)mouseDown:(NSEvent *)event {
    _previous=_down=event.locationInWindow;
    _dragged=NO;
}

- (void)mouseDragged:(NSEvent *)event {
    if (!fretting(&_n)) return;
    NSPoint pos=event.locationInWindow;
    if (!_dragged && hypot(pos.x-_down.x,pos.y-_down.y)<3) return;
    _dragged=YES;
    turnNeck(&_n,pos.x-_previous.x,pos.y-_previous.y);
    _previous=pos;
}

- (void)mouseUp:(NSEvent *)event {
    if (_dragged) return;
    NSPoint at=[_scene.view convertPoint:event.locationInWindow fromView:nil];
    int s=stringAt(&_n,at.x,at.y);
    if (s>=0) _picked=s;
}

// Puts what neck_view.h worked out into the scene.
- (void)place:(BOOL)changed {
    [_arm show:_n.showHand concert:_n.layout==&concert];
    if (_n.handMoved) [_arm pose:&_n.motion.shown.bones];
    if (_n.handMoved || _lastShowHand!=_n.showHand) { _lastShowHand=_n.showHand; _scene->armDirty=YES; }
    if (_pick.hidden!=_n.pickHidden) _scene->sceneDirty=YES;
    _pick.hidden=_n.pickHidden;
    if (!changed) return;
    _scene->sceneDirty=YES;
    if (!_n.pickHidden) {
        _pick.geometry.firstMaterial=pigment(_n.pickRests ? RestingPick : Pick);
        _pick.simdPosition=_n.pickAt;
        _pick.simdEulerAngles=_n.pickTurn;
    }
    for (int s=0;s<6;s++) for (int i=0;i<4;i++) {
        if (s<_n.layout->strings) span(_wires[s][i],_n.wire[s][i]);
        else _wires[s][i].hidden=YES;
    }
}

- (void)look {
    _camera.camera.fieldOfView=_n.eye.tall*180/M_PI;
    _camera.simdPosition=_n.eye.at;
    _camera.simdOrientation=_n.eye.turn;
    _scene->stage.moving=_n.moving;
    _scene.alone=_n.alone;
    _scene.seen=_n.seen;
}

// The next chord, held still. `now` and `by` are the frets and fingers of the chord before it. It's only drawn again when something about it changes.
- (void)showNext:(const int64_t *)frets fingers:(const uint8_t *)fingers after:(const int64_t *)now held:(const uint8_t *)by tint:(const uint8_t *)tint hand:(BOOL)hand hour:(float)hour {
    if (_n.in<=0) { if (_ahead) _ahead->_scene.view.hidden=YES; return; }
    if (!_ahead) _ahead=[[BLNeckView alloc] initIn:_root ahead:self];
    [_ahead useLayout:_n.layout];
    NSSize win=_root.bounds.size;
    // The panel shows the middle of a whole picture, with the hand halfway across it.
    float lean=panelLean(&_n), inside=win.width*_n.split*.5f, from=floorf(inside-lean-8);
    NSView *v=_ahead->_scene.view;
    NSRect at=NSMakeRect(_n.edge-inside+from,0,ceilf(win.width-inside-from)+1,win.height);
    if (!NSEqualRects(v.frame,at)) v.frame=at;
    v.hidden=NO;
    [_ahead showStill:frets fingers:fingers after:now held:by tint:tint hand:hand yaw:_n.yaw pitch:_n.pitch from:from
                panel:(simd_float4){inside,lean,8,0} hour:roundf(hour*400)/400];
}

- (void)showStill:(const int64_t *)frets fingers:(const uint8_t *)fingers after:(const int64_t *)now held:(const uint8_t *)by tint:(const uint8_t *)tint hand:(BOOL)hand
              yaw:(float)yaw pitch:(float)pitch from:(float)from panel:(simd_float4)panel hour:(float)hour {
    NSSize win=_root.bounds.size;
    BLStill want;
    memset(&want,0,sizeof want);
    for (int s=0;s<_n.layout->strings;s++) {
        want.frets[s]=(int)frets[s]; want.fingers[s]=fingers[s]; want.tint[s]=tint[s];
        want.now[s]=(int)now[s]; want.by[s]=by[s];
    }
    want.hand=hand; want.yaw=yaw; want.pitch=pitch; want.hour=hour; want.edge=panel.x;
    want.w=win.width; want.h=win.height; want.scale=_root.window.backingScaleFactor;
    if (!memcmp(&want,&_drawn,sizeof want)) return;
    _n.win=(BLSize){win.width,win.height};
    loadHand();
    holdStill(&_n,frets,fingers,now,by,tint,hand,yaw,pitch,calm(),CACurrentMediaTime());
    [self place:YES];
    _scene->stage.panel=panel;
    BLLight light={.hour=hour,.hit=60,.muddy=60};
    if ([self drawFrom:from light:light]) _drawn=want;
}

- (BOOL)drawFrom:(float)from light:(BLLight)light {
    [self look];
    V names[6];
    for (int s=0;s<_n.layout->strings;s++) names[s]=nameAt(&_n,s);
    _scene->stage.strings=_n.layout->strings;
    _scene->stage.pegs=_n.mode!=BLAmp;
    _scene->stage.hasHand=_n.showHand;
    return [_scene drawFrom:_camera eye:_n.eye cm:_n.shot.cm size:_root.bounds.size from:from light:light marks:_n.marks
                      names:names size:(_bare ? 0 : nameSize(&_n)) tint:_n.status energy:_n.energy];
}

- (void)showIn:(NSRect)slot light:(BLLight)light focus:(BOOL)focus covered:(BOOL)covered {
    if (!NSEqualRects(_scene.view.frame,_root.bounds)) _scene.view.frame=_root.bounds;
    if (!NSEqualRects(_scene.dust.frame,_root.bounds)) _scene.dust.frame=_root.bounds;
    // The last thing it drew would show for a moment longer than the board, so it is drawn empty before it is hidden.
    BOOL none=_scene->stage.chalk.x<=0 && (light.paper<=.01f || !_scene->stage.lean);
    _scene.dust.hidden=none && _emptied;
    _emptied=none;
    NSRect over=slot;
    if (!_root.isFlipped) over.origin.y=NSHeight(_root.bounds)-NSMaxY(slot);
    if (!NSEqualRects(self.frame,over)) self.frame=over;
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
int32_t blunder_neck_place(int32_t strings, const int64_t *frets, size_t n, const uint8_t *fingers, size_t nf, float *at, size_t na, float *wire, size_t nw) {
    if ((strings!=4 && strings!=6) || n!=12 || nf!=12 || na!=12) return -1;
    float back[2][4];
    const BLLayout *l=strings==4 ? &concert : &guitar;
    placeFingers(l,frets,fingers,back);
    for (int i=0;i<12;i++) at[i]=frets[i]>0 && fingers[i]>0 ? fret(l,(int)frets[i])-back[i/6][fingers[i]-1] : -1;
    for (size_t i=0;i<nw;i++) wire[i]=fret(l,(int)i);
    return 0;
}

int32_t blunder_neck_calm(void) { return calm(); }

// Whether the picture of that corner is loaded.
int32_t blunder_neck_ready(int32_t corner) { return !view || corner==AT_BOARD || [view->_scene has:corner]; }

int32_t blunder_neck_show(uint64_t host, const float *frame, size_t n, const float *light, size_t nl, const float *chalk, size_t nc,
                          const int64_t *shapes, size_t count, int32_t mode, int32_t strings, int32_t corner, float near,
                          const uint8_t *fingers, size_t nf, const uint8_t *tint, size_t nt,
                          const float *energy, size_t ne, float pose, float pulse,
                          float phase, int32_t stroke, int32_t hand, int32_t full, int32_t focus, int32_t covered, uint64_t reset, float split, const int64_t *heard, size_t nh) {
    @autoreleasepool {
        NSWindow *window=(__bridge NSWindow *)blood_mac_nswindow(host);
        NSView *root=window.contentView;
        if (!root || (strings!=4 && strings!=6) || nh!=6 || n!=4 || nl!=sizeof(BLLight)/sizeof(float) || nc!=7 || count!=12 || nf!=12 || nt!=12 || ne!=6) return -1;
        if (view.superview!=root) {
            blunder_neck_close();
            view=[[BLNeckView alloc] initIn:root ahead:nil];
        }
        BLNeck *n_=&view->_n; BLStage *stage=&view->_scene->stage;
        double time=CACurrentMediaTime(); BOOL quiet=calm(); NSSize win=root.bounds.size;
        n_->win=(BLSize){win.width,win.height};
        for (int i=0;i<4;i++) n_->slot[i]=frame[i];
        loadHand();
        // First: across a cut the guitar is just put there.
        view->_scene.corner=MAX(0,MIN(STATION_COUNT-1,corner));
        walkTo(stage,corner,near,quiet);
        n_->walking=near>0 && near<1;
        [view useLayout:strings==4 ? &concert : &guitar];
        [view->_scene hangUkulele:strings==6];
        chooseCamera(n_,mode,full,reset,time);
        int picked=view->_picked;
        view->_picked=-1;
        [view place:updatePose(n_,pose,pulse,phase,stroke,hand,shapes,fingers,tint,energy,quiet,time)];
        heardFrets(n_,heard);
        turnTo(n_,split,quiet,time);
        fitFrets(n_,shapes,fingers,split>0 ? 12 : 6);
        stage->chalk=(simd_float4){chalk[0],chalk[1],chalk[2],chalk[3]};
        stage->wipe=chalk[4]; stage->open=chalk[5]>0; stage->pointed=(int)chalk[6];
        aim(n_,quiet,time);
        const BLLight *now=(const BLLight *)light;
        [view showIn:NSMakeRect(frame[0],frame[1],frame[2],frame[3]) light:*now focus:focus covered:covered];
        [view showNext:shapes+6 fingers:fingers+6 after:shapes held:fingers tint:tint+6 hand:hand hour:now->hour];
        return picked;
    }
}
