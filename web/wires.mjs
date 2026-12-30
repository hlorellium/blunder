// Lists what the built app asks of the page, and checks that js/ answers all of it: node web/wires.mjs
import { readFileSync } from 'node:fs'
const at = new URL('../build/web/', import.meta.url)
const module = new WebAssembly.Module(readFileSync(new URL('surface.wasm', at)))
const wants = WebAssembly.Module.imports(module).map(i => i.name)
const js = ['host.js', 'mac.js', 'neck.js', 'files.js', 'sound.js', 'listen.js'].map(f => { try { return readFileSync(new URL('js/' + f, import.meta.url), 'utf8') } catch { return '' } }).join('\n')
const missing = wants.filter(n => !new RegExp(`\\b${n}\\b`).test(js))
console.log(`${wants.length} asked for, ${missing.length} unanswered`)
if (missing.length) { console.log(missing.join('\n')); process.exitCode = 1 }
