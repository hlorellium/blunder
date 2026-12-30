// The page is Blunder's window: it answers what ui.WindowHost asks (Blood's pkg/ui/host/abi.blood) and turns the loop.
import { renderer, readRuns, setFace, fontOf } from './render.js'
import { fileCalls, openFiles, flush, listFiles } from './files.js'
import { macCalls, watchDrops } from './mac.js'
import { openRoom } from './neck.js'

const EV = { resize: 2, move: 3, down: 4, up: 5, scroll: 6, key: 7, text: 8, blur: 12, focus: 13, keyUp: 18 }
const CAP_TRIS = 1n, CAP_REDUCE_MOTION = 65536n, WHEEL_PRECISE = 0x00400000
const KEYS = { Tab: 9, Enter: 13, Escape: 27, ' ': 32, Backspace: 127, ArrowUp: 63232, ArrowDown: 63233, ArrowLeft: 63234, ArrowRight: 63235, Delete: 63272, Home: 63273, End: 63275 }
// The app's fonts by the names the Mac has for them.
const FONTS = {
  'Noteworthy-Bold': "700 {s}px Noteworthy,'Noteworthy-Bold'",
  'MarkerFelt-Wide': "400 {s}px 'MarkerFelt-Wide','Marker Felt'",
  Georgia: '400 {s}px Georgia,serif',
}
// Where Apple's are missing, two free ones stand in (index.html). Words are measured once, so they have to be there before the first.
async function openFonts() {
  const pen = document.createElement('canvas').getContext('2d')
  const wide = css => { pen.font = css.replace('{s}', '80'); return pen.measureText('Blunder, Drunken Sailor').width }
  await Promise.all([['Noteworthy-Bold', 'Free Chalk'], ['MarkerFelt-Wide', 'Free Marker']].map(async ([apple, free]) => {
    if (['monospace', 'serif'].some(other => wide(`${FONTS[apple]},${other}`) !== wide(`${FONTS[apple].split(' ', 2).join(' ')} ${other}`))) return
    FONTS[apple] = `400 {s}px '${free}',cursive`
    await document.fonts.load(`20px '${free}'`).catch(e => console.error('Font', free, e))
  }))
}
const $ = id => document.getElementById(id)
const decoder = new TextDecoder(), encoder = new TextEncoder()

// Two pages would write over each other's progress, so the second waits until the first is closed.
async function onlyHere() {
  if (!navigator.locks) return
  const wait = setTimeout(() => { $('wait').textContent = 'Blunder is open in another tab. Close it there to go on here.' }, 700)
  await new Promise(ok => { navigator.locks.request('blunder', () => { ok(); return new Promise(() => {}) }) })
  clearTimeout(wait)
  $('wait').textContent = 'Opening the club room…'
}

export async function start() {
  await onlyHere()
  const fonts = openFonts()
  await openFiles(text => { $('trouble').textContent = text; $('trouble').hidden = !text })
  const back = $('back'), ink = $('ink'), stage = $('stage')
  const room = await openRoom($('room'), $('light'))
  const [how, draw] = await renderer(back, e => fail(e))
  const words = ink.getContext('2d'), ruler = document.createElement('canvas').getContext('2d')
  const events = []
  let app, handle = 0n, stopped = false, scale = 1, wide = 0, high = 0
  const stats = window.blunder = { how, frames: 0, turns: 0, slowest: 0, last: null }

  const mem = {
    bytes: (p, n) => new Uint8Array(app.memory.buffer, p >>> 0, n),
    floats: (p, n) => new Float32Array(app.memory.buffer, p >>> 0, n),
    longs: (p, n) => new BigInt64Array(app.memory.buffer, p >>> 0, n),
    text: (p, n) => decoder.decode(new Uint8Array(app.memory.buffer, p >>> 0, n)),
  }
  const now = () => BigInt(Math.round(performance.now() * 1e6))
  const push = (kind, mods = 0, a = 0, b = 0) => events.push([kind, mods, Math.round(a), Math.round(b), now()])
  const poll = (host, wait, out) => {
    const n = Math.min(events.length, 32), view = new DataView(app.memory.buffer, out >>> 0, n * 24)
    events.splice(0, n).forEach(([kind, mods, a, b, t], i) => {
      view.setUint32(i * 24, kind, true); view.setUint32(i * 24 + 4, mods, true)
      view.setInt32(i * 24 + 8, a, true); view.setInt32(i * 24 + 12, b, true); view.setBigUint64(i * 24 + 16, t, true)
    })
    return BigInt(n)
  }
  const widths = new Map()
  const measure = (text, size, face) => {
    const key = face + '|' + size + '|' + text
    let w = widths.get(key)
    if (w === undefined) {
      ruler.font = fontOf(face, size)
      w = ruler.measureText(text).width
      if (widths.size > 20000) widths.clear()
      widths.set(key, w)
    }
    return w
  }
  const windowCalls = {
    blood_ui_capabilities: () => CAP_TRIS | (matchMedia('(prefers-reduced-motion: reduce)').matches ? CAP_REDUCE_MOTION : 0n),
    blood_ui_now_ns: now,
    blood_ui_open: () => { size(); push(EV.focus); return 1n },
    blood_ui_close: () => 0n,
    blood_ui_poll: poll, blood_ui_poll_live: poll, blood_ui_wait: () => {},
    blood_ui_font: (host, face, p, n) => { const css = FONTS[mem.text(p, n)]; if (css) setFace(Number(face), css); return css ? 1n : 0n },
    blood_ui_measure_text: (host, p, n, size, face) => measure(mem.text(p, n), size, Number(face & 255n)),
    blood_ui_font_metrics: (host, size, face, out, cap) => {
      if (cap < 4) return 0n
      ruler.font = fontOf(Number(face & 255n), size)
      const m = ruler.measureText('H')
      mem.floats(out, 4).set([m.fontBoundingBoxAscent, m.fontBoundingBoxDescent, 0, m.actualBoundingBoxAscent])
      return 4n
    },
    blood_ui_present_frame: (host, quads, nq, tris, nt, icons, ni, runs, nr, text, nb, strokes, ns, images, nm, clips, nc) => {
      const clip = mem.bytes(clips, nc * 32)
      const frame = {
        quads: mem.bytes(quads, nq * 80), count: nq, tris: mem.bytes(tris, nt * 64), triCount: nt,
        strokes: mem.bytes(strokes, ns * 64), strokeCount: ns, clips: clip, clipCount: nc,
        runs: readRuns(app.memory.buffer, runs >>> 0, nr, text >>> 0, nb, clip, nc), focus: 0n, controls: [],
      }
      if (stats.keep) { stats.keep = false; stats.kept = { ...frame, quads: frame.quads.slice(), tris: frame.tris.slice(), strokes: frame.strokes.slice(), clips: clip.slice() } }
      draw(frame, wide, high, scale, { baseInk: words })
      stats.frames++
      stats.last = { shapes: nq, triangles: nt, words: nr, lines: ns, pictures: nm, icons: ni }
      return 1n
    },
    blood_ui_gpu_fence: () => 0n,
    blood_ui_window_display: () => 0n,
    blood_ui_clipboard_read: () => 0n,
    blood_ui_clipboard_write: (host, p, n) => { navigator.clipboard?.writeText(mem.text(p, n)).catch(() => {}); return 1n },
    // What a page has no say in, or doesn't need.
    blood_ui_a11y_update: () => 1n, blood_ui_ime_commit: () => 0n, blood_ui_ime_preedit: () => 0n, blood_ui_rearm_fd: () => 0n,
    blood_ui_set_ime_cursor: () => 1n, blood_ui_set_logical_size: () => {}, blood_ui_set_min_size: () => 1n, blood_ui_set_overlay_hits: () => 1n,
    blood_ui_set_panel_origin: () => 0n, blood_ui_set_screen_share_private: () => 0n, blood_ui_set_theme: () => 1n,
    blood_ui_set_title: (host, p, n) => { document.title = mem.text(p, n); return 1n },
    blood_ui_set_visible: () => 1n, blood_ui_set_window_level: () => 1n, blood_ui_toggle_fullscreen: () => 0n,
    blood_ui_unwatch_fd: () => 0n, blood_ui_watch_fd: () => 0n,
  }

  function size() {
    wide = Math.max(320, stage.clientWidth); high = Math.max(240, stage.clientHeight); scale = Math.min(3, devicePixelRatio || 1)
    for (const c of [back, ink]) { c.width = Math.round(wide * scale); c.height = Math.round(high * scale) }
    push(EV.resize, 0, wide * 16, high * 16)
  }
  function fail(e) {
    stopped = true
    console.error(e)
    const why = app && e instanceof WebAssembly.RuntimeError ? trap() : ''
    $('sorry').textContent = `Blunder stopped: ${why || e.message}. Reload the page to start again.`
    $('sorry').hidden = false
  }
  // Blood leaves its last words in memory before it stops.
  function trap() {
    try {
      const at = app.__blood_last_trap_ptr(), all = mem.bytes(at, 512), end = all.indexOf(0)
      return decoder.decode(all.subarray(0, end < 0 ? 512 : end))
    } catch { return '' }
  }
  const named = f => { const b = encoder.encode(f), p = app.blood_alloc(b.length || 1, 16); mem.bytes(p, b.length).set(b); const r = app.page_open(handle, p, b.length); app.blood_free(p, b.length || 1); return r }

  await fonts
  const module = await WebAssembly.compileStreaming(fetch('surface.wasm'))
  const env = { ...windowCalls, ...fileCalls(mem), ...macCalls(mem, room, stats) }
  app = (await WebAssembly.instantiate(module, { env })).exports
  app.__wasm_call_ctors?.()
  size()
  handle = app.page_start(wide, high)
  if (location.hash.length > 1) named(decodeURIComponent(location.hash.slice(1)))
  window.blunder.open = named

  const mods = e => (e.metaKey ? 1 : 0) | (e.shiftKey ? 2 : 0) | (e.altKey ? 4 : 0) | (e.ctrlKey ? 8 : 0)
  let held = false
  const place = e => { const r = stage.getBoundingClientRect(); return [e.clientX - r.left, e.clientY - r.top] }
  const point = (kind, e) => { const r = stage.getBoundingClientRect(); push(kind, mods(e), (e.clientX - r.left) * 16, (e.clientY - r.top) * 16) }
  stage.addEventListener('pointermove', e => { if (held) room.drag(...place(e)); else point(EV.move, e) })
  stage.addEventListener('pointerdown', e => {
    if (e.button) return
    stage.setPointerCapture(e.pointerId)
    // A press on the guitar plucks a string or turns the neck, and isn't the page's.
    held = room.down(...place(e))
    if (!held) { point(EV.move, e); point(EV.down, e) }
  })
  stage.addEventListener('pointerup', e => { if (e.button) return; if (held) room.up(...place(e)); else point(EV.up, e); held = false })
  stage.addEventListener('pointercancel', () => { held = false; push(EV.blur) })
  stage.addEventListener('pointerleave', () => push(EV.move, 0, -16, -16))
  stage.addEventListener('wheel', e => {
    e.preventDefault()
    const k = e.deltaMode === 1 ? 16 : e.deltaMode === 2 ? high : 1
    push(EV.scroll, mods(e) | WHEEL_PRECISE, -e.deltaX * k * 16, -e.deltaY * k * 16)
  }, { passive: false })
  addEventListener('keydown', e => {
    // The browser's own shortcuts stay the browser's.
    if ((e.metaKey || e.ctrlKey) && !'zxcva'.includes(e.key.toLowerCase())) return
    const m = mods(e) | (e.repeat ? 16 : 0), special = KEYS[e.key]
    if (special) push(EV.key, m, special)
    else if ([...e.key].length === 1) push(e.metaKey || e.ctrlKey ? EV.key : EV.text, m, e.key.codePointAt(0), e.key.codePointAt(0))
    else return
    e.preventDefault()
  })
  addEventListener('blur', () => push(EV.blur))
  addEventListener('focus', () => push(EV.focus))
  addEventListener('resize', size)
  addEventListener('hashchange', () => named(decodeURIComponent(location.hash.slice(1))))
  // `flush` last: it is the browser's from then on, even when the page is gone.
  const leave = how => { if (!stopped) try { how(handle) } catch (e) { fail(e) } flush() }
  document.addEventListener('visibilitychange', () => { if (document.hidden) leave(app.page_save) })
  addEventListener('pagehide', () => leave(app.page_leave))
  // Asks the browser not to clear the player's files when it needs room.
  navigator.storage?.persist?.().then(yes => { stats.persists = yes }, () => {})
  stats.files = listFiles
  watchDrops(stage)

  const turn = () => {
    if (stopped) return
    once()
    requestAnimationFrame(turn)
  }
  const once = () => {
    const from = performance.now()
    try { app.page_turn(handle, wide, high) } catch (e) { return fail(e) }
    const took = performance.now() - from
    stats.turns++; stats.slowest = Math.max(stats.slowest * .99, took)
    return took
  }
  // For looking into it from the console: turns the loop for a while without waiting for the screen. Returns what turns took.
  stats.run = async ms => {
    const took = [], end = performance.now() + ms
    while (!stopped && performance.now() < end) { const t = performance.now(); took.push(once()); await new Promise(r => setTimeout(r, Math.max(0, 16 - (performance.now() - t)))) }
    took.sort((a, b) => a - b)
    return { turns: took.length, middle: took[took.length >> 1], most: took[Math.floor(took.length * .95)], slowest: took[took.length - 1] }
  }
  $('wait').hidden = true
  turn()
}
start().catch(e => { console.error(e); $('sorry').textContent = `Blunder could not start: ${e.message}`; $('sorry').hidden = false })
