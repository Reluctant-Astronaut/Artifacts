// Tape-244: the tape machine, running in the audio thread.
//
// Four mono tracks on one tape (16-bit, in chunks so a song only takes the room it uses), one transport with
// varispeed, wow and flutter, recording with the phone's own delay taken out, punch in and out with short fades,
// undo, and side B. Each track plays through its channel (tape tone, drive, EQ, compressor, pan, fader, plate send),
// the plate (a Dattorro plate, voiced like the EMT of Duality) comes back on the master, and the master gets
// a gentle tape saturation.

const CHUNK = 1 << 16;                 // samples in one chunk of tape
const TRACKS = 4;
const MAX_SECONDS = 15 * 60;          // a long side

// ------------------------------------------------------------------ the tape itself
class Track {
  constructor() { this.chunks = []; this.len = 0; }
  get(i) {
    if (i < 0) return 0;
    const c = this.chunks[i >> 16];
    return c ? c[i & (CHUNK - 1)] : 0;
  }
  set(i, v) {
    const ci = i >> 16;
    let c = this.chunks[ci];
    if (!c) c = this.chunks[ci] = new Int16Array(CHUNK);
    c[i & (CHUNK - 1)] = v;
    if (i >= this.len) this.len = i + 1;
  }
  load(int16) {
    this.chunks = []; this.len = int16 ? int16.length : 0;
    if (!int16) return;
    for (let o = 0, ci = 0; o < int16.length; o += CHUNK, ++ci) {
      const c = new Int16Array(CHUNK);
      c.set(int16.subarray(o, Math.min(o + CHUNK, int16.length)));
      this.chunks[ci] = c;
    }
  }
  dump() {
    const out = new Int16Array(this.len);
    for (let ci = 0; ci * CHUNK < this.len; ++ci) {
      const c = this.chunks[ci];
      if (c) out.set(c.subarray(0, Math.min(CHUNK, this.len - ci * CHUNK)), ci * CHUNK);
    }
    return out;
  }
  // 4-point Hermite read at a fractional position
  read(p) {
    const i = Math.floor(p), f = p - i;
    const y0 = this.get(i - 1), y1 = this.get(i), y2 = this.get(i + 1), y3 = this.get(i + 2);
    const c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
    return (((c3 * f + c2) * f + c1) * f + y1) / 32768;
  }
  reverse(a, b) {   // in place, samples a..b-1
    for (let i = a, j = b - 1; i < j; ++i, --j) { const t = this.get(i); this.set(i, this.get(j)); this.set(j, t); }
  }
}

// ------------------------------------------------------------------ small DSP parts
class Biquad {
  constructor() { this.b0 = 1; this.b1 = 0; this.b2 = 0; this.a1 = 0; this.a2 = 0; this.z1 = 0; this.z2 = 0; }
  process(x) { const y = this.b0 * x + this.z1; this.z1 = this.b1 * x - this.a1 * y + this.z2; this.z2 = this.b2 * x - this.a2 * y; return y; }
  shelf(high, f, dB, q, sr) {
    const A = Math.pow(10, dB / 40), w = 2 * Math.PI * Math.min(f, sr * 0.45) / sr, cw = Math.cos(w), al = Math.sin(w) / (2 * q), sA = 2 * Math.sqrt(A) * al;
    const s = high ? -1 : 1, a0 = (A + 1) + s * (A - 1) * cw + sA;
    this.b0 = A * ((A + 1) - s * (A - 1) * cw + sA) / a0;
    this.b1 = s * 2 * A * ((A - 1) - s * (A + 1) * cw) / a0;
    this.b2 = A * ((A + 1) - s * (A - 1) * cw - sA) / a0;
    this.a1 = -s * 2 * ((A - 1) + s * (A + 1) * cw) / a0;
    this.a2 = ((A + 1) + s * (A - 1) * cw - sA) / a0;
  }
  bell(f, dB, q, sr) {
    const A = Math.pow(10, dB / 40), w = 2 * Math.PI * Math.min(f, sr * 0.45) / sr, cw = Math.cos(w), al = Math.sin(w) / (2 * q), a0 = 1 + al / A;
    this.b0 = (1 + al * A) / a0; this.b1 = -2 * cw / a0; this.b2 = (1 - al * A) / a0; this.a1 = -2 * cw / a0; this.a2 = (1 - al / A) / a0;
  }
  lowpass(f, q, sr) {
    const w = 2 * Math.PI * f / sr, cw = Math.cos(w), al = Math.sin(w) / (2 * q), a0 = 1 + al;
    this.b0 = (1 - cw) / 2 / a0; this.b1 = (1 - cw) / a0; this.b2 = this.b0; this.a1 = -2 * cw / a0; this.a2 = (1 - al) / a0;
  }
  highpass(f, sr) {
    const w = 2 * Math.PI * f / sr, cw = Math.cos(w), al = Math.sin(w) / (2 * 0.707), a0 = 1 + al;
    this.b0 = (1 + cw) / 2 / a0; this.b1 = -(1 + cw) / a0; this.b2 = this.b0; this.a1 = -2 * cw / a0; this.a2 = (1 - al) / a0;
  }
}

// the faders' scale: +6 at the top, 0 at 0.82, -6, -12, -24, then down to nothing
function faderGain(v) {
  const pts = [[0, -90], [0.04, -48], [0.28, -24], [0.46, -12], [0.64, -6], [0.82, 0], [1, 6]];
  if (v <= 0.002) return 0;
  for (let i = 1; i < pts.length; ++i)
    if (v <= pts[i][0]) {
      const [x0, y0] = pts[i - 1], [x1, y1] = pts[i];
      return Math.pow(10, (y0 + (y1 - y0) * (v - x0) / (x1 - x0)) / 20);
    }
  return Math.pow(10, 6 / 20);
}

// the cassettes: each one's tone, as its tape is known for (and how worn it is). lp: where the top rolls off;
// bump: the head bump (Hz, dB); pres: a touch of presence or air (Hz, dB); hp: thin lows (Hz, 0 for none);
// sat: how soon it saturates; wow, fl: how much it wobbles and flutters; drop: how often it drops out
const CASSETTES = [
  { lp: 9500, q: 0.6, bump: [90, 1.5], pres: [0, 0], hp: 0, sat: 0.85, wow: 1, fl: 1, drop: 0 },              // Normal (Type I): warm
  { lp: 12500, q: 0.65, bump: [75, 0.8], pres: [0, 0], hp: 0, sat: 0.8, wow: 0.9, fl: 0.9, drop: 0 },        // Chrome (Type II): brighter, tighter
  { lp: 15000, q: 0.7, bump: [60, 1.0], pres: [0, 0], hp: 0, sat: 0.7, wow: 0.8, fl: 0.8, drop: 0 },         // Metal (Type IV): open, the most headroom
  { lp: 6500, q: 0.6, bump: [120, 1.0], pres: [0, 0], hp: 90, sat: 1.1, wow: 2.2, fl: 2.0, drop: 0.12 },    // Bargain C-90: dull, thin, wobbly
  { lp: 12000, q: 0.65, bump: [80, 0.8], pres: [2500, 1.2], hp: 0, sat: 0.8, wow: 0.9, fl: 0.9, drop: 0 },   // KOMET SX: bright, a forward middle
  { lp: 9000, q: 0.6, bump: [100, 2.2], pres: [0, 0], hp: 0, sat: 0.9, wow: 1.0, fl: 1.0, drop: 0 },         // ORBITA: warm, a rounder bottom
  { lp: 13000, q: 0.6, bump: [70, 0.4], pres: [9000, 1.0], hp: 40, sat: 0.8, wow: 0.9, fl: 0.9, drop: 0 },   // POLARIS: airy, lighter lows
  { lp: 4800, q: 0.55, bump: [130, 1.5], pres: [0, 0], hp: 110, sat: 1.35, wow: 3.2, fl: 3.0, drop: 0.5 },  // NOVA: worn out
  { lp: 5600, q: 0.55, bump: [110, 1.2], pres: [0, 0], hp: 80, sat: 1.15, wow: 2.6, fl: 2.4, drop: 0.35 },  // VEGA: coffee-stained
  { lp: 14500, q: 0.7, bump: [65, 1.4], pres: [3000, 0.8], hp: 0, sat: 0.7, wow: 0.8, fl: 0.8, drop: 0 },    // NEBULA HX: punchy, clear
  { lp: 8000, q: 0.6, bump: [100, 1.8], pres: [1200, 0.6], hp: 0, sat: 1.05, wow: 1.2, fl: 1.2, drop: 0 },   // FERRO 60: dark, vintage
  // the endless loops: tape that has been round and round, a little worn; loop: its length in seconds
  // frag: how fragile the loop is: short ones are, going round so often (more small faults, more often; see LoopTape)
  { lp: 10500, q: 0.6, bump: [90, 1.2], pres: [0, 0], hp: 30, sat: 0.9, wow: 1.3, fl: 1.3, drop: 0, loop: 4, frag: 1.9 },     // LOOP 4
  { lp: 10000, q: 0.6, bump: [85, 1.3], pres: [0, 0], hp: 30, sat: 0.9, wow: 1.3, fl: 1.3, drop: 0, loop: 10, frag: 1.15 },    // LOOP 10
  { lp: 9500, q: 0.6, bump: [80, 1.4], pres: [0, 0], hp: 30, sat: 0.92, wow: 1.4, fl: 1.4, drop: 0, loop: 30, frag: 0.15 },   // LOOP 30
];
// on a loop: each pass that is recorded over wears what was there a little (a touch duller, a touch quieter)
const LOOP_KEEP = 0.93, LOOP_WEAR = 1 - Math.exp(-2 * Math.PI * 9000 / 48000);
// the speed knob: the middle is normal speed; right, up to 12% faster; left, finely at first, then down to a crawl (4%)
const speedOf = (v) => v >= 0.5 ? 1 + 0.24 * (v - 0.5) : 1 - 0.96 * Math.pow((0.5 - v) / 0.5, 1.6);
globalThis.speedOf = speedOf;
const cassetteOf = (i) => CASSETTES[Math.max(0, Math.min(CASSETTES.length - 1, i | 0))];

// ---- a tape loop, as a thing: not effects laid on, but a strip of tape with its own small faults, going round.
// Each loop gets its own tape when it goes in: along it, the oxide touches the head well or a little less well
// (shed spots, creases, the splice), which mostly takes a little of the highs and barely any level, and creases
// that nudge the speed as they cross the capstan. The same spots come round each pass, never quite the same (the
// contact differs a little each time), and a fragile loop picks up new ones as it wears. Over that: wow and flutter
// as smooth, never-repeating random movement; scrape flutter and modulation noise (a fine grain that follows the
// music); a "mood" that drifts over half a minute or so, so a loop is calmer for a while, then rougher; small
// hesitations, nearly all under 1% and each its own shape; and the machine's own quiet sounds (TAPE NOISES).

// smooth random movement between -1 and 1, changing about f times a second, never quite regularly
class Wander {
  constructor(f, sr) { this.sr = sr; this.f = f; this.a = 0; this.b = Math.random() * 2 - 1; this.t = 1; this.step = 1; this.v = 0; }
  get() {
    this.t += this.step;
    if (this.t >= 1) { this.a = this.b; this.b = Math.random() * 2 - 1; this.t = 0; this.step = this.f * (0.55 + 0.9 * Math.random()) / this.sr; }
    return (this.v = this.a + (this.b - this.a) * (0.5 - 0.5 * Math.cos(Math.PI * this.t)));
  }
}
const TONE_K = (f, sr) => 1 - Math.exp(-2 * Math.PI * f / sr);

class LoopTape {
  constructor(sr, len, frag) {
    this.sr = sr; this.len = len; this.f = frag;
    this.rough = 0.35 + 0.65 * frag;              // LOOP 30 0.45, LOOP 10 1.1, LOOP 4 1.6
    const n = Math.ceil(len / sr * 1000) + 1; this.perMs = sr / 1000;
    this.contact = new Float32Array(n).fill(1);   // how well each millisecond of the tape meets the head
    this.crease = new Float32Array(n);            // and how creased it is there
    const spots = Math.round(n / 1000 * (2.5 + 5 * frag));
    for (let k = 0; k < spots; ++k) this.spot();
    this.mark(0, 4 + 4 * Math.random(), 0.25 + 0.2 * Math.random(), 0.35 + 0.3 * frag);   // the splice
    this.passJit = 0;
    this.mood = new Wander(1 / 25, sr);           // calmer for a while, then rougher
    this.wow1 = new Wander(0.45, sr); this.wow2 = new Wander(1.6, sr);
    this.fl1 = new Wander(7, sr); this.fl2 = new Wander(13, sr);
    this.breath = new Wander(3, sr);              // the head contact breathing
    this.capPh = Math.random() * 6.28; this.capF = new Wander(0.2, sr);   // the capstan's own turn, a little out of round
    this.cr = 0;                                  // a crease under the head: its jitter
    this.hes = null;                              // a hesitation now
    this.hesWait = this.nextWait(0.5);
    this.g1 = 0; this.g2 = 0;                     // the grain's noise
    this.sc1 = 0; this.sc2 = 0;                   // scrape flutter
    this.lp = new Float32Array(8);                // per track: the highs the head loses
    this.kHi = TONE_K(2600, sr); this.kWear = TONE_K(9000, sr);
    this.crk = 0; this.crkLp = 0; this.bed1 = 0; this.bed2 = 0; this.tick = 0; this.tickLp = 0;
    this.motor = 0; this.motorGoal = 0; this.motorT = 0; this.motorPh = 0;
    this.c = 1; this.moodV = 0.5; this.speedV = 1; this.lastPos = 0; this.printed = 0; this.nz = null;
  }
  // a fault on the tape: mostly tiny and shallow, now and then a wider or deeper one
  spot(at) {
    const n = this.contact.length, r = Math.random();
    const c = at === undefined ? Math.floor(Math.random() * n) : at;
    const w = 1.5 + 30 * r * r + (Math.random() < 0.08 ? 40 * Math.random() : 0);
    const d = Math.min(0.75, (0.04 + 0.4 * Math.pow(Math.random(), 3)) * (0.6 + 0.4 * this.f));
    const crease = Math.random() < 0.25 + 0.2 * this.f ? 0.2 + 0.8 * Math.random() : 0;
    this.mark(c, w, d, crease);
  }
  mark(c, w, d, crease) {
    const n = this.contact.length;
    for (let i = -Math.ceil(w); i <= Math.ceil(w); ++i) {
      const q = Math.cos(0.5 * Math.PI * Math.min(1, Math.abs(i) / w)), j = ((c + i) % n + n) % n;
      this.contact[j] = Math.min(this.contact[j], 1 - d * q * q);
      if (crease) this.crease[j] = Math.max(this.crease[j], crease * q);
    }
  }
  nextWait(mood) {   // how long until the tape hesitates again (a rough loop, a rough mood: sooner)
    const rate = (0.05 + 0.35 * this.f) * (0.3 + 1.4 * mood);
    return Math.round(-Math.log(1 - Math.random()) / rate * this.sr);
  }
  // round once more: the contact a little different this pass, and a fragile loop wears a new spot or two
  wrapped() {
    this.passJit = Math.random() * 2 - 1;
    if (Math.random() < 0.35 * this.f) this.spot();
    if (Math.random() < 0.6) this.tick = (0.0006 + 0.0022 * Math.random() * Math.random()) * (0.5 + 0.5 * this.f);   // the splice going past
  }
  // one sample of the transport: the speed, as a factor around 1; and how well the head meets the tape here
  step(pos, noises) {
    const sr = this.sr, i = Math.floor(pos / this.perMs) % this.contact.length; this.lastPos = pos;
    const mood = this.moodV = 0.5 + 0.5 * this.mood.get(), rough = this.rough;
    // the contact: the tape's own spots (a little different each pass), and the breathing of the head
    const c0 = this.contact[i], deep = 1 - c0;
    let c = 1 - deep * (1 + 0.45 * this.passJit) * (0.75 + 0.5 * mood);
    c -= 0.012 * rough * (0.5 + mood) * (0.5 + 0.5 * this.breath.get());
    this.c = c = Math.max(0.15, Math.min(1, c));
    // wow and flutter: smooth random movement, deeper when the mood is rough
    const m = 0.55 + 0.9 * mood;
    let s = (0.0016 * this.wow1.get() + 0.0006 * this.wow2.get()) * m * (0.8 + 0.5 * this.f)
          + (0.00028 * this.fl1.get() + 0.00014 * this.fl2.get()) * m * rough;
    this.capPh += 2 * Math.PI * (4.1 + 0.3 * this.capF.get()) / sr; if (this.capPh > 6.2832) this.capPh -= 6.2832;
    s += 0.00018 * rough * Math.sin(this.capPh);
    // scrape flutter: very fast, very small: the tape's grain rubbing on the head
    const w = Math.random() * 2 - 1; this.sc1 += 0.08 * (w - this.sc1); this.sc2 += 0.01 * (this.sc1 - this.sc2);
    s += (this.sc1 - this.sc2) * 0.0009 * rough;
    // a crease crossing the capstan: a brief, uneven jitter
    const cr = this.crease[i];
    if (cr > 0) { this.cr += 0.02 * ((Math.random() * 2 - 1) - this.cr); s += cr * this.cr * 0.006 * (0.6 + 0.4 * this.f); }
    // a hesitation: the tape catching for a moment. Nearly all tiny; each its own depth, length and shape
    if (noises) {
      if (this.hes) {
        const h = this.hes, t = h.t++ / h.n;
        const e = t < h.a ? Math.pow(Math.sin(0.5 * Math.PI * t / h.a), h.p) : Math.pow(Math.cos(0.5 * Math.PI * (t - h.a) / (1 - h.a)), h.q);
        s -= h.d * e * (1 + h.wob * Math.sin(h.ph += h.wf));
        if (h.t >= h.n) { this.hes = null; this.hesWait = this.nextWait(mood); }
      } else if (--this.hesWait <= 0) {
        const r = Math.random(), big = Math.random() < 0.05 * this.f;
        this.hes = {
          t: 0, n: Math.round((big ? 0.15 + 0.5 * Math.random() : 0.03 + 0.25 * Math.random() * Math.random()) * sr),
          d: big ? (0.008 + 0.02 * Math.random()) * Math.min(1.3, this.f) : (0.0012 + 0.009 * r * r * r) * rough,
          a: 0.1 + 0.6 * Math.random(), p: 0.6 + 1.6 * Math.random(), q: 0.6 + 1.6 * Math.random(),
          wob: Math.random() < 0.4 ? 0.3 * Math.random() : 0, ph: 0, wf: 2 * Math.PI * (8 + 20 * Math.random()) / sr,
        };
      }
    }
    return (this.speedV = 1 + s);
  }
  // one track's sound off the tape: the highs follow the contact (a dropout takes the highs first, the level
  // barely), and a fine grain rides on the music (modulation noise): more where the oxide is thin
  play(t, x) {
    const lp = (this.lp[t] += this.kHi * (x - this.lp[t])), c = this.c;
    const y = lp + (x - lp) * c * c;
    return y * (0.82 + 0.18 * c) * (1 + this.grain * (1 + 4 * (1 - c)));
  }
  // the grain for this sample (the same for all four tracks): band-limited noise, around 300 Hz to 3 kHz
  grainStep() {
    const w = Math.random() * 2 - 1; this.g1 += 0.33 * (w - this.g1); this.g2 += 0.04 * (this.g1 - this.g2);
    this.grain = (this.g1 - this.g2) * 0.02 * this.rough * (0.5 + this.moodV);
  }
  // the wear on what is already on the loop, as it is recorded over: dulled a little, more where the oxide is thin
  wearK() { return this.kWear * (0.45 + 0.55 * this.c); }
  // the machine's own sounds (TAPE NOISES): a bed that is always there and never the same, under the music, not
  // over it. The tape's surface (a soft, breathing noise, rougher over thin oxide); dust (small ticks and pops,
  // each its own size and colour, here and there in the stereo); the creases crinkling as they pass, at the same
  // places each time round; the motor's whirr and its brushes; a low rumble; the splice. Returns [left, right];
  // this.printed is the part that, while recording over the loop, finds its way onto the tape (only the events:
  // the bed itself would pile up, pass on pass, into hiss)
  noises(speed) {
    const sr = this.sr, mood = this.moodV, f = this.f, c = this.c, run = Math.min(1, speed), lvl = 0.75 + 0.25 * f;
    if (!this.nz) this.nz = { s1: 0, s2: 0, sw: new Wander(0.6, sr), mw: new Wander(0.25, sr), dw: new Wander(0.15, sr), b1: 0, b2: 0, rot: 0,
      d: [], hum: 0, tl: 0, tr: 0, o: new Float32Array(6) };
    const N = this.nz;
    let y = 0, ev = 0;
    // the surface: band-limited noise, about 250 Hz to 4 kHz, breathing; more over thin oxide and creases
    const w = Math.random() * 2 - 1; N.s1 += 0.3 * (w - N.s1); N.s2 += 0.032 * (N.s1 - N.s2);
    const cr = this.crease[Math.floor(this.lastPos / this.perMs) % this.crease.length] || 0;
    y += (N.s1 - N.s2) * 0.0075 * lvl * run * (0.55 + 0.6 * mood) * (0.75 + 0.35 * N.sw.get()) * (1 + 1.8 * (1 - c) + 0.8 * cr);
    // the rumble of the transport
    const w2 = Math.random() * 2 - 1; this.bed1 += 0.02 * (w2 - this.bed1); this.bed2 += 0.002 * (this.bed1 - this.bed2);
    y += (this.bed1 - this.bed2) * 0.012 * run * (0.6 + 0.8 * mood);
    // the motor: a low whirr, always, and its brushes' faint scratch, turning
    N.hum += 2 * Math.PI * 41 * Math.max(0.2, speed) / sr; if (N.hum > 6.2832) N.hum -= 6.2832;
    const mw = 0.5 + 0.5 * N.mw.get();
    y += (0.00045 + 0.0005 * mw) * run * (Math.sin(N.hum) + 0.5 * Math.sin(2 * N.hum + 0.7) + 0.3 * Math.sin(3 * N.hum + 1.9));
    N.rot += 2 * Math.PI * 8.2 * Math.max(0.2, speed) / sr; if (N.rot > 6.2832) N.rot -= 6.2832;
    const w3 = Math.random() * 2 - 1; N.b1 += 0.25 * (w3 - N.b1); N.b2 += 0.06 * (N.b1 - N.b2);
    y += (N.b1 - N.b2) * 0.0022 * run * (0.4 + 0.6 * mw) * (0.6 + 0.4 * Math.sin(N.rot));
    if (this.motorT <= 0 && Math.random() < 0.03 * (0.5 + mood) / sr) { this.motorGoal = 0.0006 + 0.0016 * Math.random(); this.motorT = Math.round((1 + 3 * Math.random()) * sr); }
    if (this.motorT > 0 && --this.motorT === 0) this.motorGoal = 0;
    this.motor += (this.motorGoal - this.motor) * (1 / sr);
    if (this.motor > 1e-6) y += this.motor * Math.sin(N.hum * 0.5 + 0.3);
    // dust: ticks and pops, sparse to busy as the mood goes; a crease crinkles as it passes
    const dust = (5 + 16 * f) * (0.35 + 1.1 * mood) * (0.6 + 0.4 * N.dw.get() + 0.4) * (1 + 5 * (1 - c)) + 260 * cr * cr * (0.5 + 0.5 * f);
    if (run > 0.2 && Math.random() < dust / sr && N.d.length < 12) {
      const r = Math.random(), big = Math.pow(r, 6);
      const amp = (cr > 0.3 && Math.random() < 0.7 ? 0.0012 * cr : 0.0016 * (1 + 10 * big)) * lvl;
      const pan = Math.random();
      N.d.push({ v: (Math.random() < 0.5 ? -1 : 1) * amp, k: 0.06 + 0.3 * Math.random(), dec: 0.55 + 0.4 * Math.random(), lp: 0,
        n: 2 + Math.floor(Math.random() * Math.random() * 90), gl: Math.sqrt(1 - pan), gr: Math.sqrt(pan) });
    }
    let dl = 0, dr = 0;
    for (let k = N.d.length - 1; k >= 0; --k) {   // (each one a short burst, its own brightness and length)
      const d = N.d[k]; d.lp += d.k * (d.v * (Math.random() * 0.6 + 0.4) - d.lp); d.v *= d.dec + (1 - d.dec) * Math.min(1, d.n / 60);
      dl += d.lp * d.gl; dr += d.lp * d.gr;
      if (--d.n <= 0 || Math.abs(d.v) < 1e-6) N.d.splice(k, 1);
    }
    // (and the dust's top rolled off once more, gently, around 3 kHz: a soft crackle, not a sharp one)
    N.tl += 0.33 * (dl - N.tl); N.tr += 0.33 * (dr - N.tr); dl = N.tl * 1.3; dr = N.tr * 1.3;
    ev += (dl + dr) * 0.5;
    // the splice going past
    let t = 0;
    if (this.tick > 1e-6) { const v = this.tick * (Math.random() * 2 - 1); this.tickLp += 0.18 * (v - this.tickLp); t = this.tickLp; this.tick *= 0.992; }
    ev += t;
    this.printed = ev;
    const B = 2.1;   // (how present the bed is, all of it: about 50 dB under a full level, rising and falling)
    // all of it through a gentle, steeper roll-off above about 4 kHz (three soft poles): no fizz, nothing to dip
    const o = N.o, k = 0.42;
    o[0] += k * (B * (y + dl * 1.2) + t - o[0]); o[1] += k * (o[0] - o[1]); o[2] += k * (o[1] - o[2]);
    o[3] += k * (B * (y + dr * 1.2) + t - o[3]); o[4] += k * (o[3] - o[4]); o[5] += k * (o[4] - o[5]);
    return [o[2] * 1.15, o[5] * 1.15];
  }
}

// ---- the sampler: a sound taken from the input, played on keys. Up to 8 notes at once; each with its own attack
// and release; LOOP holds a note by going round the trimmed sound (with a short crossfade at its seam)
class Sampler {
  constructor(sr) {
    this.sr = sr; this.on = false; this.track = 0; this.buf = null; this.bufSr = sr; this.root = 57;
    this.start = 0; this.end = 1; this.loop = false; this.dir = 0; this.attack = 0.1; this.release = 0.45; this.tune = 0.5;
    this.voices = []; this.cap = null;
  }
  set(m) { for (const k of ['start', 'end', 'loop', 'dir', 'attack', 'release', 'tune', 'root', 'track', 'on']) if (m[k] !== undefined) this[k] = m[k]; }
  noteOn(note) {
    if (!this.buf) return;
    if (this.voices.length >= 8) this.voices.shift();   // (the oldest note gives way)
    // (the direction: 0 FWD from the start marker; 1 REV from the end marker, backwards; 2 ALT forward, then back
    // and forth between the markers while held)
    const len = this.buf.length, S = this.start * len, E = Math.max(S + 64, this.end * len) - 1;
    this.voices.push({ note, pos: this.dir === 1 ? E : S, d: this.dir === 1 ? -1 : 1, env: 0, held: true });
  }
  noteOff(note) { for (const v of this.voices) if (v.note === note) v.held = false; }
  allOff() { for (const v of this.voices) v.held = false; }
  render() {
    const b = this.buf; if (!b || !this.voices.length) return 0;
    const sr = this.sr, len = b.length, S = Math.floor(this.start * len), E = Math.max(S + 64, Math.floor(this.end * len));
    const aStep = 1 / (0.001 * Math.pow(1000, this.attack) * sr);                  // attack: 1 ms to 1 s
    const rK = Math.exp(Math.log(0.001) / (0.02 * Math.pow(150, this.release) * sr));   // release: 20 ms to 3 s
    const xf = Math.min(Math.floor(0.02 * this.bufSr), Math.floor((E - S) / 4));        // the loop's crossfade
    const cents = (this.tune - 0.5) * 200;                                               // tune: a semitone either way
    let out = 0;
    for (let i = this.voices.length - 1; i >= 0; --i) {
      const v = this.voices[i];
      if (v.held) v.env = Math.min(1, v.env + aStep); else v.env *= rK;
      if (!v.held && v.env < 0.0005) { this.voices.splice(i, 1); continue; }
      const rate = v.rate = Math.pow(2, (v.note - this.root + cents / 100) / 12) * this.bufSr / sr;
      const at = (p) => { const k = Math.floor(p), f = p - k; return (b[k] || 0) * (1 - f) + (b[k + 1] || 0) * f; };
      let x = at(v.pos);
      if (this.dir === 2) {   // ALT: back and forth between the markers, turning at each (always going round)
        out += x * v.env;
        v.pos += rate * v.d;
        if (v.pos >= E - 1) { v.pos = 2 * (E - 1) - v.pos; v.d = -1; }
        else if (v.pos <= S) { v.pos = 2 * S - v.pos; v.d = 1; }
        continue;
      }
      if (v.d < 0) {          // REV: backwards from the end marker
        if (this.loop && v.pos < S + xf) { const a = (S + xf - v.pos) / xf; x = x * (1 - a) + at(v.pos + (E - S - xf)) * a; }   // (into the end again, smoothly)
        else if (!this.loop) x *= Math.min(1, (v.pos - S) / (0.005 * this.bufSr));
        out += x * v.env;
        v.pos -= rate;
        if (v.pos <= S) { if (this.loop) v.pos += E - S - xf; else { this.voices.splice(i, 1); continue; } }
        continue;
      }
      if (this.loop && v.pos > E - xf) { const a = (v.pos - (E - xf)) / xf; x = x * (1 - a) + at(v.pos - (E - S - xf)) * a; }   // (into the start again, smoothly)
      else if (!this.loop) x *= Math.min(1, (E - v.pos) / (0.005 * this.bufSr));   // (no click at the end)
      out += x * v.env;
      v.pos += rate;
      if (v.pos >= E) { if (this.loop) v.pos -= E - S - xf; else { this.voices.splice(i, 1); continue; } }
    }
    return Math.tanh(out * 0.6);
  }
  // SAMPLE: the input taken in, up to 8 seconds
  capture(x) { if (this.cap && this.cap.n < this.cap.data.length) this.cap.data[this.cap.n++] = x; }
}

// one track's channel: tape tone, EQ, then the output stage: drive and the one-knob compressor
class Channel {
  constructor(sr) {
    this.sr = sr;
    this.lo = new Biquad(); this.mid = new Biquad(); this.hi = new Biquad();
    this.tapeA = new Biquad(); this.tapeB = new Biquad(); this.tapeC = new Biquad(); this.tapeH = new Biquad(); this.tapeHp = false;
    // the phone's own microphone is a little hard around 4 kHz: a gentle tuck there
    this.micTuck = new Biquad(); this.micTuck.bell(4000, -2, 0.8, sr);
    // hiss reduction, as the cassette decks had it (single-ended, on playback: nothing recorded is changed): above
    // about 4 kHz, when there is only hiss the highs are turned down; real treble (a pick, an "s") opens them again
    this.nrK = 1 - Math.exp(-2 * Math.PI * 4000 / sr); this.nrLp = 0; this.nrEnv = 0; this.nrG = 1;
    this.nrAtt = 1 - Math.exp(-1 / (0.001 * sr)); this.nrRel = 1 - Math.exp(-1 / (0.06 * sr)); this.nrSm = 1 - Math.exp(-1 / (0.005 * sr));
    // (it listens for the hiss's own level: the quietest the highs get, creeping up slowly when there is no quiet)
    this.nrFloor = 1e-4; this.nrRise = Math.pow(10, 2 / 20 / sr);
    this.setTape(CASSETTES[0]);
    this.tapeLp = 0; this.dc = 0; this.dcx = 0; this.dlp = 0; this.ein = 0; this.eout = 0; this.lv = 1; this.tb = 0; this.dlpK = 1; this.lvK = 0.0001;
    this.env = 0; this.p = {}; this.key = '';
    this.panL = 1; this.panR = 1; this.gain = 1; this.g = 1;
    this.peak = 0;
    this.eb = new Float32Array(Math.ceil(sr * 1.0) + 8); this.ew = 0; this.et = sr * 0.3; this.elp = 0; this.ehp = 0; this.ehx = 0;
  }
  setTape(c) {   // the cassette's own tone
    this.tapeA.lowpass(c.lp, c.q, this.sr); this.tapeB.bell(c.bump[0], c.bump[1], 0.9, this.sr);
    if (c.pres[1]) this.tapeC.bell(c.pres[0], c.pres[1], 0.7, this.sr); else this.tapeC = new Biquad();
    this.tapeHp = c.hp > 0; if (this.tapeHp) this.tapeH.highpass(c.hp, this.sr);
  }
  set(p) {
    this.p = p;
    const key = [p.low, p.mid, p.freq, p.high].join();
    if (key !== this.key) {
      this.key = key;
      // broad, gentle curves (as on an old console), ±18 dB
      this.lo.shelf(false, 150, (p.low - 0.5) * 36, 0.45, this.sr);                     // a wide low shelf, turning at 150 Hz
      this.mid.bell(200 * Math.pow(30, p.freq), (p.mid - 0.5) * 36, 0.55, this.sr);     // a broad bell, 200 Hz to 6 kHz
      this.hi.shelf(true, 5000, (p.high - 0.5) * 36, 0.45, this.sr);                    // a wide high shelf, from 5 kHz up
    }
    const th = p.pan * Math.PI / 2;
    this.panL = Math.cos(th) * Math.SQRT2; this.panR = Math.sin(th) * Math.SQRT2;
    this.gain = p.mute ? 0 : faderGain(p.fader);
    // the one knob: from a gentle 2:1 to a 20:1 squash, faster as it is turned, the level made up
    const a = p.comp;
    this.thr = -8 - 34 * a; this.ratio = 2 + 18 * a * a;
    this.att = 1 - Math.exp(-1 / ((0.006 - 0.005 * a) * this.sr)); this.rel = 1 - Math.exp(-1 / ((0.16 - 0.09 * a) * this.sr));
    this.makeup = a > 0.001 ? Math.pow(10, (-this.thr * (1 - 1 / this.ratio) * 0.68) / 20) : 1;
    // the echo: a tape echo, 60 to 900 ms, its repeats darker and softer each time
    this.echoTime = 0.06 * Math.pow(15, p.time) * this.sr;
    this.echoLevel = p.echo * p.echo * 1.1; this.echoFb = 0.2 + 0.35 * p.echo;
    this.tb = Math.tanh(0.18 * p.drive);
    this.dlpK = 1 - Math.exp(-2 * Math.PI * (20000 - 11000 * p.drive) / this.sr);   // darker as it is pushed
    this.lvK = 1 - Math.exp(-1 / (0.25 * this.sr));
  }
  process(x) {
    // the tape's own tone: the top rolled off from about 9 kHz (12 dB an octave), a little head bump at 90 Hz
    x = this.tapeC.process(this.tapeB.process(this.tapeA.process(x)));
    if (this.tapeHp) x = this.tapeH.process(x);
    if (this.p.phoneMic !== false) x = this.micTuck.process(x);   // (only on what the phone's own microphone recorded)
    {   // the hiss reduction
      this.nrLp += this.nrK * (x - this.nrLp);
      const hf = x - this.nrLp, a = Math.abs(hf);
      this.nrEnv += (a > this.nrEnv ? this.nrAtt : this.nrRel) * (a - this.nrEnv);
      this.nrFloor = this.nrEnv < this.nrFloor ? this.nrFloor + 0.01 * (this.nrEnv - this.nrFloor) : this.nrFloor * this.nrRise;
      const db = 20 * Math.log10(this.nrEnv + 1e-9), fl = Math.max(-72, 20 * Math.log10(this.nrFloor + 1e-9));
      const g = Math.min(1, Math.max(0.15, (db - fl - 3) / 14));   // at the hiss's level the highs come down 16 dB; 17 dB above it, all of them
      this.nrG += this.nrSm * (g - this.nrG);
      x = this.nrLp + hf * this.nrG;
    }
    x = this.hi.process(this.mid.process(this.lo.process(x)));
    // drive: the signal pushed up to 30 dB into a tape-like saturation (a little lopsided, so even harmonics too,
    // and darker as it is pushed), then brought back to the loudness it came in with: Drive changes the colour, not the level
    const d = this.p.drive;
    if (d > 0.001) {
      const k = Math.pow(10, 30 * d / 20), bias = 0.18 * d;
      let y = Math.tanh(k * x + bias) - this.tb;
      const hp = y - this.dcx + 0.9995 * this.dc; this.dcx = y; this.dc = hp; y = hp;   // (the bias's DC out)
      this.dlp += this.dlpK * (y - this.dlp); y = this.dlp;
      this.ein += this.lvK * (x * x - this.ein); this.eout += this.lvK * (y * y - this.eout);
      const want = Math.min(1, Math.sqrt((this.ein + 1e-10) / (this.eout + 1e-10)));
      this.lv += 0.0005 * (want - this.lv);
      x = y * this.lv;
    }
    // the compressor: peak detector, 5 ms attack, 140 ms release, gain made up
    if (this.p.comp > 0.001) {
      const lvl = Math.abs(x);
      this.env += (lvl - this.env) * (lvl > this.env ? this.att : this.rel);
      const db = 20 * Math.log10(this.env + 1e-9);
      const over = db - this.thr;
      const knee = 6;   // (a soft knee)
      const red = over <= -knee / 2 ? 0 : over >= knee / 2 ? over * (1 - 1 / this.ratio) : (1 - 1 / this.ratio) * (over + knee / 2) * (over + knee / 2) / (2 * knee);
      if (red > 0) x *= Math.pow(10, -red / 20);
      x *= this.makeup;
    }
    this.g += (this.gain - this.g) * 0.003;
    x *= this.g;
    const a = Math.abs(x); if (a > this.peak) this.peak = a;
    return x;
  }
  // the echo, fed from the channel's output; returns the repeats
  echo(x) {
    if (this.echoLevel < 1e-5 && this.eIdle) return 0;
    this.et += (this.echoTime - this.et) * 0.0004;   // (a time change glides, as on a tape echo)
    const n = this.eb.length;
    let rp = this.ew - this.et; while (rp < 0) rp += n;
    const i = Math.floor(rp), f = rp - i, out = this.eb[i % n] * (1 - f) + this.eb[(i + 1) % n] * f;
    // the loop: darker and thinner each pass, a little saturated
    this.elp += 0.35 * (out - this.elp);
    const hp = this.elp - this.ehx + 0.995 * this.ehp; this.ehx = this.elp; this.ehp = hp;
    this.eb[this.ew] = Math.tanh(x * this.echoLevel + hp * this.echoFb);
    this.ew = (this.ew + 1) % n;
    this.eIdle = this.echoLevel < 1e-5 && Math.abs(out) < 1e-6;
    return out;
  }
}

// the plate: Dattorro's plate reverb, a little darker, its low end cut (as Duality's EMT)
class Delay {
  constructor(n) { this.buf = new Float32Array(n + 4); this.n = n; this.w = 0; }
  push(x) { this.buf[this.w] = x; this.w = (this.w + 1) % this.buf.length; }
  tap(d) { let i = this.w - 1 - d; while (i < 0) i += this.buf.length; return this.buf[i]; }
  tapF(d) { const i = Math.floor(d), f = d - i; return this.tap(i) * (1 - f) + this.tap(i + 1) * f; }
}
class Plate {
  constructor(sr) {
    const s = sr / 29761, L = (n) => Math.max(1, Math.round(n * s));
    this.s = s;
    this.pre = new Delay(L(400));
    this.inAp = [L(142), L(107), L(379), L(277)].map((n) => new Delay(n));
    this.inK = [0.75, 0.75, 0.625, 0.625];
    this.apA = new Delay(L(672) + 40); this.dA1 = new Delay(L(4453)); this.apA2 = new Delay(L(1800)); this.dA2 = new Delay(L(3720));
    this.apB = new Delay(L(908) + 40); this.dB1 = new Delay(L(4217)); this.apB2 = new Delay(L(2656)); this.dB2 = new Delay(L(3163));
    this.n = { a: L(672), b: L(908), a2: L(1800), b2: L(2656), dA1: L(4453), dA2: L(3720), dB1: L(4217), dB2: L(3163) };
    this.t = (n) => L(n);
    this.bw = 0; this.dampA = 0; this.dampB = 0; this.hp = new Biquad(); this.hp.highpass(160, sr);
    this.decay = 0.62; this.damp = 0.6; this.phase = 0; this.sr = sr;
    this.lp = new Biquad(); this.lp.lowpass(5500, 0.6, sr); this.outL = 0; this.outR = 0;
  }
  allpass(d, n, k, x) { const v = d.tap(n - 1); const u = x + k * v; d.push(u); return v - k * u; }
  process(x) {
    x = this.lp.process(this.hp.process(x));
    this.pre.push(x); x = this.pre.tap(this.t(180));   // ~6 ms
    this.bw += 0.5 * (x - this.bw); x = this.bw;
    for (let i = 0; i < 4; ++i) x = this.allpass(this.inAp[i], this.inAp[i].n, this.inK[i], x);
    this.phase += 2 * Math.PI * 0.9 / this.sr; if (this.phase > 2 * Math.PI) this.phase -= 2 * Math.PI;
    const ex = 8 * this.s, mA = this.n.a + ex * (1 + Math.sin(this.phase)), mB = this.n.b + ex * (1 + Math.cos(this.phase));
    // left half of the tank
    let a = x + this.dB2.tap(this.n.dB2 - 1) * this.decay;
    { const v = this.apA.tapF(mA - 1); const u = a - 0.7 * v; this.apA.push(u); a = v + 0.7 * u; }
    this.dA1.push(a); a = this.dA1.tap(this.n.dA1 - 1);
    this.dampA += (1 - this.damp) * (a - this.dampA); a = this.dampA * this.decay;
    a = this.allpass(this.apA2, this.n.a2, 0.5, a); this.dA2.push(a);
    // right half
    let b = x + this.dA2.tap(this.n.dA2 - 1) * this.decay;
    { const v = this.apB.tapF(mB - 1); const u = b - 0.7 * v; this.apB.push(u); b = v + 0.7 * u; }
    this.dB1.push(b); b = this.dB1.tap(this.n.dB1 - 1);
    this.dampB += (1 - this.damp) * (b - this.dampB); b = this.dampB * this.decay;
    b = this.allpass(this.apB2, this.n.b2, 0.5, b); this.dB2.push(b);
    const t = this.t;
    const L = this.dB1.tap(t(266)) + this.dB1.tap(t(2974)) - this.apB2.tap(t(1913)) + this.dB2.tap(t(1996)) - this.dA1.tap(t(1990)) - this.apA2.tap(t(187)) - this.dA2.tap(t(1066));
    const R = this.dA1.tap(t(353)) + this.dA1.tap(t(3627)) - this.apA2.tap(t(1228)) + this.dA2.tap(t(2673)) - this.dB1.tap(t(2111)) - this.apB2.tap(t(335)) - this.dB2.tap(t(121));
    this.outL += 0.45 * (L - this.outL); this.outR += 0.45 * (R - this.outR);   // (the return softened too)
    return [this.outL * 0.7, this.outR * 0.7];
  }
}

const defaultTrack = () => ({ mute: 0, echo: 0, time: 0.4, gain: 0.5, drive: 0.15, comp: 0, high: 0.5, mid: 0.5, freq: 0.5, low: 0.5, reverb: 0.2, pan: 0.5, fader: 0.82 });
const defaultMaster = () => ({ plate: 0.5, pitch: 0.5, master: 0.82 });

// ------------------------------------------------------------------ the machine
class TapeMachine extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const o = (options && options.processorOptions) || {};
    this.sr = sampleRate;
    this.tracks = Array.from({ length: TRACKS }, () => new Track());
    this.ch = Array.from({ length: TRACKS }, () => new Channel(this.sr));
    this.params = Array.from({ length: TRACKS }, defaultTrack);
    this.master = defaultMaster();
    this.plate = new Plate(this.sr);
    this.pos = 0; this.playing = false; this.recording = false; this.wind = 0; this.windTo = -1;
    this.armed = -1; this.side = 'A'; this.bRegions = [];
    this.sampler = new Sampler(this.sr);
    this.latency = Math.round(0.03 * this.sr);
    this.recEnv = 0; this.take = null; this.undo = [];
    this.lastWp = 0; this.lastX = 0;
    this.wowPh = 0; this.flPh = 0; this.flNoise = 0;
    this.loopLen = 0; this.passes = 0; this.noises = true; this.wearLp = 0; this.gateEnv = 0; this.gateG = 1;
    this.gateFloor = 1e-4; this.gateRise = Math.pow(10, 2 / 20 / this.sr);
    this.lt = null;   // a loop's tape (see LoopTape)
    this.cassette = 0; this.cas = CASSETTES[0]; this.dropT = 0; this.dropLen = 0; this.dropDepth = 0; this.dropG = 1;
    this.speed = 0; this.lp = [0, 0]; this.windT = 0;
    this.inPeak = 0; this.mPeak = [0, 0];
    this.tick = 0; this.offline = !!o.offline;
    this.endAt = o.endAt || 0;
    this.only = o.only === undefined ? -1 : o.only;   // (printing one stem: only that track is played)
    for (let i = 0; i < TRACKS; ++i) this.ch[i].set(this.params[i]);
    if (o.song) this.load(o.song);
    if (o.play) { this.pos = 0; this.playing = true; }
    this.port.onmessage = (e) => this.onMessage(e.data);
  }

  load(song) {
    for (let i = 0; i < TRACKS; ++i) {
      this.tracks[i].load(song.tracks && song.tracks[i] ? song.tracks[i] : null);
      if (song.params && song.params[i]) this.params[i] = Object.assign(defaultTrack(), song.params[i]);
      this.ch[i].set(this.params[i]);
    }
    this.master = Object.assign(defaultMaster(), song.master || {});
    this.side = song.side || 'A'; this.bRegions = song.bRegions || [];
    this.setCassette(song.cassette || 0);
    if (song.noises !== undefined) this.noises = !!song.noises;
    this.pos = 0; this.playing = false; this.recording = false; this.wind = 0; this.undo = []; this.take = null;
  }

  setCassette(i) {
    if (this.recording) this.endTake();
    this.cassette = i | 0; this.cas = cassetteOf(i);
    for (const c of this.ch) c.setTape(this.cas);
    this.loopLen = this.cas.loop ? Math.round(this.cas.loop * this.sr) : 0;
    if (this.loopLen) { this.pos = ((this.pos % this.loopLen) + this.loopLen) % this.loopLen; this.passes = 0; }
    this.lt = this.loopLen ? new LoopTape(this.sr, this.loopLen, this.cas.frag || 0) : null;   // (a fresh loop: a tape of its own)
  }
  // round once more: the splice goes past the head; while recording, each pass is its own take (undo takes back one)
  wrapped() {
    ++this.passes;
    if (this.lt) this.lt.wrapped();
    if (this.recording) { this.endTake(); this.startTake(); }
  }

  songLength() { if (this.loopLen) return this.loopLen; let n = 0; for (const t of this.tracks) n = Math.max(n, t.len); return n; }

  onMessage(m) {
    switch (m.type) {
      case 'load': this.load(m.song); break;
      case 'param':
        if (m.track >= 0) { this.params[m.track][m.name] = m.value; this.ch[m.track].set(this.params[m.track]); }
        else this.master[m.name] = m.value;
        break;
      case 'arm': this.armed = m.track; if (this.recording && this.armed < 0) this.endTake(); break;
      case 'latency': this.latency = Math.max(0, Math.round(m.seconds * this.sr)); break;
      case 'play':
        if (this.recording) this.endTake();      // PLAY while recording: punch out
        this.wind = 0; this.windTo = -1; this.playing = true; break;
      case 'stop': if (this.recording) this.endTake(); this.playing = false; this.wind = 0; this.windTo = -1; break;
      case 'rec':
        if (this.armed < 0) break;
        this.wind = 0; this.windTo = -1;
        if (!this.recording) { this.playing = true; this.startTake(); }   // punch in (or record from a stop)
        break;
      case 'rew': if (this.recording) this.endTake(); this.playing = false; this.wind = -1; this.windTo = -1; break;
      case 'ffw': if (this.recording) this.endTake(); this.playing = false; this.wind = 1; this.windTo = -1; break;
      case 'windstop': this.wind = 0; this.windTo = -1; if (m.play) this.playing = true; break;   // (REW or FWD let go)
      case 'rtz': if (this.recording) this.endTake(); this.playing = false; this.wind = -1; this.windTo = 0; break;
      case 'flip': this.flip(); break;
      case 'cassette': this.setCassette(m.index); break;
      case 'noises': this.noises = !!m.on; break;
      case 'locate': {   // (the tape put back where it was, after the machine was built again)
        let q = Math.max(0, Math.round(m.pos * this.sr)); if (this.loopLen) q %= this.loopLen;
        this.pos = q; this.lastWp = q; break;
      }
      // the sampler
      case 'sampler': this.sampler.set(m); if (m.on === false) this.sampler.allOff(); break;
      case 'note-on': this.sampler.noteOn(m.note); break;
      case 'note-off': this.sampler.noteOff(m.note); break;
      case 'sample-buf': this.sampler.buf = m.data; this.sampler.bufSr = m.sr || this.sr; this.sampler.voices = []; break;
      case 'sample-rec':
        if (m.on) this.sampler.cap = { data: new Float32Array(8 * this.sr), n: 0 };
        else if (this.sampler.cap) {   // (the sound taken: its silence before trimmed, its level brought up, and sent to the app)
          const c = this.sampler.cap; this.sampler.cap = null;
          let a = 0; for (let i = 0; i < c.n; ++i) a = Math.max(a, Math.abs(c.data[i]));
          let s0 = 0; while (s0 < c.n && Math.abs(c.data[s0]) < a * 0.05) ++s0;
          s0 = Math.max(0, s0 - Math.floor(0.005 * this.sr));
          const g = a > 1e-4 ? 0.7 / a : 1, data = new Float32Array(Math.max(0, c.n - s0));
          for (let i = 0; i < data.length; ++i) data[i] = c.data[s0 + i] * g;
          this.sampler.buf = data; this.sampler.bufSr = this.sr; this.sampler.voices = [];
          this.port.postMessage({ type: 'sampled', data, sr: this.sr });
        }
        break;
      case 'undo': this.doUndo(); break;
      case 'dump': {
        const tracks = m.tracks.map((i) => this.tracks[i].dump());
        this.port.postMessage({ type: 'dump', id: m.id, tracks: tracks, which: m.tracks, side: this.side, bRegions: this.bRegions }, tracks.map((t) => t.buffer));
        break;
      }
    }
  }

  // ---- takes and undo
  startTake() {
    this.recording = true;
    const t = this.armed;
    this.take = { type: 'take', track: t, saved: new Map(), prevLen: this.tracks[t].len, start: -1, end: -1 };
  }
  endTake() {
    this.recording = false;
    const tk = this.take; this.take = null;
    if (!tk || tk.start < 0) return;
    if (this.side === 'B') { tk.bRegion = { track: tk.track, start: tk.start, end: tk.end + 1 }; this.bRegions.push(tk.bRegion); }
    this.undo.push(tk); if (this.undo.length > 12) this.undo.shift();
    this.port.postMessage({ type: 'changed', tracks: [tk.track] });
  }
  writeSample(t, idx, v) {
    const tr = this.tracks[t], ci = idx >> 16;
    if (this.take && !this.take.saved.has(ci)) { const c = tr.chunks[ci]; this.take.saved.set(ci, c ? c.slice() : null); }
    tr.set(idx, v);
    if (this.take) { if (this.take.start < 0 || idx < this.take.start) this.take.start = idx; if (idx > this.take.end) this.take.end = idx; }
  }
  doUndo() {
    if (this.recording) this.endTake();
    const e = this.undo.pop();
    if (!e) return;
    if (e.type === 'take') {
      const tr = this.tracks[e.track];
      for (const [ci, c] of e.saved) { if (c) tr.chunks[ci] = c; else delete tr.chunks[ci]; }
      tr.len = e.prevLen;
      if (e.bRegion) this.bRegions = this.bRegions.filter((r) => r !== e.bRegion);
      this.port.postMessage({ type: 'changed', tracks: [e.track] });
    } else if (e.type === 'flip') {
      if (e.to === 'A') {   // back to B: what was reversed plays forwards again
        for (const r of e.regions) this.tracks[r.track].reverse(r.start, r.end);
        this.bRegions = e.regions; this.side = 'B';
        this.port.postMessage({ type: 'changed', tracks: [...new Set(e.regions.map((r) => r.track))] });
      } else this.side = 'A';
    }
  }
  // the flip: on B everything plays forwards as before; what you record on B is reversed when you turn back to A
  flip() {
    if (this.recording) this.endTake();
    if (this.side === 'A') { this.side = 'B'; this.undo.push({ type: 'flip', to: 'B' }); return; }
    // merge each track's B regions, then reverse each
    const merged = [];
    for (let t = 0; t < TRACKS; ++t) {
      const rs = this.bRegions.filter((r) => r.track === t).sort((x, y) => x.start - y.start);
      for (const r of rs) {
        const last = merged.length && merged[merged.length - 1].track === t ? merged[merged.length - 1] : null;
        if (last && r.start <= last.end) last.end = Math.max(last.end, r.end); else merged.push({ track: t, start: r.start, end: r.end });
      }
    }
    for (const r of merged) this.tracks[r.track].reverse(r.start, r.end);
    this.undo.push({ type: 'flip', to: 'A', regions: merged });
    this.bRegions = []; this.side = 'A';
    if (merged.length) this.port.postMessage({ type: 'changed', tracks: [...new Set(merged.map((r) => r.track))] });
  }

  process(inputs, outputs) {
    const out = outputs[0], L = out[0], R = out[1] || out[0];
    const inp = inputs[0] && inputs[0][0];
    const n = L.length, sr = this.sr, maxPos = MAX_SECONDS * sr;
    const rate = speedOf(this.master.pitch);
    const plateRet = this.master.plate * this.master.plate * 1.4;
    const mGain = faderGain(this.master.master);
    const inGain = (t) => Math.pow(10, (-12 + 48 * this.params[t].gain) / 20);   // -12 to +36 dB; 12 o'clock +12 dB, a good level for the phone's own microphone
    const armed = this.armed, ig = armed >= 0 ? inGain(armed) : 1;
    const sends = this.params.map((p) => p.reverb * p.reverb);   // (post-fader: the channel's output already has its fader)
    for (let i = 0; i < n; ++i) {
      // the transport: winding (16x, silent), playing (varispeed, with wow and flutter), or stopped
      let target = 0;
      if (this.wind !== 0) {   // winding: starts at 3x, so a short press finds a spot, and gathers speed to 20x as it is held
        this.windT += 1 / sr;
        target = this.wind * Math.min(20, 3 + 9 * this.windT);
      } else this.windT = 0;
      if (this.wind === 0 && this.playing) {
        this.wowPh += 2 * Math.PI * 0.55 / sr; this.flPh += 2 * Math.PI * 6.3 / sr;
        if (this.wowPh > 6.2832) this.wowPh -= 6.2832; if (this.flPh > 6.2832) this.flPh -= 6.2832;
        this.flNoise += 0.0005 * ((Math.random() - 0.5) - this.flNoise);
        const cs = this.cas;
        if (this.lt) target = rate * this.lt.step(this.pos, this.noises);   // a loop: its own tape, going round
        else target = rate * (1 + cs.wow * 0.0011 * Math.sin(this.wowPh) + cs.fl * (0.00035 * Math.sin(this.flPh) + 0.002 * this.flNoise));
        // a worn tape drops out now and then: the level dips for a moment where the oxide has gone thin
        if (this.dropT > 0) {
          this.dropT -= 1;
          this.dropG = 1 - this.dropDepth * Math.sin(Math.PI * (1 - this.dropT / this.dropLen));
        } else {
          this.dropG = 1;
          if (cs.drop > 0 && Math.random() < cs.drop * 0.25 / sr) {
            this.dropLen = this.dropT = Math.round((0.04 + 0.18 * Math.random()) * sr); this.dropDepth = 0.3 + 0.45 * Math.random();
          }
        }
      }
      // the capstan takes a moment to come up to speed and to stop
      this.speed += (target - this.speed) * (this.wind !== 0 ? 0.0015 : 0.004);
      if (!this.playing && this.wind === 0 && Math.abs(this.speed) < 1e-4) this.speed = 0;

      let l = 0, r = 0, send = 0;
      const smp = this.sampler.on ? this.sampler.render() : 0, st = this.sampler.track;
      const audible = this.wind === 0 && this.speed > 0.01;
      const lt = audible ? this.lt : null;
      if (lt) lt.grainStep();
      if (audible) {
        for (let t = 0; t < TRACKS; ++t) {
          if (this.only >= 0 && t !== this.only) continue;
          let x = this.tracks[t].read(this.pos) * this.dropG;
          if (lt) x = lt.play(t, x);
          if (t === armed && this.recEnv > 0) x *= 1 - this.recEnv;   // the track being recorded is not played back
          if (t === st) x += smp;   // (the sampler is heard through its track's channel)
          const y0 = this.ch[t].process(x), y = y0 + this.ch[t].echo(y0);
          l += y * this.ch[t].panL; r += y * this.ch[t].panR; send += y * sends[t];
        }
      } else for (let t = 0; t < TRACKS; ++t) {
        const y0 = this.ch[t].process(t === st ? smp : 0), y = y0 + this.ch[t].echo(y0);
        l += y * this.ch[t].panL; r += y * this.ch[t].panR; send += y * sends[t];
      }
      let mech = 0;
      if (lt && this.noises) { const [nl, nr] = lt.noises(this.speed); l += nl; r += nr; mech = lt.printed; }
      // the plate on the master
      const [pl, pr] = this.plate.process(send);
      l += pl * plateRet; r += pr * plateRet;
      // master: a gentle tape saturation, then the master fader
      const sat = this.cas.sat;
      l = Math.tanh(l * sat) / sat * mGain; r = Math.tanh(r * sat) / sat * mGain;
      L[i] = l; if (R !== L) R[i] = r;
      const al = Math.abs(l), ar = Math.abs(r);
      if (al > this.mPeak[0]) this.mPeak[0] = al; if (ar > this.mPeak[1]) this.mPeak[1] = ar;

      // recording: the input to tape, through the gain only, the phone's delay taken out
      if (inp && this.sampler.cap) this.sampler.capture(inp[i]);
      const fromSampler = this.sampler.on && armed >= 0, lat = fromSampler ? 0 : this.latency;
      const x = fromSampler ? smp : inp ? inp[i] * ig : 0;
      if (armed >= 0) { const a = Math.abs(x); if (a > this.inPeak) this.inPeak = a; }
      const recTarget = this.recording && audible ? 1 : 0;
      if (recTarget > 0 && this.recEnv === 0) { this.lastWp = this.pos - lat * this.speed - this.speed; this.lastX = 0; }
      this.recEnv += (recTarget - this.recEnv) * 0.012; if (recTarget === 0 && this.recEnv < 0.001) this.recEnv = 0;
      if (this.recEnv > 0 && armed >= 0) {
        // nothing is printed but the gain: the signal goes to tape clean, with only a soft knee above -1 dBFS so it never clips
        const xm = x + mech * 0.6;   // (a loop's mechanics find their way onto the tape now and then)
        const ax = Math.abs(xm), xs = ax <= 0.89 ? xm : Math.sign(xm) * (0.89 + 0.11 * Math.tanh((ax - 0.89) / 0.11));
        const wp = this.pos - lat * this.speed, LL = this.loopLen;
        if (LL) {   // the loop's gentle gate: it learns the hiss's level; near it, the input falls away (3:1, at most 20 dB)
          const a = Math.abs(xs); this.gateEnv += (a > this.gateEnv ? 0.02 : 0.0002) * (a - this.gateEnv);
          this.gateFloor = this.gateEnv < this.gateFloor ? this.gateFloor + 0.01 * (this.gateEnv - this.gateFloor) : this.gateFloor * this.gateRise;
          const db = 20 * Math.log10(this.gateEnv + 1e-9), th = Math.max(-66, 20 * Math.log10(this.gateFloor + 1e-9)) + 8;
          const gt = db >= th ? 1 : Math.max(Math.pow(10, -20 / 20), Math.pow(10, 2 * (db - th) / 20));
          this.gateG += 0.002 * (gt - this.gateG);
        }
        const from = Math.floor(this.lastWp) + 1, to = Math.floor(wp);
        for (let idx = Math.max(0, from); idx <= to; ++idx) {
          const f = (idx - this.lastWp) / Math.max(1e-6, wp - this.lastWp);
          let v = this.lastX + (xs - this.lastX) * f;
          if (LL) {   // a loop: sound on sound, what was there worn a little
            if (!fromSampler) v *= this.gateG;   // (and the quiet between phrases, which is only hiss, turned down: else it piles up pass after pass; the sampler is clean)
            const at = ((idx % LL) + LL) % LL;
            const old = this.tracks[armed].get(at) / 32768;
            this.wearLp += (this.lt ? this.lt.wearK() : LOOP_WEAR) * (old - this.wearLp);   // (dulled more where the oxide is thin: faults gather at their spots, pass on pass)
            const sum = this.wearLp * LOOP_KEEP + v, as = Math.abs(sum);
            const ov = as <= 0.89 ? sum : Math.sign(sum) * (0.89 + 0.11 * Math.tanh((as - 0.89) / 0.11));
            const w = old * (1 - this.recEnv) + ov * this.recEnv;
            this.writeSample(armed, at, Math.max(-32767, Math.min(32767, Math.round(w * 32767))));
            continue;
          }
          const old = this.tracks[armed].get(idx) / 32768;
          const w = old * (1 - this.recEnv) + v * this.recEnv;
          this.writeSample(armed, idx, Math.max(-32767, Math.min(32767, Math.round(w * 32767))));
        }
        if (wp > this.lastWp) { this.lastWp = wp; this.lastX = xs; }
      }

      this.pos += this.speed;
      if (this.windTo >= 0 && this.pos <= this.windTo) { this.pos = this.windTo; this.wind = 0; this.speed = 0; this.windTo = -1; }
      else if (this.loopLen) {   // a loop goes round and round, both ways
        if (this.pos >= this.loopLen) { this.pos -= this.loopLen; this.lastWp -= this.loopLen; if (this.wind === 0) this.wrapped(); }
        else if (this.pos < 0) { this.pos += this.loopLen; this.lastWp += this.loopLen; }
      } else {
        if (this.pos < 0) { this.pos = 0; this.wind = 0; this.speed = 0; this.windTo = -1; }
        if (this.wind > 0 && this.pos > Math.max(this.songLength(), sr)) { this.wind = 0; }
      }
      if (this.pos > maxPos) { this.pos = maxPos; if (this.recording) this.endTake(); this.playing = false; this.wind = 0; }
    }
    if (this.offline) return true;
    if (++this.tick % 6 === 0) {   // ~30 times a second
      this.port.postMessage({
        // (the sampler's voices, for the playheads over the waveform: where, which way and how fast (share of the
        // sound per second), and how loud)
        smpV: this.sampler.on && this.sampler.buf ? this.sampler.voices.map((v) => [v.pos / this.sampler.buf.length, (v.d || 1) * (v.rate || 0) * sr / this.sampler.buf.length, v.env]) : null,
        type: 'state', pos: this.pos / sr, playing: this.playing, recording: this.recording, wind: this.wind,
        side: this.side, undo: this.undo.length, length: this.songLength() / sr, loop: this.loopLen / sr, passes: this.passes,
        inPeak: this.inPeak, smp: this.sampler.on && !!this.sampler.buf, peaks: this.ch.map((c) => c.peak), master: this.mPeak.slice(), speed: this.speed,
      });
      this.inPeak = 0; this.mPeak = [0, 0]; for (const c of this.ch) c.peak = 0;
    }
    return true;
  }
}

registerProcessor('tape-machine', TapeMachine);
