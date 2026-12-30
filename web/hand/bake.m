// Every shape on stdin, in every place its fingers stand beside another one, solved by the Mac. Part `n` of 4.
//   strings frets... fingers... a line; writes strings, frets, fingers, back, whether it holds, and the angles as raw `Solved`.
#import "../../native/hand_motion.h"
typedef struct { int strings; int8_t fret[6], finger[6]; float back[4]; int valid; float a[28]; } Solved;
int main(int argc, char **argv) { @autoreleasepool {
    if (argc!=2 || !loadModels(nil) || !loadHand()) return 1;
    static struct { int strings; int64_t frets[6]; uint8_t fingers[6]; } shape[256];
    int n=0, v, found=0, part=atoi(argv[1]);
    while (n<256 && scanf("%d",&shape[n].strings)==1) {
        for (int i=0;i<6;i++) { scanf("%d",&v); shape[n].frets[i]=v; }
        for (int i=0;i<6;i++) { scanf("%d",&v); shape[n].fingers[i]=v; }
        n++;
    }
    for (int a=0;a<n;a++) {
        const BLLayout *l=shape[a].strings==4 ? &concert : &guitar;
        float had[256][4]; int kinds=0;
        for (int b=0;b<n;b++) for (int second=0;second<2;second++) if (shape[b].strings==shape[a].strings) {
            int64_t frets[12]; uint8_t fingers[12]; float back[2][4];
            memcpy(frets+6*second,shape[a].frets,48); memcpy(frets+6*!second,shape[b].frets,48);
            memcpy(fingers+6*second,shape[a].fingers,6); memcpy(fingers+6*!second,shape[b].fingers,6);
            placeFingers(l,frets,fingers,back);
            BOOL old=NO;
            for (int k=0;k<kinds && !old;k++) { old=YES; for (int j=0;j<4;j++) old&=fabsf(had[k][j]-back[second][j])<1e-4f; }
            if (old || kinds>=256) continue;
            memcpy(had[kinds++],back[second],16);
            if (found++%4!=part) continue;
            BLGrip g=grip(l,shape[a].frets,shape[a].fingers,back[second]);
            Solved s={.strings=l->strings,.valid=g.valid};
            for (int i=0;i<l->strings;i++) { s.fret[i]=MAX(0,shape[a].frets[i]); s.finger[i]=shape[a].fingers[i]; }
            memcpy(s.back,back[second],16); memcpy(s.a,g.pose.a,sizeof s.a);
            fwrite(&s,sizeof s,1,stdout);
        }
    }
} }
