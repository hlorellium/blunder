// Exercise both directions of the workbench interchange without a window or renderer.
#import "../native/model_kit.h"
#import "../native/rig_asset.h"
#import "hand-export.h"
#include <assert.h>

static void checkTriangle(NSDictionary *lib) {
    NSDictionary *rig=lib[@"rig"], *clip=rig[@"clips"][0];
    NSMutableData *world=[NSMutableData data];
    NSArray *(^frame)(float,NSDictionary *)=^NSArray *(float time, NSDictionary *shape) {
        return sampleRig(rig,lib[@"preview"],clip,time,shape,0,world);
    };
    // Parent translation, a 90 degree turn, and a half-strength local +X morph.
    NSArray *mid=frame(1,nil);
    assert(simd_distance(rigXYZ([mid[0][@"positions"] bytes]),xyz(100,150,0))<.001);
    SCNNode *root=importParts(mid);
    SCNNode *child=root.childNodes.firstObject;
    NSArray *end=frame(2,nil);
    assert(simd_distance(rigXYZ([end[0][@"positions"] bytes]),xyz(0,100,0))<.001);
    assert(updateParts(root,end)==root && root.childNodes.firstObject==child);
    for (NSArray *sample in @[frame(1,rig[@"shapes"][0]),frame(0,nil)])
        assert(simd_distance(rigXYZ([sample[0][@"positions"] bytes]),xyz(100,100,0))<.001);
    NSMutableDictionary *step=[clip[@"tracks"][0] mutableCopy];
    step[@"step"]=@YES;
    assert(*(const float *)sampleTrack(step,1.99,1).bytes==0);
    assert(*(const float *)sampleTrack(step,2,1).bytes==1);
}

static void checkHand(NSString *file, BOOL uke, BOOL write) {
    static const int64_t guitarFrets[12]={-1,0,2,2,1,0, -1,-1,0,2,3,2}, ukeFrets[12]={0,0,0,3,0,0, 2,0,0,0,0,0};
    static const uint8_t guitarIds[12]={0,0,2,3,1,0, 0,0,0,1,3,2}, ukeIds[12]={0,0,0,3,0,0, 2,0,0,0,0,0};
    BLHandMotion m={0};
    void (^sample)(BLHandMotion *,float)=^(BLHandMotion *motion,float t) {
        sampleHand(motion,uke ? &concert : &guitar,uke ? ukeFrets : guitarFrets,uke ? ukeIds : guitarIds,t,YES,NO,0);
    };
    sample(&m,0);
    if (write) {
        NSData *data=[[HandGLB new] motion:&m name:@"Round trip"];
        assert([data writeToFile:file atomically:YES]);
        m.from.valid=NO;
        assert(![[HandGLB new] motion:&m name:@"Invalid"]);
        return;
    }
    NSDictionary *lib=[NSDictionary dictionaryWithContentsOfFile:file];
    NSDictionary *rig=lib[@"rig"], *clip=rig[@"clips"][0], *lesson=clip[@"lesson"];
    assert([rig[@"joints"] count]==25 && [rig[@"shapes"] count]==13);
    assert([lesson[@"instrument"] isEqual:uke ? @"concert" : @"guitar"]);
    NSMutableData *world=[NSMutableData data];
    float worst=0;
    for (int i=0;i<=60;i++) @autoreleasepool {
        float t=(float)i/60;
        sample(&m,t);
        assert(m.shown.valid && !m.snapped);
        NSArray *frame=sampleRig(rig,lib[@"preview"],clip,2*t,nil,0,world);
        NSData *vertices=frame[0][@"positions"];
        assert(vertices.length==12*handModel.corners);
        const float *p=vertices.bytes;
        for (int k=0;k<handModel.corners;k++,p+=3) assert(isfinite(simd_length_squared(rigXYZ(p))));
        for (int s=0;s<m.layout->strings;s++) assert([lesson[@"stops"][i][s] intValue]==handContact(&m,s).stop);
        const BLMatrix *matrices=world.bytes;
        NSArray *ordered=frame[0][@"skin"][@"joints"];
        for (int j=0;j<HandJoints;j++) {
            BLMatrix transform=matrices[[ordered[j] intValue]];
            float error=simd_distance(100*transform.columns[3].xyz,m.shown.bones.joint[j].p);
            assert(error<.001f);
            worst=fmaxf(worst,error);
            assert(simd_distance(transform.columns[0].xyz,simd_act(m.shown.bones.joint[j].q,xyz(1,0,0)))<.001f);
        }
        if (i==30) {
            NSArray *override=sampleRig(rig,lib[@"preview"],clip,2*t,rig[@"shapes"][0],0,world);
            assert(![vertices isEqual:override[0][@"positions"]]);
        }
    }
    printf("%s · 61 frames × 25 joints · max error %.6f mm\n",uke ? "Concert" : "Guitar",10*worst);
}

int main(int argc, const char **argv) {
    @autoreleasepool {
        assert(argc==4 && loadModels(nil) && loadHand());
        NSString *dir=@(argv[1]);
        BOOL write=!strcmp(argv[2],"export");
        if (!write) checkTriangle([NSDictionary dictionaryWithContentsOfFile:@(argv[3])]);
        for (int uke=0;uke<=1;uke++) {
            NSString *file=[NSString stringWithFormat:@"%@/%d.%@",dir,uke,write ? @"glb" : @"plist"];
            checkHand(file,uke,write);
        }
    }
}
