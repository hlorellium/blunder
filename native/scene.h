// The picture behind every screen: a music room (room/room.c) with the guitar and the hand in it.
// SceneKit writes down which surface is where; scene.metal draws and lights it for the hour.
#import <Metal/Metal.h>
#import <MetalPerformanceShaders/MetalPerformanceShaders.h>
#include "../room/stations.h"

// What the app tells the picture. Same order as `Light` in neck.blood.
typedef struct {
    float hour;            // 0 late morning, 1/3 after school, 2/3 low sun, 1 night
    float hit, muddy;      // seconds since a clean change and since a muddy strum
    float paper;           // how much of the light lies on the paper
} BLLight;

typedef struct { V at, heard; int fret, finger, tint; float shown; BOOL correcting; } BLMark;

typedef struct {
    simd_float2 res, pt;
    float time, calm, cm, size;     // cm: points to a centimetre, size: radius of a string's name
    BLLight light;
    float fresh, elapsed;           // the trail starts over, seconds since the last frame
    simd_float4 mark[6];            // x, y, how visible, tint
    simd_float4 shape[6];           // fret, finger, ringing, correcting
    simd_float4 name[6];            // string name x, y and heard position x, y
    simd_float2 view, from;         // which part of the whole picture is drawn, in points
    simd_float4 panel;              // a panel's slanted left edge: x halfway down, lean, gutter. No gutter: no panel
    simd_float4 chalk;              // how far down the board is written on, then where the big letters are: top, bottom, right
    simd_float4 eye[6];             // where we look from now, from the board, and from the corner: x y z lens, yaw pitch roll shift
    simd_float4 face[4];            // the flat thing in the corner: its middle and half its width, then right, up and away. Half its height is in face[1].w
    float lean, pegs;               // how much of the corner shows, and whether a tuning peg takes the colour of its string
    float wipe;                     // 0..1 progress of the board erase-and-write transition
    float focus;                    // how far the eye has settled on the chalkboard, to read it
    float settle;                   // how much smaller the corner still is than at rest
    int strings, inspection;
    simd_float4 lit;
    simd_float2 press;
    simd_float4 guitar;
    simd_float4 palette[32];
} BLFrame;

// The room's picture is this high in a window: it always fills it, and hangs from the top left.
static inline float roomHeight(NSSize win) { return MAX(win.width/1.5,win.height); }
// How far the guitar in front of the room moves to the left in a narrow window, to stay in sight. station.blood has the same.
static inline float guitarAside(NSSize win) { return MAX(0,roomHeight(win)*1.248f-win.width*.88f); }

@interface BLSceneView : NSView
@end
@implementation BLSceneView
- (CALayer *)makeBackingLayer { return [CAMetalLayer layer]; }
- (NSView *)hitTest:(NSPoint)p { return nil; }
- (BOOL)isFlipped { return YES; }
@end

static NSURL *asset(NSString *name, NSString *kind) {
    NSURL *u=[NSBundle.mainBundle URLForResource:name withExtension:kind];
    return u ?: [NSURL fileURLWithPath:[NSString stringWithFormat:@"native/%@.%@",name,kind]];
}

@interface BLScene : NSObject {
    id<MTLDevice> _dev;
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _paint, _bright, _finish, _age, _dusting, _lighting;
    NSData *_walls[2];         // the patch of the wall where an instrument hangs: the guitar, and the ukulele
    int _hangs;
    id<MTLTexture> _surface[2], _depth[2], _trail[2], _picture, _small, _blur, _marks, _board, _there, _things;
    MPSImageGaussianBlur *_gauss;
    float _focus;
    BOOL _open; int _pointed; float _shown, _lit[8];
    BOOL _came;      // loading the corner's picture is over
    SCNRenderer *_scn[2];      // guitar, hand
    SCNNode *_cams[2];
    CFTimeInterval _born, _drawn;
    int _w, _h, _flip;
    BOOL _stale;
    BLLight _resting;          // the light of the last picture of a corner where nothing moves
    BOOL _rests;
}
// While the camera moves, the hand leaves no shapes behind.
@property BOOL moving;
// Nothing in the picture moves by itself.
@property BOOL still;
// Points from the left edge that can be seen; the rest lies under another panel. 0: all of it.
@property float seen;
@property simd_float4 panel;
@property simd_float4 chalk;
@property float wipe;
// What can be pressed in the room: whether it shows, then what is pointed at, in the order of `Thing` in home_view.blood.
- (void)showThings:(BOOL)shown at:(int)pointed;
// The corner of the room we go to or come from, how much of it shows, and how much of the step towards it is taken.
@property (nonatomic) int corner;
// The instrument on the wall is the one the player isn't holding.
- (void)hangUkulele:(BOOL)ukulele;
@property float lean, step, settle;
// The tuning pegs show how their strings did.
@property BOOL pegs;
@property int strings, inspection;
#ifdef BL_MODEL_STUDIO
@property (copy) NSString *capture;
#endif
// The guitar is out of the picture.
@property BOOL alone;
@property (readonly) BLSceneView *view;
// Goes over the words, and roughens the ones on the board. Hidden when there is no writing.
@property (readonly) BLSceneView *dust;
// The hand has a scene to itself: a second camera on the guitar's scene often draws nothing.
@property (readonly) SCNScene *handScene;
@end

@implementation BLScene

// A second picture shares the shaders and the room with the first.
- (instancetype)initWithGuitar:(SCNScene *)guitar like:(BLScene *)first {
    self=[super init];
    _dev=MTLCreateSystemDefaultDevice();
    _queue=[_dev newCommandQueue];
    _view=[[BLSceneView alloc] initWithFrame:NSZeroRect];
    _view.wantsLayer=YES;
    CAMetalLayer *layer=(CAMetalLayer *)_view.layer;
    layer.device=_dev;
#ifdef BL_MODEL_STUDIO
    layer.framebufferOnly=NO;
#endif
    layer.backgroundColor=[NSColor colorWithSRGBRed:.06 green:.09 blue:.19 alpha:1].CGColor;
    layer.pixelFormat=MTLPixelFormatBGRA8Unorm;
    layer.allowsNextDrawableTimeout=YES;
    CGColorSpaceRef space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    layer.colorspace=space;
    CGColorSpaceRelease(space);
    _handScene=[SCNScene scene];
    for (int i=0;i<2;i++) {
        SCNScene *own=i ? _handScene : guitar;
        _cams[i]=[SCNNode node];
        _cams[i].camera=[SCNCamera camera];
        _cams[i].camera.zNear=1;
        _cams[i].camera.zFar=350;
        [own.rootNode addChildNode:_cams[i]];
        _scn[i]=[SCNRenderer rendererWithDevice:_dev options:nil];
        _scn[i].scene=own;
        _scn[i].usesReverseZ=NO;
        _scn[i].autoenablesDefaultLighting=NO;
        _scn[i].pointOfView=_cams[i];
    }
    _gauss=[[MPSImageGaussianBlur alloc] initWithDevice:_dev sigma:9];
    _gauss.edgeMode=MPSImageEdgeModeClamp;
    _born=CACurrentMediaTime();
    _wipe=1.0f;
    if (first) {
        layer.opaque=NO;
        layer.backgroundColor=nil;
        _board=first->_board; _things=first->_things; _marks=first->_marks;
        _paint=first->_paint; _age=first->_age; _bright=first->_bright; _finish=first->_finish;
        return self;
    }
    _board=[self picture:stations[AT_BOARD].name];
    _things=[self picture:"things"];
    [self loadMarks];
    NSError *e=nil;
    NSString *src=[NSString stringWithContentsOfURL:asset(@"scene",@"metal") encoding:NSUTF8StringEncoding error:&e];
    id<MTLLibrary> lib=src ? [_dev newLibraryWithSource:src options:nil error:&e] : nil;
    if (!lib) { NSLog(@"scene: %@",e); return self; }
    _paint=[self pipe:@"paint" format:MTLPixelFormatRGBA16Float from:lib];
    _age=[self pipe:@"age" format:MTLPixelFormatR16Float from:lib];
    _bright=[self pipe:@"bright" format:MTLPixelFormatRGBA16Float from:lib];
    _finish=[self pipe:@"finish" format:MTLPixelFormatBGRA8Unorm from:lib];
    _lighting=[self pipe:@"light" format:MTLPixelFormatBGRA8Unorm from:lib];
    _dusting=[self pipe:@"chalk" format:MTLPixelFormatBGRA8Unorm from:lib];
    _dust=[[BLSceneView alloc] initWithFrame:NSZeroRect];
    _dust.wantsLayer=YES;
    _dust.hidden=YES;
    CAMetalLayer *over=(CAMetalLayer *)_dust.layer;
    over.device=_dev; over.pixelFormat=MTLPixelFormatBGRA8Unorm; over.opaque=NO; over.backgroundColor=nil;
    over.allowsNextDrawableTimeout=YES; over.colorspace=layer.colorspace;
    return self;
}

// A picture takes 50 MB, so only the board's and one corner's are kept, however many there are. The other one comes
// within the first frames of the step. Until then there is no cut.
- (void)setCorner:(int)corner {
    if (corner==_corner) return;
    _corner=corner; _there=nil; _came=NO;
    if (corner==AT_BOARD) return;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE,0),^{ @autoreleasepool {
        id<MTLTexture> made=[self picture:stations[corner].name];
        dispatch_async(dispatch_get_main_queue(),^{ if (self->_corner==corner) { self->_there=made; self->_came=YES; } });
    } });
}

- (BOOL)has:(int)corner { return _corner==corner && _came; }

- (id<MTLRenderPipelineState>)pipe:(NSString *)fn format:(MTLPixelFormat)f from:(id<MTLLibrary>)lib {
    MTLRenderPipelineDescriptor *d=[MTLRenderPipelineDescriptor new];
    d.vertexFunction=[lib newFunctionWithName:@"cover"];
    d.fragmentFunction=[lib newFunctionWithName:fn];
    d.colorAttachments[0].pixelFormat=f;
    NSError *e=nil;
    id<MTLRenderPipelineState> p=[_dev newRenderPipelineStateWithDescriptor:d error:&e];
    if (!p) NSLog(@"scene: %@",e);
    return p;
}

- (id<MTLTexture>)texture:(MTLPixelFormat)f w:(int)w h:(int)h {
    MTLTextureDescriptor *d=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:MAX(1,w) height:MAX(1,h) mipmapped:NO];
    d.usage=MTLTextureUsageRenderTarget|MTLTextureUsageShaderRead;
    if (f==MTLPixelFormatRGBA16Float) d.usage|=MTLTextureUsageShaderWrite;
    d.storageMode=MTLStorageModePrivate;
    return [_dev newTextureWithDescriptor:d];
}

- (void)showThings:(BOOL)shown at:(int)pointed { _open=shown; _pointed=pointed; }

// Only a patch of the board's picture changes, in each of its four layers, so there is no second picture of 50 MB.
- (void)hangUkulele:(BOOL)ukulele {
    if (!_board || _hangs==ukulele) return;
    const int *at=wallPatch;
    size_t row=at[2]*4, layer=_board.height/4;
    if (!_walls[1]) {
        size_t w=0, h=0;
        NSData *patch=[self pixels:"wall" w:&w h:&h];
        if (!patch || w!=at[2] || h!=at[3]*4 || _board.width!=2160) return;
        NSMutableData *was=[NSMutableData dataWithLength:row*at[3]*4];
        for (int i=0;i<4;i++) [_board getBytes:(char *)was.mutableBytes+i*row*at[3] bytesPerRow:row fromRegion:MTLRegionMake2D(at[0],i*layer+at[1],at[2],at[3]) mipmapLevel:0];
        _walls[0]=was; _walls[1]=patch;
    }
    _hangs=ukulele;
    for (int i=0;i<4;i++) [_board replaceRegion:MTLRegionMake2D(at[0],i*layer+at[1],at[2],at[3]) mipmapLevel:0 withBytes:(const char *)_walls[_hangs].bytes+i*row*at[3] bytesPerRow:row];
}

// Four layers, one above the other. room/room.c says what is in them.
- (id<MTLTexture>)picture:(const char *)name {
    size_t w=0, h=0;
    NSData *rgba=[self pixels:name w:&w h:&h];
    if (!rgba) return nil;
    id<MTLTexture> made=[_dev newTextureWithDescriptor:[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:w height:h mipmapped:NO]];
    [made replaceRegion:MTLRegionMake2D(0,0,w,h) mipmapLevel:0 withBytes:rgba.bytes bytesPerRow:4*w];
    return made;
}

- (NSData *)pixels:(const char *)name w:(size_t *)wide h:(size_t *)high {
    CGImageSourceRef file=CGImageSourceCreateWithURL((__bridge CFURLRef)asset(@(name),@"png"),NULL);
    CGImageRef im=file ? CGImageSourceCreateImageAtIndex(file,0,NULL) : NULL;
    if (file) CFRelease(file);
    if (!im) { NSLog(@"scene: %s.png is missing",name); return nil; }
    size_t w=CGImageGetWidth(im), h=CGImageGetHeight(im);
    NSMutableData *rgba=[NSMutableData dataWithLength:w*h*4];
    CGColorSpaceRef space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx=CGBitmapContextCreate(rgba.mutableBytes,w,h,8,4*w,space,(CGBitmapInfo)kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    CGContextDrawImage(ctx,CGRectMake(0,0,w,h),im);
    CGContextRelease(ctx);
    CGImageRelease(im);
    *wide=w; *high=h;
    return rgba;
}

// Finger numbers, string names, muted and open marks, thirteen cells in a row.
- (void)loadMarks {
    NSArray *all=@[@"1",@"2",@"3",@"4",@"E",@"A",@"D",@"G",@"B",@"e",@"×",@"○",@"C"];
    const int side=160, w=side*(int)all.count;
    NSMutableData *data=[NSMutableData dataWithLength:w*side];
    CGColorSpaceRef gray=CGColorSpaceCreateDeviceGray();
    CGContextRef ctx=CGBitmapContextCreate(data.mutableBytes,w,side,8,w,gray,(CGBitmapInfo)kCGImageAlphaNone);
    CGColorSpaceRelease(gray);
    NSGraphicsContext *was=NSGraphicsContext.currentContext;
    NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO];
    NSFont *face=[NSFont fontWithName:@"AvenirNext-Heavy" size:132] ?: [NSFont boldSystemFontOfSize:132];
    NSDictionary *at=@{NSFontAttributeName:face,NSForegroundColorAttributeName:NSColor.whiteColor};
    for (int i=0;i<all.count;i++) {
        NSRect ink=[all[i] boundingRectWithSize:NSMakeSize(1e4,1e4) options:NSStringDrawingUsesDeviceMetrics attributes:at];
        [all[i] drawWithRect:NSMakeRect(i*side+(side-ink.size.width)/2-ink.origin.x,(side-ink.size.height)/2-ink.origin.y,0,0) options:0 attributes:at];
    }
    NSGraphicsContext.currentContext=was;
    CGContextRelease(ctx);
    _marks=[_dev newTextureWithDescriptor:[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm width:w height:side mipmapped:NO]];
    [_marks replaceRegion:MTLRegionMake2D(0,0,w,side) mipmapLevel:0 withBytes:data.bytes bytesPerRow:w];
}

- (void)resize:(CGFloat)scale {
    CAMetalLayer *layer=(CAMetalLayer *)_view.layer;
    layer.contentsScale=scale;
    layer.drawableSize=CGSizeMake(_w,_h);
    for (int i=0;i<2;i++) {
        _surface[i]=[self texture:MTLPixelFormatRGBA16Float w:_w h:_h];
        _depth[i]=[self texture:MTLPixelFormatDepth32Float w:_w h:_h];
        _trail[i]=[self texture:MTLPixelFormatR16Float w:_w/2 h:_h/2];
    }
    _picture=[self texture:MTLPixelFormatRGBA16Float w:_w h:_h];
    _small=[self texture:MTLPixelFormatRGBA16Float w:_w/4 h:_h/4];
    _blur=[self texture:MTLPixelFormatRGBA16Float w:_w/4 h:_h/4];
    _stale=YES;
}

- (void)pass:(id<MTLRenderPipelineState>)pipe to:(id<MTLTexture>)out in:(id<MTLCommandBuffer>)cmd
         with:(BLFrame *)u textures:(NSArray<id<MTLTexture>> *)tex {
    MTLRenderPassDescriptor *d=[MTLRenderPassDescriptor renderPassDescriptor];
    d.colorAttachments[0].texture=out;
    d.colorAttachments[0].loadAction=MTLLoadActionDontCare;
    d.colorAttachments[0].storeAction=MTLStoreActionStore;
    id<MTLRenderCommandEncoder> e=[cmd renderCommandEncoderWithDescriptor:d];
    [e setRenderPipelineState:pipe];
    [e setFragmentBytes:u length:sizeof(*u) atIndex:0];
    if (_seen>0) {
        float share=fminf(1,_seen/u->pt.x);
        [e setScissorRect:(MTLScissorRect){0,0,MAX(1,(NSUInteger)ceilf(share*out.width)),out.height}];
    }
    for (NSUInteger i=0;i<tex.count;i++) [e setFragmentTexture:tex[i] atIndex:i];
    [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [e endEncoding];
}

// Draws the part of a `pt`-sized picture that starts `from` points in and fills the view. Says whether it could.
- (BOOL)drawFrom:(SCNNode *)camera cm:(float)cm size:(NSSize)pt from:(float)from light:(BLLight)light
           marks:(const BLMark *)marks names:(const V *)names size:(float)size
            tint:(const uint8_t *)tint energy:(const float *)energy {
    NSWindow *window=_view.window;
    // A hidden window hands out no drawables, and waiting for one would hold up the listening.
    if (!_finish || !_paint || !_age || !_bright || !_board || !(window.occlusionState & NSWindowOcclusionStateVisible)) return NO;
    NSSize part=_view.bounds.size;
    // On a very large screen the picture is drawn a little coarser and stretched, to keep up. The words stay sharp.
    CGFloat scale=MIN(window.backingScaleFactor,sqrt(8.3e6/MAX(1,part.width*part.height)));
    int w=part.width*scale, h=part.height*scale;
    if (w<8 || h<8) return NO;
    if (w!=_w || h!=_h) { _w=w; _h=h; [self resize:scale]; }
    id<MTLTexture> corner=_there ?: _board;
    float lean=_there ? _lean : 0;
    // Nothing moves in a corner without the guitar, so its picture is drawn once for each light.
    BOOL rests=lean>=1 && _settle<=0 && _alone && !_stale && light.hit>1 && light.muddy>1;
    if (rests && _rests && fabsf(light.hour-_resting.hour)<1e-3f && fabsf(light.paper-_resting.paper)<4e-3f) return YES;
    _rests=rests; _resting=light;
    CAMetalLayer *layer=(CAMetalLayer *)_view.layer;
    id<CAMetalDrawable> to=[layer nextDrawable];
    if (!to) return NO;

    CFTimeInterval now=CACurrentMediaTime();
    // There is writing on the board: the eye settles on it, and lets go when there is none.
    float settle=_still || _drawn<=0 || calm() ? 1 : MIN(.1,now-_drawn)/.3f;
    _focus=_chalk.x>0 ? fminf(1,_focus+settle) : fmaxf(0,_focus-settle);
    BLFrame u={.res={w,h},.pt={pt.width,pt.height},.time=_still ? 12 : now-_born,.calm=calm(),.cm=cm,.size=size,.light=light,
               .fresh=_stale || _moving || _still,.elapsed=_drawn>0 ? MIN(.1,now-_drawn) : 0,
               .view={part.width,part.height},.from={from,0},.panel=_panel,.chalk=_chalk,.lean=lean,.pegs=_pegs,.strings=_strings,
               .settle=_there ? _settle : 0,
               .wipe=_still ? 1 : _wipe,.focus=_focus*_focus*(3-2*_focus)};
    u.inspection=_inspection;
    float quick=_still || _drawn<=0 || calm() ? 1 : MIN(.1,now-_drawn)/.13f;
    _shown=_open ? fminf(1,_shown+quick*.5f) : fmaxf(0,_shown-quick);
    // Skills (9) is the neck and the body together.
    for (int i=0;i<8;i++) _lit[i]=_open && (_pointed==i+1 || (_pointed==9 && (i==5 || i==6))) ? fminf(1,_lit[i]+quick) : fmaxf(0,_lit[i]-quick);
    u.lit=(simd_float4){_lit[0],_lit[1],_lit[2],_lit[3]}; u.press=(simd_float2){_things ? _shown : 0,_lit[7]}; u.guitar=(simd_float4){_lit[4],_lit[5],_lit[6],guitarAside(pt)/roomHeight(pt)};
    memcpy(u.palette,surfacePalette[_strings==4],sizeof u.palette);
    Station from_=stations[AT_BOARD], to_=stations[_corner], all[3]={step_towards(&from_,&to_,_there ? _step : 0),from_,to_};
    float right[3], up[3], away[3]; axes(&to_,right,up,away);
    u.face[0]=(simd_float4){to_.at[0],to_.at[1],to_.at[2],to_.half[0]};
    u.face[1]=(simd_float4){right[0],right[1],right[2],to_.half[1]};
    u.face[2]=(simd_float4){up[0],up[1],up[2],0};
    u.face[3]=(simd_float4){away[0],away[1],away[2],0};
    for (int i=0;i<3;i++) {
        u.eye[2*i]=(simd_float4){all[i].x,all[i].y,all[i].z,all[i].lens};
        u.eye[2*i+1]=(simd_float4){all[i].yaw,all[i].pitch,all[i].roll,all[i].shift};
    }
    _stale=NO; _drawn=now;
    simd_float4x4 eye=simd_inverse(camera.simdTransform);
    float zoom=pt.height*.5f/tanf(camera.camera.fieldOfView*M_PI/360);
    simd_float2 (^seen)(V)=^(V at) {
        simd_float4 c=simd_mul(eye,simd_make_float4(at,1));
        return (simd_float2){pt.width*.5f-c.x/c.z*zoom,pt.height*.5f+c.y/c.z*zoom};
    };
    for (int s=0;s<_strings;s++) {
        simd_float2 a=seen(marks[s].at), b=seen(names[s]);
        u.mark[s]=(simd_float4){a.x,a.y,marks[s].shown,tint[s]};
        simd_float2 h=marks[s].correcting ? seen(marks[s].heard) : b;
        u.shape[s]=(simd_float4){marks[s].fret,marks[s].finger,energy[s],marks[s].correcting};
        u.name[s]=(simd_float4){b.x,b.y,h.x,h.y};
    }

    id<MTLCommandBuffer> cmd=[_queue commandBuffer];
    for (int i=0;i<2;i++) {
        _cams[i].simdTransform=camera.simdTransform;
        _cams[i].camera.fieldOfView=camera.camera.fieldOfView;
    }
    [SCNTransaction flush];
    for (int i=0;i<2;i++) {
        MTLRenderPassDescriptor *d=[MTLRenderPassDescriptor renderPassDescriptor];
        d.colorAttachments[0].texture=_surface[i];
        d.colorAttachments[0].loadAction=MTLLoadActionClear;
        d.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,0);      // nothing there: not a surface
        d.colorAttachments[0].storeAction=MTLStoreActionStore;
        d.depthAttachment.texture=_depth[i];
        d.depthAttachment.loadAction=MTLLoadActionClear;
        d.depthAttachment.storeAction=MTLStoreActionStore;
        d.depthAttachment.clearDepth=1;
        [_scn[i] renderAtTime:now viewport:CGRectMake(-from*scale,0,pt.width*scale,h) commandBuffer:cmd passDescriptor:d];
    }
    // How long ago the hand last covered each pixel, for the shapes it leaves behind.
    [self pass:_age to:_trail[!_flip] in:cmd with:&u textures:@[_surface[1],_trail[_flip],_surface[0],_depth[0],_depth[1]]];
    _flip=!_flip;
    [self pass:_paint to:_picture in:cmd with:&u textures:@[_surface[0],_surface[1],_depth[0],_depth[1],_marks,_board,_trail[_flip],corner,_things ?: _board]];
    [self pass:_bright to:_small in:cmd with:&u textures:@[_picture]];
    [_gauss encodeToCommandBuffer:cmd sourceTexture:_small destinationTexture:_blur];
    [self pass:_finish to:to.texture in:cmd with:&u textures:@[_picture,_blur,corner]];
    if (_dust && !_dust.hidden) {
        CAMetalLayer *over=(CAMetalLayer *)_dust.layer;
        if (over.drawableSize.width!=w || over.drawableSize.height!=h) { over.contentsScale=scale; over.drawableSize=CGSizeMake(w,h); }
        id<CAMetalDrawable> top=[over nextDrawable];
        if (top) {
            MTLRenderPassDescriptor *d=[MTLRenderPassDescriptor renderPassDescriptor];
            d.colorAttachments[0].texture=top.texture;
            d.colorAttachments[0].loadAction=MTLLoadActionClear;
            d.colorAttachments[0].clearColor=MTLClearColorMake(0,0,0,0);
            d.colorAttachments[0].storeAction=MTLStoreActionStore;
            id<MTLRenderCommandEncoder> e=[cmd renderCommandEncoderWithDescriptor:d];
            float k=fmaxf(pt.width/1180,pt.height/786.7f)*scale;
            BOOL lit=_chalk.x<=0;
            [e setRenderPipelineState:lit ? _lighting : _dusting];
            if (!lit) [e setScissorRect:(MTLScissorRect){0,0,MIN((NSUInteger)w,(NSUInteger)(500*k)),MIN((NSUInteger)h,(NSUInteger)(740*k))}];
            [e setFragmentBytes:&u length:sizeof u atIndex:0];
            id<MTLTexture> under[4]={lit ? corner : _picture,_blur,_surface[0],_surface[1]};
            for (int i=0;i<4;i++) [e setFragmentTexture:under[i] atIndex:i];
            [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            [e endEncoding];
            [cmd presentDrawable:top];
        }
    }
#ifdef BL_MODEL_STUDIO
    id<MTLBuffer> pixels=nil;
    NSUInteger row=(w*4+255)&~255;
    if (_capture) {
        pixels=[_dev newBufferWithLength:row*h options:MTLResourceStorageModeShared];
        id<MTLBlitCommandEncoder> blit=[cmd blitCommandEncoder];
        [blit copyFromTexture:to.texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0)
                   sourceSize:MTLSizeMake(w,h,1) toBuffer:pixels destinationOffset:0
         destinationBytesPerRow:row destinationBytesPerImage:row*h];
        [blit endEncoding];
    }
#endif
    [cmd presentDrawable:to];
    [cmd commit];
#ifdef BL_MODEL_STUDIO
    if (pixels) {
        [cmd waitUntilCompleted];
        CGColorSpaceRef rgb=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef context=CGBitmapContextCreate(pixels.contents,w,h,8,row,rgb,
            kCGBitmapByteOrder32Little | kCGImageAlphaNoneSkipFirst);
        CGImageRef image=CGBitmapContextCreateImage(context);
        NSBitmapImageRep *rep=[[NSBitmapImageRep alloc] initWithCGImage:image];
        NSData *png=[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        if (![png writeToFile:_capture atomically:YES]) NSLog(@"Could not save %@",_capture);
        CGImageRelease(image);
        CGContextRelease(context);
        CGColorSpaceRelease(rgb);
        _capture=nil;
    }
#endif
    return YES;
}
@end
