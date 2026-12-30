// The Mac's side of compare.mjs: reads "strings phase frets... fingers..." a line and writes the hand's angles.
#import "../../native/hand_motion.h"
int main(void) { @autoreleasepool {
    if (!loadModels(nil) || !loadHand()) return 1;
    static BLHandMotion m; int strings; float phase;
    while (scanf("%d %f",&strings,&phase)==2) {
        int64_t frets[12]; uint8_t fingers[12]; int v;
        for (int i=0;i<12;i++) { scanf("%d",&v); frets[i]=v; }
        for (int i=0;i<12;i++) { scanf("%d",&v); fingers[i]=v; }
        sampleHand(&m,strings==4 ? &concert : &guitar,frets,fingers,phase,YES,NO,0);
        for (int i=0;i<HandAngles;i++) printf("%.6f ",m.shown.pose.a[i]);
        printf("%d %d\n",m.shown.valid,m.snapped);
    }
} }
