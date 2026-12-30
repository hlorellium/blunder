// Stands in for native/: what Blunder asks of the Mac besides a window. neck.js draws the room, the guitar and the hand, sound.js is the microphone and the speaker, and listen.js the note network.
import { put } from './files.js'
import { soundCalls } from './sound.js'
import { networkCalls } from './listen.js'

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

export function macCalls(mem, room, stats) {
  const no = () => 0n, nothing = () => {}
  return {
    ...soundCalls(mem, stats), ...networkCalls(mem, stats),
    blunder_in_front: () => document.hasFocus() ? 1 : 0,
    blunder_lyrics_start: nothing, blunder_lyrics_poll: no,
    blunder_bring_watch: () => held ? 1 : 0, blunder_bring_choose: choose, blunder_bring_pending: () => incoming.length ? 1 : 0,
    blunder_bring_take: (out, cap) => {
      const b = new TextEncoder().encode(incoming.splice(0).join('\n')).subarray(0, cap)
      mem.bytes(out, b.length).set(b)
      return BigInt(b.length)
    },
    blunder_neck_calm: () => matchMedia('(prefers-reduced-motion: reduce)').matches ? 1 : 0,
    blunder_neck_ready: corner => room.ready(corner) ? 1 : 0,
    blunder_neck_close: nothing,
    blunder_neck_place: (strings, frets, n, fingers, nf, at, na, wire, nw) => {
      const [a, w] = room.place(strings, mem.longs(frets, n), mem.bytes(fingers, nf), nw)
      mem.floats(at, na).set(a); mem.floats(wire, nw).set(w)
      return 0
    },
    blunder_neck_show: (host, frame, fn, light, ln, chalk, cn, shapes, sn, camera, strings, corner, near, fingers, fgn, tint, tn, energy, en,
      pose, pulse, phase, stroke, hand, full, focus, covered, reset, split, heard, hn) => room.show({ hour: stats.hour,
      frame: mem.floats(frame, fn), light: mem.floats(light, ln), chalk: mem.floats(chalk, cn), shapes: mem.bytes(shapes, sn * 8), fingers: mem.bytes(fingers, fgn), tint: mem.bytes(tint, tn),
      energy: mem.floats(energy, en), heard: mem.bytes(heard, hn * 8), camera, strings, corner, near, pose, pulse, phase, stroke, hand, full, focus, covered, reset, split }),
  }
}
