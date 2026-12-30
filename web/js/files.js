// The player's files. For now they live only as long as the page: a reload starts afresh.
const files = new Map()          // path -> { bytes, at }
const dirs = new Set(['/', '/blunder'])
const open = new Map()
let nextFd = 100

const parent = p => p.slice(0, Math.max(1, p.lastIndexOf('/')))
const tidy = p => p.length > 1 ? p.replace(/\/+/g, '/').replace(/\/$/, '') : p
function makeDir(p) { for (p = tidy(p); !dirs.has(p); p = parent(p)) dirs.add(p) }
const now = () => Date.now() * 1e6

export function put(path, bytes) { path = tidy(path); makeDir(parent(path)); files.set(path, { bytes, at: now() }) }

export function fileCalls(mem) {
  const path = (p, n) => tidy(mem.text(p, n))
  return {
    page_file_size: (p, n) => { p = path(p, n); return dirs.has(p) ? -1n : files.has(p) ? BigInt(files.get(p).bytes.length) : -2n },
    page_file_read: (p, n, at, out, cap) => {
      const part = files.get(path(p, n)).bytes.subarray(Number(at), Number(at) + cap)
      mem.bytes(out, part.length).set(part)
      return BigInt(part.length)
    },
    page_file_write: (p, n, at, from, len, whole) => {
      p = path(p, n)
      const old = whole ? new Uint8Array(0) : files.get(p)?.bytes ?? new Uint8Array(0), start = Number(at)
      const bytes = new Uint8Array(Math.max(old.length, start + len))
      bytes.set(old); bytes.set(mem.bytes(from, len), start)
      put(p, bytes)
    },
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
      for (const f of inside) { files.delete(f); dirs.delete(f) }
      return inside.length ? 1 : 0
    },
    page_file_rename: (a, an, b, bn) => {
      a = path(a, an); b = path(b, bn)
      if (files.has(a)) { const f = files.get(a); files.delete(a); makeDir(parent(b)); files.set(b, f); return 1 }
      if (!dirs.has(a)) return 0
      for (const f of [...files.keys()]) if (f.startsWith(a + '/')) { files.set(b + f.slice(a.length), files.get(f)); files.delete(f) }
      for (const d of [...dirs]) if (d === a || d.startsWith(a + '/')) { dirs.delete(d); makeDir(b + d.slice(a.length)) }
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
