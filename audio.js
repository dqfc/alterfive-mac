// The browser's sound thread: plays what the game's mixer put in the ring (web.c): write place, read place, then 16-bit stereo
registerProcessor('af', class extends AudioWorkletProcessor {
  constructor(o) { super(); const { mem, at, size } = o.processorOptions; this.p = new Int32Array(mem, at, 2); this.b = new Int16Array(mem, at + 8, size * 2); this.n = size; }
  process(_, out) {
    const l = out[0][0], r = out[0][1] || l, w = Atomics.load(this.p, 0); let a = Atomics.load(this.p, 1);
    if (((w - a) | 0) < l.length) return true;   // late: silence, and nothing is lost
    for (let i = 0; i < l.length; i++, a = (a + 1) | 0) { const k = (a >>> 0) % this.n * 2; l[i] = this.b[k] / 32768; r[i] = this.b[k + 1] / 32768; }
    Atomics.store(this.p, 1, a); return true;
  }
});
