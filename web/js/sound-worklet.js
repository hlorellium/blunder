// The audio thread's side of sound.js. Ear hands over the microphone, and Voice plays what is queued, as native/audio_mac.m does.
const PIECE = 512

class Ear extends AudioWorkletProcessor {
  constructor() { super(); this.piece = new Float32Array(PIECE); this.at = 0; this.on = true; this.port.onmessage = () => { this.on = false } }
  process([input]) {
    const from = input[0]
    if (from) for (let i = 0; i < from.length; i++) {
      this.piece[this.at++] = from[i]
      if (this.at === PIECE) { this.port.postMessage({ piece: this.piece, end: currentFrame + i + 1 }, [this.piece.buffer]); this.piece = new Float32Array(PIECE); this.at = 0 }
    }
    return this.on
  }
}

/// Pieces of sound in a row. `gone` counts the samples that have been played or dropped.
class Queue {
  constructor() { this.pieces = []; this.at = 0; this.gone = 0; this.come = 0 }
  push(p) { this.pieces.push(p); this.come += p.length }
  drop() { this.pieces = []; this.at = 0; this.gone = this.come }
  next() {
    const p = this.pieces[0]
    if (!p) return 0
    const x = p[this.at++]
    this.gone++
    if (this.at === p.length) { this.pieces.shift(); this.at = 0 }
    return x
  }
}

class Voice extends AudioWorkletProcessor {
  constructor() {
    super()
    this.out = new Queue(); this.club = new Queue(); this.touches = []; this.to = 0; this.level = 0; this.turn = 0
    this.port.onmessage = ({ data: d }) => {
      if (d.say) this.out.push(d.say)
      else if (d.hush) this.out.drop()
      else if (d.club) this.club.push(d.club)
      else if (d.touch) { if (this.touches.length < 6) this.touches.push({ sound: d.touch, at: 0 }) }
      else if ('level' in d) this.to = d.level
    }
  }
  process(_, [output]) {
    const o = output[0]
    for (let i = 0; i < o.length; i++) o[i] = this.out.next()
    // The club next door takes 1.4 s to come in and 0.3 s to leave. What was ready for a moment that has passed is dropped.
    if (this.to <= 0 && this.level <= 0) this.club.drop()
    else for (let i = 0; i < o.length; i++) {
      if (this.level < this.to) this.level = Math.min(this.to, this.level + 1 / (1.4 * sampleRate))
      else if (this.level > this.to) this.level = Math.max(this.to, this.level - 1 / (.3 * sampleRate))
      o[i] += this.club.next() * this.level * this.level
    }
    for (const t of this.touches) for (let i = 0; i < o.length && t.at < t.sound.length; i++) o[i] += t.sound[t.at++]
    this.touches = this.touches.filter(t => t.at < t.sound.length)
    for (let c = 1; c < output.length; c++) output[c].set(o)
    if (++this.turn % 4 === 0) this.port.postMessage({ frame: currentFrame + o.length, out: this.out.gone, club: this.club.gone })
    return true
  }
}
registerProcessor('ear', Ear)
registerProcessor('voice', Voice)
