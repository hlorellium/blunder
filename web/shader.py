#!/usr/bin/env python3
"""Turns native/scene.metal into what a browser draws with: python3 web/shader.py native/scene.metal out.js

The Mac's shader is the only one that is written by hand. Metal's language is rewritten as desktop GLSL, which like Metal turns whole
numbers into fractions by itself, glslang compiles that, and spirv-cross writes it as WebGL 2's GLSL. Needs `brew install glslang spirv-cross`.
The few spellings GLSL has no word for are listed in SPECIAL. A new one that isn't fails here, with its line, and not in the browser.
"""
import json, pathlib, re, subprocess, sys, tempfile

SPECIAL = [
    ('if (any(q<0)||any(q>1)) return 0;', 'if (any(lessThan(q,vec2(0)))||any(greaterThan(q,vec2(1)))) return 0.;'),
    ('select(d,float3(1e-5),abs(d)<1e-5)', 'mix(d,vec3(1e-5),lessThan(abs(d),vec3(1e-5)))'),
    ('all(u.eye[0]==u.eye[2])', '(u.eye[0]==u.eye[2])'),
    ('any(u.eye[0]!=u.eye[2])', '(u.eye[0]!=u.eye[2])'),
    ('Cloth o={0,0,0,0};', 'Cloth o=Cloth(0.,0.,vec3(0),0.);'),
    ('Cloth hung={0,0,0,0};', 'Cloth hung=Cloth(0.,0.,vec3(0),0.);'),
    ('bool strings=c.id', 'bool strings_=c.id'), ('o.id!=c.id && !strings', 'o.id!=c.id && !strings_'),
    ('float3 L(.3,.59,.11), m=', 'float3 L=float3(.3,.59,.11), m='),
    ('cloths(cr,0,time)', 'cloths(cr,float2(0),time)'),
    ('u.lean<=0) return 0;', 'u.lean<=0) return float4(0);'),
    ('j%2 ? 1.', 'j%2!=0 ? 1.'),
    ('0,i?-2.2:2.2', '0,i!=0?-2.2:2.2'),
    ('float2(i&1 ? 1 : -1,i&2 ? 1 : -1)', 'float2((i&1)!=0 ? 1 : -1,(i&2)!=0 ? 1 : -1)'),
    ('sin(i*.7854))*w*px : 0)', 'sin(i*.7854))*w*px : float2(0))'),
    ('p.x>x1+.12) return 0;', 'p.x>x1+.12) return float3(0);'),
]
TYPES = {'float2': 'vec2', 'float3': 'vec3', 'float4': 'vec4'}
# Names that mean something else in GLSL.
RENAME = {'patch': 'patch1', 'sample': 'sample1', 'shared': 'shared1', 'cast': 'cast1', 'input': 'input1', 'output': 'output1', 'filter': 'filter1', 'active': 'active1', 'common': 'common1', 'fixed': 'fixed1'}


def inside(text, at):
    """The index after the bracket that closes the one at `at`."""
    depth = 0
    for i in range(at, len(text)):
        depth += text[i] in '([{'
        depth -= text[i] in ')]}'
        if not depth:
            return i + 1
    raise ValueError('A bracket is never closed')


def split(text):
    parts, depth, start = [], 0, 0
    for i, c in enumerate(text):
        depth += c in '([{'
        depth -= c in ')]}'
        if c == ',' and not depth:
            parts.append(text[start:i]); start = i + 1
    return [p.strip() for p in parts + [text[start:]]]


def translate(src):
    src = re.sub(r'//[^\n]*', '', src)
    for a, b in SPECIAL:
        if a not in src:
            raise SystemExit(f'web/shader.py: scene.metal no longer has "{a}", so SPECIAL needs a look')
        src = src.replace(a, b)
    src = src.replace('#include <metal_stdlib>', '').replace('using namespace metal;', '')
    src = re.sub(r'constexpr sampler[^;]*;', '', src)
    src = re.sub(r'struct V \{[^}]*\};', '', src)
    vertex = src.index('vertex V cover')
    src = src[:vertex] + src[inside(src, src.index('{', vertex)):]
    # Textures: `t.sample(near,uv)`. Which filter a picture has is set where it is made (web/js/neck.js).
    while (m := re.search(r'(\w+)\.sample\((near|smooth),', src)):
        end = inside(src, src.index('(', m.start()))
        src = src[:m.start()] + f'textureLod({m[1]},{src[m.end():end - 1]},0.)' + src[end:]
    # A scalar given to a vector, or to several at once.
    def spread(m):
        kind, rest = m[1], m[2]
        names = []
        for part in split(rest):
            name, _, value = part.partition('=')
            if value and re.fullmatch(r'-?[\d.]+', value.strip()):
                part = f'{name}={kind}({value.strip()})'
            names.append(part)
        return f'{kind} {", ".join(names)};'
    src = re.sub(r'\b(float[234]) ([^;(){}]*?=\s*-?[\d.]+\s*(?:,[^;]*)?);', spread, src)
    src = re.sub(r'(?<![\w.])(c|L\[i\])=0(?=[,;])', r'\1=float3(0)', src)
    # Lists: `const float3 paint[]={...}`.
    while (m := re.search(r'(?:const )?(\w+) (\w+)\[\]=\{', src)):
        end = inside(src, m.end() - 1)
        src = src[:m.start()] + f'{m[1]} {m[2]}[]={m[1]}[]({src[m.end():end - 1]})' + src[end:]
    src = re.sub(r', (\w+)\[\]=\{([^}]*)\}', lambda m: f', {m[1]}[]=float[]({m[2]})', src)
    # What a function gets: the frame is there for all of them.
    src = re.sub(r',?\s*constant U &u(?: \[\[buffer\(0\)\]\])?', '', src)
    src = re.sub(r',\s*u(?=[,)])', '', src)
    src = re.sub(r'\(\s*,\s*', '(', src)
    src = re.sub(r'\(u,\s*', '(', src)
    src = re.sub(r'thread (\w+) &(\w+)', r'out \1 \2', src)
    src = re.sub(r'constant float4 \*face', 'float4 face[4]', src)
    stages = {}
    while (m := re.search(r'fragment float4 (\w+)\(V v \[\[stage_in\]\]', src)):
        head = inside(src, src.index('(', m.start()))
        body = inside(src, src.index('{', head))
        stages[m[1]] = (re.findall(r'texture2d<float> (\w+) \[\[texture\((\d+)\)\]\]', src[m.start():head]), src[src.index('{', head):body])
        src = src[:m.start()] + src[body:]
    return src, stages


def words(text):
    text = text.replace('texture2d<float>', 'sampler2D').replace('saturate', 'saturate_').replace('exp2(-pow', 'exp2(-pow')
    text = re.sub(r'\b(' + '|'.join(TYPES) + r')\b', lambda m: TYPES[m[1]], text)
    return re.sub(r'(?<!\.)\b(' + '|'.join(RENAME) + r')\b', lambda m: RENAME[m[1]], text)


HEAD = '''#version 450
#define saturate_(v) clamp(v,0.,1.)
'''


def compile_(name, shared, textures, body):
    decl = shared.index('struct U {')
    end = inside(shared, shared.index('{', decl))
    frame = shared[shared.index('{', decl):end]
    shared = shared[:decl] + 'layout(std140,binding=0) uniform Frame_ ' + frame + ' u' + shared[end:]
    given = '\n'.join(f'layout(binding={int(i) + 1}) uniform sampler2D {words(t)}_;' for t, i in textures)
    body = body.replace('{', '{ ' + '', 1)
    for t, _ in textures:      # inside, a picture goes by its own name
        body = re.sub(rf'(?<![\w.]){words(t)}(?!\w)', words(t) + '_', body)
    body = re.sub(r'\bv\.uv\b', 'uv_', body)
    body = re.sub(r'return 0;', 'return vec4(0);', body)
    code = HEAD + given + '\nlayout(location=0) in vec2 uv_;\nlayout(location=0) out vec4 ink_;\n' + shared + '\nvec4 stage_() ' + body + '\nvoid main() { ink_=stage_(); }\n'
    return build(name, code, ['-V', '--target-env', 'vulkan1.0'])


def build(name, code, how):
    with tempfile.TemporaryDirectory() as d:
        d = pathlib.Path(d); (d / 'a.frag').write_text(code)
        r = subprocess.run(['glslangValidator', *how, str(d / 'a.frag'), '-o', str(d / 'a.spv')], capture_output=True, text=True)
        if r.returncode:
            lines = code.split('\n')
            for said in [t for t in (r.stdout + r.stderr).split('\n') if t.startswith('ERROR')][:14]:
                at = re.search(r'\.frag:(\d+): (.*)', said)
                print(f'{name}: ' + (f'{at[2]}\n    {lines[int(at[1]) - 1].strip()[:260]}' if at else said), file=sys.stderr)
            raise SystemExit(1)
        r = subprocess.run(['spirv-cross', '--version', '300', '--es', '--no-420pack-extension', str(d / 'a.spv')], capture_output=True, text=True)
        if r.returncode:
            raise SystemExit(f'{name}: {r.stderr}')
        return r.stdout


def surface(path):
    """What writes down which surface is where: Metal's text sits in a string in native/materials.h, for SceneKit.
    SceneKit turns the normal of a face seen from behind. neck.js draws upside down, so here the front is the back."""
    text = pathlib.Path(path).read_text()
    text = text[text.index('writeSurface=@') + 14:]
    text = re.sub(r'^\s*//[^\n]*', '', text[:text.index(';\n\n')], flags=re.M)
    text = ''.join(json.loads('"' + t + '"') for t in re.findall(r'"((?:[^"\\]|\\.)*)"', text)).split('#pragma body')[1]
    for a, b in (('? 1.25 : float2', '? float2(1.25) : float2'), ('_surface.normal', '(gl_FrontFacing ? -normal_ : normal_)'), ('_surface.diffuseTexcoord', 'uv_'), ('scn_node.inverseModelViewTransform*float4(_surface.position,1)', 'vec4(local_,1)'),
                 ('scn_node.modelViewTransform', 'modelViewMatrix'), ('_output.color=', 'ink_=')):
        if a not in text:
            raise SystemExit(f'web/shader.py: materials.h no longer has "{a}"')
        text = text.replace(a, b)
    code = HEAD + """layout(location=0) in vec2 uv_; layout(location=1) in vec3 normal_; layout(location=2) in vec3 local_; layout(location=0) out vec4 ink_;
layout(location=0) uniform float blId; layout(location=1) uniform mat4 modelViewMatrix;
void main() {""" + words(text) + '}\n'
    return build('surface', code, ['-G'])


def main():
    src, stages = translate(pathlib.Path(sys.argv[1]).read_text())
    shared = words(src)
    out = {n: {'textures': [words(t) + '_' for t, _ in tex], 'code': compile_(n, shared, tex, words(body))} for n, (tex, body) in stages.items()}
    out['surface'] = {'textures': [], 'code': surface(pathlib.Path(sys.argv[1]).with_name('materials.h'))}
    pathlib.Path(sys.argv[2]).write_text('// Written by web/shader.py from native/scene.metal.\nexport default ' + json.dumps(out) + '\n')
    print('scene.metal:', ', '.join(f"{n} {len(s['code'])}" for n, s in out.items()))


main()
