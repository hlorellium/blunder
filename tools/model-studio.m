// Developer workbench using the same mesh builders, solver and Metal passes as lessons.
#define BL_MODEL_STUDIO 1
#import "../native/model_kit.h"
static BOOL calm(void) { return YES; }
#import "../native/scene.h"
#import "../native/rig_asset.h"
#import "hand-export.h"

static NSString *const catalog=@"build/studio/models.plist";

static NSDictionary *chordBook(BOOL uke) {
    NSString *source=[NSString stringWithContentsOfFile:@"chords.blood"
        encoding:NSUTF8StringEncoding error:nil];
    NSRegularExpression *row=[NSRegularExpression regularExpressionWithPattern:
        @"Known \\{ name: \"([^\"]+)\", full: \"([0-9x]+ [0-9]+)\"(?:, easy: \"([0-9x]+ [0-9]+)\")?"
        options:0 error:nil];
    NSUInteger want=uke ? 9 : 13;
    NSMutableDictionary *book=[NSMutableDictionary dictionary];
    for (NSTextCheckingResult *r in [row matchesInString:source options:0 range:NSMakeRange(0,source.length)]) {
        NSString *full=[source substringWithRange:[r rangeAtIndex:2]];
        if (full.length!=want) continue;
        NSString *name=[source substringWithRange:[r rangeAtIndex:1]];
        book[name]=full;
        if ([r rangeAtIndex:3].length) book[[name stringByAppendingString:@" · easy"]]=[source substringWithRange:[r rangeAtIndex:3]];
    }
    return book;
}

@interface Studio : NSView <NSWindowDelegate> {
    BLScene *_scene;
    SCNScene *_stage;
    SCNNode *_camera, *_model, *_context, *_wire[6][4];
    BLArm *_arm;
    BLHandMotion _motion;
    NSDictionary *_book;
    NSString *_import;
    NSButton *_copy, *_neck;
    NSDictionary *_rig;
    NSMutableData *_world;
    NSPopUpButton *_clip, *_shape;
    NSTextField *_section, *_taperLabel, *_assetSummary;
    NSSlider *_weight;
    V _focus;
    float _span;
    BOOL _mesh;
    const BLLayout *_layout;
    NSPopUpButton *_instrument, *_view, *_mode, *_from, *_to;
    NSSlider *_phase, *_sun, *_taper;
    NSButton *_play, *_skeleton, *_collision, *_targets, *_flip, *_photo;
    NSTextField *_status, *_readout;
    NSImageView *_reference, *_overlay;
    NSView *_controls;
    NSTimer *_timer;
    double _start;
    float _yaw, _pitch, _zoom, _cm;
    NSPoint _pan;
    BOOL _dirty;
    int _joint;
    NSString *_shot, *_exportPath;
    int _attempts;
}
- (void)prepare;
@end

@implementation Studio
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (void)windowWillClose:(NSNotification *)note { [NSApp terminate:nil]; }
- (void)windowDidResize:(NSNotification *)note { _dirty=YES; }
- (void)windowDidChangeOcclusionState:(NSNotification *)note { _dirty=YES; }

- (NSTextField *)label:(NSString *)title y:(int)y {
    NSTextField *f=[NSTextField labelWithString:title];
    f.font=[NSFont systemFontOfSize:11 weight:NSFontWeightSemibold];
    f.textColor=NSColor.secondaryLabelColor;
    f.frame=NSMakeRect(20,740-y-18,236,18);
    [_controls addSubview:f];
    return f;
}
- (NSPopUpButton *)menu:(NSArray *)items x:(int)x y:(int)y width:(int)w action:(SEL)action {
    NSPopUpButton *p=[[NSPopUpButton alloc] initWithFrame:NSMakeRect(x,740-y-28,w,28) pullsDown:NO];
    [p addItemsWithTitles:items];
    p.target=self; p.action=action;
    [_controls addSubview:p];
    return p;
}
- (NSButton *)button:(NSString *)title x:(int)x y:(int)y width:(int)w action:(SEL)sel {
    NSButton *b=[NSButton buttonWithTitle:title target:self action:sel];
    b.frame=NSMakeRect(x,740-y-30,w,30);
    [_controls addSubview:b];
    return b;
}
- (NSButton *)toggle:(NSString *)title x:(int)x y:(int)y {
    NSButton *b=[NSButton checkboxWithTitle:title target:self action:@selector(change:)];
    b.frame=NSMakeRect(x,740-y-22,118,22);
    [_controls addSubview:b];
    return b;
}
- (NSSlider *)slider:(int)y value:(double)value {
    NSSlider *s=[NSSlider sliderWithValue:value minValue:0 maxValue:1 target:self action:@selector(change:)];
    s.frame=NSMakeRect(20,740-y-22,232,22);
    s.continuous=YES;
    [_controls addSubview:s];
    return s;
}
- (void)prepare {
    self.wantsLayer=YES;
    self.layer.backgroundColor=[NSColor colorWithWhite:.095 alpha:1].CGColor;
    _controls=[[NSView alloc] initWithFrame:NSMakeRect(0,0,272,740)];
    [self addSubview:_controls];
    NSTextField *heading=[self label:@"Model Studio" y:18];
    heading.frame=NSMakeRect(20,690,232,32);
    heading.font=[NSFont systemFontOfSize:23 weight:NSFontWeightBold];
    heading.textColor=NSColor.labelColor;
    [self label:@"MODEL" y:65];
    _instrument=[self menu:@[@"Guitar",@"Concert ukulele"] x:16 y:83 width:240 action:@selector(selectModel:)];
    _view=[self menu:@[@"Fretting hand",@"Hand only",@"Whole instrument",@"Headstock",@"Bridge"]
         x:16 y:115 width:240 action:@selector(reset:)];
    [self label:@"SURFACE" y:160];
    _mode=[self menu:@[@"Illustrated",@"Studio light",@"Base colour",@"Normals"] x:16 y:178 width:240 action:@selector(change:)];
    [self label:@"Time of day" y:218];
    _sun=[self slider:234 value:.34];
    _assetSummary=[self label:@"" y:120];
    _section=[self label:@"CHORD CHANGE" y:276];
    _clip=[self menu:@[] x:16 y:294 width:240 action:@selector(change:)];
    _from=[self menu:@[] x:16 y:294 width:116 action:@selector(change:)];
    _to=[self menu:@[] x:140 y:294 width:116 action:@selector(change:)];
    _phase=[self slider:330 value:0];
    _play=[self button:@"Play" x:15 y:361 width:117 action:@selector(play:)];
    [self button:@"Reset view" x:139 y:361 width:117 action:@selector(reset:)];
    [self label:@"INSPECT" y:410];
    _skeleton=[self toggle:@"Skeleton" x:20 y:432];
    _collision=[self toggle:@"Collisions" x:139 y:432];
    _neck=[self toggle:@"Instrument" x:20 y:460];
    _neck.state=YES;
    _targets=[self toggle:@"Contacts" x:20 y:460];
    _flip=[self toggle:@"Rotate 180°" x:139 y:460];
    _taperLabel=[self label:@"Finger taper" y:498];
    _shape=[self menu:@[] x:16 y:486 width:240 action:@selector(change:)];
    _weight=[self slider:517 value:0];
    _taper=[self slider:517 value:.5];
    _readout=[self label:@"" y:548];
    _readout.frame=NSMakeRect(20,134,236,58);
    _readout.font=[NSFont monospacedSystemFontOfSize:11 weight:NSFontWeightRegular];
    _readout.maximumNumberOfLines=3;
    _readout.lineBreakMode=NSLineBreakByWordWrapping;
    _photo=[self button:@"Reference…" x:15 y:617 width:117 action:@selector(reference:)];
    [self button:@"Load GLB…" x:139 y:617 width:117 action:@selector(openModel:)];
    [self button:@"Reload assets" x:15 y:650 width:117 action:@selector(reload:)];
    _copy=[self button:@"Copy pose" x:139 y:650 width:117 action:@selector(copyPose:)];
    _status=[self label:@"" y:697];
    _status.textColor=NSColor.systemMintColor;
    _reference=[[NSImageView alloc] init];
    _reference.imageScaling=NSImageScaleProportionallyUpOrDown;
    [self addSubview:_reference];
    _overlay=[[NSImageView alloc] init];
    [self addSubview:_overlay];
    _overlay.imageScaling=NSImageScaleAxesIndependently;
    _camera=[SCNNode node];
    _camera.camera=[SCNCamera camera];
    NSUserDefaults *args=NSUserDefaults.standardUserDefaults;
    _shot=[args stringForKey:@"shot"];
    _exportPath=[args stringForKey:@"exportGLB"];
    _import=[args stringForKey:@"mesh"];
    if (_import) [self reload:nil];
    else {
        if ([args boolForKey:@"uke"]) [_instrument selectItemAtIndex:1];
        [self selectModel:nil];
    }
    if (!_mesh) for (NSPopUpButton *menu in @[_from,_to]) {
        NSString *chord=[args stringForKey:menu==_from ? @"chord" : @"to"];
        if (!chord) continue;
        if (!_book[chord]) { NSLog(@"Unknown chord %@",chord); exit(1); }
        [menu selectItemWithTitle:chord];
    }
    if (_mesh) {
        NSInteger clip=[args integerForKey:@"clip"], shape=[args integerForKey:@"shape"];
        if ([args stringForKey:@"clip"] && clip>=0 && clip<_clip.numberOfItems)
            [_clip selectItemAtIndex:clip];
        if (shape>=0 && shape<_shape.numberOfItems) [_shape selectItemAtIndex:shape];
        _weight.floatValue=[args floatForKey:@"weight"];
        [self updateControls];
        if ([args stringForKey:@"clip"] || shape) [self fitImport];
    }
    _phase.floatValue=[args floatForKey:@"phase"];
    NSInteger mode=[args integerForKey:@"mode"], view=[args integerForKey:@"view"];
    if (mode>=0 && mode<_mode.numberOfItems) [_mode selectItemAtIndex:mode];
    if (view>=0 && view<_view.numberOfItems) [_view selectItemAtIndex:view];
    _skeleton.state=[args boolForKey:@"bones"];
    _targets.state=[args boolForKey:@"contacts"];
    if ([args stringForKey:@"neck"]) _neck.state=[args boolForKey:@"neck"];
    _collision.state=[args boolForKey:@"collisions"];
    _flip.state=[args objectForKey:@"flip"] ? [args boolForKey:@"flip"] : NSControlStateValueOn;
    _timer=[NSTimer timerWithTimeInterval:1./30 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
}
- (NSDictionary *)selectedClip {
    NSInteger i=_clip.indexOfSelectedItem;
    return i>0 ? _rig[@"clips"][i-1] : nil;
}
- (NSDictionary *)selectedShape {
    NSInteger i=_shape.indexOfSelectedItem;
    return i>0 ? _rig[@"shapes"][i-1] : nil;
}
- (double)duration {
    return _mesh ? [[self selectedClip][@"duration"] doubleValue] : 2;
}
- (void)updateControls {
    _phase.enabled=_play.enabled=[self duration]>0;
    _neck.hidden=!_mesh;
    _targets.hidden=_mesh;
    _neck.enabled=[self selectedClip][@"lesson"]!=nil;
    _weight.enabled=[self selectedShape]!=nil;
    _skeleton.enabled=!_mesh || [_rig[@"joints"] count]>0;
}
- (NSArray *)sampleImport {
    if (!_rig) return modelLibrary[@"preview"];
    return sampleRig(_rig,modelLibrary[@"preview"],[self selectedClip],_phase.floatValue*[self duration],
        [self selectedShape],_weight.floatValue,_world);
}
- (SCNNode *)newInstrument:(SCNNode *)root {
    SCNNode *instrument=buildInstrument(root,_layout);
    for (int i=0;i<_layout->strings;i++) for (int j=0;j<4;j++)
        _wire[i][j]=rod(instrument,xyz(0,0,0),xyz(1,0,0),.04,pigment(String+i));
    return instrument;
}
- (void)fitImport {
    // Keep a fixed camera while scrubbing. Include the trajectory, not just frame zero.
    V low=INFINITY, high=-INFINITY;
    int intervals=[self duration]>0 ? 8 : 0;
    for (int i=0;i<=intervals;i++) @autoreleasepool {
        NSArray *frame=_rig ? sampleRig(_rig,modelLibrary[@"preview"],[self selectedClip],i*[self duration]/8,
            [self selectedShape],_weight.floatValue,_world) : modelLibrary[@"preview"];
        for (NSDictionary *entry in frame) {
            NSData *points=entry[@"positions"];
            const float *p=points.bytes;
            for (NSUInteger j=0;j<points.length/12;j++,p+=3) {
                V v=rigXYZ(p);
                low=simd_min(low,v); high=simd_max(high,v);
            }
        }
    }
    _focus=.5f*(low+high);
    _span=fmaxf(.1,1.14f*simd_reduce_max(high-low));
}
- (void)selectModel:(id)sender {
    BOOL uke=_instrument.indexOfSelectedItem==1;
    _layout=uke ? &concert : &guitar;
    BOOL mesh=_instrument.indexOfSelectedItem==2;
    if (mesh!=_mesh) _phase.floatValue=0;
    _mesh=mesh;
    _rig=mesh ? modelLibrary[@"rig"] : nil;
    _world=[NSMutableData data];
    _clip.hidden=_shape.hidden=_weight.hidden=_assetSummary.hidden=!mesh;
    _view.hidden=_from.hidden=_to.hidden=_taper.hidden=_taperLabel.hidden=mesh;
    _targets.enabled=_collision.enabled=!mesh;
    _section.stringValue=mesh ? @"ANIMATION" : @"CHORD CHANGE";
    if (mesh) {
        NSInteger clip=_clip.indexOfSelectedItem, shape=_shape.indexOfSelectedItem;
        [_clip removeAllItems]; [_shape removeAllItems];
        [_clip addItemWithTitle:@"Rest pose"];
        [_shape addItemWithTitle:@"Use authored weights"];
        for (NSDictionary *item in _rig[@"clips"])
            [_clip addItemWithTitle:[NSString stringWithFormat:@"%ld · %@",(long)_clip.numberOfItems,item[@"name"]]];
        for (NSDictionary *item in _rig[@"shapes"])
            [_shape addItemWithTitle:[NSString stringWithFormat:@"%ld · %@",(long)_shape.numberOfItems,item[@"name"]]];
        _clip.enabled=_clip.numberOfItems>1;
        _shape.enabled=_shape.numberOfItems>1;
        [_clip selectItemAtIndex:clip>=0 && clip<_clip.numberOfItems ? clip : (_clip.enabled ? 1 : 0)];
        [_shape selectItemAtIndex:shape>0 && shape<_shape.numberOfItems ? shape : 0];
        _assetSummary.stringValue=[NSString stringWithFormat:@"%lu parts · %lu joints · %lu shapes",
            [modelLibrary[@"preview"] count],[_rig[@"joints"] count],[_rig[@"shapes"] count]];
    } else {
        NSString *a=_from.titleOfSelectedItem ?: @"Am", *b=_to.titleOfSelectedItem ?: @"C";
        _book=chordBook(uke);
        for (NSPopUpButton *menu in @[_from,_to]) {
            [menu removeAllItems];
            [menu addItemsWithTitles:[_book.allKeys sortedArrayUsingSelector:@selector(compare:)]];
            [menu selectItemWithTitle:menu==_from ? a : b];
        }
    }
    [self updateControls];
    [_scene.view removeFromSuperview];
    SCNScene *stage=_stage=[SCNScene scene];
    _scene=[[BLScene alloc] initWithGuitar:stage like:nil];
    _scene->stage.still=YES;
    [self addSubview:_scene.view positioned:NSWindowBelow relativeTo:_controls];
    _context=nil;
    _arm=[[BLArm alloc] initIn:_scene.handScene.rootNode];
    if (mesh) {
        _model=importParts([self sampleImport]);
        [self fitImport];
        BOOL skin=YES;
        for (NSDictionary *entry in modelLibrary[@"preview"])
            if (![entry[@"material"] isEqual:@"skin"]) skin=NO;
        [(skin ? _scene.handScene : stage).rootNode addChildNode:_model];
    } else {
        _model=[self newInstrument:stage.rootNode];
    }
    _motion=(BLHandMotion){0};
    _copy.enabled=NO;
    _play.title=@"Play";
    _start=0;
    [self reset:nil];
}
- (void)change:(id)sender {
    if (sender==_clip) { _phase.floatValue=0; [self fitImport]; }
    [self updateControls];
    if (sender==_phase || sender==_clip) { _start=0; _play.title=@"Play"; }
    _dirty=YES;
}
- (void)play:(id)sender {
    _start=_start ? 0 : CACurrentMediaTime()-_phase.floatValue*[self duration];
    _play.title=_start ? @"Pause" : @"Play";
}
- (void)reset:(id)sender {
    _yaw=-.035; _pitch=.15; _zoom=1; _pan=NSZeroPoint;
    _dirty=YES;
}
- (BOOL)validateMenuItem:(NSMenuItem *)item {
    if (item.action==@selector(exportMotion:)) return !_mesh && _motion.from.valid && _motion.to.valid;
    return YES;
}
- (BOOL)writeMotion:(NSURL *)url {
    NSString *name=[NSString stringWithFormat:@"%@ · %@ → %@",_instrument.titleOfSelectedItem,
        _from.titleOfSelectedItem,_to.titleOfSelectedItem];
    NSData *glb=[[HandGLB new] motion:&_motion name:name];
    if (!glb) { _status.stringValue=@"No continuous hand motion"; return NO; }
    BOOL ok=[glb writeToURL:url atomically:YES];
    _status.stringValue=ok ? @"Saved hand motion" : @"Could not save GLB";
    return ok;
}
- (void)exportMotion:(id)sender {
    _start=0; _play.title=@"Play";
    NSSavePanel *panel=NSSavePanel.savePanel;
    panel.nameFieldStringValue=@"Hand motion.glb";
    if ([panel runModal]==NSModalResponseOK) [self writeMotion:panel.URL];
}
- (void)copyPose:(id)sender {
    if (!_motion.shown.valid || !_copy.enabled) return;
    NSMutableDictionary *pose=[NSMutableDictionary dictionary];
    int i=0;
    for (NSString *group in @[@"wrist",@"index",@"middle",@"ring",@"little",@"thumb",@"cup"]) {
        int count=i==0 ? 6 : i==22 ? 5 : i==27 ? 1 : 4;
        NSMutableArray *angles=[NSMutableArray array];
        for (int k=0;k<count;k++,i++) {
            double value=_motion.shown.pose.a[i]*(i<3 ? 1 : 180/M_PI);
            [angles addObject:@(round(value*1000)/1000)];
        }
        pose[group]=angles;
    }
    NSString *key=[_book[(_phase.floatValue<.5f ? _from : _to).titleOfSelectedItem]
        stringByReplacingOccurrencesOfString:@"x" withString:@"0"];
    NSData *data=[NSJSONSerialization dataWithJSONObject:@{key:pose} options:NSJSONWritingPrettyPrinted error:nil];
    [NSPasteboard.generalPasteboard clearContents];
    [NSPasteboard.generalPasteboard setString:[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]
        forType:NSPasteboardTypeString];
    _status.stringValue=@"Copied pose JSON";
}
- (void)reload:(id)sender {
    NSTask *task=[NSTask new];
    task.executableURL=[NSURL fileURLWithPath:@"/usr/bin/env"];
    NSMutableArray *args=[@[@"python3",@"assets/compile.py",catalog] mutableCopy];
    BOOL preview=_import && (!sender || _instrument.indexOfSelectedItem==2 || sender==_instrument);
    if (preview) [args addObjectsFromArray:@[@"--preview",_import]];
    task.arguments=args;
    NSPipe *log=[NSPipe pipe];
    task.standardError=log;
    NSError *error=nil;
    NSString *detail=nil;
    if ([task launchAndReturnError:&error]) {
        NSData *bytes=log.fileHandleForReading.readDataToEndOfFile;
        NSString *output=[[NSString alloc] initWithData:bytes encoding:NSUTF8StringEncoding];
        detail=[[[output componentsSeparatedByString:@"error: "] lastObject]
            stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        [task waitUntilExit];
    }
    if (error || task.terminationStatus || !loadModels(catalog)) {
        _start=0; _play.title=@"Play";
        _status.stringValue=@"Load failed";
        NSString *why=error.localizedDescription ?: (detail.length ? detail : @"Invalid catalog");
        if (!sender) { NSLog(@"Load failed · %@",why); exit(1); }
        NSAlert *alert=[NSAlert new];
        alert.messageText=@"Couldn’t load the model";
        alert.informativeText=why;
        [alert runModal];
        return;
    }
    if (!preview && _instrument.numberOfItems==3) [_instrument removeItemAtIndex:2];
    if (preview && _instrument.numberOfItems==2) [_instrument addItemWithTitle:@"Imported mesh"];
    if (preview) [_instrument selectItemAtIndex:2];
    float yaw=_yaw, pitch=_pitch, zoom=_zoom;
    NSPoint pan=_pan;
    if (sender==_instrument) {
        [_clip removeAllItems]; [_shape removeAllItems];
        _phase.floatValue=0;
    }
    [self selectModel:nil];
    if (sender && sender!=_instrument) {
        _yaw=yaw; _pitch=pitch; _zoom=zoom; _pan=pan;
    }
}
- (void)openModel:(id)sender {
    NSOpenPanel *panel=NSOpenPanel.openPanel;
    if ([panel runModal]!=NSModalResponseOK) return;
    NSString *previous=_import;
    unsigned revision=modelRevision;
    _import=panel.URL.path;
    [self reload:_instrument];
    if (revision==modelRevision) _import=previous;
}
- (void)reference:(id)sender {
    if (_reference.image) _reference.image=nil;
    else {
        NSOpenPanel *panel=NSOpenPanel.openPanel;
        if ([panel runModal]==NSModalResponseOK) _reference.image=[[NSImage alloc] initWithContentsOfURL:panel.URL];
    }
    _photo.title=_reference.image ? @"Close photo" : @"Reference…";
    _dirty=YES;
}
- (void)mouseDragged:(NSEvent *)event {
    if (event.modifierFlags & NSEventModifierFlagShift) {
        _pan.x+=event.deltaX;
        _pan.y+=event.deltaY;
    } else {
        _yaw-=event.deltaX*.009;
        _pitch=simd_clamp(_pitch+.009f*(float)event.deltaY,-1.54f,1.54f);
    }
    _dirty=YES;
}
- (void)scrollWheel:(NSEvent *)event {
    _zoom=simd_clamp(_zoom*expf(event.scrollingDeltaY*.012),.25f,5.f);
    _dirty=YES;
}
- (NSPoint)project:(V)point {
    NSSize size=_scene.view.bounds.size;
    V eye=simd_mul(simd_inverse(_camera.simdTransform),simd_make_float4(point,1)).xyz;
    float f=.5f*size.height/tanf(_camera.camera.fieldOfView*M_PI/360);
    return NSMakePoint(.5*size.width-f*eye.x/eye.z,.5*size.height+f*eye.y/eye.z);
}
- (void)inspect {
    NSSize size=_scene.view.bounds.size;
    BOOL show=_motion.shown.valid && _instrument.indexOfSelectedItem!=2 && _view.indexOfSelectedItem<2;
    _overlay.hidden=_mesh ? !(_skeleton.enabled && _skeleton.state)
        : !show || !(_targets.state || _skeleton.state || _collision.state);
    if (_overlay.hidden) return;
    _overlay.frame=_scene.view.frame;
    NSImage *image=[[NSImage alloc] initWithSize:size];
    [image lockFocusFlipped:YES];
    if (_mesh) {
        const BLMatrix *world=_world.bytes;
        NSSet *joints=[NSSet setWithArray:_rig[@"joints"]];
        NSBezierPath *lines=[NSBezierPath bezierPath], *dots=[NSBezierPath bezierPath];
        for (NSNumber *item in joints) {
            int i=item.intValue;
            NSPoint a=[self project:100*world[i].columns[3].xyz];
            [dots appendBezierPathWithOvalInRect:NSMakeRect(a.x-3,a.y-3,6,6)];
            int p=[_rig[@"nodes"][i][@"parent"] intValue];
            while (p>=0 && ![joints containsObject:@(p)]) p=[_rig[@"nodes"][p][@"parent"] intValue];
            if (p>=0) {
                [lines moveToPoint:a];
                [lines lineToPoint:[self project:100*world[p].columns[3].xyz]];
            }
        }
        [NSColor.blackColor setStroke]; lines.lineWidth=4; [lines stroke];
        [NSColor.systemCyanColor setStroke]; lines.lineWidth=2; [lines stroke];
        [NSColor.systemMintColor setFill]; [dots fill]; [NSColor.blackColor setStroke]; [dots stroke];
        [image unlockFocus]; _overlay.image=image;
        return;
    }
    const BLGrip *g=&_motion.shown;
    NSColor *colors[]={NSColor.systemCyanColor, NSColor.systemMintColor, NSColor.systemOrangeColor,
                       NSColor.systemPinkColor, NSColor.systemYellowColor};
    for (int i=0;i<5;i++) {
        NSPoint start=[self project:g->bones.pad[i]];
        for (int j=1;j<=4;j++) {
            NSPoint end=[self project:g->bones.joint[bone[i][j]].p];
            if (_collision.state && j<4) {
                NSBezierPath *path=[NSBezierPath bezierPath];
                path.lineCapStyle=NSLineCapStyleRound;
                path.lineWidth=1.04*_cm*boneRadius[i];
                [path moveToPoint:start]; [path lineToPoint:end];
                [[colors[i] colorWithAlphaComponent:.36] setStroke]; [path stroke];
            }
            if (_skeleton.state) {
                NSBezierPath *line=[NSBezierPath bezierPath];
                [line moveToPoint:start]; [line lineToPoint:end];
                [NSColor.blackColor setStroke]; line.lineWidth=4; [line stroke];
                [colors[i] setStroke]; line.lineWidth=2; [line stroke];
                [colors[i] setFill];
                if (i<4 && j<=3) {
                    int angle=6+4*i+4-j;
                    simd_float2 range=jointRange(angle);
                    float value=g->pose.a[angle]*180/M_PI;
                    if (value<range.x+2 || value>range.y-2) [NSColor.systemRedColor setFill];
                }
                NSBezierPath *dot=[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(end.x-4,end.y-4,8,8)];
                [dot fill]; [NSColor.blackColor setStroke]; [dot stroke];
            }
            start=end;
        }
    }
    if (_targets.state) for (int s=0;s<_layout->strings;s++) {
        BLStringContact c=handContact(&_motion,s);
        if (c.fret<=0 || !c.finger) continue;
        NSPoint at=[self project:c.at];
        NSBezierPath *circle=[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(at.x-10,at.y-10,20,20)];
        [NSColor.blackColor setStroke]; circle.lineWidth=5; [circle stroke];
        [colors[c.finger-1] setStroke]; circle.lineWidth=3; [circle stroke];
    }
    [image unlockFocus];
    _overlay.image=image;
}
- (void)tick:(NSTimer *)timer {
    if (_start) {
        _phase.floatValue=1-fabs(fmod((CACurrentMediaTime()-_start)/[self duration],2)-1);
        _dirty=YES;
    }
    if (!_dirty) return;
    if (_shot && ++_attempts>150) { NSLog(@"No drawable for capture"); exit(2); }
    CGFloat width=self.bounds.size.width-272, height=self.bounds.size.height;
    if (_reference.image) width*=.5;
    _reference.frame=NSMakeRect(272+width,0,_reference.image ? width : 0,height);
    _scene.view.frame=NSMakeRect(272,0,width,height);
    BOOL mesh=_instrument.indexOfSelectedItem==2;
    NSDictionary *lesson=mesh && _neck.state ? [self selectedClip][@"lesson"] : nil;
    if (mesh) {
        if (_rig) updateParts(_model,[self sampleImport]);
        _context.hidden=!lesson;
        if (lesson) {
            const BLLayout *layout=[lesson[@"instrument"] isEqual:@"concert"] ? &concert : &guitar;
            if (!_context || layout!=_layout) {
                [_context removeFromParentNode];
                _layout=layout;
                _context=[self newInstrument:_stage.rootNode];
            }
            const BLMatrix *world=_world.bytes;
            [_arm poseSleeve:100*world[[lesson[@"wrist"] intValue]].columns[3].xyz];
            NSArray *frames=lesson[@"stops"];
            NSArray *stops=frames[lround(_phase.doubleValue*(frames.count-1))];
            for (int s=0;s<_layout->strings;s++)
                positionWire(_wire[s],_layout,s,[stops[s] intValue],0);
        }
    }
    BOOL uke=_layout==&concert;
    NSInteger view=_view.indexOfSelectedItem;
    _scene->stage.inspection=_mode.indexOfSelectedItem;
    _sun.enabled=!_scene->stage.inspection;
    _scene->stage.strings=_layout->strings;
    float taper=2*_taper.floatValue;
    BOOL changed=taper!=fingerTaper;
    fingerTaper=taper;
    if (!mesh) {
        int64_t f[12]={0};
        uint8_t ids[12]={0};
        for (int i=0;i<2;i++) {
            NSString *shape=_book[(i ? _to : _from).titleOfSelectedItem];
            for (int s=0;s<_layout->strings;s++) {
                int n=[shape characterAtIndex:s];
                f[6*i+s]=n=='x' ? -1 : n-'0';
                ids[6*i+s]=[shape characterAtIndex:s+_layout->strings+1]-'0';
            }
        }
        changed|=sampleHand(&_motion,_layout,f,ids,_phase.floatValue,YES,NO,0);
        if (changed && _motion.shown.valid) [_arm pose:&_motion.shown.bones];
        _model.hidden=view==1;
        for (int s=0;s<_layout->strings;s++)
            positionWire(_wire[s],_layout,s,view<2 ? handContact(&_motion,s).stop : 0,0);
    }
    if (_exportPath) {
        if (mesh || ![self writeMotion:[NSURL fileURLWithPath:_exportPath]]) {
            NSLog(@"Export failed · %@",_status.stringValue); exit(4);
        }
        [NSApp terminate:nil]; return;
    }
    [_arm show:lesson || (!mesh && view<2 && _motion.shown.valid) concert:uke];
    V focus=xyz(uke ? 3.8 : 5.2,2.1,0);
    float span=uke ? 16 : 19;
    if (mesh && !lesson) {
        focus=_focus;
        span=_span;
    } else if (!mesh && view==2) {
        focus=xyz(uke ? 19 : 35,0,-2); span=uke ? 65 : 117;
    } else if (!mesh && view==3) {
        focus=xyz(uke ? -5 : -8,0,0); span=uke ? 17 : 23;
    } else if (!mesh && view==4) {
        focus=xyz(_layout->scale,0,0); span=uke ? 16 : 26;
    }
    float distance=simd_clamp(span*1.7f,25.f,220.f);
    _cm=fminf(width/span,height/(span*(mesh && !lesson ? 1 : .72f)))*_zoom;
    _camera.camera.fieldOfView=2*atanf(.5f*height/_cm/distance)*180/M_PI;
    _camera.simdPosition=focus+distance*xyz(sinf(_yaw)*cosf(_pitch),-sinf(_pitch),cosf(_yaw)*cosf(_pitch));
    [_camera simdLookAt:focus up:xyz(0,1,0) localFront:xyz(0,0,-1)];
    if (_flip.state) _camera.simdOrientation=simd_mul(_camera.simdOrientation,simd_quaternion((float)M_PI,xyz(0,0,1)));
    _camera.simdPosition+=simd_act(_camera.simdOrientation,xyz(-_pan.x/_cm,_pan.y/_cm,0));
    BLMark marks[6]={0}; V names[6]={0}; uint8_t tint[6]={0}; float energy[6]={0};
    for (int i=0;i<_layout->strings;i++) names[i]=xyz(-.82f,stringY(_layout,i,0),.24f);
    _scene.capture=_shot;
    BLEye eye={_camera.simdPosition,_camera.simdOrientation,2*atanf(.5f*height/_cm/distance)};
    BOOL ok=[_scene drawFrom:_camera eye:eye cm:_cm size:_scene.view.bounds.size from:0
                       light:(BLLight){_sun.floatValue,10,10,0} marks:marks names:names size:0 tint:tint energy:energy];
    if (!ok) return;
    _dirty=NO;
    [self inspect];
    _copy.enabled=!mesh && _motion.shown.valid && (_phase.floatValue==0 || _phase.floatValue==1);
    _status.stringValue=mesh ? _import.lastPathComponent : !_motion.shown.valid ? @"Unreachable grip" :
        _motion.snapped ? @"Motion cut" : [NSString stringWithFormat:@"%@  ·  %d strings  ·  %.0f%%",_motion.shown.referenced ? @"Reference" : @"Solved",_layout->strings,_phase.floatValue*100];
    _readout.stringValue=@"Drag to orbit · Scroll to zoom\nShift-drag to pan";
    if (_rig) {
        NSString *shape=[self selectedShape][@"name"] ?: @"Authored";
        _readout.stringValue=[NSString stringWithFormat:@"%.2f / %.2f s\n%@%@",_phase.floatValue*[self duration],
            [self duration],shape,_weight.enabled ? [NSString stringWithFormat:@" · %.0f%%",100*_weight.floatValue] : @""];
    }
    if (_skeleton.state && !mesh && _motion.shown.valid) {
        float least=INFINITY;
        for (int i=6;i<HandAngles;i++) {
            simd_float2 range=jointRange(i);
            float deg=_motion.shown.pose.a[i]*180/M_PI;
            float diff=fminf(deg-range.x,range.y-deg);
            if (diff<least) { least=diff; _joint=i; }
        }
        NSArray *names=@[@"Index",@"Middle",@"Ring",@"Little",@"Thumb",@"Palm"];
        NSArray *joints=@[@"spread",@"base",@"middle",@"tip"];
        NSString *joint=_joint==27 ? @"cup" : _joint>=22 ? @[@"spread",@"swing",@"twist",@"base",@"tip"][_joint-22] : joints[(_joint-6)%4];
        simd_float2 range=jointRange(_joint);
        _readout.stringValue=[NSString stringWithFormat:@"Nearest limit\n%@ %@   %.1f°\nRange   %.0f° to %.0f°",
            names[_joint==27 ? 5 : _joint>=22 ? 4 : (_joint-6)/4],joint,_motion.shown.pose.a[_joint]*180/M_PI,range.x,range.y];
    }
    if (_shot) {
        NSImage *output=[[NSImage alloc] initWithContentsOfFile:_shot];
        if (!output) exit(3);
        if (!_overlay.hidden) {
            NSBitmapImageRep *rep=[NSBitmapImageRep imageRepWithData:output.TIFFRepresentation];
            [NSGraphicsContext saveGraphicsState];
            NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
            [_overlay.image drawInRect:NSMakeRect(0,0,rep.pixelsWide,rep.pixelsHigh)];
            [NSGraphicsContext restoreGraphicsState];
            if (![[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:_shot atomically:YES]) exit(3);
        }
        [NSApp terminate:nil];
    }
}
@end

int main(void) {
    @autoreleasepool {
        // The development bundle lives directly under the checkout's build folder.
        NSURL *bundle=NSBundle.mainBundle.bundleURL;
        if ([bundle.pathExtension isEqual:@"app"]) {
            NSString *root=bundle.URLByDeletingLastPathComponent.URLByDeletingLastPathComponent.path;
            [NSFileManager.defaultManager changeCurrentDirectoryPath:root];
        }
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        if (!loadModels(catalog) || !loadHand()) { NSLog(@"Run tools/model-studio.sh from the project"); return 1; }
        NSMenu *bar=[NSMenu new];
        NSMenuItem *app=[bar addItemWithTitle:@"Model Studio" action:nil keyEquivalent:@""];
        app.submenu=[NSMenu new];
        [app.submenu addItemWithTitle:@"Quit Model Studio" action:@selector(terminate:) keyEquivalent:@"q"];
        NSMenuItem *file=[bar addItemWithTitle:@"File" action:nil keyEquivalent:@""];
    file.submenu=[[NSMenu alloc] initWithTitle:@"File"];
    NSMenuItem *export=[file.submenu addItemWithTitle:@"Export Hand Motion…" action:@selector(exportMotion:) keyEquivalent:@"e"];
    NSApp.mainMenu=bar;
        NSRect rect=NSMakeRect(0,0,1160,740);
        NSWindow *window=[[NSWindow alloc] initWithContentRect:rect styleMask:NSWindowStyleMaskTitled |
            NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
            backing:NSBackingStoreBuffered defer:NO];
        window.title=@"Blunder   /   Model Studio";
        window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
        window.contentMinSize=NSMakeSize(850,740);
        Studio *studio=[[Studio alloc] initWithFrame:rect];
        window.contentView=studio;
    export.target=studio;
        window.delegate=studio;
        [studio prepare];
        [window center];
        [window makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        [NSApp run];
    }
    return 0;
}
