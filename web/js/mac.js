// Stands in for native/: what Blunder asks of the Mac besides a window. The microphone, the speaker, the note network and
// the 3D guitar and hand are not in the browser yet, so these say so in the words Blunder already knows.
import { put } from './files.js'

const MIC_MISSING = 3, NETWORK_MISSING = -1
const incoming = []
let held = false

async function take(list) {
  for (const f of list) {
    const path = '/incoming/' + (f.webkitRelativePath || f.name)
    put(path, new Uint8Array(await f.arrayBuffer()))
    incoming.push(path)
  }
}

export function watchDrops(target) {
  const over = e => { e.preventDefault(); held = true }
  target.addEventListener('dragenter', over)
  target.addEventListener('dragover', over)
  target.addEventListener('dragleave', () => { held = false })
  target.addEventListener('drop', e => { e.preventDefault(); held = false; take(e.dataTransfer.files) })
}

function choose() {
  const input = Object.assign(document.createElement('input'), { type: 'file', multiple: true })
  input.onchange = () => take(input.files)
  input.click()
}

export function macCalls(mem, room) {
  const none = () => 0, no = () => 0n, nothing = () => {}
  return {
    blunder_listen: () => MIC_MISSING, blunder_stop_listening: nothing, blunder_pick_input: none, blunder_set_muted: nothing,
    blunder_heard: no, blunder_say: no, blunder_timing_delay: none, blunder_unsaid: no, blunder_hush: nothing,
    blunder_touch: nothing, blunder_wants_touch: none, blunder_club_say: no, blunder_club_unsaid: no, blunder_club_level: nothing,
    blunder_in_front: () => document.hasFocus() ? 1 : 0,
    blunder_network_warm: nothing, blunder_network_status: () => NETWORK_MISSING, blunder_network_ready: none,
    blunder_network_notes: () => -1, blunder_network_submit: none, blunder_network_poll: () => -1,
    blunder_lyrics_start: nothing, blunder_lyrics_poll: no,
    blunder_bring_watch: () => held ? 1 : 0, blunder_bring_choose: choose, blunder_bring_pending: () => incoming.length ? 1 : 0,
    blunder_bring_take: (out, cap) => {
      const b = new TextEncoder().encode(incoming.splice(0).join('\n')).subarray(0, cap)
      mem.bytes(out, b.length).set(b)
      return BigInt(b.length)
    },
    blunder_neck_calm: () => matchMedia('(prefers-reduced-motion: reduce)').matches ? 1 : 0,
    blunder_neck_ready: corner => room.ready(corner) ? 1 : 0,
    // host, frame, light, chalk, shapes, camera, strings, corner, near, ...
    blunder_neck_show: (host, frame, fn, light, ln, chalk, cn, shapes, sn, camera, strings, corner, near) => {
      room.show(mem.floats(light, ln)[0], corner, near, mem.floats(light, ln)[3])
      return -1
    },
  }
}
