// The painted room behind everything, lit for the hour. A plain copy of music() and hourAt() in native/scene.metal, without
// what moves in it. The guitar and the hand, which are 3D, are not here yet.
const PLACES = ['board', 'table', 'amp', 'tapes']
const VERTEX = `#version 300 es
void main() { gl_Position = vec4(vec2(gl_VertexID == 1 ? 3. : -1., gl_VertexID == 2 ? 3. : -1.), 0, 1); }`
const PAINT = `#version 300 es
precision highp float;
uniform sampler2D from, to; uniform vec2 size; uniform float w, step_, close_, paper; out vec4 ink;
vec3 rgb(int c) { return vec3((c >> 16) & 255, (c >> 8) & 255, c & 255) / 255.; }
vec3 hour(vec3 a, vec3 b, vec3 c, vec3 d) { float t = w * 3.; return t < 1. ? mix(a, b, t) : t < 2. ? mix(b, c, t - 1.) : mix(c, d, t - 2.); }
float lampPool(vec2 at) { vec2 d = (at - vec2(.80, .16)) / vec2(.78, .92); return exp(-dot(d, d) * 1.15); }
vec3 layer(sampler2D room, vec2 at, int i, float wide) {
  vec3 sum = vec3(0);
  for (int j = 0; j < 8; j++) {
    float a = float(j) * 2.39996, d = sqrt((float(j) + .5) / 8.);
    vec2 p = at + vec2(cos(a), sin(a)) * d * wide / vec2(1180, 780);
    sum += texture(room, vec2(p.x, (clamp(p.y, .002, .998) + float(i)) / 4.)).rgb / 8.;
  }
  return sum;
}
vec3 music(sampler2D room, vec2 at, bool near_) {
  vec3 window = hour(rgb(0xf9fcf4), rgb(0xfff6dc), rgb(0xffd2ae), rgb(0x485a88)), sunlit = hour(rgb(0xfff4c8), rgb(0xffe6ac), rgb(0xffc48c), rgb(0x7f93bd));
  vec3 beam = hour(vec3(1.13, 1.08, .95), vec3(1.16, 1.05, .84), vec3(1.14, .93, .74), vec3(.62, .66, .86));
  vec3 veil = hour(vec3(.475, .480, .500), vec3(.485, .430, .450), vec3(.400, .385, .500), vec3(.33, .34, .47));
  vec3 wall = hour(rgb(0x7f8c90), rgb(0x8a6a68), rgb(0x76607c), rgb(0x34405f)), half_ = hour(rgb(0xcfdad6), rgb(0xcfc4bc), rgb(0xd0a09c), rgb(0x6a7598));
  float set = clamp(1. - abs(w - .83) / .165, 0., 1.); set = set * set * (3. - 2. * set);
  window = mix(window, rgb(0xe6a8a0), set * .80); sunlit = mix(sunlit, rgb(0xe08c88), set * .75); beam = mix(beam, vec3(1.04, .90, .82), set * .8);
  veil = mix(veil, vec3(.38, .37, .50), set * .6); wall = mix(wall, rgb(0x5e4a6c), set * .6); half_ = mix(half_, rgb(0xa484a4), set * .6);
  vec2 q = (at - .5) * vec2(1180, 786.7);
  float low = near_ ? 0. : smoothstep(110., 190., q.y), wide = near_ ? .8 : 1.2;
  vec3 own = layer(room, at, 0, wide), sun3 = layer(room, at, 1, near_ ? 2.6 : 1.4) * (1. - .08 * low), shade = layer(room, at, 2, wide), lamp = layer(room, at, 3, wide);
  float t = w * 3., sun = t < 1. ? mix(sun3.r, sun3.g, t) : t < 2. ? mix(sun3.g, sun3.b, t - 1.) : mix(sun3.b, sun3.g * .60, t - 2.), night = smoothstep(.72, 1., w);
  vec3 v = own * veil * mix(.85, 1.55, shade.g) + wall * .12 * shade.g;
  v *= mix(.94, 1.04, smoothstep(-600., 120., q.x));
  vec3 sunny = mix(own * beam * 1.10, sunlit, .22); float top = max(sunny.r, max(sunny.g, sunny.b));
  if (top > .98) sunny = mix(sunny * .98 / top, vec3(.98, .93, .80), clamp((top - .98) * 1.6, 0., 1.) * .6);
  v = mix(v, sunny, sun);
  v = mix(v, own * vec3(1.38, 1.10, .76) + .03, lamp.r * smoothstep(.62, .97, w));
  if (near_) v = mix(v, own * vec3(1.30, 1.0, .66), lampPool(at) * .55 * night * shade.g);
  vec2 desk = (q - vec2(330, -190)) / vec2(620, 430);
  v = mix(v, own * vec3(1.16, .80, .50) + vec3(.03, .015, 0), exp(-dot(desk, desk) * 1.5) * night * .80);
  v = mix(v, half_, mix(.13, .05, night) * (1. - sun) * (near_ ? .3 : 1.));
  v = mix(v, v * v * mix(1.05, .8, night) + wall * .10, clamp(shade.r * 1.25, 0., 1.) * mix(.66, .36, low));
  v *= 1. - .10 * low * smoothstep(120., 390., q.y);
  return mix(v, window, near_ ? 0. : smoothstep(.72, .96, shade.b));
}
void main() {
  vec2 p = vec2(gl_FragCoord.x, size.y - gl_FragCoord.y), at = p / max(size.x / 1.5, size.y) / vec2(1.5, 1);
  vec3 c = step_ < 1. ? music(from, at, false) : vec3(0);
  if (step_ > 0.) c = mix(c, music(to, at, close_ > 0.), step_);
  ink = vec4(clamp(c, 0., 1.), 1);
}`

// Paper is drawn in its own colours, and this goes over it, so it always shares the room's light: shadeOn() and over(). `room`
// gets the opposite, as in finish(), so only the paper changes.
const SHADE = `
vec4 shadeOn(sampler2D above, vec2 at) {
  vec3 s = vec3(0); float y = clamp(at.y, .004, .996);
  for (int j = 0; j < 8; j++) {
    float a = float(j) * 2.39996, d = sqrt((float(j) + .5) / 8.) * 3.;
    vec2 p = vec2(at.x, y) + vec2(cos(a), sin(a)) * d / vec2(1180, 780);
    s += texture(above, vec2(p.x, (clamp(p.y, .002, .998) + 1.) / 4.)).rgb / 8.;
  }
  float t = w * 3., sun = t < 1. ? mix(s.r, s.g, t) : t < 2. ? mix(s.g, s.b, t - 1.) : s.b * (3. - t), night = smoothstep(.72, 1., w), pool = lampPool(at);
  float a = mix(.20 * (1. - sun), mix(.46, .20, pool), night);
  vec3 dusk = mix(rgb(0x3a2c4a), rgb(0xffa850), smoothstep(.25, .85, pool)), deep = hour(rgb(0xa87068), rgb(0xb0705f), rgb(0x965560), rgb(0x84565c));
  return vec4(mix(deep * .55, dusk, night), a * paper * smoothstep(.6, 1., step_));
}
`
const LIGHT = PAINT.replace(/void main\(\)[^]*$/, SHADE + `void main() {
  vec2 p = vec2(gl_FragCoord.x, size.y - gl_FragCoord.y), at = p / max(size.x / 1.5, size.y) / vec2(1.5, 1);
  vec4 s = shadeOn(to, at); ink = vec4(s.rgb * s.a, s.a);
}`)
const ROOM = PAINT.replace('void main()', SHADE + 'void main()').replace('ink = vec4(', 'if (close_ > 0.) { vec4 s = shadeOn(to, at); c = (c - s.rgb * s.a) / (1. - s.a); }\n  ink = vec4(')

export async function openRoom(canvas, over) {
  const below = await painter(canvas, ROOM, false)
  const above = below.pictures && await painter(over, LIGHT, true)
  if (!above) return below
  return { ready: c => below.ready(c) && above.ready(c), show(...a) { below.show(...a); above.show(...a) } }
}

async function painter(canvas, paint, clear) {
  const gl = canvas.getContext('webgl2', { antialias: false, alpha: clear })
  if (!gl) return { ready: () => true, show() {} }
  const program = gl.createProgram()
  for (const [kind, code] of [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, paint]]) {
    const s = gl.createShader(kind)
    gl.shaderSource(s, code); gl.compileShader(s)
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(s))
    gl.attachShader(program, s)
  }
  gl.linkProgram(program); gl.useProgram(program)
  gl.bindVertexArray(gl.createVertexArray())
  const at = Object.fromEntries(['from', 'to', 'size', 'w', 'step_', 'close_', 'paper'].map(n => [n, gl.getUniformLocation(program, n)]))
  const pictures = [null, null, null, null]
  const load = async i => {
    const image = await createImageBitmap(await (await fetch(PLACES[i] + '.png')).blob(), { colorSpaceConversion: 'none' })
    const t = gl.createTexture()
    gl.bindTexture(gl.TEXTURE_2D, t)
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, gl.RGB, gl.UNSIGNED_BYTE, image)
    for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v)
    image.close()
    pictures[i] = t; drawn = ''
  }
  let drawn = ''
  await load(0)
  for (const i of [1, 2, 3]) load(i).catch(e => console.error('Room picture', PLACES[i], e))
  return {
    pictures,
    ready: corner => !!pictures[corner],
    show(hour, corner, near, paper) {
      const w = Math.max(0, Math.min(1, hour)), to = pictures[corner] ? corner : 0
      const t = to ? Math.max(0, Math.min(1, near)) : 0
      const now = [w.toFixed(4), to, t.toFixed(3), paper.toFixed(3), canvas.width, canvas.height].join()
      if (now === drawn) return
      drawn = now
      gl.viewport(0, 0, canvas.width, canvas.height)
      gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, pictures[0]); gl.uniform1i(at.from, 0)
      gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, pictures[to]); gl.uniform1i(at.to, 1)
      gl.uniform2f(at.size, canvas.width, canvas.height); gl.uniform1f(at.w, w); gl.uniform1f(at.step_, t * t * (3 - 2 * t)); gl.uniform1f(at.close_, to ? 1 : 0); gl.uniform1f(at.paper, paper)
      gl.drawArrays(gl.TRIANGLES, 0, 3)
    },
  }
}
