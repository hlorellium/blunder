// The network beside the page, so that the picture doesn't wait for it.
import { openNetwork } from './network.js'
let net
try {
  net = await openNetwork('webgl')
  net.notes(new Float32Array(15360), 40, 1)   // the first one is slow: it builds the network on the graphics chip
  postMessage({ ready: net.on })
} catch (e) { postMessage({ failed: String(e) }) }
onmessage = ({ data: { token, samples, lowest, count } }) => {
  const from = performance.now()
  let out = null
  try { out = net.notes(samples, lowest, count) } catch (e) { console.error(e) }
  postMessage({ token, out, took: performance.now() - from })
}
