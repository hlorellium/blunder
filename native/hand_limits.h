// Hard stops for this rig, in degrees. The preferences in judge() act inside
// this envelope. Project every trial step, including lifted transition poses.
static simd_float2 jointRange(int i) {
    static const float low[]={-23,-6,0,0, -45,-40,-35,-8,-22,0};
    static const float high[]={23,85,100,65, 45,40,35,55,60,18};
    int k=i<22 ? (i-6)%4 : i-18;
    return (simd_float2){low[k],high[k]};
}

static void limitPose(BLPose *p) {
    const float deg=M_PI/180;
    for (int i=6;i<HandAngles;i++) {
        simd_float2 range=jointRange(i);
        p->a[i]=fminf(range.y*deg,fmaxf(range.x*deg,p->a[i]));
    }
}

// One finger can cover a barre, but cannot fret two different positions
// or pass across an open string on its way to a second contact.
static BOOL possibleShape(const BLLayout *l, const int64_t *frets, const uint8_t *fingers) {
    for (int s=0;s<l->strings;s++) {
        int finger=fingers[s];
        if (frets[s]>l->frets || finger>4 || (frets[s]>0)!=(finger>0)) return NO;
        if (!finger) continue;
        for (int j=0;j<s;j++) if (fingers[j]==finger) {
            if (frets[j]!=frets[s]) return NO;
            for (int k=j+1;k<s;k++) if (frets[k]>=0 && frets[k]<frets[s]) return NO;
        }
    }
    return YES;
}

// Closest points on two finite bone segments. Include end caps even
// when parallel bones have no unique closest pair on the infinite lines.
static float boneGap(V a, V b, V c, V d) {
    V u=b-a, v=d-c, w=a-c;
    float uu=simd_dot(u,u), vv=simd_dot(v,v), uv=simd_dot(u,v);
    float uw=simd_dot(u,w), vw=simd_dot(v,w), det=uu*vv-uv*uv;
    float s=det>1e-6f ? simd_clamp((uv*vw-vv*uw)/det,0.f,1.f) : 0;
    float t=simd_clamp((uv*s+vw)/vv,0.f,1.f);
    s=simd_clamp((uv*t-uw)/uu,0.f,1.f);
    return simd_length(w+s*u-t*v);
}

static float fingerGap(const BLBones *b, int i, int j) {
    float gap=INFINITY;
    V a=b->pad[i];
    for (int k=1;k<=3;k++) {
        V end=b->joint[bone[i][k]].p, c=b->pad[j];
        for (int u=1;u<=3;u++) {
            V d=b->joint[bone[j][u]].p;
            gap=fminf(gap,boneGap(a,end,c,d));
            c=d;
        }
        a=end;
    }
    return gap;
}

static float barreGap(const BLBones *b, int i, V c) {
    V last=b->joint[bone[i][1]].p, mid=b->joint[bone[i][2]].p, root=b->joint[bone[i][3]].p;
    return fminf(toSegment(c,b->pad[i],last)-tipRadius[i],
                 fminf(toSegment(c,last,mid)-.92f*boneRadius[i],toSegment(c,mid,root)-boneRadius[i]));
}

// Check the solved skeleton independently of its score. Use the core of each
// finger for collision tests so soft tissue can compress against its neighbour.
static BOOL reachable(const BLLayout *l, const BLGrip *g) {
    BLPose p=g->pose;
    limitPose(&p);
    for (int k=0;k<HandAngles;k++)
        if (!isfinite(g->pose.a[k]) || p.a[k]!=g->pose.a[k]) return NO;
    const BLBones *b=&g->bones;
    V hand=b->joint[bone[1][3]].p-b->joint[WristJoint].p;
    if (-simd_dot(simd_normalize(hand),simd_normalize(forearm))<cosf(55*M_PI/180)) return NO;
    if (b->pad[Thumb].z>=-1 || outside(l,b->pad[Thumb])>tipRadius[Thumb]+.45f) return NO;
    for (int i=0;i<5;i++) {
        V pad=b->pad[i];
        if (!isfinite(simd_length_squared(pad)) || outside(l,pad)<.55f*tipRadius[i]) return NO;
        for (int k=1;k<=3;k++) {
            V a=b->joint[bone[i][k]].p, end=k==1 ? pad : b->joint[bone[i][k-1]].p;
            for (int t=0;t<4;t++) {
                V sample=a+(end-a)*(.25f*t);
                if (outside(l,sample)<.5f*boneRadius[i]) return NO;
            }
        }
        for (int j=0;j<i;j++)
            if (fingerGap(b,i,j)<.52f*(boneRadius[i]+boneRadius[j])) return NO;
        if (i==Thumb) continue;
        BLDigit digit=g->digit[i];
        if (!digit.fret) continue;
        if (digit.first==digit.last) {
            V target=digit.tip+xyz(0,0,tipRadius[i]-.06f);
            if (simd_distance(pad,target)>.2f) return NO;
        } else {
            for (int s=digit.first;s<=digit.last;s++) {
                V c=contact(l,s,digit.tip.x);
                float gap=barreGap(b,i,c);
                if (gap>.2f) return NO;
            }
        }
    }
    return YES;
}
