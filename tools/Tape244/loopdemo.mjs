// Renders a loop cassette doing sound-on-sound: four passes layered (a pad, plucks, a high line, a low drone),
// then three passes played back. Writes a WAV and prints how the speed moved.
//   node loopdemo.mjs <tape-worklet.js> <cassette 11|12|13> <out.wav> [seed]
import fs from 'fs';
const [, , worklet, casArg, outPath, seedArg] = process.argv;
let seed = +(seedArg || 1);
Math.random = () => { seed = (seed * 16807) % 2147483647; return (seed - 1) / 2147483646; };   // (the same take each time)
const sr = 48000; let Proc;
globalThis.sampleRate = sr;
globalThis.AudioWorkletProcessor = class { constructor() { this.port = { postMessage() {}, onmessage: null }; } };
globalThis.registerProcessor = (n, c) => { Proc = c; };
eval(fs.readFileSync(worklet, 'utf8'));
const m = new Proc({ processorOptions: {} });
const send = (msg) => m.port.onmessage({ data: msg });
const out = []; const speeds = [];
function run(sec, inputFn) {
  const block = 128, n = Math.round(sec * sr / block);
  for (let b = 0; b < n; ++b) {
    const inp = new Float32Array(block), L = new Float32Array(block), R = new Float32Array(block);
    if (inputFn) for (let i = 0; i < block; ++i) inp[i] = inputFn();
    m.process([[inp]], [[L, R]]);
    for (let i = 0; i < block; ++i) out.push(L[i]);
    speeds.push(m.speed);
  }
}
send({ type: 'cassette', index: +casArg }); send({ type: 'latency', seconds: 0 });
for (let k = 0; k < 4; ++k) { send({ type: 'param', track: k, name: 'reverb', value: 0.35 }); send({ type: 'param', track: k, name: 'gain', value: 0.25 }); }
send({ type: 'param', track: -1, name: 'plate', value: 0.45 });
const L = m.loopLen / sr;
let t = 0;
const env = (x, a, d) => x < 0 ? 0 : Math.min(1, x / a) * Math.exp(-x / d);
const mtof = (n) => 440 * Math.pow(2, (n - 69) / 12);
const layers = [
  (tt) => { const p = tt % L; let s = 0; for (const n of [57, 60, 64, 67]) s += Math.sin(2 * Math.PI * mtof(n) * tt) * 0.06; return s * Math.min(1, p / 1.5) * Math.min(1, (L - p) / 1.5); },
  (tt) => { const p = tt % L, step = L / 8; let s = 0; for (let k = 0; k < 8; ++k) { const x = p - k * step; s += Math.sin(2 * Math.PI * mtof([69, 72, 76, 74, 72, 67, 69, 64][k]) * tt) * 0.25 * env(x, 0.004, 0.5); } return s; },
  (tt) => { const p = tt % L; return 0.08 * Math.sin(2 * Math.PI * mtof(81 + (Math.floor(p / (L / 4)) % 2) * 3) * tt) * (0.5 + 0.5 * Math.sin(2 * Math.PI * p / L)); },
  (tt) => 0.1 * Math.sin(2 * Math.PI * mtof(45) * tt) * (0.7 + 0.3 * Math.sin(2 * Math.PI * 0.2 * tt)),
];
send({ type: 'arm', track: 0 });
send({ type: 'rec' });
let layer = 0;
run(L * 4, () => { t += 1 / sr; layer = Math.min(3, Math.floor(t / L)); let s = 0; s = layers[layer](t); return s; });
send({ type: 'stop' }); send({ type: 'arm', track: -1 }); run(0.3); out.length = 0; speeds.length = 0;
send({ type: 'rtz' }); run(0.1); send({ type: 'play' }); run(Math.max(24, L * 2));
// speed: how far from running freely, and how often it dipped
const base = speedOf(0.5); let dev = 0, dips1 = 0, dips5 = 0, maxDip = 0, inDip1 = false, inDip5 = false;
const sp = speeds.slice(Math.round(0.5 * sr / 128));
for (const s of sp) { const d = 1 - s / base; dev += d * d; maxDip = Math.max(maxDip, d); if (d > 0.01 && !inDip1) ++dips1; inDip1 = d > 0.01; if (d > 0.05 && !inDip5) ++dips5; inDip5 = d > 0.05; }
console.log(`speed: rms ${(Math.sqrt(dev / sp.length) * 100).toFixed(3)}%  deepest ${(maxDip * 100).toFixed(1)}%  dips>1% ${dips1}  dips>5% ${dips5}  over ${(sp.length * 128 / sr).toFixed(0)} s`);
// a 16-bit WAV
const n = out.length, buf = Buffer.alloc(44 + n * 2);
buf.write('RIFF', 0); buf.writeUInt32LE(36 + n * 2, 4); buf.write('WAVEfmt ', 8); buf.writeUInt32LE(16, 16); buf.writeUInt16LE(1, 20); buf.writeUInt16LE(1, 22);
buf.writeUInt32LE(sr, 24); buf.writeUInt32LE(sr * 2, 28); buf.writeUInt16LE(2, 32); buf.writeUInt16LE(16, 34); buf.write('data', 36); buf.writeUInt32LE(n * 2, 40);
for (let i = 0; i < n; ++i) buf.writeInt16LE(Math.max(-32767, Math.min(32767, Math.round(out[i] * 32767))), 44 + i * 2);
fs.writeFileSync(outPath, buf);
