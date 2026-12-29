// Confirm that compiled coordinates survive the final SceneKit conversion.
#import "../native/model_kit.h"
#include <assert.h>

int main(int argc, const char **argv) {
    @autoreleasepool {
        assert(argc==2 && loadModels(@(argv[1])));
        SCNNode *mesh=importParts(modelLibrary[@"preview"]);
        SCNVector3 low, high;
        assert([mesh getBoundingBoxMin:&low max:&high]);
        assert(simd_distance(SCNVector3ToFloat3(low),xyz(10,20,0))<.001);
        assert(simd_distance(SCNVector3ToFloat3(high),xyz(20,40,0))<.001);
        assert(mesh.childNodes.firstObject.geometry.firstMaterial==pigment(Top));
        assert([mesh.childNodes.firstObject.geometry geometrySourcesForSemantic:SCNGeometrySourceSemanticTexcoord].count==1);
        for (int i=0;i<2;i++) {
            const BLLayout *l=i ? &concert : &guitar;
            SCNNode *instrument=buildInstrument([SCNNode node],l);
            assert([instrument getBoundingBoxMin:&low max:&high]);
            assert(low.x<0 && high.x>l->scale && high.x<l->scale*1.6f);
            assert(fabs(high.y+low.y)<.2f);
        }
        puts("Model checks passed");
    }
}
