#import <SceneKit/SceneKit.h>
#import "model_library.h"

// What each surface is made of. scene.metal decides the colour. String and Peg take the string's number.
enum { Board=1, Bone, Fret, Pearl, Side, Lacquer, Metal, Top, Binding, String=10, Dark=16, Guard, Cream, Cap,
       Skin=20, Sleeve, Cuff, CuffBand, Peg=24, Pick=30, RestingPick };

// SceneKit only writes down what is where: the surface's direction, its paint, and the hand's drawn lines.
static NSString *const writeSurface=@"#pragma arguments\nfloat blId;\n#pragma body\n"
    "float3 n=normalize(_surface.normal);\n"
    "float mark=.8;\n"
    "if (blId==20.) {\n"
    "float2 uv=_surface.diffuseTexcoord; float f=uv.y*4.; float a=(fract(uv.x)-.5)*6.283;\n"
    "float2 nail=float2((a+.06*(f-.5))/.77,(f-.45)/.31); float2 b=nail*nail;\n"
    "float cut=dot(b,b)+.35*dot(b,float2(1));\n"
    "float j=round(f); float u=a+(j<1.5?.14:-.09);\n"
    "float fold=f-j+.062*u*u+.035*u;\n"
    "float stroke=abs(fold)+.017*u*u;\n"
    "float nick=abs(fold-.068+.032*u)+.030*(u-.21)*(u-.21);\n"
    "mark=.6; if(f>.72 && f<2.22) {\n"
    "  if(stroke<.014 || nick<.008) mark=.31;\n"
    "  else if(fold>0 && fold<.095-.22*u*u) mark=.48;\n"
    "}\n"
    "if(cut<1.12) mark=cut>.89?.27:(nail.y<-.55 || (nail.x>.36 && nail.x<.61 && abs(nail.y+.21)<.28)?.99:.83);\n"
    "}\n"
    // The headstock's grain belongs to the wood, so it is written here, in centimetres: 0 plain, .5 a band, 1 a line.
    "if (blId==6.) {\n"
    "float2 at=(scn_node.inverseModelViewTransform*float4(_surface.position,1)).xy;\n"
    "float sway=.16*sin(at.x*.52+.9*sin(at.y*.8))+.05*sin(at.x*1.7+at.y*2.1);\n"
    "float2 ring=float2((at.y-.55+sway)*1.05,(at.x+17.5)*.125);\n"
    "float r=length(ring)*2.7+.12*sin(at.x*.9+at.y*3.);\n"
    "float f=fract(r), odd=fract(sin(floor(r)*12.99)*43758.5);\n"
    "float w=max(fwidth(r),1e-4);\n"
    "float vein=1-smoothstep(.035+.05*odd,.035+.05*odd+w,min(f,1-f));\n"
    "float band=smoothstep(.48,.48+w,f)*step(.35,odd);\n"
    "mark=.8*max(vein,.5*band)+.2;\n"
    "}\n"
    // Polished caps and buttons are slightly domed, so what they mirror bends across them.
    "if (blId==19. || (blId>=24. && blId<30.)) {\n"
    "float2 at=(scn_node.inverseModelViewTransform*float4(_surface.position,1)).xy;\n"
    "float3 lean=(scn_node.modelViewTransform*float4(at*(blId==19. ? 1.25 : float2(.55,1.05)),0,0)).xyz;\n"
    "n=normalize(n+lean);\n"
    "}\n"
    "_output.color=float4(n.x*.5+.5,n.y*.5+.5,blId/32.,mark);\n";

static SCNMaterial *pigment(int paint) {
    static SCNMaterial *cache[32];
    if (!cache[paint]) {
        SCNMaterial *m=[SCNMaterial material];
        m.lightingModelName=SCNLightingModelConstant;
        m.shaderModifiers=@{SCNShaderModifierEntryPointFragment:writeSurface};
        [m setValue:@(paint) forKey:@"blId"];
        m.doubleSided=YES;
        cache[paint]=m;
    }
    return cache[paint];
}

