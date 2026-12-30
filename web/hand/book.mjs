// The shapes of chords.blood, and the Mac's hand on any of them.
import { readFileSync } from 'node:fs'
import { spawn } from 'node:child_process'
const pad = (a, v) => [...a, ...Array(6 - a.length).fill(v)]
export function shapes() {
  const all = { 6: [], 4: [] }
  for (const m of readFileSync('chords.blood', 'utf8').matchAll(/Known \{ name: "([^"]+)", full: "([0-9x]+) ([0-9]+)"(?:, easy: "([0-9x]+) ([0-9]+)")?/g))
    for (const [f, g] of [[m[2], m[3]], [m[4], m[5]]]) if (f && all[f.length]) all[f.length].push({
      name: m[1], key: f.replaceAll('x', '0') + ' ' + g, frets: pad([...f].map(c => c === 'x' ? -1 : +c), -1), fingers: pad([...g].map(Number), 0) })
  return all
}
// Four at a time: solving a shape takes the Mac a while.
export async function mac(trace, asks) {
  const size = Math.ceil(asks.length / 4), parts = [0, 1, 2, 3].map(i => asks.slice(i * size, (i + 1) * size))
  return (await Promise.all(parts.map(part => new Promise((done, fail) => {
    const p = spawn(trace); let text = ''
    p.stdout.on('data', d => text += d); p.on('error', fail)
    p.on('close', code => code ? fail(Error('trace stopped with ' + code)) : done(text.trim() ? text.trim().split('\n').map(l => l.trim().split(' ').map(Number)) : []))
    p.stdin.end(part.map(q => [q.strings, q.t, ...q.a.frets, ...q.b.frets, ...q.a.fingers, ...q.b.fingers].join(' ') + '\n').join(''))
  })))).flat()
}
