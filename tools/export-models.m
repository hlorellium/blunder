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
static int accessor(Out *o, NSData *d, int kind, int count, NSString *type, int target, NSDictionary *range) {
    NSNumber *had=o->shapes[d];
    if (had) return had.intValue;
    while (o->bin.length%4) [o->bin appendBytes:"\0" length:1];
    [o->views addObject:@{@"buffer":@0,@"byteOffset":@(o->bin.length),@"byteLength":@(d.length),@"target":@(target)}];
    [o->bin appendData:d];
    NSMutableDictionary *a=[@{@"bufferView":@(o->views.count-1),@"componentType":@(kind),@"count":@(count),@"type":type} mutableCopy];
    [a addEntriesFromDictionary:range];
    [o->accessors addObject:a];
    o->shapes[d]=@(o->accessors.count-1);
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
    if (!simd_equal(m,matrix_identity_float4x4)) {
        NSMutableArray *v=[NSMutableArray array];
        for (int c=0;c<4;c++) for (int r=0;r<4;r++) [v addObject:@(m.columns[c][r])];
        node[@"matrix"]=v;
    }
    SCNGeometry *g=n.geometry;
    if (g) {
        SCNGeometrySource *at=[g geometrySourcesForSemantic:SCNGeometrySourceSemanticVertex].firstObject;
        SCNGeometrySource *normal=[g geometrySourcesForSemantic:SCNGeometrySourceSemanticNormal].firstObject;
        NSData *p=numbers(at,3), *index=triangles(g);
        const float *v=p.bytes; int count=(int)at.vectorCount;
        if (!count || !index.length) { fprintf(stderr,"A part came out empty: %s\n",g.className.UTF8String); exit(1); }
        float lo[3]={INFINITY,INFINITY,INFINITY}, hi[3]={-INFINITY,-INFINITY,-INFINITY};
        for (int i=0;i<count;i++) for (int k=0;k<3;k++) { lo[k]=fminf(lo[k],v[3*i+k]); hi[k]=fmaxf(hi[k],v[3*i+k]); }
        int paint=[[g.firstMaterial valueForKey:@"blId"] intValue];
        int a=accessor(o,p,5126,count,@"VEC3",34962,@{@"min":@[@(lo[0]),@(lo[1]),@(lo[2])],@"max":@[@(hi[0]),@(hi[1]),@(hi[2])]});
        int b=accessor(o,numbers(normal,3),5126,count,@"VEC3",34962,nil);
        int i=accessor(o,narrow(index,count),count>65535 ? 5125 : 5123,(int)index.length/4,@"SCALAR",34963,nil);
        [o->meshes addObject:@{@"primitives":@[@{@"attributes":@{@"POSITION":@(a),@"NORMAL":@(b)},@"indices":@(i),@"material":@(material(o,paint,nylon))}]}];
        node[@"mesh"]=@(o->meshes.count-1);
    }
    NSMutableArray *children=[NSMutableArray array];
    for (SCNNode *c in n.childNodes) [children addObject:@(add(o,c,nylon))];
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
