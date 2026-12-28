// Saves a picture of the app's own window, to compare how it looks between versions (see tools/look.sh).
#import <AppKit/AppKit.h>
#import <ImageIO/ImageIO.h>
#include <dlfcn.h>

void *blood_mac_nswindow(uint64_t host);

// Returns 1 when the picture was written. The window has to be on screen, and may lie behind others.
int32_t blunder_look_save(uint64_t host, const uint8_t *path, size_t n) {
    @autoreleasepool {
        NSWindow *window=(__bridge NSWindow *)blood_mac_nswindow(host);
        // The replacement needs permission to record the screen, even for one's own window.
        CGImageRef (*grab)(CGRect,uint32_t,uint32_t,uint32_t)=dlsym(RTLD_DEFAULT,"CGWindowListCreateImage");
        if (!window || !grab) return 0;
        CGImageRef im=grab(CGRectNull,8 /* only this window */,(uint32_t)window.windowNumber,1 /* without its shadow */);
        if (!im) return 0;
        NSString *to=[[NSString alloc] initWithBytes:path length:n encoding:NSUTF8StringEncoding];
        CGImageDestinationRef out=CGImageDestinationCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:to],CFSTR("public.png"),1,NULL);
        int ok=0;
        if (out) { CGImageDestinationAddImage(out,im,NULL); ok=CGImageDestinationFinalize(out); CFRelease(out); }
        CGImageRelease(im);
        return ok;
    }
}
