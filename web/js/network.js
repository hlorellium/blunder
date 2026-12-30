// Spotify's Basic Pitch on one strum, as native/listen_mac.m runs it: the same resampling, the same moments, the same notes.
const IN_RATE = 48000, NET_RATE = 22050, NET_IN = 43844, FRAMES = 172, HOP = 256, LOWEST = 21, NOTES = 88, LEAD = 5512, TAIL = 12

function resample(samples) {
  const out = new Float32Array(NET_IN), step = IN_RATE / NET_RATE, cut = 10000 / IN_RATE, n = samples.length
  for (let i = LEAD; i < NET_IN; i++) {
    const at = (i - LEAD) * step, mid = Math.trunc(at)
    if (mid >= n) break
    let sum = 0
    for (let k = Math.max(0, mid - 24), end = Math.min(n - 1, mid + 25); k <= end; k++) {
      const d = k - at
      sum += samples[k] * (.5 + .5 * Math.cos(Math.PI * d / 26)) * (Math.abs(d) < 1e-9 ? 2 * cut : Math.sin(2 * Math.PI * cut * d) / (Math.PI * d))
    }
    out[i] = sum
  }
  return out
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
