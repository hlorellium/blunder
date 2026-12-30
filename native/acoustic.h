// Centimetre-scale acoustic body, headstock and hardware for the shared instrument.
// The fretboard and strings are attached in neck_mac.m.
static SCNNode *profile(SCNNode *parent, NSBezierPath *path, float z, float depth,
                        float bevel, SCNMaterial *material) {
    SCNShape *shape=[SCNShape shapeWithPath:path extrusionDepth:depth];
    shape.chamferRadius=bevel;
    return part(parent,shape,material,xyz(0,0,z-depth*.5f));
}

// A half-profile in the same local coordinates as the rosette and bridge.
// Mirror the cubic segments in reverse order to close the two bouts.
static NSBezierPath *bodyOutline(const BLLayout *l) {
    NSArray *segments=instrumentSpec(l)[@"outline"];
    NSBezierPath *path=[NSBezierPath bezierPath];
    NSPoint (^point)(NSArray *,int,float)=^NSPoint(NSArray *v,int i,float sign) {
        return NSMakePoint([v[i] doubleValue],sign*[v[i+1] doubleValue]);
    };
    [path moveToPoint:NSMakePoint(35,0)];
    for (NSArray *v in segments)
        [path curveToPoint:point(v,4,1) controlPoint1:point(v,0,1) controlPoint2:point(v,2,1)];
    for (NSInteger i=(NSInteger)segments.count-1;i>=0;i--) {
        NSArray *v=segments[i];
        NSPoint end=i ? point(segments[i-1],4,-1) : NSMakePoint(35,0);
        [path curveToPoint:end controlPoint1:point(v,2,-1) controlPoint2:point(v,0,-1)];
    }
    [path closePath];
    path.flatness=.014;
    return path;
}

static NSBezierPath *scaledBody(const BLLayout *l, float scale) {
    NSBezierPath *path=bodyOutline(l);
    NSAffineTransform *m=[NSAffineTransform transform];
    [m translateXBy:61 yBy:0];
    [m scaleBy:scale];
    [m translateXBy:-61 yBy:0];
    [path transformUsingAffineTransform:m];
    return path;
}

static NSBezierPath *insetBody(const BLLayout *l, float scale) {
    NSBezierPath *path=scaledBody(l,scale);
    [path appendBezierPath:[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(46,-5,10,10)] bezierPathByReversingPath]];
    path.windingRule=NSWindingRuleEvenOdd;
    return path;
}

// A flat ring around the sound hole.
static SCNNode *inlay(SCNNode *world, float inner, float outer, float z, SCNMaterial *mat) {
    NSBezierPath *path=[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(51-outer,-outer,2*outer,2*outer)];
    [path appendBezierPath:[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(51-inner,-inner,2*inner,2*inner)] bezierPathByReversingPath]];
    path.windingRule=NSWindingRuleEvenOdd;
    path.flatness=.006;
    return profile(world,path,z,.05,0,mat);
}

// A belly bridge: straight towards the hole, swelling behind the pins, thin at the wings.
static NSBezierPath *bridgeOutline(void) {
    NSBezierPath *path=[NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(63.7,-7.3)];
    [path lineToPoint:NSMakePoint(63.7,7.3)];
    [path curveToPoint:NSMakePoint(66.5,7.3) controlPoint1:NSMakePoint(63.7,7.95) controlPoint2:NSMakePoint(66.5,7.95)];
    [path curveToPoint:NSMakePoint(67.7,0) controlPoint1:NSMakePoint(66.5,4.4) controlPoint2:NSMakePoint(67.7,4.6)];
    [path curveToPoint:NSMakePoint(66.5,-7.3) controlPoint1:NSMakePoint(67.7,-4.6) controlPoint2:NSMakePoint(66.5,-4.4)];
    [path curveToPoint:NSMakePoint(63.7,-7.3) controlPoint1:NSMakePoint(66.5,-7.95) controlPoint2:NSMakePoint(63.7,-7.95)];
    [path closePath];
    path.flatness=.01;
    return path;
}

static void hoop(SCNNode *world, float radius, float width, SCNMaterial *mat) {
    SCNTorus *ring=[SCNTorus torusWithRingRadius:radius pipeRadius:width];
    ring.ringSegmentCount=160;
    SCNNode *node=part(world,ring,mat,xyz(51,0,-.496));
    node.eulerAngles=SCNVector3Make(M_PI_2,0,0);
    node.simdScale=xyz(1,.24,1);
}

static void buildBody(SCNNode *model, const BLLayout *l) {
    SCNNode *world=[SCNNode node];
    [model addChildNode:world];
    NSArray *size=instrumentSpec(l)[@"size"];
    V scale=xyz([size[0] floatValue],[size[1] floatValue],[size[2] floatValue]);
    world.simdScale=scale;
    world.simdPosition=xyz(l->joint-.5f-35*scale.x,0,.5f*(scale.z-1));
    SCNMaterial *cream=pigment(Cream), *dark=pigment(Dark), *bone=pigment(Bone);
    profile(world,insetBody(l,1),-1.08,10.2,.35,pigment(Side));
    profile(world,insetBody(l,1),-.64,.56,.05,cream);
    profile(world,insetBody(l,.985),-.59,.09,0,dark);
    profile(world,insetBody(l,.976),-.55,.06,0,cream);
    profile(world,insetBody(l,.966),-.50,.08,0,pigment(Top));
    // Look through the hole to an unlit cavity and the bare back.
    SCNTube *wall=[SCNTube tubeWithInnerRadius:4.985 outerRadius:5.03 height:10];
    wall.radialSegmentCount=128;
    SCNNode *cavity=part(world,wall,pigment(Dark),xyz(51,0,-5.72));
    cavity.eulerAngles=SCNVector3Make(M_PI_2,0,0);
    rod(world,xyz(51,0,-10.9),xyz(51,0,-10.6),5.1,pigment(Dark));
    // Purfling around a ring of shell.
    inlay(world,4.99,5.10,-.485,cream);
    inlay(world,5.36,5.46,-.485,dark);
    inlay(world,5.46,5.53,-.482,cream);
    inlay(world,5.53,6.0,-.482,pigment(Metal));
    inlay(world,6.24,6.34,-.485,dark);
    hoop(world,6.12,.115,cream);
    if (l==&concert) {
        // A low tie bridge instead of bridge pins.
        block(model,xyz(2.1,8.2,.64),xyz(l->scale+.55,0,-.18),.13,dark);
        block(model,xyz(.18,4.6,.42),xyz(l->scale,0,.34),.05,bone);
        block(model,xyz(.65,4.5,.27),xyz(l->scale+1.02,0,.24),.05,dark);
        for (int s=0;s<l->strings;s++) {
            float y=stringY(l,s,l->scale);
            rod(model,xyz(l->scale,y,.55),xyz(l->scale+1.34,y,.38),gauge(l,s),pigment(String+s));
        }
        return;
    }
    // Tortoiseshell pickguard hugs the treble side of the sound hole.
    NSBezierPath *guard=[NSBezierPath bezierPath];
    [guard moveToPoint:NSMakePoint(46.4,5.25)];
    [guard curveToPoint:NSMakePoint(57.7,1.8) controlPoint1:NSMakePoint(50.2,8.4) controlPoint2:NSMakePoint(56.4,6.6)];
    [guard curveToPoint:NSMakePoint(58,10.7) controlPoint1:NSMakePoint(64,1.8) controlPoint2:NSMakePoint(64,10.7)];
    [guard curveToPoint:NSMakePoint(46.4,5.25) controlPoint1:NSMakePoint(52,10.7) controlPoint2:NSMakePoint(46,8.8)];
    [guard closePath];
    guard.flatness=.01;
    profile(world,guard,-.43,.06,.012,pigment(Guard));
    profile(world,bridgeOutline(),.16,.66,.2,dark);
    block(world,xyz(.24,6.5,.4),xyz(64.8,0,.33),.06,bone);
    for (int s=0;s<l->strings;s++) {
        float y=stringY(l,s,l->scale), r=gauge(l,s);
        rod(world,xyz(64.8,y,.55),xyz(66.16,y,.17),r,pigment(String+s));
        SCNNode *pin=part(world,[SCNSphere sphereWithRadius:.29],bone,xyz(66.16,y,.18));
        pin.simdScale=xyz(1,1,.65);
        rod(world,xyz(66.16,y,.33),xyz(66.16,y,.372),.09,dark);
    }
}

// Flares out of the nut, narrows a little between the tuners and ends in a low crown.
static NSBezierPath *headOutline(void) {
    NSBezierPath *path=[NSBezierPath bezierPath];
    [path moveToPoint:NSMakePoint(0,-2.44)];
    [path curveToPoint:NSMakePoint(-3.0,-3.66) controlPoint1:NSMakePoint(-1.1,-2.50) controlPoint2:NSMakePoint(-1.5,-3.60)];
    [path curveToPoint:NSMakePoint(-13.7,-4.05) controlPoint1:NSMakePoint(-6.2,-3.72) controlPoint2:NSMakePoint(-9.4,-3.42)];
    [path curveToPoint:NSMakePoint(-15.0,-2.9) controlPoint1:NSMakePoint(-14.7,-4.18) controlPoint2:NSMakePoint(-15.15,-3.7)];
    [path curveToPoint:NSMakePoint(-15.9,0) controlPoint1:NSMakePoint(-14.85,-1.9) controlPoint2:NSMakePoint(-15.8,-1.3)];
    [path curveToPoint:NSMakePoint(-15.0,2.9) controlPoint1:NSMakePoint(-15.8,1.3) controlPoint2:NSMakePoint(-14.85,1.9)];
    [path curveToPoint:NSMakePoint(-13.7,4.05) controlPoint1:NSMakePoint(-15.15,3.7) controlPoint2:NSMakePoint(-14.7,4.18)];
    [path curveToPoint:NSMakePoint(-3.0,3.66) controlPoint1:NSMakePoint(-9.4,3.42) controlPoint2:NSMakePoint(-6.2,3.72)];
    [path curveToPoint:NSMakePoint(0,2.44) controlPoint1:NSMakePoint(-1.5,3.60) controlPoint2:NSMakePoint(-1.1,2.50)];
    [path closePath];
    path.flatness=.01;
    return path;
}

// The same outline, `d` further in, except along the nut.
static NSBezierPath *headInset(float d) {
    // Flattening works to about half a unit, so do it a hundred times larger.
    NSBezierPath *big=headOutline(), *path=[NSBezierPath bezierPath];
    NSAffineTransform *grow=[NSAffineTransform transform];
    [grow scaleBy:100];
    [big transformUsingAffineTransform:grow];
    NSBezierPath *flat=[big bezierPathByFlatteningPath];
    NSPoint at[2000]; int n=0;
    for (NSInteger i=0;i<flat.elementCount && n<2000;i++) {
        NSPoint p[3];
        if ([flat elementAtIndex:i associatedPoints:p]==NSBezierPathElementClosePath) break;
        p[0].x/=100; p[0].y/=100;
        if (!n || hypot(p[0].x-at[n-1].x,p[0].y-at[n-1].y)>1e-2) at[n++]=p[0];
    }
    if (hypot(at[0].x-at[n-1].x,at[0].y-at[n-1].y)<1e-2) n--;
    for (int i=0;i<n;i++) {
        NSPoint a=at[(i+n-1)%n], b=at[(i+1)%n], p=at[i];
        double x=b.x-a.x, y=b.y-a.y, l=hypot(x,y);
        BOOL nut=p.x>-.01;
        NSPoint q=nut ? NSMakePoint(0,p.y-copysign(d,p.y)) : NSMakePoint(fmin(0,p.x+y/l*d),p.y-x/l*d);
        if (i) [path lineToPoint:q]; else [path moveToPoint:q];
    }
    [path closePath];
    return path;
}

// A tuner's button from the front: a narrow waist at the shaft and two round lobes.
static NSBezierPath *buttonOutline(float sign) {
    NSBezierPath *path=[NSBezierPath bezierPath];
    float s=sign;
    [path moveToPoint:NSMakePoint(-.34,-.80*s)];
    [path curveToPoint:NSMakePoint(-1.16,.10*s) controlPoint1:NSMakePoint(-.50,-.42*s) controlPoint2:NSMakePoint(-1.10,-.52*s)];
    [path curveToPoint:NSMakePoint(-.52,.80*s) controlPoint1:NSMakePoint(-1.20,.58*s) controlPoint2:NSMakePoint(-.92,.84*s)];
    [path curveToPoint:NSMakePoint(.52,.80*s) controlPoint1:NSMakePoint(-.24,.77*s) controlPoint2:NSMakePoint(.24,.77*s)];
    [path curveToPoint:NSMakePoint(1.16,.10*s) controlPoint1:NSMakePoint(.92,.84*s) controlPoint2:NSMakePoint(1.20,.58*s)];
    [path curveToPoint:NSMakePoint(.34,-.80*s) controlPoint1:NSMakePoint(1.10,-.52*s) controlPoint2:NSMakePoint(.50,-.42*s)];
    [path closePath];
    path.flatness=.006;
    return path;
}

// A plectrum, point down.
static NSBezierPath *pickOutline(void) {
    NSBezierPath *path=[NSBezierPath bezierPath];
    path.flatness=.02;
    [path moveToPoint:NSMakePoint(0,-1.6)];
    [path curveToPoint:NSMakePoint(0,1.4) controlPoint1:NSMakePoint(-.35,-1.6) controlPoint2:NSMakePoint(-2.66,1.4)];
    [path curveToPoint:NSMakePoint(0,-1.6) controlPoint1:NSMakePoint(2.66,1.4) controlPoint2:NSMakePoint(.35,-1.6)];
    return path;
}

static SCNNode *disk(SCNNode *world, V at, float radius, float depth, float bevel, SCNMaterial *mat) {
    NSBezierPath *path=[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(-radius,-radius,2*radius,2*radius)];
    path.flatness=.004;
    SCNNode *n=profile(world,path,0,depth,bevel,mat);
    n.simdPosition=at-xyz(0,0,depth*.5f);
    return n;
}

static void buildHead(SCNNode *model, const BLLayout *l) {
    SCNNode *world=[SCNNode node];
    [model addChildNode:world];
    world.simdScale=xyz(l->head,l->head,1);
    SCNMaterial *metal=pigment(Metal), *cap=pigment(Cap);
    // Bare wood at the edge, a cream line, then the face.
    profile(world,headOutline(),-.27,1.55,.13,pigment(Side));
    profile(world,headInset(.13),-.235,.10,0,pigment(Cream));
    profile(world,headInset(.27),-.21,.12,.03,pigment(Lacquer));
    for (int s=0;s<l->strings;s++) {
        V p=post(l,s)/xyz(l->head,l->head,1);
        float sign=copysignf(1,p.y);
        disk(world,xyz(p.x,p.y,-.13),.80,.10,.05,cap);
        disk(world,xyz(p.x,p.y,-.02),.62,.14,.07,cap);
        disk(world,p+xyz(0,0,.27),.37,.62,.08,cap);
        rod(world,xyz(p.x,p.y,-1.2),xyz(p.x,sign*4.85,-1.2),.19,metal);
        rod(world,xyz(p.x,sign*3.6,-1.2),xyz(p.x,sign*4.12,-1.2),.36,metal);
        rod(world,xyz(p.x,sign*4.40,-1.2),xyz(p.x,sign*4.60,-1.2),.30,metal);
        // Three turns of string settle around the post.
        for (int turn=0;turn<3;turn++) {
            float r=gauge(l,s);
            SCNTorus *coil=[SCNTorus torusWithRingRadius:.41+r*.6 pipeRadius:r];
            coil.ringSegmentCount=48;
            coil.pipeSegmentCount=12;
            SCNNode *n=part(world,coil,pigment(String+s),p-xyz(0,0,.02f+turn*1.9f*r));
            n.eulerAngles=SCNVector3Make(M_PI_2,0,0);
        }
        SCNNode *button=profile(world,buttonOutline(sign),0,.80,.12,pigment(Peg+s));
        button.simdPosition=xyz(p.x,sign*5.4,-1.2);
    }
    SCNNode *diamond=block(world,xyz(.99,.99,.04),xyz(-13.6,0,-.2),.02,pigment(Pearl));
    diamond.eulerAngles=SCNVector3Make(0,0,M_PI_4);
}
