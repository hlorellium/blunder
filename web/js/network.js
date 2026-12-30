// Spotify's Basic Pitch on one strum, as native/listen_mac.m runs it: the same resampling, the same moments, the same notes.
const IN_RATE = 48000, NET_RATE = 22050, NET_IN = 43844, FRAMES = 172, HOP = 256, LOWEST = 21, NOTES = 88, LEAD = 5512, TAIL = 12
// 48000 / 22050 = 320 / 147 exact rational ratio: 147 polyphase 50-tap windowed-sinc kernels (exact to ~1 ULP, ~16x faster).
const PHASES = 147, TAPS = 50, HALF = 24
const SINC_LUT = (() => {
  const lut = new Float32Array(PHASES * TAPS), cut = 10000 / IN_RATE
  for (let ph = 0; ph < PHASES; ph++) {
    const frac = ((ph * 320) % PHASES) / PHASES, base = ph * TAPS
    for (let t = 0; t < TAPS; t++) {
      const d = (t - HALF) - frac
      lut[base + t] = (.5 + .5 * Math.cos(Math.PI * d / 26)) * (Math.abs(d) < 1e-9 ? 2 * cut : Math.sin(2 * Math.PI * cut * d) / (Math.PI * d))
    }
  }
  return lut
})()
const resampled = new Float32Array(NET_IN)

function resample(samples) {
  resampled.fill(0)
  const n = samples.length
  let ph = 0, num = 0
  for (let i = LEAD; i < NET_IN; i++) {
    const mid = (num / PHASES) | 0
    if (mid >= n) break
    const base = ph * TAPS, k0 = mid - HALF, lo = k0 < 0 ? -k0 : 0, hi = Math.min(TAPS, n - k0)
    let sum = 0
    for (let t = lo; t < hi; t++) sum += samples[k0 + t] * SINC_LUT[base + t]
    resampled[i] = sum
    if (++ph === PHASES) ph = 0
    num += 320
  }
  return resampled
}

/// Loads the network. `on` is where it runs: 'webgl', or 'cpu'. WebGL gives way to the processor where it is not exact enough.
export async function openNetwork(on) {
  const tf = await import('./vendor/tf.js')
  if (on === 'webgl' && !(await tf.setBackend('webgl').catch(() => false) && tf.env().getBool('WEBGL_RENDER_FLOAT32_ENABLED'))) on = 'cpu'
  if (on === 'cpu') await tf.setBackend('cpu')
  await tf.ready()
  const get = async name => { const r = await fetch(new URL(name, import.meta.url)); if (!r.ok) throw new Error(`${name}: ${r.status}`); return r }
  const [about, weightData] = await Promise.all([get('vendor/basic-pitch.json').then(r => r.json()), get('vendor/basic-pitch.bin').then(r => r.arrayBuffer())])
  const model = await tf.loadGraphModel({ load: async () => ({ modelTopology: about.modelTopology, signature: about.signature, weightSpecs: about.weightsManifest[0].weights, weightData }) })
  /// How sure it is of `count` notes from MIDI note `lowest` up, or null when that can't be answered.
  const notes = (samples, lowest, count) => {
    if (!count || lowest < LOWEST || lowest - LOWEST + count > NOTES) return null
    const all = tf.tidy(() => model.execute(tf.tensor3d(resample(samples), [1, NET_IN, 1]), 'Identity_1').dataSync())
    const end = Math.min(FRAMES - 1, Math.trunc((LEAD + samples.length * NET_RATE / IN_RATE) / HOP)), start = Math.max(0, end - TAIL + 1)
    return Float32Array.from({ length: count }, (_, m) => {
      let sum = 0
      for (let t = start; t <= end; t++) sum += all[t * NOTES + lowest - LOWEST + m]
      return sum / (end - start + 1)
    })
  }
  return { on: tf.getBackend(), notes }
}
