// The microphone and the speaker, for native/audio_mac.m: 48 kHz, one channel. sound-worklet.js is the audio thread's side.
const RATE = 48000, KEEP = 1 << 18, TOUCH = 96000
const WAITING = 0, DENIED = 1, LISTENING = 2, MISSING = 3, MUTED = 4
const INPUT = 'BlunderInput', OFF = 'BlunderMicMuted'
const recall = key => { try { return localStorage.getItem(key) ?? '' } catch { return '' } }
const remember = (key, value) => { try { value ? localStorage.setItem(key, value) : localStorage.removeItem(key) } catch {} }

export function soundCalls(mem, stats) {
  let ctx, voice, opening, level = 0
  // A page may only make sound once it has been touched. What is queued before that waits.
  const early = []
  const open = () => opening ??= (async () => {
    ctx = new AudioContext({ sampleRate: RATE, latencyHint: 'interactive' })
    await ctx.audioWorklet.addModule(new URL('sound-worklet.js', import.meta.url))
    voice = new AudioWorkletNode(ctx, 'voice', { numberOfInputs: 0, outputChannelCount: [2] })
    voice.port.onmessage = ({ data }) => { told = data }
    voice.connect(ctx.destination)
    for (const m of early.splice(0)) voice.port.postMessage(m)
  })()
  const wake = () => { open().then(() => ctx.resume()).catch(e => console.error('No sound:', e)) }
  for (const e of ['pointerdown', 'keydown']) addEventListener(e, () => { if (ctx?.state !== 'running') wake() }, { capture: true })
  const tell = m => { voice ? voice.port.postMessage(m) : early.push(m) }

  // ---- the speaker. `told` is where the audio thread was when it last said so.
  let told = null, said = 0, floor = 0, clubSaid = 0
  const since = () => told && ctx.state === 'running' ? Math.max(0, ctx.currentTime * RATE - told.frame) : 0
  const unsaid = () => Math.max(0, said - Math.max(floor, Math.min(said, (told?.out ?? 0) + since())))
  const clubUnsaid = () => Math.max(0, clubSaid - Math.min(clubSaid, (told?.club ?? 0) + since()))
  const queue = (left, p, n) => { n = Math.max(0, Math.min(n, Math.floor(KEEP - left))); return n ? mem.floats(p, n).slice() : null }

  // ---- the microphone
  let mic = null, asking = false, answer = WAITING, turn = 0, pieces = [], at = 0, held = 0, heardTo = 0
  const forget = () => { pieces = []; at = 0; held = 0 }
  const close = () => {
    turn++; asking = false; answer = WAITING
    if (mic) { mic.ear.port.onmessage = null; mic.ear.port.postMessage('stop'); mic.from.disconnect(); for (const t of mic.stream.getTracks()) t.stop() }
    mic = null
    forget()
  }
  const ask = async () => {
    const mine = ++turn, id = recall(INPUT)
    asking = true
    let stream
    try {
      if (!navigator.mediaDevices?.getUserMedia) throw new DOMException('This page may not use a microphone', 'NotFoundError')
      // A browser cleans up speech unless it is told not to, and a guitar suffers from that.
      const how = { echoCancellation: false, noiseSuppression: false, autoGainControl: false, channelCount: 1, sampleRate: RATE }
      stream = await navigator.mediaDevices.getUserMedia({ audio: id ? { ...how, deviceId: id } : how })
      await open()
      if (mine !== turn) return stream.getTracks().forEach(t => t.stop())
      const from = ctx.createMediaStreamSource(stream), track = stream.getAudioTracks()[0], set = track.getSettings()
      const ear = new AudioWorkletNode(ctx, 'ear', { numberOfOutputs: 0, channelCount: 1, channelCountMode: 'explicit' })
      ear.port.onmessage = ({ data }) => { if (held + data.piece.length <= KEEP) { pieces.push(data); held += data.piece.length } }
      from.connect(ear)
      track.onended = () => { if (mic?.stream === stream) close() }
      mic = { stream, from, ear, late: set.latency ?? 0 }
      stats.mic = { name: track.label, echoCancellation: set.echoCancellation, noiseSuppression: set.noiseSuppression, autoGainControl: set.autoGainControl, sampleRate: set.sampleRate, latency: set.latency }
      ctx.resume()
      asking = false
    } catch (e) {
      stream?.getTracks().forEach(t => t.stop())
      if (mine !== turn) return
      asking = false
      answer = e.name === 'NotAllowedError' || e.name === 'SecurityError' ? DENIED : MISSING
      stats.mic = `${e.name}: ${e.message}`
    }
  }
  // The loop stands still while the page is out of sight, so nobody is listening then.
  document.addEventListener('visibilitychange', () => { if (document.hidden) close() })

  const choose = async () => {
    const list = (await navigator.mediaDevices?.enumerateDevices() ?? []).filter(d => d.kind === 'audioinput' && d.deviceId && d.deviceId !== 'default')
    const box = document.getElementById('mics'), now = recall(INPUT)
    box.replaceChildren(...[{ deviceId: '', label: 'System Default' }, ...list].map(d => {
      const b = document.createElement('button')
      b.textContent = d.label || 'Microphone'
      b.setAttribute('aria-pressed', String(d.deviceId === now))
      b.onclick = () => { box.close(); if (d.deviceId !== now) { remember(INPUT, d.deviceId); close() } }
      return b
    }))
    box.onclick = e => { if (e.target === box) box.close() }
    box.showModal()
  }

  return {
    blunder_listen: () => {
      if (recall(OFF)) return MUTED
      if (mic) return ctx.state === 'running' ? LISTENING : WAITING
      if (answer !== WAITING) { const a = answer; answer = WAITING; return a }
      if (!asking && !document.hidden) ask()
      return WAITING
    },
    blunder_stop_listening: () => { if (mic || asking) close() },
    // The choice comes later than this answer. It closes the microphone, and the app opens it again by itself.
    blunder_pick_input: () => { choose(); return 0 },
    blunder_set_muted: on => { if (on) close(); remember(OFF, on ? '1' : '') },
    blunder_heard: (out, cap) => {
      let n = 0
      while (pieces.length && n < cap) {
        const { piece, end } = pieces[0], k = Math.min(cap - n, piece.length - at)
        mem.floats(out + n * 4, k).set(piece.subarray(at, at + k))
        n += k; at += k; held -= k
        heardTo = end - (piece.length - at)
        if (at === piece.length) {
          pieces.shift(); at = 0
          if (mic) mic.ear.port.postMessage(piece, [piece.buffer])
        }
      }
      return BigInt(n)
    },
    // How old the last sample is that was handed over, and how far ahead of the speaker the app is.
    blunder_timing_delay: () => {
      if (!ctx) return 0
      let age = ctx.currentTime - heardTo / RATE
      if (age < 0 || age > .5) age = 512 / RATE
      return age + (mic?.late ?? 0) + unsaid() / RATE + (ctx.baseLatency || 0) + (ctx.outputLatency || 0)
    },
    blunder_say: (p, n) => { const s = queue(unsaid(), p, n); if (!s) return 0n; said += s.length; tell({ say: s }); return BigInt(s.length) },
    blunder_unsaid: () => BigInt(Math.round(unsaid())),
    blunder_hush: () => { floor = said; tell({ hush: true }) },
    blunder_touch: (p, n) => { if (ctx?.state === 'running') tell({ touch: mem.floats(p, Math.min(n, TOUCH)).slice() }) },
    blunder_wants_touch: () => 1,
    blunder_club_say: (p, n) => { const s = queue(clubUnsaid(), p, n); if (!s) return 0n; clubSaid += s.length; tell({ club: s }); return BigInt(s.length) },
    blunder_club_unsaid: () => BigInt(Math.round(clubUnsaid())),
    blunder_club_level: to => { if (to !== level) { level = to; tell({ level }) } },
  }
}
