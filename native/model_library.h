#import "instrument_layout.h"

// A packaged app reads one compiled catalog. Running from source also
// supports the text version for the built-in profiles and materials.
static NSDictionary *modelLibrary;
static unsigned modelRevision;
static simd_float4 surfacePalette[2][32];

static NSArray<NSString *> *materialNames(BOOL nylon) {
    NSString *wire=nylon ? @"nylon" : @"steel";
    return @[@"", @"fingerboard", @"bone", @"nickel", @"pearl", @"rosewood",
             @"lacquer", @"chrome", @"spruce", @"binding",
             wire,wire,wire,wire,wire,wire, @"ebony", @"shell", @"cream", @"chrome",
             @"skin", @"linen", @"cuff", @"trim", @"chrome", @"chrome", @"chrome",
             @"chrome", @"chrome", @"chrome", @"pick", @"pick"];
}

static BOOL loadModels(NSString *file) {
    NSDictionary *lib=nil;
    if (file) lib=[NSDictionary dictionaryWithContentsOfFile:file];
    else {
        NSURL *url=[NSBundle.mainBundle URLForResource:@"models" withExtension:@"plist"];
        if (url) lib=[NSDictionary dictionaryWithContentsOfURL:url];
        else {
            NSData *source=[NSData dataWithContentsOfFile:@"assets/models.json"];
            if (source) lib=[NSJSONSerialization JSONObjectWithData:source options:0 error:nil];
        }
    }
    if ([lib[@"version"] intValue]!=1) return NO;
    simd_float4 palette[2][32]={0};
    for (int k=0;k<2;k++) {
        NSDictionary *profile=lib[k ? @"concert" : @"guitar"];
        if (![profile[@"outline"] count] || [profile[@"size"] count]!=3) return NO;
        for (NSArray *curve in profile[@"outline"]) if (curve.count!=6) return NO;
        NSArray *names=materialNames(k);
        for (int i=1;i<32;i++) {
            NSArray *entry=lib[@"materials"][names[i]];
            unsigned color;
            if (entry.count!=2 || ![[NSScanner scannerWithString:entry[0]] scanHexInt:&color]) return NO;
            palette[k][i]=(simd_float4){(color>>16)/255.f,((color>>8)&255)/255.f,(color&255)/255.f,[entry[1] floatValue]};
        }
    }
    memcpy(surfacePalette,palette,sizeof palette);
    modelLibrary=lib;
    modelRevision++;
    return YES;
}

static NSDictionary *instrumentSpec(const BLLayout *l) {
    if (!modelLibrary && !loadModels(nil)) NSLog(@"Missing model catalog");
    return modelLibrary[l==&concert ? @"concert" : @"guitar"];
}
