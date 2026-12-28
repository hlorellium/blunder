// Files dropped on the window or picked from a panel (see bring.blood). Everything runs on the main thread.
#import <AppKit/AppKit.h>

void *blood_mac_nswindow(uint64_t host);

static NSMutableArray<NSString *> *came;
static BOOL over;

static void bring(NSArray<NSURL *> *urls) {
    if (!came) came=[NSMutableArray array];
    // A line break in a name would split it in two, and no song needs one.
    for (NSURL *u in urls) if (u.fileURL && u.path && ![u.path containsString:@"\n"]) [came addObject:u.path];
}

// Lies over everything and lets clicks through. Drags are found by what a view has registered for, not by hitTest.
@interface BLDrop : NSView
@end
@implementation BLDrop
- (NSView *)hitTest:(NSPoint)p { return nil; }
- (NSArray<NSURL *> *)files:(id<NSDraggingInfo>)d {
    return [d.draggingPasteboard readObjectsForClasses:@[NSURL.class] options:@{NSPasteboardURLReadingFileURLsOnlyKey:@YES}];
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)d {
    over=[self files:d].count>0;
    return over ? NSDragOperationCopy : NSDragOperationNone;
}
- (void)draggingExited:(id<NSDraggingInfo>)d { over=NO; }
- (void)draggingEnded:(id<NSDraggingInfo>)d { over=NO; }
- (BOOL)performDragOperation:(id<NSDraggingInfo>)d {
    NSArray *urls=[self files:d];
    over=NO;
    bring(urls);
    return urls.count>0;
}
@end

static BLDrop *drop;

int32_t blunder_bring_watch(uint64_t host) {
    @autoreleasepool {
        NSView *root=((__bridge NSWindow *)blood_mac_nswindow(host)).contentView;
        if (!root) return 0;
        if (drop.superview!=root) {
            [drop removeFromSuperview];
            drop=[[BLDrop alloc] initWithFrame:root.bounds];
            drop.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
            [drop registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
            over=NO;
        }
        // The guitar comes and goes. This stays in front of it.
        if (root.subviews.lastObject!=drop) [root addSubview:drop positioned:NSWindowAbove relativeTo:nil];
        return over;
    }
}

void blunder_bring_choose(void) {
    @autoreleasepool {
        NSOpenPanel *panel=[NSOpenPanel openPanel];
        panel.canChooseDirectories=YES;
        panel.allowsMultipleSelection=YES;
        panel.message=@"Choose song files, or a folder of them.";
        panel.prompt=@"Add";
        if ([panel runModal]==NSModalResponseOK) bring(panel.URLs);
    }
}

int32_t blunder_bring_pending(void) { return came.count > 0 ? 1 : 0; }

uint64_t blunder_bring_take(uint8_t *out, uint64_t room) {
    @autoreleasepool {
        uint64_t n=0;
        while (came.count) {
            NSData *line=[[came[0] stringByAppendingString:@"\n"] dataUsingEncoding:NSUTF8StringEncoding];
            // What doesn't fit waits for the next call. A path longer than all the room never would.
            if (line.length>room) { [came removeObjectAtIndex:0]; continue; }
            if (n+line.length>room) break;
            memcpy(out+n,line.bytes,line.length);
            n+=line.length;
            [came removeObjectAtIndex:0];
        }
        return n;
    }
}
