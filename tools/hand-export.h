// A portable preview of the selected motion. GLB uses linear skinning. The
// lesson renderer still uses dual quaternions with the same rest-space shapes.
#import "../native/hand_skin.h"
#import "../native/hand_motion.h"

static NSArray *triple(V v) { return @[@(v.x),@(v.y),@(v.z)]; }

@interface HandGLB : NSObject {
    NSMutableData *_bin;
    NSMutableArray *_views, *_accessors, *_samplers, *_channels;
    NSNumber *_time;
}
- (NSData *)motion:(const BLHandMotion *)motion name:(NSString *)name;
@end

@implementation HandGLB
- (NSNumber *)append:(const void *)src count:(int)count type:(NSString *)type format:(int)format {
    int width=[@{@"SCALAR":@1,@"VEC2":@2,@"VEC3":@3,@"VEC4":@4,@"MAT4":@16}[type] intValue];
    NSUInteger size=count*width*(format==5121 ? 1 : 4);
    NSNumber *slot=@(_views.count);
    [_views addObject:@{@"buffer":@0,@"byteOffset":@(_bin.length),@"byteLength":@(size)}];
    [_bin appendBytes:src length:size];
    NSMutableDictionary *a=[@{@"bufferView":slot,@"count":@(count),@"type":type,@"componentType":@(format)} mutableCopy];
    if (width==3) {
        V low=INFINITY, high=-INFINITY;
        const float *p=src;
        for (int i=0;i<count;i++,p+=3) {
            V v=xyz(p[0],p[1],p[2]);
            low=simd_min(low,v); high=simd_max(high,v);
        }
        a[@"min"]=triple(low); a[@"max"]=triple(high);
    }
    [_accessors addObject:a];
    return slot;
}
- (void)track:(int)node path:(NSString *)path values:(NSNumber *)values {
    [_channels addObject:@{@"sampler":@(_samplers.count),@"target":@{@"node":@(node),@"path":path}}];
    [_samplers addObject:@{@"input":_time,@"output":values}];
}
- (NSData *)motion:(const BLHandMotion *)motion name:(NSString *)name {
    NSString *license=[NSString stringWithContentsOfFile:@"hand/LICENSE.md" encoding:NSUTF8StringEncoding error:nil];
    if (!license || !motion->from.valid || !motion->to.valid) return nil;
    _bin=[NSMutableData data];
    _views=[NSMutableArray array]; _accessors=[NSMutableArray array];
    _samplers=[NSMutableArray array]; _channels=[NSMutableArray array];
    enum { Frames=61, Mesh=HandJoints };
    float times[Frames], wrist[Frames][3], flex[Frames][HandJoints];
    simd_float4 rotation[HandJoints][Frames];
    int parent[HandJoints];
    parent[WristJoint]=-1;
    NSArray *digits=@[@"Index",@"Middle",@"Ring",@"Little",@"Thumb"];
    NSMutableDictionary *labels=[@{@(WristJoint):@"Wrist"} mutableCopy];
    for (int i=0;i<5;i++) {
        int up=WristJoint;
        for (int k=i==Thumb ? 3 : 4;k>=0;k--) {
            int j=bone[i][k];
            parent[j]=up;
            labels[@(j)]=[NSString stringWithFormat:@"%@ %@",digits[i],@[@"tip",@"distal",@"middle",@"base",@"palm"][k]];
            up=j;
        }
    }
    NSMutableArray *stops=[NSMutableArray array];
    BLHandMotion sample=*motion;
    for (int i=0;i<Frames;i++) {
        float t=(float)i/(Frames-1);
        sampleHand(&sample,motion->layout,motion->frets,motion->fingers,t,YES,NO,0);
        // Never introduce an interpolated path across a safety cut.
        if (sample.snapped || !sample.shown.valid) return nil;
        NSMutableArray *frets=[NSMutableArray array];
        for (int s=0;s<motion->layout->strings;s++) [frets addObject:@(handContact(&sample,s).stop)];
        [stops addObject:frets];
        times[i]=2*t;
        BLBones *b=&sample.shown.bones;
        handFlex(b,flex[i]);
        V pos=.01f*b->joint[WristJoint].p;
        memcpy(wrist[i],&pos,12);
        for (int j=0;j<HandJoints;j++) {
            Frame f=b->joint[j];
            if (parent[j]>=0) f=within(undo(b->joint[parent[j]]),f);
            simd_float4 q=simd_normalize(f.q).vector;
            if (i && simd_dot(q,rotation[j][i-1])<0) q=-q;
            rotation[j][i]=q;
        }
    }
    _time=[self append:times count:Frames type:@"SCALAR" format:5126];
    _accessors[_time.intValue][@"min"]=@[@0]; _accessors[_time.intValue][@"max"]=@[@2];
    [self track:WristJoint path:@"translation" values:[self append:wrist count:Frames type:@"VEC3" format:5126]];
    NSMutableArray *nodes=[NSMutableArray array], *joints=[NSMutableArray array];
    simd_float4x4 inverse[HandJoints];
    for (int j=0;j<HandJoints;j++) {
        [joints addObject:@(j)];
        Frame rest=parent[j]<0 ? handModel.rest[j] : handModel.local[j];
        simd_float4 q=rest.q.vector;
        NSMutableDictionary *node=[@{@"name":labels[@(j)],@"translation":triple(.01f*rest.p),
            @"rotation":@[@(q.x),@(q.y),@(q.z),@(q.w)]} mutableCopy];
        NSMutableArray *children=[NSMutableArray array];
        for (int k=0;k<HandJoints;k++) if (parent[k]==j) [children addObject:@(k)];
        if (children.count) node[@"children"]=children;
        [nodes addObject:node];
        inverse[j]=simd_matrix4x4(handModel.away[j].q);
        inverse[j].columns[3]=simd_make_float4(.01f*handModel.away[j].p,1);
        [self track:j path:@"rotation" values:[self append:rotation[j] count:Frames type:@"VEC4" format:5126]];
    }
    [nodes addObject:@{@"name":@"Left hand",@"mesh":@0,@"skin":@0}];
    NSNumber *bind=[self append:inverse count:HandJoints type:@"MAT4" format:5126];
    int count=handModel.corners;
    NSUInteger firstAttribute=_views.count;
    NSMutableData *buffer=[NSMutableData dataWithLength:count*16];
    float *data=buffer.mutableBytes;
    for (int i=0;i<count;i++) for (int k=0;k<3;k++) data[i*3+k]=handModel.point[handModel.corner[i].point].at[k]*handSize*.01f;
    NSNumber *positions=[self append:data count:count type:@"VEC3" format:5126];
    for (int i=0;i<count;i++) {
        const HandPoint *point=&handModel.point[handModel.corner[i].point];
        for (int k=0;k<4;k++) data[i*4+k]=point->weight[k]*(1.f/65535.f);
    }
    NSNumber *weights=[self append:data count:count type:@"VEC4" format:5126];
    for (int i=0;i<count;i++) {
        const HandPoint *point=&handModel.point[handModel.corner[i].point];
        for (int k=0;k<4;k++) ((uint8_t *)data)[i*4+k]=point->weight[k] ? point->joint[k] : 0;
    }
    NSNumber *ids=[self append:data count:count type:@"VEC4" format:5121];
    for (int i=0;i<count;i++) { data[i*2]=handCornerU(&handModel.corner[i]); data[i*2+1]=handCornerV(&handModel.corner[i]); }
    NSNumber *uv=[self append:data count:count type:@"VEC2" format:5126];
    // Share normals across the UV seam. Other glTF viewers can shade the rest surface directly.
    NSMutableData *surface=[NSMutableData dataWithLength:handModel.points*sizeof(V)*2];
    V *at=surface.mutableBytes, *normals=at+handModel.points;
    BLBones restBones={0};
    memcpy(restBones.joint,handModel.rest,sizeof handModel.rest);
    deformHand(&restBones,at,normals);
    for (int i=0;i<count;i++) {
        V v=normals[handModel.corner[i].point];
        v=simd_length_squared(v)>1e-10f ? simd_normalize(v) : xyz(0,0,1);
        memcpy(data+3*i,&v,12);
    }
    NSNumber *normal=[self append:data count:count type:@"VEC3" format:5126];
    NSNumber *triangles=[self append:handModel.index count:handModel.triangles*3 type:@"SCALAR" format:5123];
    const BLContour *shape=handContours();
    NSMutableArray *targets=[NSMutableArray array], *names=[NSMutableArray array], *defaults=[NSMutableArray array];
    float curves[HandJoints+1][Frames];
    for (int j=-1;j<HandJoints;j++) {
        BOOL active=NO;
        for (int i=0;i<count;i++) {
            BLContour c=shape[handModel.corner[i].point];
            V v=j<0 ? c.taper : c.joint==j ? c.bend : xyz(0,0,0);
            active|=simd_length_squared(v)>0;
            v*=.01f;
            memcpy(data+3*i,&v,12);
        }
        if (!active) continue;
        for (int i=0;i<Frames;i++) curves[targets.count][i]=j<0 ? fingerTaper : flex[i][j];
        [defaults addObject:j<0 ? @(fingerTaper) : @0];
        [names addObject:j<0 ? @"Finger taper" : labels[@(j)]];
        [targets addObject:@{@"POSITION":[self append:data count:count type:@"VEC3" format:5126]}];
    }
    for (NSUInteger i=firstAttribute;i<_views.count;i++) {
        NSMutableDictionary *view=[_views[i] mutableCopy];
        view[@"target"]=i==triangles.integerValue ? @34963 : @34962;
        _views[i]=view;
    }
    float track[Frames*(HandJoints+1)];
    int n=0;
    for (int i=0;i<Frames;i++) for (int k=0;k<targets.count;k++) track[n++]=curves[k][i];
    [self track:Mesh path:@"weights" values:[self append:track count:n type:@"SCALAR" format:5126]];
    NSDictionary *prim=@{@"indices":triangles,@"material":@0,@"targets":targets,
        @"attributes":@{@"POSITION":positions,@"TEXCOORD_0":uv,@"NORMAL":normal,@"WEIGHTS_0":weights,@"JOINTS_0":ids}};
    NSDictionary *context=@{@"instrument":motion->layout==&concert ? @"concert" : @"guitar",
        @"wrist":@(WristJoint),@"stops":stops};
    NSDictionary *doc=@{@"asset":@{@"version":@"2.0",@"copyright":license},
        @"scene":@0,@"scenes":@[@{@"nodes":@[@(WristJoint),@(Mesh)]}],@"nodes":nodes,
        @"skins":@[@{@"joints":joints,@"skeleton":@(WristJoint),@"inverseBindMatrices":bind}],
        @"meshes":@[@{@"primitives":@[prim],@"weights":defaults,@"extras":@{@"targetNames":names}}],
        @"materials":@[@{@"name":@"skin",@"pbrMetallicRoughness":@{@"metallicFactor":@0,
            @"baseColorFactor":@[@.94,@.62,@.44,@1]}}],
        @"animations":@[@{@"name":name,@"channels":_channels,@"samplers":_samplers,@"extras":@{@"blunder":context}}],
        @"accessors":_accessors,@"bufferViews":_views,@"buffers":@[@{@"byteLength":@(_bin.length)}]};
    NSMutableData *json=[[NSJSONSerialization dataWithJSONObject:doc options:0 error:nil] mutableCopy];
    if (!json) return nil;
    while (json.length%4) [json appendBytes:" " length:1];
    uint32_t head[]={0x46546c67,2,(uint32_t)(28+json.length+_bin.length),(uint32_t)json.length,0x4e4f534a};
    uint32_t bin[]={(uint32_t)_bin.length,0x004e4942};
    NSMutableData *glb=[NSMutableData dataWithBytes:head length:sizeof head];
    [glb appendData:json]; [glb appendBytes:bin length:sizeof bin]; [glb appendData:_bin];
    return glb;
}
@end
