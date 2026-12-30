// The player's files. The app reads and writes them at once, in memory, and they are kept in the browser's storage (IndexedDB)
// a moment later. Everything that changed since the last time is kept together or not at all. The sound of a recording is only
// in memory while it is needed.
const HOME = '/blunder', TAKES = HOME + '/takes/'
const files = new Map()          // path -> { id, buf, size, at, parts, kept, safe }. `safe`: all of it is in storage. Then `buf` may be null.
const dirs = new Set(['/', HOME])
const open = new Map()
let nextFd = 100, nextId = 1

const parent = p => p.slice(0, Math.max(1, p.lastIndexOf('/')))
const tidy = p => p.length > 1 ? p.replace(/\/+/g, '/').replace(/\/$/, '') : p
const ours = p => p.startsWith(HOME + '/')
const isSound = p => p.startsWith(TAKES) && p.endsWith('.wav')
const now = () => Date.now() * 1e6

// ---- what is to be kept
let db = null, timer = 0, tell = () => {}
const paths = new Set(), gone = new Set()
const mark = p => { if (db && ours(p)) { paths.add(p); timer ||= setTimeout(flush, 250) } }

const asked = r => new Promise((ok, no) => { r.onsuccess = () => ok(r.result); r.onerror = () => no(r.error) })
const every = id => IDBKeyRange.bound([id], [id, []])

/// Brings back what was kept. `say` is told when keeping goes wrong, and with '' when it is right again. Without storage the
/// files last as long as the page.
export async function openFiles(say) {
  tell = say
  try {
    const r = indexedDB.open('blunder', 1)
    r.onupgradeneeded = () => { r.result.createObjectStore('files'); r.result.createObjectStore('parts') }
    const got = await asked(r), t = got.transaction(['files', 'parts']), list = t.objectStore('files'), parts = t.objectStore('parts')
    const [names, about] = await Promise.all([asked(list.getAllKeys()), asked(list.getAll())])
    await Promise.all(names.map(async (p, i) => {
      const f = about[i]
      if (f.dir) return dirs.add(p)
      nextId = Math.max(nextId, f.id + 1)
      const file = { id: f.id, size: f.size, at: f.at, parts: f.parts, kept: f.size, safe: true, buf: null }
      if (!isSound(p)) file.buf = join(await asked(parts.getAll(every(f.id))), f.size)
      files.set(p, file)
    }))
    db = got
    // Another version of the page may need to change the storage.
    db.onversionchange = () => { db.close(); db = null; tell('Blunder was updated. Reload the page to go on saving.') }
  } catch (e) { console.error(e); tell("This browser doesn't let Blunder save. What you do here is gone when you close the page.") }
}

function join(parts, size) {
  const all = new Uint8Array(size)
  let at = 0
  for (const p of parts) { all.set(p.subarray(0, size - at), at); at += p.length }
  return all
}

/// Keeps what changed. It is on its way when this returns, so it can be the last thing that a page does.
export function flush() {
  clearTimeout(timer); timer = 0
  if (!db || !(paths.size + gone.size)) return
  const these = [...paths], dead = [...gone], done = []
  paths.clear(); gone.clear()
  const failed = e => {
    for (const p of these) { paths.add(p); const f = files.get(p); if (f?.buf) f.kept = 0 }
    for (const id of dead) gone.add(id)
    timer ||= setTimeout(flush, 10000)
    console.error('Not saved:', e)
    tell(e?.name === 'QuotaExceededError' ? "There is no room left to save. Remove some recordings, or free some space." : "I couldn't save just now. I'll keep trying.")
  }
  try {
    const t = db.transaction(['files', 'parts'], 'readwrite'), list = t.objectStore('files'), parts = t.objectStore('parts')
    for (const id of dead) parts.delete(every(id))
    for (const p of these) {
      const f = files.get(p)
      if (!f) { dirs.has(p) ? list.put({ dir: true }, p) : list.delete(p); continue }
      if (f.buf && (f.kept < f.size || !f.kept)) {
        // A recording that is being made only grows, so only what is new is written.
        if (!f.kept) { parts.delete(every(f.id)); f.parts = 0 }
        parts.put(f.buf.slice(f.kept, f.size), [f.id, f.parts++])
        f.kept = f.size
      }
      list.put({ id: f.id, size: f.size, at: f.at, parts: f.parts }, p)
      done.push([p, f])
    }
    t.oncomplete = () => { for (const [p, f] of done) if (f.kept === f.size && files.get(p) === f && !paths.has(p)) { f.safe = true; if (isSound(p)) f.buf = null }; tell('') }
    t.onabort = () => failed(t.error)
    t.commit?.()
  } catch (e) { failed(e) }
}

// ---- the files themselves
function makeDir(p) { for (p = tidy(p); !dirs.has(p); p = parent(p)) { dirs.add(p); mark(p) } }
function drop(p) { const f = files.get(p); if (f) { files.delete(p); if (db && ours(p)) gone.add(f.id); mark(p) } }

function write(p, at, bytes, whole) {
  let f = files.get(p)
  if (!f) { makeDir(parent(p)); files.set(p, f = { id: nextId++, buf: new Uint8Array(0), size: 0, at: 0, parts: 0, kept: 0 }) }
  if (whole) { f.buf = new Uint8Array(0); f.size = 0; f.kept = 0 }
  f.safe = false
  const end = at + bytes.length
  if (!f.buf) throw new Error(`${p} is not in memory`)
  if (end > f.buf.length) { const more = new Uint8Array(whole ? end : Math.max(end, f.buf.length * 2)); more.set(f.buf.subarray(0, f.size)); f.buf = more }
  f.buf.set(bytes, at)
  if (at < f.kept) f.kept = 0
  f.size = Math.max(f.size, end); f.at = now()
  mark(p)
}

function rename(a, b) {
  const f = files.get(a)
  drop(b); files.delete(a); makeDir(parent(b)); files.set(b, f)
  // It leaves its old place, or comes from outside, but it is the same file.
  if (!ours(a)) { f.kept = 0; f.safe = false }
  mark(a); mark(b)
}

export function put(path, bytes) { write(tidy(path), 0, bytes, true) }

const fetching = new Set()
/// 1 when a file can be read now, or never. 0 while its sound is on its way from storage.
function fetchSound(p) {
  const f = files.get(p)
  if (!f || f.buf || !db) return 1
  if (fetching.has(p)) return 0
  fetching.add(p)
  asked(db.transaction('parts').objectStore('parts').getAll(every(f.id)))
    .then(parts => { f.buf ??= join(parts, f.size) }, e => { console.error(e); f.buf = new Uint8Array(0); f.size = 0 })
    .finally(() => fetching.delete(p))
  return 0
}

export function fileCalls(mem) {
  const path = (p, n) => tidy(mem.text(p, n))
  return {
    page_file_size: (p, n) => { p = path(p, n); return dirs.has(p) ? -1n : files.has(p) ? BigInt(files.get(p).size) : -2n },
    page_file_read: (p, n, at, out, cap) => {
      p = path(p, n)
      const f = files.get(p)
      if (!f?.buf) return 0n
      const part = f.buf.subarray(Number(at), Math.min(f.size, Number(at) + cap))
      mem.bytes(out, part.length).set(part)
      // The app has its own copy now.
      if (db && isSound(p) && f.safe) f.buf = null
      return BigInt(part.length)
    },
    page_file_write: (p, n, at, from, len, whole) => write(path(p, n), Number(at), mem.bytes(from, len), whole),
    page_file_fetch: (p, n) => fetchSound(path(p, n)),
    page_file_changed: (p, n) => BigInt(Math.round(files.get(path(p, n))?.at ?? 0)),
    page_file_dir: (p, n) => makeDir(path(p, n)),
    page_file_list: (p, n, out, cap) => {
      const dir = path(p, n), names = []
      for (const d of dirs) if (d !== '/' && parent(d) === dir) names.push(d.slice(d.lastIndexOf('/') + 1) + '/')
      for (const f of files.keys()) if (parent(f) === dir) names.push(f.slice(f.lastIndexOf('/') + 1))
      const bytes = new TextEncoder().encode(names.join('\n'))
      if (cap >= bytes.length) mem.bytes(out, bytes.length).set(bytes)
      return BigInt(bytes.length)
    },
    page_file_remove: (p, n) => {
      p = path(p, n)
      const inside = [...files.keys(), ...dirs].filter(f => f === p || f.startsWith(p + '/'))
      for (const f of inside) { drop(f); if (dirs.delete(f)) mark(f) }
      return inside.length ? 1 : 0
    },
    page_file_rename: (a, an, b, bn) => {
      a = path(a, an); b = path(b, bn)
      if (files.has(a)) { if (a !== b) rename(a, b); return 1 }
      if (!dirs.has(a)) return 0
      for (const f of [...files.keys()]) if (f.startsWith(a + '/')) rename(f, b + f.slice(a.length))
      for (const d of [...dirs]) if (d === a || d.startsWith(a + '/')) { dirs.delete(d); mark(d); makeDir(b + d.slice(a.length)) }
      return 1
    },
    page_file_open: (p, n) => { open.set(++nextFd, path(p, n)); return nextFd },
    page_file_path: (fd, out, cap) => { const b = new TextEncoder().encode(open.get(fd) ?? '').subarray(0, cap); mem.bytes(out, b.length).set(b); return BigInt(b.length) },
    page_file_close: fd => { open.delete(fd) },
    page_now: () => BigInt(Math.round(performance.now() * 1e6)),
    page_wall: () => BigInt(Date.now()) * 1000000n,
    page_zone: ns => BigInt(-new Date(Number(ns / 1000000n)).getTimezoneOffset() * 60),
  }
}

/// For looking into it from the console: every file, and whether it is in memory.
export const listFiles = () => [...files].map(([path, f]) => ({ path, size: f.size, kept: f.kept, inMemory: !!f.buf }))
