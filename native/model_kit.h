#import "materials.h"
#import "neck_view.h"
#import "hand_surface.h"

static SCNNode *part(SCNNode *parent, SCNGeometry *g, SCNMaterial *m, V pos) {
    g.firstMaterial=m;
    SCNNode *n=[SCNNode nodeWithGeometry:g];
    n.simdPosition=pos;
    [parent addChildNode:n];
    return n;
}

static SCNNode *block(SCNNode *parent, V size, V pos, float bevel, SCNMaterial *mat) {
    SCNBox *b=[SCNBox boxWithWidth:size.x height:size.y length:size.z chamferRadius:bevel];
    b.chamferSegmentCount=5;
    return part(parent,b,mat,pos);
}

static void span(SCNNode *node, BLSpan s) {
    node.hidden=s.hidden;
    if (s.hidden) return;
    node.simdPosition=s.at;
    node.simdScale=s.size;
    node.simdOrientation=s.turn;
}

static SCNNode *rod(SCNNode *parent, V start, V end, float radius, SCNMaterial *m) {
    SCNCylinder *c=[SCNCylinder cylinderWithRadius:1 height:1];
    c.radialSegmentCount=32;
    SCNNode *n=part(parent,c,m,start);
    span(n,spanOf(start,end,radius));
    return n;
}

#import "imported_mesh.h"
#import "acoustic.h"

static NSBezierPath *boardOutline(const BLLayout *l, float grow) {
    const float end=l->boardEnd;
    NSBezierPath *path=[NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(0,-boardHalf(l,0)-grow)];
    [path lineToPoint:NSMakePoint(end,-boardHalf(l,end)-grow)];
    [path lineToPoint:NSMakePoint(end,boardHalf(l,end)+grow)];
    [path lineToPoint:NSMakePoint(0,boardHalf(l,0)+grow)];
    [path closePath];
    return path;
}

// A rounded D section that flares into the heel where it meets the body.
static V neckAt(const BLLayout *l, float x, float angle) {
    float heel=band(l->joint-6,l->joint,x);
    float half=boardHalf(l,x)-.02f;
    float depth=-neckBackZ-.5f+.10f*x/30+l->depth*heel*heel;
    float squeeze=1-.34f*heel*sinf(angle);
    return xyz(x,half*squeeze*cosf(angle),-.5f-depth*powf(sinf(angle),.82f));
}

static SCNGeometry *neckBack(const BLLayout *l) {
    enum { Rows=60, Sides=28, Stride=Sides+1 };
    NSMutableData *points=[NSMutableData dataWithLength:Rows*Stride*sizeof(SCNVector3)];
    NSMutableData *normals=[NSMutableData dataWithLength:points.length];
    NSMutableData *uvs=[NSMutableData dataWithLength:Rows*Stride*sizeof(CGPoint)];
    NSMutableData *indices=[NSMutableData data];
    SCNVector3 *p=points.mutableBytes, *n=normals.mutableBytes;
    CGPoint *uv=uvs.mutableBytes;
    for (int r=0;r<Rows;r++) for (int k=0;k<Stride;k++) {
        float x=(l->joint+.5f)*r/(Rows-1), a=.004f+(M_PI-.008f)*k/Sides;
        V along=neckAt(l,x+.05f,a)-neckAt(l,x-.05f,a), around=neckAt(l,x,a+.004f)-neckAt(l,x,a-.004f);
        int at=r*Stride+k;
        p[at]=SCNVector3FromFloat3(neckAt(l,x,a));
        n[at]=SCNVector3FromFloat3(simd_normalize(simd_cross(around,along)));
        uv[at]=CGPointMake(x/(l->joint+.5f),(float)k/Sides);
        if (r+1<Rows && k<Sides) {
            uint16_t q[]={at,at+1,at+Stride,at+1,at+Stride+1,at+Stride};
            [indices appendBytes:q length:sizeof(q)];
        }
    }
    return [SCNGeometry geometryWithSources:@[
        [SCNGeometrySource geometrySourceWithVertices:p count:Rows*Stride],
        [SCNGeometrySource geometrySourceWithNormals:n count:Rows*Stride],
        [SCNGeometrySource geometrySourceWithTextureCoordinates:uv count:Rows*Stride]]
        elements:@[[SCNGeometryElement geometryElementWithData:indices
            primitiveType:SCNGeometryPrimitiveTypeTriangles
            primitiveCount:indices.length/6 bytesPerIndex:2]]];
}

static void buildBoard(const BLLayout *l, SCNNode *world) {
    SCNMaterial *bone=pigment(Bone);
    part(world,neckBack(l),pigment(Side),xyz(0,0,0));
    profile(world,boardOutline(l,-.01f),-.42f,.2f,.03f,pigment(Binding));
    profile(world,boardOutline(l,0),0,.44f,.06f,pigment(Board));

    block(world,xyz(.39,2*l->halfNut,.76),xyz(-.17,0,-.145),.09,bone);
    for (int f=1; f<=l->frets; f++) {
        float x=fret(l,f), half=boardHalf(l,x)-.07f;
        rod(world,xyz(x,-half,.018),xyz(x,half,.018),.099,pigment(Fret));
        if (f==3 || f==5 || f==7 || f==9 || f==12 || f==15 || f==17 || f==19) {
            float mid=(fret(l,f-1)+x)/2;
            for (int side=-1; side<=1; side+=2) {
                // The octave carries a pair of dots, as on a real board.
                float y=f==12 ? side*1.36f*l->head : 0;
                if (f!=12 && side>0) break;
                SCNCylinder *disc=[SCNCylinder cylinderWithRadius:.24 height:.01];
                disc.radialSegmentCount=48;
                SCNNode *dot=part(world,disc,pigment(Pearl),xyz(mid,y,.001));
                dot.eulerAngles=SCNVector3Make(M_PI_2,0,0);
            }
            SCNNode *mark=part(world,[SCNSphere sphereWithRadius:.07],bone,xyz(mid,-boardHalf(l,mid),-.22));
            mark.scale=SCNVector3Make(1,.22,1);
        }
    }
}

static SCNNode *buildInstrument(SCNNode *world, const BLLayout *l) {
    SCNNode *model=[SCNNode node];
    [world addChildNode:model];
    buildBoard(l,model);
    buildHead(model,l);
    buildBody(model,l);
    NSArray *parts=instrumentSpec(l)[@"parts"];
    if (parts.count) {
        SCNNode *extra=importParts(parts);
        if (extra) [model addChildNode:extra];
    }
    return model;
}

static void positionWire(SCNNode * __strong *wire, const BLLayout *l, int s, int f, float wave) {
    BLSpan rods[4]={{{0}}};
    wireSpans(rods,l,s,f,wave);
    for (int i=0;i<4;i++) span(wire[i],rods[i]);
}

@interface BLArm : NSObject {
    SCNNode *_hand, *_sleeve, *_upperSleeve;
}
- (instancetype)initIn:(SCNNode *)arm;
- (void)show:(BOOL)visible concert:(BOOL)concertMode;
- (void)pose:(const BLBones *)bones;
- (void)poseSleeve:(V)wrist;
@end

@implementation BLArm
- (instancetype)initIn:(SCNNode *)arm {
    if (!(self=[super init])) return nil;
    _hand=[SCNNode node];
    [arm addChildNode:_hand];
    _sleeve=[SCNNode node];
    _sleeve.name=@"sleeve";
    [arm addChildNode:_sleeve];
    part(_sleeve,[SCNCone coneWithTopRadius:6.2 bottomRadius:2.62 height:44],pigment(Sleeve),xyz(0,22,0));
    // The concert wide shot sees past the forearm. Continue the fabric beyond the frame.
    _upperSleeve=part(_sleeve,[SCNCylinder cylinderWithRadius:6.2 height:104],pigment(Sleeve),xyz(0,95.98,0));
    _upperSleeve.name=@"upper";
    _upperSleeve.hidden=YES;
    for (int i=0;i<3;i++) {
        SCNCylinder *cuff=[SCNCylinder cylinderWithRadius:2.68+.08*i height:i==1 ? .40 : .12];
        part(_sleeve,cuff,pigment(i==1 ? CuffBand : Cuff),xyz(0,.14+i*.44,0));
    }
    return self;
}
- (void)show:(BOOL)visible concert:(BOOL)concertMode {
    _hand.hidden=_sleeve.hidden=!visible;
    _upperSleeve.hidden=!concertMode;
}
- (void)pose:(const BLBones *)bones {
    _hand.geometry=handSurface(bones,pigment(Skin));
    [self poseSleeve:bones->joint[WristJoint].p];
}
- (void)poseSleeve:(V)wrist {
    _sleeve.simdPosition=wrist+.75f*forearm;
    _sleeve.simdOrientation=simd_quaternion(xyz(0,1,0),simd_normalize(forearm));
}
@end
