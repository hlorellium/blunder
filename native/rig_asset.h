// Evaluate the dense buffers produced by assets/rig.py. No SceneKit or hand-specific conventions.
// Local geometry and transforms stay in metres until they leave the sampler.
#import <Foundation/Foundation.h>
#import <simd/simd.h>

typedef simd_float4x4 BLMatrix;
static simd_float3 rigXYZ(const float *p) { return simd_make_float3(p[0],p[1],p[2]); }

static NSData *sampleTrack(NSDictionary *track, float time, NSUInteger width) {
    NSData *keys=track[@"times"], *values=track[@"values"];
    const float *t=keys.bytes, *v=values.bytes;
    NSUInteger lo=0, hi=keys.length/4;
    while (lo+1<hi) {
        NSUInteger mid=(lo+hi)/2;
        if (time<t[mid]) hi=mid;
        else lo=mid;
    }
    const float *a=v+width*lo, *b=a+width;
    if (time<=t[lo] || hi==keys.length/4 || [track[@"step"] boolValue])
        return [NSData dataWithBytes:a length:width*4];
    float u=(time-t[lo])/(t[hi]-t[lo]);
    if ([track[@"path"] isEqual:@"rotation"]) {
        simd_quatf q,r;
        memcpy(&q,a,16); memcpy(&r,b,16);
        simd_quatf rotation=simd_normalize(simd_slerp(q,r,u));
        return [NSData dataWithBytes:&rotation length:16];
    }
    NSMutableData *out=[NSMutableData dataWithLength:width*4];
    float *result=out.mutableBytes;
    for (NSUInteger i=0;i<width;i++) result[i]=a[i]+u*(b[i]-a[i]);
    return out;
}

static BLMatrix localMatrix(NSDictionary *node) {
    BLMatrix m;
    if (node[@"matrix"]) {
        memcpy(&m,[node[@"matrix"] bytes],sizeof m);
        return m;
    }
    simd_quatf q;
    memcpy(&q,[node[@"rotation"] bytes],sizeof q);
    m=simd_matrix4x4(q);
    const float *s=[node[@"scale"] bytes];
    for (int i=0;i<3;i++) m.columns[i]*=s[i];
    m.columns[3]=simd_make_float4(rigXYZ([node[@"translation"] bytes]),1);
    return m;
}

static NSData *rigPositions(NSDictionary *part, NSData *weights, const BLMatrix *world) {
    NSData *rest=part[@"rest"];
    NSMutableData *out=[rest mutableCopy];
    float *p=out.mutableBytes;
    NSUInteger count=rest.length/12;
    const float *mix=weights.bytes;
    int k=0;
    for (NSData *delta in part[@"deltas"]) {
        float w=mix[k++];
        if (!w) continue;
        const float *d=delta.bytes;
        for (NSUInteger i=0;i<3*count;i++) p[i]+=w*d[i];
    }
    NSDictionary *skin=part[@"skin"];
    NSArray *joints=skin[@"joints"];
    NSMutableData *buffer=[NSMutableData dataWithLength:joints.count*sizeof(BLMatrix)];
    BLMatrix *palette=buffer.mutableBytes;
    for (NSUInteger i=0;i<joints.count;i++) {
        BLMatrix inverse;
        memcpy(&inverse,(const char *)[skin[@"bind"] bytes]+i*sizeof inverse,sizeof inverse);
        palette[i]=simd_mul(world[[joints[i] intValue]],inverse);
    }
    const uint16_t *ids=[part[@"joints"] bytes];
    const float *influence=[part[@"weights"] bytes];
    BLMatrix transform=world[[part[@"node"] intValue]];
    for (NSUInteger i=0;i<count;i++,p+=3) {
        simd_float4 point=simd_make_float4(rigXYZ(p),1), result=0;
        if (ids) {
            for (int j=0;j<4;j++) result+=influence[i*4+j]*simd_mul(palette[ids[i*4+j]],point);
        } else result=simd_mul(transform,point);
        p[0]=100*result.x; p[1]=100*result.y; p[2]=100*result.z;
    }
    return out;
}

// Clip and override are optional. Sampling is absolute, including on backward seeks.
static NSArray *sampleRig(NSDictionary *rig, NSArray *parts, NSDictionary *clip, float time,
                          NSDictionary *override, float weight, NSMutableData *transforms) {
    NSMutableArray *nodes=[NSMutableArray array];
    for (NSDictionary *n in rig[@"nodes"]) [nodes addObject:[n mutableCopy]];
    for (NSDictionary *track in clip[@"tracks"]) {
        NSMutableDictionary *n=nodes[[track[@"node"] intValue]];
        NSString *path=track[@"path"];
        n[path]=sampleTrack(track,time,[n[path] length]/4);
    }
    if (override) {
        NSMutableDictionary *n=nodes[[override[@"node"] intValue]];
        NSMutableData *weights=[n[@"weights"] mutableCopy];
        ((float *)weights.mutableBytes)[[override[@"index"] intValue]]=weight;
        n[@"weights"]=weights;
    }
    transforms.length=nodes.count*sizeof(BLMatrix);
    BLMatrix *world=transforms.mutableBytes;
    for (NSUInteger i=0;i<nodes.count;i++) {
        int parent=[nodes[i][@"parent"] intValue];
        BLMatrix local=localMatrix(nodes[i]);
        world[i]=parent<0 ? local : simd_mul(world[parent],local);
    }
    NSMutableArray *result=[NSMutableArray array];
    for (NSDictionary *part in parts) {
        NSMutableDictionary *entry=[part mutableCopy];
        NSData *weights=nodes[[part[@"node"] intValue]][@"weights"];
        entry[@"positions"]=rigPositions(part,weights,world);
        [result addObject:entry];
    }
    return result;
}
