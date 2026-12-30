// The picture behind every screen: a music room (room/room.c) with the guitar and the hand in it.
// SceneKit writes down which surface is where; scene.metal draws and lights it for the hour.
#import <Metal/Metal.h>
#import <MetalPerformanceShaders/MetalPerformanceShaders.h>
#include "neck_view.h"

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

// Finger numbers, string names, muted and open marks, thirteen cells in a row.
enum { markSide=160, markCount=13 };
static NSData *drawMarks(void) {
    NSArray *all=@[@"1",@"2",@"3",@"4",@"E",@"A",@"D",@"G",@"B",@"e",@"×",@"○",@"C"];
    const int side=markSide, w=side*markCount;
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
    return data;
}

@interface BLScene : NSObject {
    id<MTLDevice> _dev;
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _paint, _roomBake, _bright, _haloDown, _skinBlurH, _skinBlurV, _finish, _age, _dusting, _lighting;
    NSData *_walls[2];         // the patch of the wall where an instrument hangs: the guitar, and the ukulele
    int _hangs;
    id<MTLTexture> _surface[2], _depth[2], _trail[2], _picture, _roomLit, _small, _blur, _haloSmall, _halo, _shadowColor, _shadow, _smoothTmp, _smoothN, _marks, _board, _there, _things;
    MPSImageGaussianBlur *_gauss, *_haloGauss;
    BOOL _came;      // loading the corner's picture is over
    SCNRenderer *_scn[2], *_shadowScn;      // guitar, hand, hand shadow
    SCNNode *_cams[2], *_shadowCam;
    int _w, _h, _flip;
    BLLight _resting;          // the light of the last picture of a corner where nothing moves
    BOOL _rests, _roomBaked;
    simd_float4x4 _lastCam;
    float _lastFov, _lastFrom;
    struct { float hour, focus, lean, settle, playing, from; simd_float4 lit, guitar, eye[6]; simd_float2 press; int corner, hangs, strings; BOOL hasThere, hasThings; } _roomKey;
@public
    BLStage stage;             // what neck_view.h keeps between frames, and what the picture is told
    BOOL cacheGeometry, sceneDirty, armDirty;
}
// Points from the left edge that can be seen; the rest lies under another panel. 0: all of it.
@property float seen;
// The corner of the room we go to or come from.
@property (nonatomic) int corner;
// The instrument on the wall is the one the player isn't holding.
- (void)hangUkulele:(BOOL)ukulele;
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
    _shadowCam=[SCNNode node];
    _shadowCam.camera=[SCNCamera camera];
    _shadowCam.camera.usesOrthographicProjection=YES;
    _shadowCam.camera.zNear=1;
    _shadowCam.camera.zFar=101;
    [_handScene.rootNode addChildNode:_shadowCam];
    _shadowScn=[SCNRenderer rendererWithDevice:_dev options:nil];
    _shadowScn.scene=_handScene;
    _shadowScn.usesReverseZ=NO;
    _shadowScn.autoenablesDefaultLighting=NO;
    _shadowScn.pointOfView=_shadowCam;
    _shadowColor=[self texture:MTLPixelFormatRGBA8Unorm w:1024 h:1024];
    _shadow=[self texture:MTLPixelFormatDepth32Float w:1024 h:1024];
    _gauss=[[MPSImageGaussianBlur alloc] initWithDevice:_dev sigma:9];
    _gauss.edgeMode=MPSImageEdgeModeClamp;
    _haloGauss=[[MPSImageGaussianBlur alloc] initWithDevice:_dev sigma:2.5];
    _haloGauss.edgeMode=MPSImageEdgeModeClamp;
    stage.born=CACurrentMediaTime();
    stage.wipe=1.0f;
    stage.hasHand=YES;
    if (first) {
        layer.opaque=NO;
        layer.backgroundColor=nil;
        _board=first->_board; _things=first->_things; _marks=first->_marks;
        _paint=first->_paint; _roomBake=first->_roomBake; _age=first->_age; _bright=first->_bright; _haloDown=first->_haloDown;
        _skinBlurH=first->_skinBlurH; _skinBlurV=first->_skinBlurV; _finish=first->_finish;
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
    _roomBake=[self pipe:@"roomBake" format:MTLPixelFormatRGBA16Float from:lib];
    _age=[self pipe:@"age" format:MTLPixelFormatR16Float from:lib];
    _bright=[self pipe:@"bright" format:MTLPixelFormatRGBA16Float from:lib];
    _haloDown=[self pipe:@"haloDown" format:MTLPixelFormatRGBA16Float from:lib];
    _skinBlurH=[self pipe:@"skinBlurH" format:MTLPixelFormatRGBA16Float from:lib];
    _skinBlurV=[self pipe:@"skinBlurV" format:MTLPixelFormatRGBA16Float from:lib];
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
    _corner=stage.corner=corner; _there=nil; _came=NO;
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

- (void)loadMarks {
    const int side=markSide, w=side*markCount;
    _marks=[_dev newTextureWithDescriptor:[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm width:w height:side mipmapped:NO]];
    [_marks replaceRegion:MTLRegionMake2D(0,0,w,side) mipmapLevel:0 withBytes:drawMarks().bytes bytesPerRow:w];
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
    _roomLit=[self texture:MTLPixelFormatRGBA16Float w:_w h:_h];
    _small=[self texture:MTLPixelFormatRGBA16Float w:_w/4 h:_h/4];
    _blur=[self texture:MTLPixelFormatRGBA16Float w:_w/4 h:_h/4];
    _haloSmall=[self texture:MTLPixelFormatRGBA16Float w:_w/4 h:_h/4];
    _halo=[self texture:MTLPixelFormatRGBA16Float w:_w/4 h:_h/4];
    _smoothTmp=[self texture:MTLPixelFormatRGBA16Float w:_w/2 h:_h/2];
    _smoothN=[self texture:MTLPixelFormatRGBA16Float w:_w/2 h:_h/2];
    stage.stale=YES;
    sceneDirty=armDirty=YES;
    _roomBaked=NO;
}

- (void)pass:(id<MTLRenderPipelineState>)pipe to:(id<MTLTexture>)out in:(id<MTLCommandBuffer>)cmd
         with:(BLFrame *)u textures:(NSArray<id<MTLTexture>> *)tex clip:(BOOL)clip {
    MTLRenderPassDescriptor *d=[MTLRenderPassDescriptor renderPassDescriptor];
    d.colorAttachments[0].texture=out;
    d.colorAttachments[0].loadAction=MTLLoadActionDontCare;
    d.colorAttachments[0].storeAction=MTLStoreActionStore;
    id<MTLRenderCommandEncoder> e=[cmd renderCommandEncoderWithDescriptor:d];
    [e setRenderPipelineState:pipe];
    [e setFragmentBytes:u length:sizeof(*u) atIndex:0];
    if (clip && _seen>0) {
        float share=fminf(1,_seen/u->pt.x);
        [e setScissorRect:(MTLScissorRect){0,0,MAX(1,(NSUInteger)ceilf(share*out.width)),out.height}];
    }
    for (NSUInteger i=0;i<tex.count;i++) [e setFragmentTexture:tex[i] atIndex:i];
    [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
    [e endEncoding];
}

- (void)pass:(id<MTLRenderPipelineState>)pipe to:(id<MTLTexture>)out in:(id<MTLCommandBuffer>)cmd
         with:(BLFrame *)u textures:(NSArray<id<MTLTexture>> *)tex {
    [self pass:pipe to:out in:cmd with:u textures:tex clip:YES];
}

// Draws the part of a `pt`-sized picture that starts `from` points in and fills the view. Says whether it could.
- (BOOL)drawFrom:(SCNNode *)camera eye:(BLEye)eye cm:(float)cm size:(NSSize)pt from:(float)from light:(BLLight)light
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
    float lean=_there ? stage.lean : 0;
    // Nothing moves in a corner without the guitar, so its picture is drawn once for each light.
    BOOL rests=lean>=1 && stage.settle<=0 && _alone && !stage.stale && light.hit>1 && light.muddy>1;
    if (rests && _rests && fabsf(light.hour-_resting.hour)<1e-3f && fabsf(light.paper-_resting.paper)<4e-3f) return YES;
    _rests=rests; _resting=light;
    CAMetalLayer *layer=(CAMetalLayer *)_view.layer;
    id<CAMetalDrawable> to=[layer nextDrawable];
    if (!to) return NO;

    CFTimeInterval now=CACurrentMediaTime();
    BLFrame u=sceneFrame(&stage,&eye,cm,(BLSize){pt.width,pt.height},(BLSize){part.width,part.height},(BLSize){w,h},from,light,marks,names,size,
                         tint,energy,_there!=nil,_things!=nil,calm(),now);
    memcpy(u.palette,surfacePalette[stage.strings==4],sizeof u.palette);

    id<MTLCommandBuffer> cmd=[_queue commandBuffer];
    BOOL camMoved=!cacheGeometry || !simd_equal(_lastCam,camera.simdTransform) || _lastFov!=camera.camera.fieldOfView || _lastFrom!=from;
    if (camMoved) {
        _lastCam=camera.simdTransform; _lastFov=camera.camera.fieldOfView; _lastFrom=from;
        sceneDirty=armDirty=YES;
    }
    BOOL drawScene=!cacheGeometry || sceneDirty, drawArm=!cacheGeometry || armDirty;
    BOOL drewScene=drawScene;
    if (drawScene || drawArm) {
        for (int i=0;i<2;i++) {
            _cams[i].simdTransform=camera.simdTransform;
            _cams[i].camera.fieldOfView=camera.camera.fieldOfView;
        }
        if (drawArm && stage.hasHand) {
            BLShadowEye sh=shadowViewFor(&eye,cm,(BLSize){pt.width,pt.height},NULL,NULL);
            _shadowCam.simdPosition=sh.at;
            _shadowCam.simdOrientation=sh.turn;
            _shadowCam.camera.orthographicScale=sh.halfExtent;
        }
        [SCNTransaction flush];
        for (int i=0;i<2;i++) {
            if (i==0 ? !drawScene : !drawArm) continue;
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
        if (drawArm && stage.hasHand) {
            MTLRenderPassDescriptor *sd=[MTLRenderPassDescriptor renderPassDescriptor];
            sd.colorAttachments[0].texture=_shadowColor;
            sd.colorAttachments[0].loadAction=MTLLoadActionDontCare;
            sd.colorAttachments[0].storeAction=MTLStoreActionDontCare;
            sd.depthAttachment.texture=_shadow;
            sd.depthAttachment.loadAction=MTLLoadActionClear;
            sd.depthAttachment.storeAction=MTLStoreActionStore;
            sd.depthAttachment.clearDepth=1;
            [_shadowScn renderAtTime:now viewport:CGRectMake(0,0,1024,1024) commandBuffer:cmd passDescriptor:sd];
            [self pass:_skinBlurH to:_smoothTmp in:cmd with:&u textures:@[_surface[1],_depth[1]] clip:NO];
            [self pass:_skinBlurV to:_smoothN in:cmd with:&u textures:@[_smoothTmp] clip:NO];
        }
        sceneDirty=armDirty=NO;
    }
    // Cached 48-tap blurred & lit room backdrop: recompute only when room/camera/lighting/hover state changes.
    __typeof__(_roomKey) rk;
    memset(&rk,0,sizeof rk);
    rk.hour=u.light.hour; rk.focus=u.focus; rk.lean=u.lean; rk.settle=u.settle; rk.playing=u.size>.01f ? 1.f : 0.f; rk.from=from;
    rk.lit=u.lit; rk.guitar=u.guitar; rk.press=u.press;
    memcpy(rk.eye,u.eye,sizeof rk.eye);
    rk.corner=_corner; rk.hangs=_hangs; rk.strings=u.strings; rk.hasThere=_there!=nil; rk.hasThings=_things!=nil;
    if (!_roomBaked || (drewScene && u.press.x>0) || memcmp(&rk,&_roomKey,sizeof rk)!=0) {
        [self pass:_roomBake to:_roomLit in:cmd with:&u textures:@[_board,corner,_things ?: _board,_surface[0]] clip:NO];
        _roomKey=rk; _roomBaked=YES;
    }
    // How long ago the hand last covered each pixel, for the shapes it leaves behind.
    [self pass:_age to:_trail[!_flip] in:cmd with:&u textures:@[_surface[1],_trail[_flip],_surface[0],_depth[0],_depth[1]]];
    _flip=!_flip;
    [self pass:_paint to:_picture in:cmd with:&u textures:@[_surface[0],_surface[1],_depth[0],_depth[1],_marks,_board,_trail[_flip],corner,_things ?: _board,_shadow,_smoothN,_roomLit]];
    [self pass:_bright to:_small in:cmd with:&u textures:@[_picture]];
    [_gauss encodeToCommandBuffer:cmd sourceTexture:_small destinationTexture:_blur];
    [self pass:_haloDown to:_haloSmall in:cmd with:&u textures:@[_picture]];
    [_haloGauss encodeToCommandBuffer:cmd sourceTexture:_haloSmall destinationTexture:_halo];
    [self pass:_finish to:to.texture in:cmd with:&u textures:@[_picture,_blur,corner,_halo]];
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
            BOOL lit=stage.chalk.x<=0;
            [e setRenderPipelineState:lit ? _lighting : _dusting];
            if (!lit) [e setScissorRect:(MTLScissorRect){0,0,MIN((NSUInteger)w,(NSUInteger)(500*k)),MIN((NSUInteger)h,(NSUInteger)(740*k))}];
            [e setFragmentBytes:&u length:sizeof u atIndex:0];
            id<MTLTexture> under[5]={lit ? corner : _picture,_blur,_surface[0],_surface[1],_halo};
            for (int i=0;i<(lit ? 1 : 5);i++) [e setFragmentTexture:under[i] atIndex:i];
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
