// Writes the Mac's hand for every shape of the chord book: node web/hand/bake.mjs bake out.bin
import { writeFileSync } from 'node:fs'
import { spawn } from 'node:child_process'
import { shapes } from './book.mjs'
const [, , bake, out] = process.argv, all = shapes()
const text = [6, 4].flatMap(n => [...new Map(all[n].map(s => [s.key, s])).values()].map(s => [n, ...s.frets, ...s.fingers].join(' ') + '\n')).join('')
const parts = await Promise.all([0, 1, 2, 3].map(i => new Promise((done, fail) => {
  const p = spawn(bake, [i]), got = []
  p.stdout.on('data', d => got.push(d)); p.on('error', fail); p.on('close', code => code ? fail(Error('bake stopped with ' + code)) : done(Buffer.concat(got)))
  p.stdin.end(text)
})))
const file = Buffer.concat(parts)
writeFileSync(out, file)
console.log(file.length / 148, 'hands')
