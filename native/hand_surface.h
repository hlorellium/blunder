#import <SceneKit/SceneKit.h>
#import "hand_skin.h"

typedef struct { V position, normal; simd_float2 uv; } HandVertex;
static V unitOr(V v, V fallback) {
    return simd_length_squared(v)>1e-10f ? simd_normalize(v) : fallback;
}

static SCNGeometry *handSurface(const BLBones *bones, SCNMaterial *skin) {
    NSMutableData *room=[NSMutableData dataWithLength:2*handModel.points*sizeof(V)];
    V *at=room.mutableBytes, *normal=at+handModel.points;
    deformHand(bones,at,normal);
    NSMutableData *mesh=[NSMutableData dataWithLength:handModel.corners*sizeof(HandVertex)];
    HandVertex *v=mesh.mutableBytes;
    for (int i=0;i<handModel.corners;i++) {
        const HandCorner *c=&handModel.corner[i];
        simd_float3 out=unitOr(normal[c->point],xyz(0,0,1));
        v[i]=(HandVertex){at[c->point],out,{handCornerU(c),handCornerV(c)}};
    }
    SCNGeometrySource *(^stream)(SCNGeometrySourceSemantic,NSInteger,NSInteger)=
        ^SCNGeometrySource *(SCNGeometrySourceSemantic kind, NSInteger size, NSInteger offset) {
            return [SCNGeometrySource geometrySourceWithData:mesh semantic:kind vectorCount:handModel.corners
                floatComponents:YES componentsPerVector:size bytesPerComponent:sizeof(float)
                dataOffset:offset dataStride:sizeof(HandVertex)];
        };
    SCNGeometryElement *el=[SCNGeometryElement geometryElementWithData:[NSData dataWithBytesNoCopy:(void *)handModel.index length:handModel.triangles*6 freeWhenDone:NO]
        primitiveType:SCNGeometryPrimitiveTypeTriangles primitiveCount:handModel.triangles bytesPerIndex:sizeof(uint16_t)];
    SCNGeometry *surface=[SCNGeometry geometryWithSources:@[
        stream(SCNGeometrySourceSemanticVertex,3,offsetof(HandVertex,position)),
        stream(SCNGeometrySourceSemanticNormal,3,offsetof(HandVertex,normal)),
        stream(SCNGeometrySourceSemanticTexcoord,2,offsetof(HandVertex,uv))] elements:@[el]];
    surface.firstMaterial=skin;
    return surface;
}
