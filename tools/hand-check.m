// Run from the repository root so loadHand can find native/hand.bin.
#import "../native/hand_motion.h"
#import "../native/hand_skin.h"
#include <assert.h>

static void checkSurface(const BLGrip *g) {
    assert(g->valid);
    V *mesh=calloc(2*handModel.points,sizeof(V));
    V *normals=mesh+handModel.points;
    deformHand(&g->bones,mesh,normals);
    for (int k=0;k<handModel.points;k++) {
        assert(isfinite(simd_length_squared(mesh[k])));
        assert(isfinite(simd_length_squared(normals[k])));
    }
    for (int i=0;i<4;i++) if (g->digit[i].fret) {
        float closest=INFINITY;
        for (int k=0;k<handModel.points;k++) {
            int joint=handModel.point[k].joint[0];
            if (joint==bone[i][0] || joint==bone[i][1])
                closest=fminf(closest,simd_distance(mesh[k],g->digit[i].tip));
        }
        assert(closest<.1f); // nearest fingertip vertex within one millimetre
    }
    free(mesh);
}


static void checkBones(const BLBones *b) {
    for (int i=0;i<5;i++) for (int k=0;k<4;k++) {
        int u=bone[i][k], v=bone[i][k+1];
        float rest=simd_distance(handModel.rest[u].p,handModel.rest[v].p);
        assert(fabsf(simd_distance(b->joint[u].p,b->joint[v].p)-rest)<.001f);
    }
}

static void checkGrip(const BLHandMotion *m) {
    const BLGrip *g=&m->shown;
    checkBones(&g->bones);
    checkSurface(g);
    BLPose flat=g->pose;
    flat.a[PalmCup]=0;
    BLBones open=bend(&flat);
    assert(g->pose.a[PalmCup]>0 && simd_distance(open.pad[3],g->bones.pad[3])>.1f);
    assert(simd_distance(open.pad[0],g->bones.pad[0])<.001f);
    for (int i=0;i<4;i++) {
        if (!g->digit[i].fret) {
            assert(g->bones.pad[i].z-tipRadius[i]>.4f);
            continue;
        }
        BLStringContact c=handContact(m,g->digit[i].first);
        assert(c.finger==i+1 && c.stop==g->digit[i].fret);
        V target=c.at+xyz(0,0,tipRadius[i]-.06f);
        assert(simd_distance(target,g->bones.pad[i])<.18f);
    }
}

// Exercise the actual full and easy shapes, including barres, in book order.
static void checkBook(NSString *file, const BLLayout *l, int expected) {
    NSString *src=[NSString stringWithContentsOfFile:file encoding:NSUTF8StringEncoding error:nil];
    assert(src);
    NSRegularExpression *shape=[NSRegularExpression regularExpressionWithPattern:
        @"(?:full|easy): \"([0-9x]+) ([0-9]+)\"" options:0 error:nil];
    BLGrip previous={0};
    int count=0;
    for (NSTextCheckingResult *r in [shape matchesInString:src options:0 range:NSMakeRange(0,src.length)]) {
        NSString *frets=[src substringWithRange:[r rangeAtIndex:1]];
        NSString *ids=[src substringWithRange:[r rangeAtIndex:2]];
        if (frets.length!=l->strings) continue;
        assert(ids.length==l->strings);
        int64_t f[12]={0};
        uint8_t n[12]={0};
        float back[2][4];
        for (int i=0;i<l->strings;i++) {
            int c=[frets characterAtIndex:i];
            f[i]=c=='x' ? -1 : c-'0';
            n[i]=[ids characterAtIndex:i]-'0';
        }
        placeFingers(l,f,n,back);
        BLGrip g=grip(l,f,n,back[0]);
        if (!g.valid) NSLog(@"Unreachable grip %@",frets);
        assert(g.valid);
        if ([frets isEqual:@"x02210"] || [frets isEqual:@"xx0232"] ||
            [frets isEqual:@"2000"] || [frets isEqual:@"0003"]) assert(g.referenced);
        if (previous.valid) for (int frame=1;frame<20;frame++) {
            BLGrip between=interpolateGrip(l,previous,g,frame/20.f);
            if (!between.valid) NSLog(@"Invalid frame %d entering %@",frame,frets);
            assert(between.valid);
        }
        previous=g;
        count++;
    }
    assert(count==expected);
}

static void checkRejections(void) {
    BLHandMotion m={0};
    int64_t shape[12]={1,0,1,0,0,0};
    uint8_t ids[12]={1,0,1,0,0,0};
    assert(!possibleShape(&guitar,shape,ids)); // open string inside a barre
    shape[2]=2;
    assert(!possibleShape(&guitar,shape,ids)); // one finger across two frets
    shape[2]=18;
    ids[2]=4;
    sampleHand(&m,&guitar,shape,ids,-1,YES,NO,0);
    assert(!m.shown.valid && handContact(&m,2).stop==18);
    shape[2]=3;
    sampleHand(&m,&guitar,shape,ids,-1,YES,NO,1);
    assert(m.shown.valid);
    BLGrip bad=m.shown;
    bad.pose.a[8]=-1;
    assert(!reachable(&guitar,&bad));
    bad=m.shown;
    bad.bones.pad[2]=bad.bones.pad[1];
    assert(!reachable(&guitar,&bad));
    bad=m.shown;
    bad.bones.pad[Thumb]=xyz(3,0,-1);
    assert(!reachable(&guitar,&bad));
}

int main(void) {
    @autoreleasepool {
        assert(loadHand());
        BLHandMotion m={0};
        int64_t am[12]={-1,0,2,2,1,0};
        uint8_t fingers[12]={0,0,2,3,1,0};
        assert(sampleHand(&m,&guitar,am,fingers,-1,YES,NO,0));
        checkGrip(&m);
        assert(!sampleHand(&m,&guitar,am,fingers,-1,YES,NO,1));

        int64_t change[12]={2,0,0,0,-1,-1, 2,0,1,0,-1,-1};
        uint8_t digits[12]={2,0,0,0,0,0, 2,0,1,0,0,0};
        assert(sampleHand(&m,&concert,change,digits,0,YES,NO,2));
        checkGrip(&m);
        V anchor=m.shown.bones.pad[1];
        for (int frame=1;frame<=30;frame++) {
            assert(sampleHand(&m,&concert,change,digits,frame/30.f,YES,NO,2));
            assert(m.shown.valid);
            checkBones(&m.shown.bones);
            assert(simd_distance(anchor,m.shown.bones.pad[1])<.1f);
            assert(handContact(&m,0).stop==2);
            if (frame==15) assert(handContact(&m,2).stop==0);
        }
        checkGrip(&m);
        V index=m.shown.bones.pad[0];
        assert(sampleHand(&m,&concert,change,digits,-1,YES,NO,3));
        assert(simd_distance(index,m.shown.bones.pad[0])<.001f);
        assert(sampleHand(&m,&concert,change,digits,-1,YES,NO,3.4));
        checkGrip(&m);
        assert(sampleHand(&m,&concert,change,digits,-1,NO,NO,4));
        assert(handContact(&m,0).finger==2);
        assert(sampleHand(&m,&concert,change,digits,-1,YES,NO,5));
        assert(m.t==1);
        assert(sampleHand(&m,&concert,change,digits,1,YES,NO,6));
        assert(sampleHand(&m,&concert,change,digits,-1,YES,YES,7));
        assert(m.t==1 && !m.shown.digit[0].fret);
        const char *chords[]={"x32010 032010","xx0232 000132","320003 210003","022000 023000",
                              "0003 0003","0232 0132","2220 1230","0432 0321"};
        for (int k=0;k<8;k++) {
            const BLLayout *l=k<4 ? &guitar : &concert;
            int64_t shape[12]={0};
            uint8_t ids[12]={0};
            for (int i=0;i<l->strings;i++) {
                shape[i]=chords[k][i]=='x' ? -1 : chords[k][i]-'0';
                ids[i]=chords[k][l->strings+1+i]-'0';
            }
            sampleHand(&m,l,shape,ids,-1,YES,YES,8+k);
            checkSurface(&m.shown);
        }
        // A catalog reload invalidates the grip cache, including old poses.
        NSDictionary *original=modelLibrary;
        NSMutableDictionary *edited=[original mutableCopy];
        NSMutableDictionary *spec=[edited[@"guitar"] mutableCopy];
        spec[@"poses"]=@{};
        edited[@"guitar"]=spec;
        modelLibrary=edited;
        modelRevision++;
        assert(sampleHand(&m,&guitar,am,fingers,-1,YES,YES,17));
        assert(m.shown.valid && !m.shown.referenced);
        modelLibrary=original;
        modelRevision++;
        checkRejections();
        checkBook(@"chords.blood",&guitar,58);
        checkBook(@"chords.blood",&concert,51);
        puts("Hand checks passed");
    }
}
