// Every chord and every change between neighbours in chords.blood, held by the Mac's hand and the browser's.
//   node web/hand/compare.mjs hand.wasm trace
import { readFileSync } from 'node:fs'
import { shapes, mac as onMac } from './book.mjs'
const [, , wasm, trace] = process.argv
const { exports: x } = (await WebAssembly.instantiate(readFileSync(wasm), { math: Math2() })).instance
function Math2() { return Object.assign(Object.fromEntries(['sin', 'cos', 'tan', 'acos', 'atan', 'exp', 'log', 'pow', 'hypot', 'atan2'].map(n => [n, Math[n]])), { exp2: v => 2 ** v }) }
const bytes = (at, n) => new Uint8Array(x.memory.buffer, at, n)
const file = readFileSync('native/hand.bin'), at = x.room(file.length)
bytes(at, file.length).set(file)
if (!x.hand_load(at, file.length)) throw Error('hand.bin was not read')
const models = JSON.parse(readFileSync('assets/models.json')), key = x.room(16), pose = x.room(28 * 4), book = shapes()
for (const [name, strings] of [['guitar', 6], ['concert', 4]]) for (const [k, p] of Object.entries(models[name].poses)) {
  bytes(key, 16).fill(0); bytes(key, 16).set(new TextEncoder().encode(k))
  new Float32Array(x.memory.buffer, pose, 28).set(['wrist', 'index', 'middle', 'ring', 'little', 'thumb', 'cup'].flatMap(g => p[g]))
  x.hand_pose(strings, key, pose)
}
const solved = readFileSync('web/js/hands.bin'), list = x.room(solved.length)
bytes(list, solved.length).set(solved)
if (x.hand_solved(list, solved.length / 148) !== 148) throw Error('hands.bin has another shape than hand.c expects')
const asks = []
for (const strings of [6, 4]) book[strings].forEach((a, i, all) => { const b = all[(i + 1) % all.length]; for (const t of [0, .25, .5, .75]) asks.push({ strings, t, a, b }) })
const mac = await onMac(trace, asks)
const frets = x.room(96), fingers = x.room(12)
let worst = 0, off = 0, kinds = 0, slowest = 0
asks.forEach((q, i) => {
  new BigInt64Array(x.memory.buffer, frets, 12).set([...q.a.frets, ...q.b.frets].map(BigInt)); bytes(fingers, 12).set([...q.a.fingers, ...q.b.fingers])
  const t0 = performance.now(), here = [...new Float32Array(x.memory.buffer, x.hand_angles(q.strings, frets, fingers, q.t), 30)]
  slowest = Math.max(slowest, performance.now() - t0)
  const say = `${q.strings} strings, ${q.a.name} to ${q.b.name} at ${q.t}`
  if (here[28] !== mac[i][28] || here[29] !== mac[i][29]) { kinds++; console.log('Holds on one side only:', say, here.slice(28), mac[i].slice(28)); return }
  const d = here[28] ? Math.max(...here.slice(0, 28).map((v, j) => Math.abs(v - mac[i][j]))) : 0
  if (d > .035) { off++; console.log(say, 'differs by', d.toFixed(3)) }
  worst = Math.max(worst, d)
})
console.log(`${asks.length} hands of ${book[6].length} guitar and ${book[4].length} ukulele shapes. ${kinds} hold on one side only, ${off} differ by more than .035 (cm or radians: two degrees). Largest difference ${worst.toFixed(4)}. Slowest ${slowest.toFixed(0)} ms.`)
process.exit(kinds || off ? 1 : 0)
