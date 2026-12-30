// The room, the guitar and the hand, as native/neck_mac.m and native/scene.h draw them on the Mac. What is where is worked out by
// native/neck_view.h (hand.wasm), Three.js loads the models and writes down which surface is where, and the look is
// native/scene.metal, which web/shader.py turns into scene.js. Pictures are kept with their first row on top, as Metal has them.
import { WebGLRenderer, Scene, Group, Mesh, PerspectiveCamera, RawShaderMaterial, WebGLRenderTarget, DepthTexture, BufferGeometry, BufferAttribute,
  InterleavedBuffer, InterleavedBufferAttribute, CylinderGeometry, GLTFLoader, GLSL3, DoubleSide, HalfFloatType, FloatType, NearestFilter, NoBlending, DynamicDrawUsage } from './vendor/three.js'
import shaders from './scene.js'

const PLACES = ['board', 'table', 'amp', 'tapes']
const COVER = `#version 300 es
uniform float down; out vec2 uv_;
void main() { vec2 p = vec2(gl_VertexID == 1 ? 3. : -1., gl_VertexID == 2 ? 3. : -1.); uv_ = p * .5 + .5; if (down > 0.) uv_.y = 1. - uv_.y; gl_Position = vec4(p, 0, 1); }`
const PLACE = `precision highp float;
uniform highp mat4 modelViewMatrix; uniform mat4 projectionMatrix; uniform mat3 normalMatrix;
in vec3 position, normal; in vec2 uv; out vec3 normal_, local_; out vec2 uv_;
void main() { local_ = position; uv_ = uv; normal_ = normalMatrix * normal; gl_Position = projectionMatrix * (modelViewMatrix * vec4(position, 1)); }`
// Sigma 9, as the Mac's.
const BLUR = `#version 300 es
precision highp float;
uniform sampler2D from_; uniform vec2 step_; in vec2 uv_; out vec4 ink_;
void main() {
  vec4 sum = textureLod(from_, uv_, 0.); float all = 1.;
  for (int i = 1; i < 28; i += 2) {
    float a = float(i), x = exp(-a * a / 162.), y = exp(-(a + 1.) * (a + 1.) / 162.), w = x + y; vec2 d = step_ * (a + y / w);
    sum += w * (textureLod(from_, uv_ + d, 0.) + textureLod(from_, uv_ - d, 0.)); all += 2. * w;
  }
  ink_ = sum / all;
}`
// Sigma 2.5 at quarter-res for smooth separable film halation (replaces 16 full-res taps/px in film()).
const HALO_BLUR = `#version 300 es
precision highp float;
uniform sampler2D from_; uniform vec2 step_; in vec2 uv_; out vec4 ink_;
void main() {
  vec4 sum = textureLod(from_, uv_, 0.); float all = 1.;
  for (int i = 1; i < 8; i += 2) {
    float a = float(i), x = exp(-a * a / 12.5), y = exp(-(a + 1.) * (a + 1.) / 12.5), w = x + y; vec2 d = step_ * (a + y / w);
    sum += w * (textureLod(from_, uv_ + d, 0.) + textureLod(from_, uv_ - d, 0.)); all += 2. * w;
  }
  ink_ = sum / all;
}`
const COPY = `#version 300 es
precision highp float;
uniform sampler2D from_; in vec2 uv_; out vec4 ink_;
void main() { ink_ = textureLod(from_, uv_, 0.); }`
// 1-tap UV-folded corner settle zoom (matches settled() in scene.metal without rerunning 48-tap blur + halo + finish).
const SETTLE_COPY = `#version 300 es
precision highp float;
uniform sampler2D from_; uniform vec2 step_; in vec2 uv_; out vec4 ink_;
void main() {
  vec2 p = abs(vec2(.5) + (uv_ - .5) / max(.5, 1. - step_.x));
  ink_ = textureLod(from_, 1. - abs(1. - p), 0.);
}`

// To neck_view.h, 0 is long ago, as on a Mac that has been on for a while. A page's own clock starts at 0.
const seconds = () => 1000 + performance.now() / 1000
const get = async f => { const r = await fetch(f); if (!r.ok) throw Error(`${f} is missing`); return r }
const bitmap = blob => createImageBitmap(blob, { colorSpaceConversion: 'none', premultiplyAlpha: 'none' })

// hand.wasm, given its poses and paints. hand.bin streams in parallel so first paint doesn't wait for it.
async function loadHand() {
  const math = { exp2: v => 2 ** v }
  for (const n of ['sin', 'cos', 'tan', 'acos', 'atan', 'exp', 'log', 'pow', 'hypot', 'atan2']) math[n] = Math[n]
  const handBin = get('hand.bin').then(r => r.arrayBuffer())
  const [made, solved, catalog] = await Promise.all([
    WebAssembly.instantiateStreaming(fetch('hand.wasm'), { math }),
    get('hands.bin').then(r => r.arrayBuffer()), get('models/catalog.json').then(r => r.json())])
  const x = made.instance.exports
  const keep = b => { const p = x.room(b.byteLength); new Uint8Array(x.memory.buffer, p, b.byteLength).set(new Uint8Array(b)); return p }
  const size = x.hand_solved(keep(solved), 0)
  x.hand_solved(keep(solved), solved.byteLength / size)
  const key = x.room(16), pose = x.room(112)
  for (const p of catalog.poses) {
    const k = new Uint8Array(x.memory.buffer, key, 16)
    k.fill(0); new TextEncoder().encodeInto(p.key, k)
    new Float32Array(x.memory.buffer, pose, 28).set(p.pose)
    x.hand_pose(p.strings, key, pose)
  }
  new Float32Array(x.memory.buffer, x.neck_palette(), 256).set(catalog.palette)
  return { x, keep, handBin }
}

export async function openRoom(canvas, over) {
  const gl = canvas.getContext('webgl2', { antialias: false, alpha: true, depth: false, stencil: false, premultipliedAlpha: true, powerPreference: 'high-performance' })
  if (!gl || !gl.getExtension('EXT_color_buffer_float')) throw Error('this browser cannot draw it (WebGL 2 is missing or turned off)')
  const loader = new GLTFLoader(), model = f => loader.loadAsync(`models/${f}.glb`).then(g => g.scene)
  const programs = compile(gl)
  const [{ x, keep, handBin }, guitar, player, marks, things, wall, board] = await Promise.all([
    loadHand(), model('guitar'), model('player'), ...['models/marks.webp', 'things.webp', 'wall.webp', 'board.webp'].map(f => get(f).then(r => r.blob()))])
  const floats = (p, n) => new Float32Array(x.memory.buffer, p, n)

  // What Three.js draws: the parts of the instrument that is played, the strings and the pick, and the hand in a scene of its own.
  const three = new WebGLRenderer({ canvas, context: gl })
  three.autoClear = true
  three.setClearColor(0, 0)
  const paints = Array.from({ length: 32 }, (_, i) => new RawShaderMaterial({ glslVersion: GLSL3, vertexShader: PLACE, fragmentShader: shaders.surface.code.replace(/#version.*\n/, ''),
    uniforms: { blId: { value: i } }, side: DoubleSide, blending: NoBlending }))
  const depthOnly = new RawShaderMaterial({
    glslVersion: GLSL3,
    vertexShader: `precision highp float; uniform highp mat4 modelViewMatrix; uniform mat4 projectionMatrix; in vec3 position; void main() { gl_Position = projectionMatrix * (modelViewMatrix * vec4(position, 1)); }`,
    fragmentShader: `precision highp float; out vec4 ink_; void main() { ink_ = vec4(0); }`,
    side: DoubleSide, colorWrite: false
  })
  // Merges static parts that share a paint ID (and don't read local position in materials.h) into one mesh per paint.
  // Cuts guitar from 139 -> ~37 draw calls and ukulele from 101 -> ~29 draw calls with identical geometry and normals.
  const mergeStatic = root => {
    root.updateMatrixWorld(true)
    const groups = new Map()
    root.traverse(n => {
      if (!n.isMesh) return
      const paint = n.material.userData.paint
      n.material = paints[paint]
      if (paint === 6 || paint === 19 || (paint >= 24 && paint < 30)) return
      let list = groups.get(paint)
      if (!list) groups.set(paint, list = [])
      list.push(n)
    })
    for (const [paint, list] of groups) {
      if (list.length < 2) continue
      let vTot = 0, iTot = 0
      for (const m of list) {
        const g = m.geometry, pos = g.getAttribute('position'), idx = g.getIndex()
        vTot += pos.count; iTot += idx ? idx.count : pos.count
      }
      const posOut = new Float32Array(vTot * 3), normOut = new Float32Array(vTot * 3)
      const idxOut = vTot > 65535 ? new Uint32Array(iTot) : new Uint16Array(iTot)
      let vOff = 0, iOff = 0
      for (const m of list) {
        const g = m.geometry, pos = g.getAttribute('position'), norm = g.getAttribute('normal'), idx = g.getIndex()
        const e = m.matrixWorld.elements
        const m00 = e[0], m01 = e[4], m02 = e[8], m03 = e[12]
        const m10 = e[1], m11 = e[5], m12 = e[9], m13 = e[13]
        const m20 = e[2], m21 = e[6], m22 = e[10], m23 = e[14]
        // Cofactor matrix of upper 3x3 for normal transform (inverse-transpose * det).
        const c00 = m11 * m22 - m12 * m21, c01 = m12 * m20 - m10 * m22, c02 = m10 * m21 - m11 * m20
        const c10 = m02 * m21 - m01 * m22, c11 = m00 * m22 - m02 * m20, c12 = m01 * m20 - m00 * m21
        const c20 = m01 * m12 - m02 * m11, c21 = m02 * m10 - m00 * m12, c22 = m00 * m11 - m01 * m10
        const det = m00 * c00 + m01 * c01 + m02 * c02, sign = det < 0 ? -1 : 1
        for (let k = 0; k < pos.count; k++) {
          const x = pos.getX(k), y = pos.getY(k), z = pos.getZ(k), o = (vOff + k) * 3
          posOut[o] = m00 * x + m01 * y + m02 * z + m03
          posOut[o + 1] = m10 * x + m11 * y + m12 * z + m13
          posOut[o + 2] = m20 * x + m21 * y + m22 * z + m23
          const nx = norm.getX(k), ny = norm.getY(k), nz = norm.getZ(k)
          const tx = (c00 * nx + c01 * ny + c02 * nz) * sign
          const ty = (c10 * nx + c11 * ny + c12 * nz) * sign
          const tz = (c20 * nx + c21 * ny + c22 * nz) * sign
          const inv = 1 / (Math.hypot(tx, ty, tz) || 1)
          normOut[o] = tx * inv; normOut[o + 1] = ty * inv; normOut[o + 2] = tz * inv
        }
        const ic = idx ? idx.count : pos.count
        if (det < 0) {
          for (let k = 0; k < ic; k += 3) {
            idxOut[iOff + k] = vOff + (idx ? idx.getX(k) : k)
            idxOut[iOff + k + 1] = vOff + (idx ? idx.getX(k + 2) : k + 2)
            idxOut[iOff + k + 2] = vOff + (idx ? idx.getX(k + 1) : k + 1)
          }
        } else {
          for (let k = 0; k < ic; k++) idxOut[iOff + k] = vOff + (idx ? idx.getX(k) : k)
        }
        vOff += pos.count; iOff += ic
        m.parent.remove(m)
      }
      const mg = new BufferGeometry()
      mg.setAttribute('position', new BufferAttribute(posOut, 3))
      mg.setAttribute('normal', new BufferAttribute(normOut, 3))
      mg.setIndex(new BufferAttribute(idxOut, 1))
      root.add(new Mesh(mg, paints[paint]))
    }
    return root
  }
  const paintModel = m => { m.traverse(n => { if (n.isMesh) n.material = paints[n.material.userData.paint] }); return m }
  mergeStatic(guitar); paintModel(player)
  const scene = new Scene(), arm = new Scene(), pick = player.getObjectByName('pick'), sleeve = player.getObjectByName('sleeve'), upper = player.getObjectByName('upper')
  const rod = new CylinderGeometry(1, 1, 1, 32)
  const wires = Array.from({ length: 24 }, (_, i) => new Mesh(rod, paints[10 + (i >> 2)]))
  pick.scale.multiplyScalar(.86)
  scene.add(guitar, pick, ...wires)
  let ukulele = null, loadingUke = false, sceneGen = 0
  const skinGen = [0, 0]
  const ensureUkulele = () => {
    if (ukulele || loadingUke) return
    loadingUke = true
    model('ukulele').then(u => { ukulele = mergeStatic(u); scene.add(ukulele); sceneGen++; x.neck_stale() }).catch(e => { loadingUke = false; console.error('ukulele.glb', e) })
  }
  let corner = 0, skins = null
  handBin.then(file => {
    if (!x.hand_load(keep(file), file.byteLength)) throw Error('hand.bin cannot be read')
    corner = x.neck_sizes(2)
    const index = new BufferAttribute(new Uint16Array(x.memory.buffer, x.hand_index(), x.neck_sizes(3)).slice(), 1)
    const uv = new BufferAttribute(floats(x.hand_uv(), corner * 2).slice(), 2)
    skins = [0, 1].map(() => {
      const g = new BufferGeometry(), b = new InterleavedBuffer(new Float32Array(corner * 6), 6).setUsage(DynamicDrawUsage)
      g.setIndex(index); g.setAttribute('uv', uv)
      g.setAttribute('position', new InterleavedBufferAttribute(b, 3, 0)); g.setAttribute('normal', new InterleavedBufferAttribute(b, 3, 3))
      const m = new Mesh(g, paints[20])
      m.frustumCulled = false
      arm.add(m)
      return { mesh: m, buffer: b, moved: true }
    })
    skinGen[0]++; skinGen[1]++; x.neck_stale()
  }).catch(e => console.error('hand.bin', e))
  sleeve.traverse(n => { if (n.isMesh) n.frustumCulled = false })
  arm.add(sleeve)
  const eye = new PerspectiveCamera(30, 1, 1, 350)
  const shadowCam = new PerspectiveCamera(30, 1, 1, 101)

  // Everything after that is this file's own: pictures, and one triangle over all of each.
  const cover = gl.createVertexArray(), pad = gl.createFramebuffer(), frame = gl.createBuffer(), size = x.neck_sizes(0)
  gl.bindBuffer(gl.UNIFORM_BUFFER, frame); gl.bufferData(gl.UNIFORM_BUFFER, size, gl.DYNAMIC_DRAW)
  const texture = (filter, how) => {
    const t = gl.createTexture()
    gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, t)
    for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, filter], [gl.TEXTURE_MAG_FILTER, filter], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v)
    how()
    return t
  }
  const unpack = () => { gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false); gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false); gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL, gl.NONE); gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4) }
  const picture = image => { unpack(); const t = texture(gl.LINEAR, () => gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE, image)); image.close(); return t }
  const blank = (w, h, format, filter) => ({ w: Math.max(1, w), h: Math.max(1, h), texture: texture(filter, () => gl.texStorage2D(gl.TEXTURE_2D, 1, format, Math.max(1, w), Math.max(1, h))) })
  // Decode board.webp once: crop the wall patches from it before uploading and closing it.
  const patch = new Int32Array(x.memory.buffer, x.neck_wall(), 4).slice()
  const [whole, lettersBmp, objectsBmp] = await Promise.all([bitmap(board), bitmap(marks), bitmap(things)])
  const layer = whole.height / 4
  const hung = await Promise.all([0, 1].map(k => Promise.all([0, 1, 2, 3].map(i => k ? createImageBitmap(wall, 0, i * patch[3], patch[2], patch[3], { colorSpaceConversion: 'none' })
    : createImageBitmap(whole, patch[0], i * layer + patch[1], patch[2], patch[3])))))
  const room = picture(whole), letters = picture(lettersBmp), objects = picture(objectsBmp)
  let hangs = 0
  const hang = k => {
    if (k === hangs) return
    hangs = k; unpack()
    gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, room)
    hung[k].forEach((b, i) => gl.texSubImage2D(gl.TEXTURE_2D, 0, patch[0], i * layer + patch[1], gl.RGBA, gl.UNSIGNED_BYTE, b))
  }
  // A corner's picture takes 50 MB in VRAM, so only one is decoded in GPU memory at a time.
  // Blobs are fetched lazily on demand (and prefetched gently after startup so opening Songs/Amp/Tapes has zero network stall).
  const cornerBlobs = [null, null, null]
  const cornerBlob = to => cornerBlobs[to - 1] ??= get(PLACES[to] + '.webp').then(r => r.blob()).catch(e => { cornerBlobs[to - 1] = null; throw e })
  const prefetch = () => { for (let i = 1; i < PLACES.length; i++) cornerBlob(i).catch(() => {}) }
  if (typeof requestIdleCallback === 'function') setTimeout(() => requestIdleCallback(prefetch, { timeout: 3000 }), 1500)
  else setTimeout(prefetch, 2000)
  const black = texture(gl.NEAREST, () => gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, 1, 1, 0, gl.RGBA, gl.UNSIGNED_BYTE, new Uint8Array([0, 0, 0, 255])))
  let here = 0, there = null, came = false
  const go = to => {
    if (to === here) return
    here = to; came = false
    if (there) gl.deleteTexture(there)
    there = null
    if (to) cornerBlob(to).then(bitmap).then(b => { if (here === to) { there = picture(b); came = true; x.neck_stale() } else b.close() }).catch(e => console.error('Room picture', PLACES[to], e))
  }

  const views = [null, null]
  const sized = (i, w, h) => {
    let v = views[i]
    if (v?.w === w && v.h === h) return v
    if (v) {
      for (const t of v.surface) { t.depthTexture.dispose(); t.dispose() }
      if (v.shadow) { v.shadow.depthTexture.dispose(); v.shadow.dispose() }
      for (const t of [...v.trail, v.picture, v.small, v.across, v.blur, v.halo, v.smoothTmp, v.smoothN, v.corner, v.out]) if (t) gl.deleteTexture(t.texture)
    }
    const surface = [0, 1].map(() => new WebGLRenderTarget(w, h, { type: HalfFloatType, minFilter: NearestFilter, magFilter: NearestFilter, generateMipmaps: false, depthTexture: new DepthTexture(w, h, FloatType) }))
    const shadow = new WebGLRenderTarget(1024, 1024, { minFilter: NearestFilter, magFilter: NearestFilter, generateMipmaps: false, depthTexture: new DepthTexture(1024, 1024, FloatType) })
    v = views[i] = { w, h, surface, shadow, flip: 0 }
    three.resetState()
    for (const t of [...surface, shadow]) three.initRenderTarget(t)
    three.resetState()
    v.trail = [0, 1].map(() => blank(w >> 1, h >> 1, gl.R16F, gl.NEAREST))
    v.picture = blank(w, h, gl.RGBA16F, gl.LINEAR)
    ;[v.small, v.across, v.blur, v.halo] = [0, 0, 0, 0].map(() => blank(w >> 2, h >> 2, gl.RGBA16F, gl.LINEAR))
    v.smoothTmp = blank(w >> 1, h >> 1, gl.RGBA16F, gl.NEAREST)
    v.smoothN = blank(w >> 1, h >> 1, gl.RGBA16F, gl.LINEAR)
    v.corner = i ? null : blank(w, h, gl.RGBA8, gl.LINEAR)
    v.out = i ? blank(w, h, gl.RGBA8, gl.LINEAR) : null
    x.neck_stale()
    return v
  }

  // One pass: `to` a picture, or the canvas when there is none.
  function pass(name, to, pictures, { share = 1, box, clear, blend, set, at = [0, 0] } = {}) {
    const p = programs[name], w = to?.w ?? canvas.width, h = to?.h ?? canvas.height
    gl.bindFramebuffer(gl.FRAMEBUFFER, to ? pad : null)
    if (to) gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, to.texture, 0)
    gl.useProgram(p.program)
    gl.uniform1f(p.down, to ? 0 : 1)
    if (set) gl.uniform2f(p.step, ...set)
    pictures.forEach((t, i) => { gl.activeTexture(gl.TEXTURE0 + i); gl.bindTexture(gl.TEXTURE_2D, t.texture ?? t) })
    if (clear) { gl.disable(gl.SCISSOR_TEST); gl.clearColor(0, 0, 0, 0); gl.clear(gl.COLOR_BUFFER_BIT) }
    gl.viewport(at[0], at[1], box?.[2] ?? w, box?.[3] ?? h)
    if (share < 1) { gl.enable(gl.SCISSOR_TEST); gl.scissor(0, 0, Math.max(1, Math.ceil(share * w)), h) }
    else if (box && !blend) { gl.enable(gl.SCISSOR_TEST); gl.scissor(...box); gl.viewport(0, 0, w, h) }
    else gl.disable(gl.SCISSOR_TEST)
    if (blend) { gl.enable(gl.BLEND); gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA) } else gl.disable(gl.BLEND)
    gl.drawArrays(gl.TRIANGLES, 0, 3)
  }

  const pose = (n, v, i) => { n.position.set(v[i], v[i + 1], v[i + 2]); n.quaternion.set(v[i + 3], v[i + 4], v[i + 5], v[i + 6]) }
  const bytes = x.neck_sizes(1), F = size / 4
  const read = i => {
    const p = shown + i * bytes, f = floats(p, bytes / 4), n = new Int32Array(x.memory.buffer, p, bytes / 4), k = F + 8 + 264 + 22
    return { frame: new Uint8Array(x.memory.buffer, p, size), res: [f[0], f[1]], pt: [f[2], f[3]], fresh: f[12], elapsed: f[13], from: f[FROM], chalk: f[CHALK], lean: f[LEAN], wipe: f[WIPE], settle: f[SETTLE], eye: f.subarray(F, F + 8), wire: f.subarray(F + 8, F + 272), pick: f.subarray(F + 272, F + 279),
      sleeve: f.subarray(F + 279, F + 286), shadowEye: f.subarray(F + 286, F + 294), pickRests: n[k], pickHidden: n[k + 1], hand: n[k + 2], handMoved: n[k + 3], alone: n[k + 4], rests: n[k + 5], shown: n[k + 6], drawn: n[k + 7], left: f[k + 8], width: f[k + 9], seen: f[k + 10] }
  }
  // Places in BLFrame, counted in numbers.
  const FROM = 90, CHALK = 96, LEAN = 140, WIPE = 142, SETTLE = 144
  const ZERO_F32 = new Float32Array([0])
  let shown = 0
  const sceneCur = new Float32Array(286), armCur = new Float32Array(22)
  const sameFloats = (a, b) => { for (let k = 0; k < a.length; k++) if (a[k] !== b[k]) return false; return true }

  // The guitar and the hand, written down as surfaces, then everything up to the glow.
  function draw(i, p, strings, scale, zeroSettle = false) {
    // The hand first: making room for it can move the memory, and what was read before is gone then.
    if (skins) {
      const skin = skins[i]
      skin.moved ||= !!p.handMoved
      if (p.hand && skin.moved) { skin.buffer.array.set(floats(x.hand_mesh(i), corner * 6)); skin.buffer.needsUpdate = true; skin.moved = false; skinGen[i]++; p = read(i) }
    }
    const v = sized(i, p.res[0], p.res[1]), [w, h] = [v.w, v.h], wide = canvas.clientWidth, high = canvas.clientHeight
    if (strings === 4) ensureUkulele()

    // Skip Three.js G-buffer rasterization when camera and geometry are unchanged (exact same texels).
    sceneCur[0] = strings; sceneCur[1] = wide; sceneCur[2] = high; sceneCur[3] = scale; sceneCur[4] = p.from; sceneCur[5] = p.pickHidden; sceneCur[6] = p.pickRests
    sceneCur.set(p.eye, 7); sceneCur.set(p.pick, 15); sceneCur.set(p.wire, 22)
    const sceneSame = v.sceneSig && v.sceneGen === sceneGen && sameFloats(sceneCur, v.sceneSig)
    armCur[0] = strings; armCur[1] = wide; armCur[2] = high; armCur[3] = scale; armCur[4] = p.from; armCur[5] = p.hand; armCur[6] = p.hand ? skinGen[i] : 0
    armCur.set(p.eye, 7); armCur.set(p.sleeve, 15)
    const armSame = v.armSig && sameFloats(armCur, v.armSig)

    if (!sceneSame || !armSame) {
      eye.fov = p.eye[7] * 180 / Math.PI; eye.aspect = wide / high; pose(eye, p.eye, 0)
      eye.updateProjectionMatrix()
      eye.projectionMatrix.elements[5] *= -1
      eye.projectionMatrixInverse.copy(eye.projectionMatrix).invert()
      three.resetState()
      if (!sceneSame) {
        guitar.visible = strings === 6
        if (ukulele) ukulele.visible = strings === 4
        wires.forEach((n, j) => {
          const o = 11 * j
          n.visible = !p.wire[o + 10]
          if (!n.visible) return
          n.position.set(p.wire[o], p.wire[o + 1], p.wire[o + 2]); n.scale.set(p.wire[o + 3], p.wire[o + 4], p.wire[o + 5]); n.quaternion.set(p.wire[o + 6], p.wire[o + 7], p.wire[o + 8], p.wire[o + 9])
        })
        pick.visible = !p.pickHidden; pose(pick, p.pick, 0)
        pick.traverse(n => { if (n.isMesh) n.material = paints[p.pickRests ? 31 : 30] })
        const t = v.surface[0]
        t.viewport.set(Math.round(-p.from * scale), 0, Math.round(wide * scale), h)
        three.setRenderTarget(t)
        three.render(scene, eye)
        ;(v.sceneSig ??= new Float32Array(sceneCur.length)).set(sceneCur)
        v.sceneGen = sceneGen
      }
      if (!armSame) {
        sleeve.visible = !!p.hand; pose(sleeve, p.sleeve, 0); upper.visible = strings === 4
        if (skins) skins.forEach((s, j) => { s.mesh.visible = j === i && !!p.hand })
        const t = v.surface[1]
        t.viewport.set(Math.round(-p.from * scale), 0, Math.round(wide * scale), h)
        three.setRenderTarget(t)
        three.render(arm, eye)
        if (p.hand) {
          const R = p.shadowEye[7]
          pose(shadowCam, p.shadowEye, 0)
          shadowCam.projectionMatrix.set(1 / R, 0, 0, 0, 0, -1 / R, 0, 0, 0, 0, -.02, -1.02, 0, 0, 0, 1)
          shadowCam.projectionMatrixInverse.copy(shadowCam.projectionMatrix).invert()
          arm.overrideMaterial = depthOnly
          three.setRenderTarget(v.shadow)
          three.render(arm, shadowCam)
          arm.overrideMaterial = null
        }
        ;(v.armSig ??= new Float32Array(armCur.length)).set(armCur)
      }
      three.resetState()
    }
    const own = t => three.properties.get(t).__webglTexture
    const [g, gh] = v.surface.map(t => own(t.texture)), [z, zh] = v.surface.map(t => own(t.depthTexture)), shDepth = own(v.shadow.depthTexture)
    gl.bindVertexArray(cover)
    gl.disable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE); gl.depthMask(false)
    gl.bindBufferBase(gl.UNIFORM_BUFFER, 0, frame)
    gl.bufferSubData(gl.UNIFORM_BUFFER, 0, p.frame)
    if (zeroSettle) gl.bufferSubData(gl.UNIFORM_BUFFER, SETTLE * 4, ZERO_F32)
    if (!armSame && p.hand) {
      pass('skinBlurH', v.smoothTmp, [gh, zh])
      pass('skinBlurV', v.smoothN, [v.smoothTmp])
    }
    const share = p.seen > 0 ? Math.min(1, p.seen / p.pt[0]) : 1, at = there ?? room, some = { share }
    if (p.fresh > .5) v.trailClear = 0
    if (p.hand || !v.trailClear || v.trailClear < .25) {
      pass('age', v.trail[1 - v.flip], [gh, v.trail[v.flip], g, z, zh], some)
      v.flip = 1 - v.flip
      v.trailClear = p.hand ? 0 : (v.trailClear || 0) + Math.max(.016, p.elapsed)
    }
    pass('paint', v.picture, [g, gh, z, zh, letters, room, v.trail[v.flip], at, objects, shDepth, v.smoothN], some)
    // In a settled/settling corner without guitar or hand, `paint` writes glow=0 everywhere, so skip the 3-pass bloom blur.
    const noGlow = !!p.alone && p.lean >= 1 && !p.hand
    if (!noGlow) {
      pass('bright', v.small, [v.picture], some)
      pass('blur', v.across, [v.small], { set: [1 / v.small.w, 0] })
      pass('blur', v.blur, [v.across], { set: [0, 1 / v.small.h] })
    }
    pass('haloDown', v.small, [v.picture], some)
    pass('haloBlur', v.across, [v.small], { set: [1 / v.small.w, 0] })
    pass('haloBlur', v.halo, [v.across], { set: [0, 1 / v.small.h] })
    return { v, g, gh, at, blur: noGlow ? black : v.blur, some, w, h, geomChanged: !sceneSame || !armSame }
  }

  const words = over.getContext('2d')
  const desk = x.room(1024)
  let last = '', emptied = true, resting = null, kept = null, overBox = [0, 0], chalkAt = 0, chalkKey = '', cornerKey = ''
  x.neck_start(seconds())
  // Shaders are only made ready when something is drawn with them, so that happens before the page shows.
  return {
    ready: c => c === 0 || (c === here && came),
    // What blunder_neck_show is given, with every list already taken out of the app's memory. Returns the string that was plucked, or -1.
    show(a) {
      const wide = canvas.clientWidth, high = canvas.clientHeight, scale = Math.min(Math.min(3, devicePixelRatio || 1), Math.sqrt(8.3e6 / Math.max(1, wide * high)))
      const w = Math.round(wide * scale), h = Math.round(high * scale)
      if (w < 8 || h < 8) return -1
      if (canvas.width !== w || canvas.height !== h) { canvas.width = over.width = w; canvas.height = over.height = h; x.neck_stale(); kept = null; chalkKey = ''; cornerKey = '' }
      go(Math.max(0, Math.min(PLACES.length - 1, a.corner)))
      hang(a.strings === 6 ? 1 : 0)
      let to = desk
      const lay = list => { const p = to; new Uint8Array(x.memory.buffer, p, list.byteLength).set(new Uint8Array(list.buffer, list.byteOffset, list.byteLength)); to = (p + list.byteLength + 15) & ~15; return p }
      // `blunder.hour = 1` in the console holds the light, as --hour does.
      if (a.hour >= 0) { a.light = a.light.slice(); a.light[0] = a.hour }
      const lists = [a.frame, a.light, a.chalk, a.shapes, a.fingers, a.tint, a.energy, a.heard].map(lay)
      const quiet = matchMedia('(prefers-reduced-motion: reduce)').matches ? 1 : 0
      const picked = x.neck_picked()
      shown = x.neck_show(...lists, a.camera, a.strings, here, a.near, a.pose, a.pulse, a.phase, a.stroke, a.hand, a.full, a.focus, a.covered, a.reset, a.split,
        wide, high, scale, there ? 1 : 0, 1, quiet, seconds())
      const next = read(1)
      if (next.shown && next.drawn) {
        const d = draw(1, next, a.strings, scale)
        pass('finish', d.v.out, [d.v.picture, d.blur, d.at, d.v.halo], d.some)
      }
      const main = read(0), [hour, hit, muddy, paper] = a.light
      const same = main.rests && resting && kept && Math.abs(hour - resting[0]) < 1e-3 && Math.abs(paper - resting[1]) < 4e-3
      resting = main.rests ? [hour, paper] : null
      if (same) return picked
      // Static corners (Table, Tapes): render the 1:1 settled room + paper light ONCE and zoom via a 1-tap shader during
      // the 0.24s settle animation instead of rerunning 48-tap blur + halo + 4K WebGL->2D drawImage every frame.
      if (there && main.alone && main.lean >= 1 && !main.hand && main.chalk <= 0 && hit > 1 && muddy > 1) {
        const ck = `${here}|${w}|${h}|${Math.round(hour * 500)}|${Math.round(paper * 250)}`
        const v0 = sized(0, main.res[0], main.res[1])
        if (ck !== cornerKey) {
          const d = kept = draw(0, main, a.strings, scale, true)
          pass('finish', v0.corner, [d.v.picture, d.blur, d.at, d.v.halo], d.some)
          const none = paper <= .01
          if (!none) {
            pass('light', null, [d.at], { clear: true, box: [0, 0, w, h] })
            words.clearRect(0, 0, w, h)
            words.drawImage(canvas, 0, 0, w, h, 0, 0, w, h)
            overBox = [w, h]
          } else if (!emptied) { words.clearRect(0, 0, overBox[0] || w, overBox[1] || h); overBox = [0, 0] }
          emptied = none
          cornerKey = ck; chalkKey = ''
        }
        gl.bindVertexArray(cover)
        gl.disable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE); gl.depthMask(false)
        pass('settleCopy', null, [v0.corner], { set: [main.settle, 0] })
        return picked
      }
      cornerKey = ''
      const d = kept = draw(0, main, a.strings, scale)
      // The light that lies over the words is drawn first and lifted onto its own canvas, as a page can't show two pictures from one place.
      const none = main.chalk <= 0 && (paper <= .01 || !main.lean)
      if (!none) {
        const k = Math.max(wide / 1180, high / 786.7) * scale, lit = main.chalk <= 0
        const bw = lit ? w : Math.min(w, Math.floor(500 * k)), bh = lit ? h : Math.min(h, Math.floor(740 * k))
        const wipe = main.wipe
        const nowMs = performance.now()
        const ck = `${lit ? 1 : 0}|${bw}|${bh}|${a.chalk[0].toFixed(1)},${a.chalk[1].toFixed(1)},${a.chalk[2].toFixed(1)},${a.chalk[3].toFixed(1)}|${Math.round(hour * 500)}|${Math.round(paper * 250)}|${main.lean.toFixed(3)}`
        // On a calm settled board, chalk dust only drifts via slow sun shafts (~18 s cycle), so updating #light at 10 Hz
        // is visually identical while avoiding a WebGL->2D copy stall on 5 of every 6 frames.
        const active = d.geomChanged || lit || wipe < .999 || hit < 1 || muddy < 1 || a.near > 0 || ck !== chalkKey || emptied
        if (active || nowMs - chalkAt >= 100) {
          pass(lit ? 'light' : 'chalk', null, lit ? [d.at] : [d.v.picture, d.blur, d.g, d.gh, d.v.halo], { clear: true, box: [0, h - bh, bw, bh] })
          words.clearRect(0, 0, Math.max(bw, overBox[0]), Math.max(bh, overBox[1]))
          words.drawImage(canvas, 0, 0, bw, bh, 0, 0, bw, bh)
          overBox = [bw, bh]; chalkAt = nowMs; chalkKey = ck
        }
      } else if (!emptied) { words.clearRect(0, 0, overBox[0] || w, overBox[1] || h); overBox = [0, 0]; chalkKey = '' }
      emptied = none
      pass('finish', null, [d.v.picture, d.blur, d.at, d.v.halo], d.some)
      if (next.shown && views[1]) pass('copy', null, [views[1].out], { blend: true, at: [Math.round(next.left * scale), 0], box: [0, 0, views[1].w, views[1].h] })
      return picked
    },
    place: (strings, frets, fingers, count) => {
      const at = desk, wire = desk + 64
      new BigInt64Array(x.memory.buffer, desk + 512, 12).set(frets); new Uint8Array(x.memory.buffer, desk + 640, 12).set(fingers)
      x.neck_place(strings, desk + 512, desk + 640, at, wire, Math.min(count, 100))
      return [floats(at, 12), floats(wire, count)]
    },
    down: (px, py) => !!x.neck_down(px, py), drag: (px, py) => x.neck_drag(px, py), up: (px, py) => x.neck_up(px, py),
  }
}

function compile(gl) {
  const make = (kind, code) => { const s = gl.createShader(kind); gl.shaderSource(s, code); gl.compileShader(s); return s }
  const vertex = make(gl.VERTEX_SHADER, COVER), all = {}
  const codes = { ...shaders, blur: { code: BLUR, textures: ['from_'] }, haloBlur: { code: HALO_BLUR, textures: ['from_'] }, copy: { code: COPY, textures: ['from_'] }, settleCopy: { code: SETTLE_COPY, textures: ['from_'] } }
  for (const [name, { code }] of Object.entries(codes)) if (name !== 'surface') {
    const program = gl.createProgram(), s = make(gl.FRAGMENT_SHADER, code)
    gl.attachShader(program, vertex); gl.attachShader(program, s); gl.linkProgram(program)
    all[name] = { program, s }
  }
  for (const [name, p] of Object.entries(all)) {
    if (!gl.getProgramParameter(p.program, gl.LINK_STATUS)) throw Error(`${name}: ${gl.getShaderInfoLog(p.s) || gl.getProgramInfoLog(p.program)}`)
    gl.useProgram(p.program)
    codes[name].textures.forEach((t, i) => gl.uniform1i(gl.getUniformLocation(p.program, t), i))
    const block = gl.getUniformBlockIndex(p.program, 'Frame_')
    if (block !== gl.INVALID_INDEX) gl.uniformBlockBinding(p.program, block, 0)
    p.down = gl.getUniformLocation(p.program, 'down'); p.step = gl.getUniformLocation(p.program, 'step_')
  }
  return all
}
