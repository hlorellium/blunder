// The room, the guitar and the hand, as native/neck_mac.m and native/scene.h draw them on the Mac. What is where is worked out by
// native/neck_view.h (hand.wasm), gl3d.js loads the GLB models directly into native WebGL2 VAOs, and the look is
// native/scene.metal, which web/shader.py turns into scene.js. Pictures are kept with their first row on top, as Metal has them.
import { loadGLB, makeCylinder, makeSkin, makeGBuffer, makeShadowTarget, createSurfacePrograms,
  mat4Mul, mat4FromTRS, mat4ViewFromPose, mat4PerspectiveFlipY, mat4OrthoFlipY, mat3NormalFromMat4 } from './gl3d.js'
import shaders from './scene.js'

const PLACES = ['board', 'table', 'amp', 'tapes']
const COVER = `#version 300 es
uniform float down; out vec2 uv_;
void main() { vec2 p = vec2(gl_VertexID == 1 ? 3. : -1., gl_VertexID == 2 ? 3. : -1.); uv_ = p * .5 + .5; if (down > 0.) uv_.y = 1. - uv_.y; gl_Position = vec4(p, 0, 1); }`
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
  const programs = compile(gl)
  const meshProg = createSurfacePrograms(gl, shaders.surface.code)
  const [{ x, keep, handBin }, guitar, player, marks, things, wall, board] = await Promise.all([
    loadHand(), loadGLB(gl, 'models/guitar.glb', { mergeStatic: true }), loadGLB(gl, 'models/player.glb'),
    ...['models/marks.webp', 'things.webp', 'wall.webp', 'board.webp'].map(f => get(f).then(r => r.blob()))])
  const floats = (p, n) => new Float32Array(x.memory.buffer, p, n)

  // Native WebGL2 3D assets: merged guitar/ukulele parts, shared cylinder for string wires, player pick/sleeve, and dynamic hand skins.
  const rod = makeCylinder(gl, 32)
  let ukulele = null, loadingUke = false, sceneGen = 0
  const skinGen = [0, 0]
  const ensureUkulele = () => {
    if (ukulele || loadingUke) return
    loadingUke = true
    loadGLB(gl, 'models/ukulele.glb', { mergeStatic: true }).then(u => { ukulele = u; sceneGen++; x.neck_stale() }).catch(e => { loadingUke = false; console.error('ukulele.glb', e) })
  }
  let corner = 0, skins = null
  handBin.then(file => {
    if (!x.hand_load(keep(file), file.byteLength)) throw Error('hand.bin cannot be read')
    corner = x.neck_sizes(2)
    const index = new Uint16Array(x.memory.buffer, x.hand_index(), x.neck_sizes(3)).slice()
    const uv = floats(x.hand_uv(), corner * 2).slice()
    skins = [0, 1].map(() => ({ ...makeSkin(gl, index, uv, corner), moved: true }))
    skinGen[0]++; skinGen[1]++; x.neck_stale()
  }).catch(e => console.error('hand.bin', e))

  // Reusable scratch matrices for zero-allocation 3D rasterization.
  const projM = new Float32Array(16), viewM = new Float32Array(16), modelM = new Float32Array(16)
  const mvM = new Float32Array(16), vpM = new Float32Array(16), mvpM = new Float32Array(16), normM = new Float32Array(9)
  const drawSurfaceItem = (item, mv, paint) => {
    gl.uniform1f(meshProg.surface.id, paint)
    gl.uniformMatrix4fv(meshProg.surface.mv, false, mv)
    gl.uniformMatrix3fv(meshProg.surface.norm, false, mat3NormalFromMat4(normM, mv))
    gl.bindVertexArray(item.vao)
    gl.drawElements(gl.TRIANGLES, item.count, item.indexType, 0)
  }
  const drawDepthItem = (item, mvp) => {
    gl.uniformMatrix4fv(meshProg.depth.mvp, false, mvp)
    gl.bindVertexArray(item.vao)
    gl.drawElements(gl.TRIANGLES, item.count, item.indexType, 0)
  }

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
      for (const t of v.surface) t.dispose()
      if (v.shadow) v.shadow.dispose()
      for (const t of [...v.trail, v.picture, v.roomLit, v.small, v.across, v.blur, v.halo, v.smoothTmp, v.smoothN, v.corner, v.out]) if (t) gl.deleteTexture(t.texture)
    }
    const surface = [0, 1].map(() => makeGBuffer(gl, w, h))
    const shadow = makeShadowTarget(gl, 1024)
    v = views[i] = { w, h, surface, shadow, flip: 0 }
    v.trail = [0, 1].map(() => blank(w >> 1, h >> 1, gl.R16F, gl.NEAREST))
    v.picture = blank(w, h, gl.RGBA16F, gl.LINEAR)
    v.roomLit = blank(w, h, gl.RGBA16F, gl.NEAREST)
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

  const bytes = x.neck_sizes(1), F = size / 4
  const read = i => {
    const p = shown + i * bytes, f = floats(p, bytes / 4), n = new Int32Array(x.memory.buffer, p, bytes / 4), k = F + 8 + 264 + 22
    return { frame: new Uint8Array(x.memory.buffer, p, size), floats: f, res: [f[0], f[1]], pt: [f[2], f[3]], fresh: f[12], elapsed: f[13], from: f[FROM], chalk: f[CHALK], lean: f[LEAN], wipe: f[WIPE], settle: f[SETTLE], eye: f.subarray(F, F + 8), wire: f.subarray(F + 8, F + 272), pick: f.subarray(F + 272, F + 279),
      sleeve: f.subarray(F + 279, F + 286), shadowEye: f.subarray(F + 286, F + 294), pickRests: n[k], pickHidden: n[k + 1], hand: n[k + 2], handMoved: n[k + 3], alone: n[k + 4], rests: n[k + 5], shown: n[k + 6], drawn: n[k + 7], left: f[k + 8], width: f[k + 9], seen: f[k + 10] }
  }
  // Places in BLFrame, counted in numbers.
  const FROM = 90, CHALK = 96, LEAN = 140, WIPE = 142, SETTLE = 144
  const ZERO_F32 = new Float32Array([0])
  let shown = 0
  const sceneCur = new Float32Array(286), armCur = new Float32Array(22), roomCur = new Float32Array(46)
  const sameFloats = (a, b) => { for (let k = 0; k < a.length; k++) if (a[k] !== b[k]) return false; return true }

  // The guitar and the hand, written down as surfaces, then everything up to the glow.
  function draw(i, p, strings, scale, zeroSettle = false) {
    // The hand first: making room for it can move the memory, and what was read before is gone then.
    if (skins) {
      const skin = skins[i]
      skin.moved ||= !!p.handMoved
      if (p.hand && skin.moved) {
        const ptr = x.hand_mesh(i)
        gl.bindBuffer(gl.ARRAY_BUFFER, skin.vbo)
        gl.bufferSubData(gl.ARRAY_BUFFER, 0, floats(ptr, corner * 6))
        skin.moved = false; skinGen[i]++; p = read(i)
      }
    }
    const v = sized(i, p.res[0], p.res[1]), [w, h] = [v.w, v.h], wide = canvas.clientWidth, high = canvas.clientHeight
    if (strings === 4) ensureUkulele()

    // Skip 3D G-buffer rasterization when camera and geometry are unchanged (exact same texels).
    sceneCur[0] = strings; sceneCur[1] = wide; sceneCur[2] = high; sceneCur[3] = scale; sceneCur[4] = p.from; sceneCur[5] = p.pickHidden; sceneCur[6] = p.pickRests
    sceneCur.set(p.eye, 7); sceneCur.set(p.pick, 15); sceneCur.set(p.wire, 22)
    const sceneSame = v.sceneSig && v.sceneGen === sceneGen && sameFloats(sceneCur, v.sceneSig)
    armCur[0] = strings; armCur[1] = wide; armCur[2] = high; armCur[3] = scale; armCur[4] = p.from; armCur[5] = p.hand; armCur[6] = p.hand ? skinGen[i] : 0
    armCur.set(p.eye, 7); armCur.set(p.sleeve, 15)
    const armSame = v.armSig && sameFloats(armCur, v.armSig)

    if (!sceneSame || !armSame) {
      mat4PerspectiveFlipY(projM, p.eye[7], wide / high, 1, 350)
      mat4ViewFromPose(viewM, p.eye, 0)
      gl.enable(gl.DEPTH_TEST); gl.depthFunc(gl.LESS); gl.depthMask(true)
      gl.disable(gl.BLEND); gl.disable(gl.SCISSOR_TEST); gl.disable(gl.CULL_FACE)
      gl.vertexAttrib2f(2, 0, 0)
      gl.useProgram(meshProg.surface.program)
      gl.uniformMatrix4fv(meshProg.surface.proj, false, projM)
      const vx = Math.round(-p.from * scale), vw = Math.round(wide * scale)
      if (!sceneSame) {
        gl.bindFramebuffer(gl.FRAMEBUFFER, v.surface[0].fbo)
        gl.viewport(vx, 0, vw, h)
        gl.clearColor(0, 0, 0, 0); gl.clearDepth(1); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT)
        const inst = strings === 6 ? guitar : ukulele
        if (inst) for (const item of inst.items) drawSurfaceItem(item, mat4Mul(mvM, viewM, item.matrix), item.paint)
        for (let j = 0; j < 24; j++) {
          const o = 11 * j
          if (p.wire[o + 10]) continue
          mat4FromTRS(modelM, p.wire[o], p.wire[o + 1], p.wire[o + 2], p.wire[o + 6], p.wire[o + 7], p.wire[o + 8], p.wire[o + 9], p.wire[o + 3], p.wire[o + 4], p.wire[o + 5])
          drawSurfaceItem(rod, mat4Mul(mvM, viewM, modelM), 10 + (j >> 2))
        }
        if (!p.pickHidden) {
          mat4FromTRS(modelM, p.pick[0], p.pick[1], p.pick[2], p.pick[3], p.pick[4], p.pick[5], p.pick[6], .86, .86, .86)
          const pp = p.pickRests ? 31 : 30
          for (const item of player.pick) drawSurfaceItem(item, mat4Mul(mvM, viewM, modelM), pp)
        }
        ;(v.sceneSig ??= new Float32Array(sceneCur.length)).set(sceneCur)
        v.sceneGen = sceneGen
      }
      if (!armSame) {
        gl.bindFramebuffer(gl.FRAMEBUFFER, v.surface[1].fbo)
        gl.viewport(vx, 0, vw, h)
        gl.clearColor(0, 0, 0, 0); gl.clearDepth(1); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT)
        if (p.hand) {
          mat4FromTRS(modelM, p.sleeve[0], p.sleeve[1], p.sleeve[2], p.sleeve[3], p.sleeve[4], p.sleeve[5], p.sleeve[6])
          mat4Mul(mvM, viewM, modelM)
          for (const item of player.sleeve) {
            if (item.name === 'upper' && strings !== 4) continue
            drawSurfaceItem(item, mvM, item.paint)
          }
          if (skins) drawSurfaceItem(skins[i], viewM, 20)
          // Render depth-only 1024x1024 directional hand shadow map.
          gl.bindFramebuffer(gl.FRAMEBUFFER, v.shadow.fbo)
          gl.viewport(0, 0, v.shadow.size, v.shadow.size)
          gl.colorMask(false, false, false, false)
          gl.clearDepth(1); gl.clear(gl.DEPTH_BUFFER_BIT)
          gl.useProgram(meshProg.depth.program)
          mat4OrthoFlipY(projM, p.shadowEye[7], 1, 101)
          mat4ViewFromPose(viewM, p.shadowEye, 0)
          mat4Mul(vpM, projM, viewM)
          mat4Mul(mvpM, vpM, modelM)
          for (const item of player.sleeve) {
            if (item.name === 'upper' && strings !== 4) continue
            drawDepthItem(item, mvpM)
          }
          if (skins) drawDepthItem(skins[i], vpM)
          gl.colorMask(true, true, true, true)
        }
        ;(v.armSig ??= new Float32Array(armCur.length)).set(armCur)
      }
    }
    const g = v.surface[0].color, gh = v.surface[1].color, z = v.surface[0].depth, zh = v.surface[1].depth, shDepth = v.shadow.depth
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
    // Cached 48-tap blurred & lit room backdrop: recompute only when room/camera/lighting/hover state changes.
    const ff = p.floats
    roomCur[0] = w; roomCur[1] = h; roomCur[2] = p.from; roomCur[3] = strings; roomCur[4] = here; roomCur[5] = there ? 1 : 0; roomCur[6] = hangs
    roomCur[7] = ff[7] > .01 ? 1 : 0; roomCur[8] = ff[8]; roomCur[9] = ff[140]; roomCur[10] = ff[143]; roomCur[11] = zeroSettle ? 0 : ff[144]
    roomCur.set(ff.subarray(100, 124), 12) // eye[0..5]
    roomCur.set(ff.subarray(148, 154), 36) // lit[0..3], press[0..1]
    roomCur.set(ff.subarray(156, 160), 42) // guitar[0..3]
    const roomSame = v.roomSig && !(ff[152] > 0 && !sceneSame) && sameFloats(roomCur, v.roomSig)
    if (!roomSame) {
      pass('roomBake', v.roomLit, [room, at, objects, g])
      ;(v.roomSig ??= new Float32Array(roomCur.length)).set(roomCur)
    }
    if (p.fresh > .5) v.trailClear = 0
    if (p.hand || !v.trailClear || v.trailClear < .25) {
      pass('age', v.trail[1 - v.flip], [gh, v.trail[v.flip], g, z, zh], some)
      v.flip = 1 - v.flip
      v.trailClear = p.hand ? 0 : (v.trailClear || 0) + Math.max(.016, p.elapsed)
    }
    pass('paint', v.picture, [g, gh, z, zh, letters, room, v.trail[v.flip], at, objects, shDepth, v.smoothN, v.roomLit], some)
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
