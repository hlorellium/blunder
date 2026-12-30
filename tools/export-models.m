// Writes the guitar, the ukulele, the sleeve and the pick the app builds (native/model_kit.h) as GLB files, for the browser and for any 3D tool.
//   export-models models.plist out-folder
// Every part stays a node of its own, in centimetres and neck coordinates, as the lesson has them. `extras.paint` of a
// material is its number in native/materials.h, which is what the shader goes by.
#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import "../native/model_kit.h"
static BOOL calm(void) { return YES; }
#import "../native/scene.h"

typedef struct { NSMutableData *bin; NSMutableArray *views, *accessors, *meshes, *nodes, *materials; NSMutableDictionary *paints, *shapes; } Out;

// Equal numbers are written once: the pins, posts and dots are the same few shapes in many places.
static int accessor(Out *o, NSData *d, int kind, int count, NSString *type, int target, int stride, BOOL norm, NSDictionary *range) {
    NSArray *key=@[d,@(kind),@(count),type,@(target),@(stride),@(norm)];
    NSNumber *had=o->shapes[key];
    if (had) return had.intValue;
    while (o->bin.length%4) [o->bin appendBytes:"\0" length:1];
    NSMutableDictionary *view=[@{@"buffer":@0,@"byteOffset":@(o->bin.length),@"byteLength":@(d.length),@"target":@(target)} mutableCopy];
    if (stride) view[@"byteStride"]=@(stride);
    [o->views addObject:view];
    [o->bin appendData:d];
    NSMutableDictionary *a=[@{@"bufferView":@(o->views.count-1),@"componentType":@(kind),@"count":@(count),@"type":type} mutableCopy];
    if (norm) a[@"normalized"]=@YES;
    if (range) [a addEntriesFromDictionary:range];
    [o->accessors addObject:a];
    o->shapes[key]=@(o->accessors.count-1);
    return (int)o->accessors.count-1;
}

static NSData *numbers(SCNGeometrySource *s, int size) {
    NSMutableData *d=[NSMutableData dataWithLength:s.vectorCount*size*4];
    float *to=d.mutableBytes;
    const char *from=(const char *)s.data.bytes+s.dataOffset;
    for (NSInteger i=0;i<s.vectorCount;i++) for (int k=0;k<size;k++) {
        const char *p=from+i*s.dataStride+k*s.bytesPerComponent;
        to[i*size+k]=k>=s.componentsPerVector ? 0 : s.bytesPerComponent==8 ? (float)*(const double *)p : *(const float *)p;
    }
    return d;
}

// Welds exact duplicate (position, normal) pairs and drops unreferenced vertices. 100% lossless.
static void weld(NSData **pos, NSData **norm, NSData **idx, int *countOut) {
    int n=(int)((*pos).length/12), ni=(int)((*idx).length/4);
    const float *p=(*pos).bytes, *no=(*norm).bytes;
    const uint32_t *in=(*idx).bytes;
    int cap=1; while (cap<n*2) cap<<=1;
    int *table=malloc(cap*sizeof(int));
    memset(table,-1,cap*sizeof(int));
    int *remap=malloc(n*sizeof(int));
    memset(remap,-1,n*sizeof(int));
    NSMutableData *op=[NSMutableData dataWithCapacity:(*pos).length], *on=[NSMutableData dataWithCapacity:(*norm).length];
    NSMutableData *oi=[NSMutableData dataWithLength:(*idx).length];
    uint32_t *outI=oi.mutableBytes;
    int outCount=0;
    for (int k=0;k<ni;k++) {
        uint32_t v=in[k];
        if (remap[v]<0) {
            uint32_t key[6];
            memcpy(key,p+3*v,12); memcpy(key+3,no+3*v,12);
            // Canonicalize -0.0f to +0.0f so identical vertices hash equal.
            for (int c=0;c<6;c++) if (key[c]==0x80000000u) key[c]=0;
            uint32_t h=2166136261u;
            for (int c=0;c<6;c++) { h^=key[c]; h*=16777619u; }
            int slot=(int)(h&(uint32_t)(cap-1)), found=-1;
            const float *opF=op.bytes, *onF=on.bytes;
            while (table[slot]>=0) {
                int j=table[slot];
                uint32_t cmp[6];
                memcpy(cmp,opF+3*j,12); memcpy(cmp+3,onF+3*j,12);
                for (int c=0;c<6;c++) if (cmp[c]==0x80000000u) cmp[c]=0;
                if (!memcmp(key,cmp,24)) { found=j; break; }
                slot=(slot+1)&(cap-1);
            }
            if (found<0) {
                found=outCount++;
                [op appendBytes:p+3*v length:12];
                [on appendBytes:no+3*v length:12];
                table[slot]=found;
            }
            remap[v]=found;
        }
        outI[k]=(uint32_t)remap[v];
    }
    free(table); free(remap);
    *pos=op; *norm=on; *idx=oi; *countOut=outCount;
}

// Packs unit normals as 16-bit signed normalized vectors (4-byte aligned int16[4], stride 8).
static NSData *packNormals(NSData *norm, int count) {
    NSMutableData *d=[NSMutableData dataWithLength:(NSUInteger)count*8];
    const float *s=norm.bytes; int16_t *t=d.mutableBytes;
    for (int i=0;i<count;i++) {
        for (int k=0;k<3;k++) t[4*i+k]=(int16_t)lrintf(fminf(32767.f,fmaxf(-32767.f,s[3*i+k]*32767.f)));
        t[4*i+3]=0;
    }
    return d;
}

// Packs positions as 16-bit signed integers with a uniform scale + center translation (precision ~0.0015 cm).
static NSData *packPositions(NSData *pos, int count, const float center[3], float scale, int loQ[3], int hiQ[3]) {
    NSMutableData *d=[NSMutableData dataWithLength:(NSUInteger)count*8];
    const float *s=pos.bytes; int16_t *t=d.mutableBytes;
    loQ[0]=loQ[1]=loQ[2]=32767; hiQ[0]=hiQ[1]=hiQ[2]=-32767;
    float inv=1.f/scale;
    for (int i=0;i<count;i++) {
        for (int k=0;k<3;k++) {
            int q=(int)lrintf(fminf(32767.f,fmaxf(-32767.f,(s[3*i+k]-center[k])*inv)));
            t[4*i+k]=(int16_t)q;
            if (q<loQ[k]) loQ[k]=q;
            if (q>hiQ[k]) hiQ[k]=q;
        }
        t[4*i+3]=0;
    }
    return d;
}

static uint32_t indexAt(const void *p, NSInteger wide, NSInteger i) {
    return wide==1 ? ((const uint8_t *)p)[i] : wide==2 ? ((const uint16_t *)p)[i] : ((const uint32_t *)p)[i];
}

// 16 bits a corner where that is enough.
static NSData *narrow(NSData *d, int points) {
    if (points>65535) return d;
    NSMutableData *to=[NSMutableData dataWithLength:d.length/2];
    for (NSUInteger i=0;i<d.length/4;i++) ((uint16_t *)to.mutableBytes)[i]=((const uint32_t *)d.bytes)[i];
    return to;
}

static NSData *triangles(SCNGeometry *g) {
    NSMutableData *d=[NSMutableData data];
    for (SCNGeometryElement *e in g.geometryElements) {
        const void *p=e.data.bytes; NSInteger w=e.bytesPerIndex, n=e.primitiveCount;
        if (e.primitiveType==SCNGeometryPrimitiveTypeTriangles) {
            for (NSInteger i=0;i<3*n;i++) { uint32_t v=indexAt(p,w,i); [d appendBytes:&v length:4]; }
        } else if (e.primitiveType==SCNGeometryPrimitiveTypeTriangleStrip) {
            for (NSInteger i=0;i<n;i++) {
                uint32_t t[3]={indexAt(p,w,i),indexAt(p,w,i+1+(i&1)),indexAt(p,w,i+2-(i&1))};
                if (t[0]!=t[1] && t[1]!=t[2] && t[0]!=t[2]) [d appendBytes:t length:12];
            }
        } else { fprintf(stderr,"A shape is made of something else than triangles\n"); exit(1); }
    }
    return d;
}

static int material(Out *o, int paint, BOOL nylon) {
    NSNumber *known=o->paints[@(paint)];
    if (known) return known.intValue;
    simd_float4 c=surfacePalette[nylon][paint];
    float (^linear)(float)=^(float v) { return v<=.04045f ? v/12.92f : powf((v+.055f)/1.055f,2.4f); };
    [o->materials addObject:@{@"name":materialNames(nylon)[paint],@"doubleSided":@YES,@"extras":@{@"paint":@(paint)},
        @"pbrMetallicRoughness":@{@"baseColorFactor":@[@(linear(c.x)),@(linear(c.y)),@(linear(c.z)),@1],@"metallicFactor":@0,@"roughnessFactor":@(c.w)}}];
    o->paints[@(paint)]=@(o->materials.count-1);
    return (int)o->materials.count-1;
}

static int add(Out *o, SCNNode *n, BOOL nylon) {
    NSMutableDictionary *node=[NSMutableDictionary dictionary];
    if (n.name) node[@"name"]=n.name;
    simd_float4x4 m=n.simdTransform;
    SCNGeometry *g=n.geometry;
    NSMutableArray *children=[NSMutableArray array];
    for (SCNNode *c in n.childNodes) [children addObject:@(add(o,c,nylon))];
    if (g) {
        SCNGeometrySource *at=[g geometrySourcesForSemantic:SCNGeometrySourceSemanticVertex].firstObject;
        SCNGeometrySource *normal=[g geometrySourcesForSemantic:SCNGeometrySourceSemanticNormal].firstObject;
        NSData *p=numbers(at,3), *no=numbers(normal,3), *index=triangles(g);
        int count=(int)at.vectorCount;
        if (!count || !index.length) { fprintf(stderr,"A part came out empty: %s\n",g.className.UTF8String); exit(1); }
        weld(&p,&no,&index,&count);
        const float *v=p.bytes;
        float lo[3]={INFINITY,INFINITY,INFINITY}, hi[3]={-INFINITY,-INFINITY,-INFINITY};
        for (int i=0;i<count;i++) for (int k=0;k<3;k++) { lo[k]=fminf(lo[k],v[3*i+k]); hi[k]=fmaxf(hi[k],v[3*i+k]); }
        int paint=[[g.firstMaterial valueForKey:@"blId"] intValue];
        // Headstock wood grain (6) and domed metal caps/pegs (19, 24..29) read local position in centimetres.
        BOOL usesLocal=paint==6 || paint==19 || (paint>=24 && paint<30);
        float half=fmaxf(fmaxf(hi[0]-lo[0],hi[1]-lo[1]),hi[2]-lo[2])*.5f;
        int a;
        simd_float4x4 qMat=matrix_identity_float4x4;
        BOOL quantized=!usesLocal && half>1e-5f;
        if (quantized) {
            float center[3]={(lo[0]+hi[0])*.5f,(lo[1]+hi[1])*.5f,(lo[2]+hi[2])*.5f};
            float scale=half/32767.f;
            int loQ[3], hiQ[3];
            NSData *pq=packPositions(p,count,center,scale,loQ,hiQ);
            a=accessor(o,pq,5122,count,@"VEC3",34962,8,NO,@{@"min":@[@(loQ[0]),@(loQ[1]),@(loQ[2])],@"max":@[@(hiQ[0]),@(hiQ[1]),@(hiQ[2])]});
            qMat.columns[0]=(simd_float4){scale,0,0,0};
            qMat.columns[1]=(simd_float4){0,scale,0,0};
            qMat.columns[2]=(simd_float4){0,0,scale,0};
            qMat.columns[3]=(simd_float4){center[0],center[1],center[2],1};
        } else {
            a=accessor(o,p,5126,count,@"VEC3",34962,0,NO,@{@"min":@[@(lo[0]),@(lo[1]),@(lo[2])],@"max":@[@(hi[0]),@(hi[1]),@(hi[2])]});
        }
        int b=accessor(o,packNormals(no,count),5122,count,@"VEC3",34962,8,YES,nil);
        int i=accessor(o,narrow(index,count),count>65535 ? 5125 : 5123,(int)index.length/4,@"SCALAR",34963,0,NO,nil);
        [o->meshes addObject:@{@"primitives":@[@{@"attributes":@{@"POSITION":@(a),@"NORMAL":@(b)},@"indices":@(i),@"material":@(material(o,paint,nylon))}]}];
        int meshIx=(int)o->meshes.count-1;
        if (quantized && children.count) {
            NSMutableArray *qv=[NSMutableArray array];
            for (int c=0;c<4;c++) for (int r=0;r<4;r++) [qv addObject:@(qMat.columns[c][r])];
            [o->nodes addObject:@{@"matrix":qv,@"mesh":@(meshIx)}];
            [children addObject:@(o->nodes.count-1)];
        } else {
            if (quantized) m=simd_mul(m,qMat);
            node[@"mesh"]=@(meshIx);
        }
    }
    if (!simd_equal(m,matrix_identity_float4x4)) {
        NSMutableArray *v=[NSMutableArray array];
        for (int c=0;c<4;c++) for (int r=0;r<4;r++) [v addObject:@(m.columns[c][r])];
        node[@"matrix"]=v;
    }
    if (children.count) node[@"children"]=children;
    [o->nodes addObject:node];
    return (int)o->nodes.count-1;
}

// SceneKit cuts out a profile and rounds a box only when it is drawn, so everything is drawn once before it is read.
static void drawOnce(SCNNode *model) {
    SCNScene *scene=[SCNScene scene];
    [scene.rootNode addChildNode:model];
    SCNNode *eye=[SCNNode node];
    eye.camera=[SCNCamera camera]; eye.camera.usesOrthographicProjection=YES; eye.camera.orthographicScale=80; eye.camera.zFar=400;
    eye.simdPosition=xyz(35,0,200);
    [scene.rootNode addChildNode:eye];
    SCNRenderer *r=[SCNRenderer rendererWithDevice:MTLCreateSystemDefaultDevice() options:nil];
    r.scene=scene; r.pointOfView=eye;
    [r prepareObject:scene shouldAbortBlock:nil];
    [r snapshotAtTime:0 withSize:CGSizeMake(256,256) antialiasingMode:SCNAntialiasingModeNone];
}

static BOOL save(const BLLayout *l, NSString *file) {
    Out o={[NSMutableData data],[NSMutableArray array],[NSMutableArray array],[NSMutableArray array],[NSMutableArray array],[NSMutableArray array],[NSMutableDictionary dictionary],[NSMutableDictionary dictionary]};
    SCNNode *model;
    if (l) {
        model=buildInstrument([SCNNode node],l);
        model.name=l==&concert ? @"ukulele" : @"guitar";
    } else {
        // What belongs to the player: the sleeve, which `BLArm` puts on the wrist, and the pick.
        model=[SCNNode node];
        model.name=@"player";
        __unused BLArm *arm=[[BLArm alloc] initIn:model];
        profile(model,pickOutline(),1.05,.13,.04,pigment(Pick)).name=@"pick";
        for (SCNNode *n in [model childNodesPassingTest:^BOOL(SCNNode *n, BOOL *stop) { return n.hidden; }]) n.hidden=NO;
    }
    drawOnce(model);
    int root=add(&o,model,l==&concert);
    while (o.bin.length%4) [o.bin appendBytes:"\0" length:1];
    NSDictionary *doc=@{@"asset":@{@"version":@"2.0",@"generator":@"Blunder tools/export-models.m",@"extras":@{@"units":@"centimetres"}},
        @"extensionsUsed":@[@"KHR_mesh_quantization"],@"extensionsRequired":@[@"KHR_mesh_quantization"],
        @"scene":@0,@"scenes":@[@{@"nodes":@[@(root)]}],@"nodes":o.nodes,@"meshes":o.meshes,@"materials":o.materials,
        @"accessors":o.accessors,@"bufferViews":o.views,@"buffers":@[@{@"byteLength":@(o.bin.length)}]};
    NSMutableData *json=[[NSJSONSerialization dataWithJSONObject:doc options:NSJSONWritingSortedKeys error:nil] mutableCopy];
    while (json.length%4) [json appendBytes:" " length:1];
    uint32_t head[]={0x46546C67,2,(uint32_t)(28+json.length+o.bin.length),(uint32_t)json.length,0x4E4F534A}, body[]={(uint32_t)o.bin.length,0x004E4942};
    NSMutableData *glb=[NSMutableData dataWithBytes:head length:20];
    [glb appendData:json]; [glb appendBytes:body length:8]; [glb appendData:o.bin];
    printf("%s: %lu parts, %lu materials, %lu bytes\n",file.lastPathComponent.UTF8String,o.meshes.count,o.materials.count,glb.length);
    return [glb writeToFile:file atomically:YES];
}

// The numbers and letters that lie on the strings, in the Mac's own lettering.
static BOOL saveMarks(NSString *file) {
    NSBitmapImageRep *rep=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:markSide*markCount pixelsHigh:markSide bitsPerSample:8
        samplesPerPixel:1 hasAlpha:NO isPlanar:NO colorSpaceName:NSDeviceWhiteColorSpace bytesPerRow:markSide*markCount bitsPerPixel:8];
    memcpy(rep.bitmapData,drawMarks().bytes,markSide*markSide*markCount);
    return [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:file atomically:YES];
}

// The colour and gloss of every paint, and the hand-tuned poses.
static BOOL saveCatalog(NSString *file) {
    NSMutableArray *palette=[NSMutableArray array], *held=[NSMutableArray array];
    for (int k=0;k<2;k++) {
        const BLLayout *l=k ? &concert : &guitar;
        for (int i=0;i<32;i++) for (int c=0;c<4;c++) [palette addObject:@(surfacePalette[k][i][c])];
        for (NSString *key in [[instrumentSpec(l)[@"poses"] allKeys] sortedArrayUsingSelector:@selector(compare:)]) {
            float a[28];
            if (!knownPose(l,key.UTF8String,a,28)) return NO;
            NSMutableArray *v=[NSMutableArray array];
            for (int i=0;i<28;i++) [v addObject:@(a[i])];
            [held addObject:@{@"strings":@(l->strings),@"key":key,@"pose":v}];
        }
    }
    return [[NSJSONSerialization dataWithJSONObject:@{@"palette":palette,@"poses":held} options:NSJSONWritingSortedKeys error:nil] writeToFile:file atomically:YES];
}

int main(int argc, const char **argv) { @autoreleasepool {
    if (argc!=3 || !loadModels(@(argv[1]))) { fprintf(stderr,"export-models models.plist out-folder\n"); return 1; }
    NSString *to=@(argv[2]);
    return save(&guitar,[to stringByAppendingPathComponent:@"guitar.glb"]) && save(&concert,[to stringByAppendingPathComponent:@"ukulele.glb"]) &&
        save(NULL,[to stringByAppendingPathComponent:@"player.glb"]) && saveMarks([to stringByAppendingPathComponent:@"marks.png"]) &&
        saveCatalog([to stringByAppendingPathComponent:@"catalog.json"]) ? 0 : 1;
} }
