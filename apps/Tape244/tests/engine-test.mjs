// Runs the tape machine outside the browser: playback, a recorded take lined up, punch in, undo, side B.
import fs from 'fs';
const sr = 48000;
let Proc;
globalThis.sampleRate = sr;
globalThis.AudioWorkletProcessor = class { constructor() { this.port = { posted: [], postMessage(m) { this.posted.push(m); }, onmessage: null }; } };
globalThis.registerProcessor = (n, c) => { Proc = c; };
eval(fs.readFileSync(process.argv[2], 'utf8'));
const m = new Proc({ processorOptions: {} });
const send = (msg) => m.port.onmessage({ data: msg });
const block = 128;
function run(seconds, inputFn) {
  const outL = [], outR = [];
  const n = Math.round(seconds * sr / block);
  for (let b = 0; b < n; ++b) {
    const inp = new Float32Array(block);
    if (inputFn) for (let i = 0; i < block; ++i) inp[i] = inputFn();
    const L = new Float32Array(block), R = new Float32Array(block);
    m.process([[inp]], [[L, R]]);
    outL.push(...L); outR.push(...R);
  }
  return [Float32Array.from(outL), Float32Array.from(outR)];
}
const rms = (a, s = 0, e = a.length) => { let t = 0; for (let i = s; i < e; ++i) t += a[i] * a[i]; return Math.sqrt(t / Math.max(1, e - s)); };
let ok = true;
const check = (name, cond, info) => { console.log((cond ? 'ok   ' : 'FAIL ') + name + (info !== undefined ? '  ' + info : '')); ok = ok && cond; };

// 1) a click track recorded on track 1, "played" by someone who hears the tape 30 ms late (the phone's delay)
send({ type: 'latency', seconds: 0.03 });
send({ type: 'arm', track: 0 });
send({ type: 'param', track: -1, name: 'pitch', value: 0.5 });
send({ type: 'rec' });
// the performer claps at tape times 1.0 s and 2.0 s; the mic hears it 30 ms later
let t = 0;
const claps = [1.0, 2.0];
run(3.2, () => { const tt = t++ / sr; for (const c of claps) { const d = tt - (c + 0.03); if (d >= 0 && d < 0.004) return 0.5; } return 0; });
send({ type: 'stop' }); run(0.3);
const tr0 = m.tracks[0];
const find = (from) => { for (let i = from; i < tr0.len; ++i) if (Math.abs(tr0.get(i)) > 3000) return i; return -1; };
const c1 = find(Math.round(0.5 * sr)), c2 = find(Math.round(1.5 * sr));
// the tape starts from rest (the capstan's ramp), so tape time lags wall time a little: compare the two claps' spacing
check('take recorded', c1 > 0 && c2 > 0, `${(c1 / sr).toFixed(4)} s, ${(c2 / sr).toFixed(4)} s`);
check('claps one second apart on tape (wow and flutter aside)', Math.abs((c2 - c1) / sr - 1.0) < 0.004, ((c2 - c1) / sr).toFixed(4));
check('an undo step was made', m.undo.length === 1);

// 2) playback: a 440 Hz tone on track 2, played at 0 dB, comes out at about its level
const tone = new Int16Array(sr * 2); for (let i = 0; i < tone.length; ++i) tone[i] = Math.round(Math.sin(2 * Math.PI * 440 * i / sr) * 0.25 * 32767);
m.tracks[1].load(tone);
send({ type: 'arm', track: -1 });
send({ type: 'rtz' }); run(1.0);
check('RTZ back at zero', m.pos === 0, m.pos);
for (let k = 0; k < 4; ++k) send({ type: 'param', track: k, name: 'reverb', value: 0 });
send({ type: 'play' });
const [pl, pr] = run(1.5);
const lvl = 20 * Math.log10(rms(pl, sr * 0.5, sr * 1.4) / (0.25 / Math.SQRT2));
check('playback level near unity (centre pan, 0 dB fader)', Math.abs(lvl) < 1.5, lvl.toFixed(2) + ' dB');
send({ type: 'stop' }); run(0.3);

// 3) undo the take: track 1 is empty again
send({ type: 'undo' });
check('undo empties the take', find(0) === -1 && m.tracks[0].len === 0);

// 4) side B: record a rising ramp on B, flip back to A, it plays reversed; undo the flip restores it
send({ type: 'rtz' }); run(0.5);
send({ type: 'flip' }); check('side B', m.side === 'B');
send({ type: 'latency', seconds: 0 });
send({ type: 'arm', track: 2 });
send({ type: 'rec' });
let k = 0; run(1.0, () => { k++; return (k % 4800) / 4800 * 0.5; });   // a saw rising every 0.1 s
send({ type: 'stop' }); run(0.3);
const tr2 = m.tracks[2];
const reg = m.bRegions[0];
check('the B take is logged', !!reg, reg && `${reg.start}..${reg.end}`);
const mid = Math.round((reg.start + reg.end) / 2);
const before = [tr2.get(mid), tr2.get(mid + 100)];
check('recorded forwards on B (rising)', before[1] > before[0], before.join(' -> '));
send({ type: 'flip' });
const after = [tr2.get(reg.start + reg.end - 1 - mid), tr2.get(reg.start + reg.end - 1 - (mid + 100))];
check('back on A it is reversed', m.side === 'A' && after[0] === before[0] && after[1] === before[1]);
send({ type: 'undo' });
check('undoing the flip puts B back as it was', m.side === 'B' && tr2.get(mid) === before[0] && tr2.get(mid + 100) === before[1]);
// time per second of audio
const t0 = performance.now(); send({ type: 'play' }); run(5); const ms = performance.now() - t0;
check('runs faster than real time', ms < 5000, (ms / 5).toFixed(1) + ' ms per second of audio');
console.log(ok ? 'ALL OK' : 'SOME FAILED');
process.exit(ok ? 0 : 1);
