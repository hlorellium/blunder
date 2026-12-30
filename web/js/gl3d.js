// Lightweight native WebGL2 glTF 2.0 / GLB loader and 3D G-buffer/shadow renderer for Blunder.
// Replaces Three.js with direct VAOs, KHR_mesh_quantization support, static paint-batch merging, and zero-alloc matrix math.

const I4 = new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1])

export function mat4Mul(out, a, b) {
  const a00 = a[0], a01 = a[1], a02 = a[2], a03 = a[3]
  const a10 = a[4], a11 = a[5], a12 = a[6], a13 = a[7]
  const a20 = a[8], a21 = a[9], a22 = a[10], a23 = a[11]
  const a30 = a[12], a31 = a[13], a32 = a[14], a33 = a[15]
  for (let c = 0; c < 4; c++) {
    const o = c * 4, b0 = b[o], b1 = b[o + 1], b2 = b[o + 2], b3 = b[o + 3]
    out[o] = a00 * b0 + a10 * b1 + a20 * b2 + a30 * b3
    out[o + 1] = a01 * b0 + a11 * b1 + a21 * b2 + a31 * b3
    out[o + 2] = a02 * b0 + a12 * b1 + a22 * b2 + a32 * b3
    out[o + 3] = a03 * b0 + a13 * b1 + a23 * b2 + a33 * b3
  }
  return out
}

export function mat4FromTRS(out, px, py, pz, qx, qy, qz, qw, sx = 1, sy = 1, sz = 1) {
  const x2 = qx + qx, y2 = qy + qy, z2 = qz + qz
  const xx = qx * x2, xy = qx * y2, xz = qx * z2
  const yy = qy * y2, yz = qy * z2, zz = qz * z2
  const wx = qw * x2, wy = qw * y2, wz = qw * z2
  out[0] = (1 - (yy + zz)) * sx; out[1] = (xy + wz) * sx; out[2] = (xz - wy) * sx; out[3] = 0
  out[4] = (xy - wz) * sy; out[5] = (1 - (xx + zz)) * sy; out[6] = (yz + wx) * sy; out[7] = 0
  out[8] = (xz + wy) * sz; out[9] = (yz - wx) * sz; out[10] = (1 - (xx + yy)) * sz; out[11] = 0
  out[12] = px; out[13] = py; out[14] = pz; out[15] = 1
  return out
}

// Inverse of rigid camera pose T(at) * R(quat): upper 3x3 is R^T, column 3 is -R^T * at.
export function mat4ViewFromPose(out, p, o = 0) {
  const px = p[o], py = p[o + 1], pz = p[o + 2]
  const qx = p[o + 3], qy = p[o + 4], qz = p[o + 5], qw = p[o + 6]
  const x2 = qx + qx, y2 = qy + qy, z2 = qz + qz
  const xx = qx * x2, xy = qx * y2, xz = qx * z2
  const yy = qy * y2, yz = qy * z2, zz = qz * z2
  const wx = qw * x2, wy = qw * y2, wz = qw * z2
  const r00 = 1 - (yy + zz), r01 = xy + wz, r02 = xz - wy
  const r10 = xy - wz, r11 = 1 - (xx + zz), r12 = yz + wx
  const r20 = xz + wy, r21 = yz - wx, r22 = 1 - (xx + yy)
  out[0] = r00; out[1] = r10; out[2] = r20; out[3] = 0
  out[4] = r01; out[5] = r11; out[6] = r21; out[7] = 0
  out[8] = r02; out[9] = r12; out[10] = r22; out[11] = 0
  out[12] = -(r00 * px + r01 * py + r02 * pz)
  out[13] = -(r10 * px + r11 * py + r12 * pz)
  out[14] = -(r20 * px + r21 * py + r22 * pz)
  out[15] = 1
  return out
}

// Perspective projection with Y flipped so framebuffer row 0 is top (matching Metal).
export function mat4PerspectiveFlipY(out, fovRad, aspect, near, far) {
  const f = 1 / Math.tan(fovRad * .5), nf = 1 / (near - far)
  out.fill(0)
  out[0] = f / aspect
  out[5] = -f
  out[10] = (far + near) * nf
  out[11] = -1
  out[14] = 2 * far * near * nf
  return out
}

// Orthographic projection [-R, R]^2 with Y flipped (matching Metal top-down) and depth [near, far] -> [-1, 1].
export function mat4OrthoFlipY(out, R, near, far) {
  const inv = 1 / R, nf = 1 / (far - near)
  out.fill(0)
  out[0] = inv
  out[5] = -inv
  out[10] = -2 * nf
  out[14] = -(far + near) * nf
  out[15] = 1
  return out
}

// Inverse-transpose of upper 3x3 of column-major 4x4 matrix `m`.
export function mat3NormalFromMat4(out, m) {
  const m00 = m[0], m01 = m[4], m02 = m[8]
  const m10 = m[1], m11 = m[5], m12 = m[9]
  const m20 = m[2], m21 = m[6], m22 = m[10]
  const c00 = m11 * m22 - m12 * m21, c01 = m12 * m20 - m10 * m22, c02 = m10 * m21 - m11 * m20
  const c10 = m02 * m21 - m01 * m22, c11 = m00 * m22 - m02 * m20, c12 = m01 * m20 - m00 * m21
  const c20 = m01 * m12 - m02 * m11, c21 = m02 * m10 - m00 * m12, c22 = m00 * m11 - m01 * m10
  const det = m00 * c00 + m01 * c01 + m02 * c02
  const inv = det ? 1 / det : 1
  out[0] = c00 * inv; out[1] = c10 * inv; out[2] = c20 * inv
  out[3] = c01 * inv; out[4] = c11 * inv; out[5] = c21 * inv
  out[6] = c02 * inv; out[7] = c12 * inv; out[8] = c22 * inv
  return out
}

const COMP_SIZE = { 5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4 }
const TYPE_COMPS = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }

function readAccessor(gltf, bin, index) {
  const acc = gltf.accessors[index], bv = gltf.bufferViews[acc.bufferView]
  const comps = TYPE_COMPS[acc.type], cSize = COMP_SIZE[acc.componentType]
  const offset = (bv.byteOffset || 0) + (acc.byteOffset || 0)
  const stride = bv.byteStride || comps * cSize
  return { acc, offset, stride, comps, cSize, count: acc.count, componentType: acc.componentType, normalized: !!acc.normalized, bin }
}

function readVec3Floats(info) {
  const { bin, offset, stride, count, componentType, normalized } = info
  const dv = new DataView(bin.buffer, bin.byteOffset, bin.byteLength)
  const out = new Float32Array(count * 3)
  const scale = normalized ? (componentType === 5122 ? 1 / 32767 : componentType === 5120 ? 1 / 127 : componentType === 5123 ? 1 / 65535 : 1 / 255) : 1
  for (let i = 0; i < count; i++) {
    const p = offset + i * stride, o = i * 3
    if (componentType === 5126) {
      out[o] = dv.getFloat32(p, true); out[o + 1] = dv.getFloat32(p + 4, true); out[o + 2] = dv.getFloat32(p + 8, true)
    } else if (componentType === 5122) {
      if (normalized) {
        out[o] = Math.max(-1, dv.getInt16(p, true) * scale)
        out[o + 1] = Math.max(-1, dv.getInt16(p + 2, true) * scale)
        out[o + 2] = Math.max(-1, dv.getInt16(p + 4, true) * scale)
      } else {
        out[o] = dv.getInt16(p, true); out[o + 1] = dv.getInt16(p + 2, true); out[o + 2] = dv.getInt16(p + 4, true)
      }
    } else if (componentType === 5123) {
      out[o] = dv.getUint16(p, true) * scale; out[o + 1] = dv.getUint16(p + 2, true) * scale; out[o + 2] = dv.getUint16(p + 4, true) * scale
    } else if (componentType === 5120) {
      out[o] = dv.getInt8(p) * scale; out[o + 1] = dv.getInt8(p + 1) * scale; out[o + 2] = dv.getInt8(p + 2) * scale
    } else {
      out[o] = dv.getUint8(p) * scale; out[o + 1] = dv.getUint8(p + 1) * scale; out[o + 2] = dv.getUint8(p + 2) * scale
    }
  }
  return out
}

function readIndices(info) {
  const { bin, offset, stride, count, componentType } = info
  const dv = new DataView(bin.buffer, bin.byteOffset, bin.byteLength)
  const out = new Uint32Array(count)
  for (let i = 0; i < count; i++) {
    const p = offset + i * stride
    out[i] = componentType === 5123 ? dv.getUint16(p, true) : componentType === 5125 ? dv.getUint32(p, true) : dv.getUint8(p)
  }
  return out
}

function uploadMesh(gl, pos, norm, idx) {
  const vao = gl.createVertexArray()
  gl.bindVertexArray(vao)
  const pBuf = gl.createBuffer()
  gl.bindBuffer(gl.ARRAY_BUFFER, pBuf); gl.bufferData(gl.ARRAY_BUFFER, pos, gl.STATIC_DRAW)
  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 0, 0)
  const nBuf = gl.createBuffer()
  gl.bindBuffer(gl.ARRAY_BUFFER, nBuf); gl.bufferData(gl.ARRAY_BUFFER, norm, gl.STATIC_DRAW)
  gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 0, 0)
  const iBuf = gl.createBuffer()
  const narrow = pos.length / 3 <= 65535
  const idxData = narrow ? (idx instanceof Uint16Array ? idx : new Uint16Array(idx)) : (idx instanceof Uint32Array ? idx : new Uint32Array(idx))
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, iBuf); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, idxData, gl.STATIC_DRAW)
  gl.bindVertexArray(null)
  return { vao, count: idxData.length, indexType: narrow ? gl.UNSIGNED_SHORT : gl.UNSIGNED_INT, buffers: [pBuf, nBuf, iBuf] }
}

function transformGeom(pos, norm, idx, m) {
  const nVerts = pos.length / 3
  const posOut = new Float32Array(pos.length), normOut = new Float32Array(norm.length)
  const m00 = m[0], m01 = m[4], m02 = m[8], m03 = m[12]
  const m10 = m[1], m11 = m[5], m12 = m[9], m13 = m[13]
  const m20 = m[2], m21 = m[6], m22 = m[10], m23 = m[14]
  const c00 = m11 * m22 - m12 * m21, c01 = m12 * m20 - m10 * m22, c02 = m10 * m21 - m11 * m20
  const c10 = m02 * m21 - m01 * m22, c11 = m00 * m22 - m02 * m20, c12 = m01 * m20 - m00 * m21
  const c20 = m01 * m12 - m02 * m11, c21 = m02 * m10 - m00 * m12, c22 = m00 * m11 - m01 * m10
  const det = m00 * c00 + m01 * c01 + m02 * c02, sign = det < 0 ? -1 : 1
  for (let k = 0; k < nVerts; k++) {
    const o = k * 3, x = pos[o], y = pos[o + 1], z = pos[o + 2]
    posOut[o] = m00 * x + m01 * y + m02 * z + m03
    posOut[o + 1] = m10 * x + m11 * y + m12 * z + m13
    posOut[o + 2] = m20 * x + m21 * y + m22 * z + m23
    const nx = norm[o], ny = norm[o + 1], nz = norm[o + 2]
    const tx = (c00 * nx + c01 * ny + c02 * nz) * sign
    const ty = (c10 * nx + c11 * ny + c12 * nz) * sign
    const tz = (c20 * nx + c21 * ny + c22 * nz) * sign
    const inv = 1 / (Math.hypot(tx, ty, tz) || 1)
    normOut[o] = tx * inv; normOut[o + 1] = ty * inv; normOut[o + 2] = tz * inv
  }
  const idxOut = new Uint32Array(idx.length)
  if (det < 0) {
    for (let k = 0; k < idx.length; k += 3) { idxOut[k] = idx[k]; idxOut[k + 1] = idx[k + 2]; idxOut[k + 2] = idx[k + 1] }
  } else idxOut.set(idx)
  return { pos: posOut, norm: normOut, idx: idxOut }
}

function nodeLocalMatrix(node) {
  if (node.matrix) return new Float32Array(node.matrix)
  const t = node.translation || [0, 0, 0], r = node.rotation || [0, 0, 0, 1], s = node.scale || [1, 1, 1]
  return mat4FromTRS(new Float32Array(16), t[0], t[1], t[2], r[0], r[1], r[2], r[3], s[0], s[1], s[2])
}

// Parses a GLB binary and returns uploaded GPU draw items.
// - When `mergeStatic` is true (guitar/ukulele): static paints (not 6, 19, 24..29) are baked & merged into one VAO per paint.
// - When `mergeStatic` is false (player): preserves named subtrees (`sleeve`, `upper`, `pick`) with exact local coordinates.
export async function loadGLB(gl, url, { mergeStatic = false } = {}) {
  const r = await fetch(url)
  if (!r.ok) throw Error(`${url} is missing`)
  const buf = await r.arrayBuffer(), dv = new DataView(buf)
  if (dv.getUint32(0, true) !== 0x46546C67) throw Error(`${url}: invalid GLB`)
  const jsonLen = dv.getUint32(12, true)
  const gltf = JSON.parse(new TextDecoder().decode(new Uint8Array(buf, 20, jsonLen)))
  const binOff = 20 + jsonLen
  const binLen = dv.getUint32(binOff, true)
  const bin = new Uint8Array(buf, binOff + 8, binLen)

  const rawParts = []
  const named = new Map()
  const walk = (ni, parentMat, groupName) => {
    const node = gltf.nodes[ni], local = nodeLocalMatrix(node)
    const world = mat4Mul(new Float32Array(16), parentMat, local)
    const name = node.name || null
    const owner = name === 'sleeve' || name === 'pick' ? name : groupName
    if (name) named.set(name, { node, local, world })
    if (node.mesh !== undefined) {
      for (const prim of gltf.meshes[node.mesh].primitives) {
        const paint = gltf.materials[prim.material]?.extras?.paint ?? 0
        const pos = readVec3Floats(readAccessor(gltf, bin, prim.attributes.POSITION))
        const norm = readVec3Floats(readAccessor(gltf, bin, prim.attributes.NORMAL))
        const idx = prim.indices !== undefined ? readIndices(readAccessor(gltf, bin, prim.indices)) : Uint32Array.from({ length: pos.length / 3 }, (_, i) => i)
        rawParts.push({ name, owner, paint, pos, norm, idx, local, world })
      }
    }
    if (node.children) for (const c of node.children) walk(c, world, owner)
  }
  const roots = gltf.scenes[gltf.scene ?? 0].nodes
  for (const root of roots) walk(root, I4, null)

  if (mergeStatic) {
    const items = [], groups = new Map()
    for (const p of rawParts) {
      if (p.paint === 6 || p.paint === 19 || (p.paint >= 24 && p.paint < 30)) {
        items.push({ ...uploadMesh(gl, p.pos, p.norm, p.idx), paint: p.paint, matrix: p.world })
      } else {
        let list = groups.get(p.paint)
        if (!list) groups.set(p.paint, list = [])
        list.push(p)
      }
    }
    for (const [paint, list] of groups) {
      let vTot = 0, iTot = 0
      for (const p of list) { vTot += p.pos.length / 3; iTot += p.idx.length }
      const posOut = new Float32Array(vTot * 3), normOut = new Float32Array(vTot * 3), idxOut = new Uint32Array(iTot)
      let vOff = 0, iOff = 0
      for (const p of list) {
        const baked = transformGeom(p.pos, p.norm, p.idx, p.world)
        posOut.set(baked.pos, vOff * 3); normOut.set(baked.norm, vOff * 3)
        for (let k = 0; k < baked.idx.length; k++) idxOut[iOff + k] = vOff + baked.idx[k]
        vOff += baked.pos.length / 3; iOff += baked.idx.length
      }
      items.push({ ...uploadMesh(gl, posOut, normOut, idxOut), paint, matrix: I4 })
    }
    return { items }
  }

  // Player model: bake each part's quantization matrix into local cm coordinates relative to its movable parent (`sleeve` or `pick`).
  const sleeve = [], pick = []
  for (const p of rawParts) {
    const baked = transformGeom(p.pos, p.norm, p.idx, p.local)
    const item = { ...uploadMesh(gl, baked.pos, baked.norm, baked.idx), name: p.name, paint: p.paint }
    if (p.owner === 'sleeve') sleeve.push(item)
    else if (p.owner === 'pick') pick.push(item)
  }
  return { sleeve, pick }
}

// Unit cylinder along Y (radius 1, height 1 from y = -0.5 to +0.5), matching Three.js CylinderGeometry(1, 1, 1, 32).
export function makeCylinder(gl, segs = 32) {
  const pos = [], norm = [], idx = []
  for (let i = 0; i <= segs; i++) {
    const a = i / segs * Math.PI * 2, x = Math.sin(a), z = Math.cos(a)
    pos.push(x, .5, z, x, -.5, z)
    norm.push(x, 0, z, x, 0, z)
  }
  for (let i = 0; i < segs; i++) {
    const a = i * 2, b = a + 1, c = a + 2, d = a + 3
    idx.push(a, b, d, a, d, c)
  }
  return uploadMesh(gl, new Float32Array(pos), new Float32Array(norm), new Uint16Array(idx))
}

// Dynamic interleaved (pos3, norm3) + static uv2 VAO for the animated hand skin.
export function makeSkin(gl, indices, uvs, cornerCount) {
  const vao = gl.createVertexArray()
  gl.bindVertexArray(vao)
  const vbo = gl.createBuffer()
  gl.bindBuffer(gl.ARRAY_BUFFER, vbo)
  gl.bufferData(gl.ARRAY_BUFFER, cornerCount * 6 * 4, gl.DYNAMIC_DRAW)
  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 24, 0)
  gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 24, 12)
  const uvBuf = gl.createBuffer()
  gl.bindBuffer(gl.ARRAY_BUFFER, uvBuf); gl.bufferData(gl.ARRAY_BUFFER, uvs, gl.STATIC_DRAW)
  gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 2, gl.FLOAT, false, 0, 0)
  const iBuf = gl.createBuffer()
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, iBuf); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, indices, gl.STATIC_DRAW)
  gl.bindVertexArray(null)
  return { vao, vbo, count: indices.length, indexType: gl.UNSIGNED_SHORT, paint: 20 }
}

export function makeGBuffer(gl, w, h) {
  const fbo = gl.createFramebuffer()
  const color = gl.createTexture()
  gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, color)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE)
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.RGBA16F, w, h)
  const depth = gl.createTexture()
  gl.bindTexture(gl.TEXTURE_2D, depth)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE)
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.DEPTH_COMPONENT32F, w, h)
  gl.bindFramebuffer(gl.FRAMEBUFFER, fbo)
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, color, 0)
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, depth, 0)
  gl.bindFramebuffer(gl.FRAMEBUFFER, null)
  return { fbo, color, depth, w, h, dispose() { gl.deleteFramebuffer(fbo); gl.deleteTexture(color); gl.deleteTexture(depth) } }
}

// Depth-only 1024x1024 shadow FBO (zero color attachment memory or bandwidth).
export function makeShadowTarget(gl, size = 1024) {
  const fbo = gl.createFramebuffer(), depth = gl.createTexture()
  gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, depth)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE)
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE)
  gl.texStorage2D(gl.TEXTURE_2D, 1, gl.DEPTH_COMPONENT32F, size, size)
  gl.bindFramebuffer(gl.FRAMEBUFFER, fbo)
  gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, depth, 0)
  gl.drawBuffers([gl.NONE])
  gl.bindFramebuffer(gl.FRAMEBUFFER, null)
  return { fbo, depth, size, dispose() { gl.deleteFramebuffer(fbo); gl.deleteTexture(depth) } }
}

const SURFACE_VS = `#version 300 es
precision highp float;
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
uniform highp mat4 modelViewMatrix;
uniform highp mat4 projectionMatrix;
uniform highp mat3 normalMatrix;
out highp vec3 normal_;
out highp vec2 uv_;
out highp vec3 local_;
void main() {
  local_ = position;
  uv_ = uv;
  normal_ = normalMatrix * normal;
  gl_Position = projectionMatrix * (modelViewMatrix * vec4(position, 1.0));
}`

const DEPTH_VS = `#version 300 es
precision highp float;
layout(location = 0) in vec3 position;
uniform highp mat4 mvpMatrix;
void main() { gl_Position = mvpMatrix * vec4(position, 1.0); }`

const DEPTH_FS = `#version 300 es
precision highp float;
void main() {}`

function link(gl, vsSrc, fsSrc, label) {
  const make = (kind, code) => { const s = gl.createShader(kind); gl.shaderSource(s, code); gl.compileShader(s); return s }
  const vs = make(gl.VERTEX_SHADER, vsSrc), fs = make(gl.FRAGMENT_SHADER, fsSrc), p = gl.createProgram()
  gl.attachShader(p, vs); gl.attachShader(p, fs); gl.linkProgram(p)
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw Error(`${label}: ${gl.getShaderInfoLog(vs) || gl.getShaderInfoLog(fs) || gl.getProgramInfoLog(p)}`)
  gl.deleteShader(vs); gl.deleteShader(fs)
  return p
}

export function createSurfacePrograms(gl, surfaceFragCode) {
  const surface = link(gl, SURFACE_VS, surfaceFragCode, 'surface')
  const depth = link(gl, DEPTH_VS, DEPTH_FS, 'depth')
  return {
    surface: {
      program: surface,
      mv: gl.getUniformLocation(surface, 'modelViewMatrix'),
      proj: gl.getUniformLocation(surface, 'projectionMatrix'),
      norm: gl.getUniformLocation(surface, 'normalMatrix'),
      id: gl.getUniformLocation(surface, 'blId'),
    },
    depth: {
      program: depth,
      mvp: gl.getUniformLocation(depth, 'mvpMatrix'),
    },
  }
}
