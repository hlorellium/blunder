import { fileCalls, put } from '/files.js'
import { openNetwork } from '/network.js'
const encoder = new TextEncoder(), decoder = new TextDecoder()
let app
try {
  const net = await openNetwork('webgl')
  const mem = {
    bytes: (p, n) => new Uint8Array(app.memory.buffer, p >>> 0, n), floats: (p, n) => new Float32Array(app.memory.buffer, p >>> 0, n),
    text: (p, n) => decoder.decode(new Uint8Array(app.memory.buffer, p >>> 0, n)),
  }
  const calls = fileCalls(mem)
  const module = await WebAssembly.compileStreaming(fetch('/surface.wasm'))
  const env = Object.fromEntries(WebAssembly.Module.imports(module).map(i => [i.name, () => { throw new Error(`judging asked for ${i.name}`) }]))
  Object.assign(env, calls, {
    blunder_network_ready: () => 1,
    blunder_network_notes: (p, n, lowest, out, count) => { const got = net.notes(mem.floats(p, n).slice(), Number(lowest), count); if (!got) return 0; mem.floats(out, count).set(got); return 1 },
  })
  app = (await WebAssembly.instantiate(module, { env })).exports
  app.__wasm_call_ctors?.()
  const text = path => { const b = encoder.encode(path), p = app.blood_alloc(b.length, 16); mem.bytes(p, b.length).set(b); return [p, b.length] }
  onmessage = async ({ data: { engine, i, group } }) => {
    try {
      for (const f of group.files) put('/' + f, new Uint8Array(await (await fetch('/strums/' + encodeURIComponent(f))).arrayBuffer()))
      put('/strums.txt', encoder.encode('/' + group.judge)); put('/judged.txt', new Uint8Array(0))
      const code = app.page_judge(engine === 'neural')
      if (code) throw new Error(`${group.judge}: judging gave ${code}`)
      const [p, n] = text('/judged.txt'), size = Number(calls.page_file_size(p, n)), out = app.blood_alloc(size || 1, 16)
      calls.page_file_read(p, n, 0n, out, size)
      const said = mem.text(out, size)
      app.blood_free(out, size || 1); app.blood_free(p, n)
      for (const f of group.files) put('/' + f, new Uint8Array(0))
      postMessage({ engine, i, text: said })
    } catch (e) { postMessage({ error: String(e) }) }
  }
  postMessage({ ready: net.on })
} catch (e) { postMessage({ error: String(e) }) }
