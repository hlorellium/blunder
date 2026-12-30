// What Blunder asks of the note network (native/listen_mac.m). Live strums go to a worker. The guitar checks want their answer
// at once, so there is a second copy on the page's own thread, without the graphics chip.
import { openNetwork } from './network.js'

export function networkCalls(mem, stats) {
  let worker, state = 0, busy = false, next = null, want = -1n, done = { token: -1n, out: null }, here = null, loadingHere = false
  const lost = why => { state = -1; stats.network = String(why); console.error('The note network is not available:', why) }
  const send = () => { if (state === 1 && !busy && next) { busy = true; worker.postMessage(next, [next.samples.buffer]); next = null } }
  const warmCpu = () => {
    if (here || loadingHere || state < 0) return
    loadingHere = true
    openNetwork('cpu').then(n => { here = n }, e => { loadingHere = false; console.error(e) })
  }
  const warm = () => {
    if (worker) return
    worker = new Worker(new URL('network-worker.js', import.meta.url), { type: 'module' })
    worker.onerror = e => lost(e.message || 'the worker did not start')
    worker.onmessage = ({ data }) => {
      if (data.failed) return lost(data.failed)
      if (data.ready) { state = 1; stats.network = data.ready }
      else { busy = false; stats.asked = (stats.asked ?? 0) + 1; stats.answerTook = data.took; if (data.token === want) done = data }
      send()
    }
  }
  return {
    blunder_network_warm: warm,
    blunder_network_status: () => state,
    blunder_network_ready: () => { warmCpu(); return here ? 1 : 0 },
    blunder_network_notes: (p, n, lowest, out, count) => {
      warmCpu()
      const got = here?.notes(mem.floats(p, n).slice(), Number(lowest), count)
      if (!got) return 0
      mem.floats(out, count).set(got)
      return 1
    },
    // A newer strum takes the place of one that is still waiting.
    blunder_network_submit: (token, p, n, lowest, count) => {
      if (state < 0 || !n || !count) return 0
      want = token
      next = { token, samples: mem.floats(p, n).slice(), lowest: Number(lowest), count: Number(count) }
      send()
      return 1
    },
    blunder_network_poll: (token, out, count) => {
      if (done.token !== token) return state < 0 ? -1 : 0
      if (!done.out) return -1
      mem.floats(out, count).set(done.out.subarray(0, count))
      return 1
    },
  }
}
