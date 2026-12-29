// Compiled mesh frames. Positions are packed float32 XYZ, indices are uint32.
// Rebuild area-weighted normals after baking the node transforms.
static SCNNode *updateParts(SCNNode *root, NSArray *parts) {
    NSArray *existing=root.childNodes;
    if (existing.count && existing.count!=parts.count) return nil;
    NSUInteger index=0;
    NSArray *names=materialNames(NO);
    for (NSDictionary *entry in parts) {
        NSData *p=entry[@"positions"], *indices=entry[@"indices"];
        NSUInteger count=p.length/12, triangles=indices.length/12;
        NSUInteger paint=[names indexOfObject:entry[@"material"]];
        if ([entry[@"material"] isEqual:@"nylon"]) paint=String;
        if (!count || !triangles || p.length%12 || indices.length%12 || paint>=32 || !paint) return nil;
        NSMutableData *buf=[NSMutableData dataWithLength:count*sizeof(V)];
        V *normals=buf.mutableBytes;
        // SCNVector3 is three doubles on macOS. The asset uses three floats.
        const float *points=p.bytes;
        V (^position)(uint32_t)=^V(uint32_t i) {
            return xyz(points[3*i],points[3*i+1],points[3*i+2]);
        };
        const uint32_t *idx=indices.bytes;
        for (NSUInteger i=0;i<triangles*3;i+=3) {
            uint32_t a=idx[i], b=idx[i+1], c=idx[i+2];
            if (a>=count || b>=count || c>=count) return nil;
            V start=position(a);
            V n=simd_cross(position(b)-start,position(c)-start);
            normals[a]+=n; normals[b]+=n; normals[c]+=n;
        }
        for (NSUInteger i=0;i<count;i++) normals[i]=unitOr(normals[i],xyz(0,0,1));
        SCNGeometrySource *n=[SCNGeometrySource geometrySourceWithData:buf semantic:SCNGeometrySourceSemanticNormal
            vectorCount:count floatComponents:YES componentsPerVector:3 bytesPerComponent:4 dataOffset:0 dataStride:sizeof(V)];
        SCNNode *child=existing.count ? existing[index++] : nil;
        SCNGeometry *previous=child.geometry;
        SCNGeometryElement *el=previous ? previous.geometryElements.firstObject : [SCNGeometryElement geometryElementWithData:indices
            primitiveType:SCNGeometryPrimitiveTypeTriangles primitiveCount:triangles bytesPerIndex:4];
        SCNGeometrySource *v=[SCNGeometrySource geometrySourceWithData:p semantic:SCNGeometrySourceSemanticVertex
            vectorCount:count floatComponents:YES componentsPerVector:3 bytesPerComponent:4 dataOffset:0 dataStride:12];
        // The shared fragment shader reads diffuseTexcoord even on untextured parts.
        SCNGeometrySource *uv=previous ? [previous geometrySourcesForSemantic:SCNGeometrySourceSemanticTexcoord].firstObject :
            [SCNGeometrySource geometrySourceWithData:entry[@"uv"] ?: [NSMutableData dataWithLength:count*8]
            semantic:SCNGeometrySourceSemanticTexcoord vectorCount:count floatComponents:YES
            componentsPerVector:2 bytesPerComponent:4 dataOffset:0 dataStride:8];
        SCNGeometry *g=[SCNGeometry geometryWithSources:@[v,n,uv]
            elements:@[el]];
        if (child) {
            g.firstMaterial=previous.firstMaterial;
            child.geometry=g;
        } else part(root,g,pigment((int)paint),xyz(0,0,0)).name=entry[@"name"];
    }
    return root;
}

static SCNNode *importParts(NSArray *parts) {
    return updateParts([SCNNode node],parts);
}
