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
// the loop cassettes: LOOP 4 goes round; recording lays layers on, the old one worn a little; undo takes back one pass
send({ type: 'stop' }); run(0.2);
for (let k = 0; k < 4; ++k) m.tracks[k].load(null);
m.undo = [];
send({ type: 'cassette', index: 11 }); send({ type: 'noises', on: false });
send({ type: 'param', track: -1, name: 'pitch', value: 0.5 });
send({ type: 'rtz' }); run(0.5);
check('LOOP 4: the loop is four seconds', m.loopLen === 4 * sr);
send({ type: 'arm', track: 2 }); send({ type: 'param', track: 2, name: 'gain', value: 0.25 });   // (0 dB in)
let ph = 0;
send({ type: 'rec' });
run(4.6, () => { ph += 2 * Math.PI * 220 / sr; return 0.3 * Math.sin(ph); });   // a pass and a bit of a 220 Hz tone
check('round and round: back near the start after 4.6 s', m.pos / sr < 1.0 && m.passes === 1, (m.pos / sr).toFixed(2) + ' s, ' + m.passes + ' pass');
run(4.0, () => 0);                                                                // a pass of silence over it
send({ type: 'stop' }); run(0.3);
const trk = m.tracks[2], seg = (a, b) => { let t = 0; for (let i = a; i < b; ++i) t += (trk.get(i) / 32768) ** 2; return Math.sqrt(t / (b - a)); };
const after2 = seg(2 * sr, 3 * sr);
check('the first layer is still there after a pass over it, worn a little', after2 > 0.15 && after2 < 0.3 / Math.SQRT2, after2.toFixed(3) + ' rms (as recorded ' + (0.3 / Math.SQRT2).toFixed(3) + ')');
check('each pass is its own undo step', m.undo.length >= 2, m.undo.length);
send({ type: 'undo' });   // (the last, short pass: the 0.6 s after the second time round)
const midU = seg(2 * sr, 3 * sr);
send({ type: 'undo' });   // the pass of silence over the first layer
const back = seg(2 * sr, 3 * sr);
check('undo takes back one pass at a time', Math.abs(midU - after2) < 0.002 && back > after2 + 0.005, `${midU.toFixed(3)} after one, ${back.toFixed(3)} after two`);
check('the counter tells the loop', m.songLength() === 4 * sr);
// at the slowest speed the loop still plays (a crawl)
send({ type: 'param', track: -1, name: 'pitch', value: 0 }); send({ type: 'arm', track: -1 }); send({ type: 'play' });
run(1.5); const p0 = m.pos; run(1.0);
check('slowest speed: about 4%', Math.abs((m.pos - p0) / sr - 0.04) < 0.01, ((m.pos - p0) / sr).toFixed(3));
send({ type: 'stop' }); send({ type: 'param', track: -1, name: 'pitch', value: 0.5 }); send({ type: 'cassette', index: 0 }); run(0.3);
check('back on an ordinary cassette: no loop', m.loopLen === 0);

// a loop's faults: many and small, never a big gesture. Its speed moves (wow, flutter, small catches), but gently;
// with TAPE NOISES off it only floats
for (const [cas, noisy] of [[11, true], [11, false], [13, true]]) {
  send({ type: 'stop' }); run(0.1); send({ type: 'cassette', index: cas }); send({ type: 'noises', on: noisy }); send({ type: 'play' }); run(0.5);
  let dev = 0, deepest = 0, n = 0; const base = speedOf(0.5);
  for (let k = 0; k < 40 * sr / 128; ++k) { run(128 / sr); const d = 1 - m.speed / base; dev += d * d; ++n; deepest = Math.max(deepest, d); }
  const rmsDev = Math.sqrt(dev / n);
  check(`LOOP ${({ 11: 4, 12: 10, 13: 30 })[cas]}${noisy ? '' : ', noises off'}: the speed moves, gently`, rmsDev > 0.0004 && rmsDev < 0.008 && deepest < (noisy ? 0.06 : 0.012), `rms ${(rmsDev * 100).toFixed(2)}%, deepest ${(deepest * 100).toFixed(1)}%`);
}
send({ type: 'stop' }); run(0.1); send({ type: 'noises', on: true }); send({ type: 'cassette', index: 0 }); m.pos = 0; m.lastWp = 0; run(0.1);
// the sampler: a sound taken from the input; a key plays it at its pitch; played onto a track, on time
send({ type: 'stop' }); run(0.2);
for (let k = 0; k < 4; ++k) m.tracks[k].load(null);
m.undo = [];
send({ type: 'cassette', index: 0 }); send({ type: 'param', track: -1, name: 'pitch', value: 0.5 });
for (let k = 0; k < 4; ++k) { send({ type: 'param', track: k, name: 'reverb', value: 0 }); send({ type: 'param', track: k, name: 'echo', value: 0 }); }
let sph = 0;
send({ type: 'sample-rec', on: true });
run(1.0, () => { sph += 2 * Math.PI * 220 / sr; return 0.2 * Math.sin(sph); });   // an A3 into the input
let sampled = null; const post0 = m.port.postMessage; m.port.postMessage = (msg) => { if (msg.type === 'sampled') sampled = msg; };
send({ type: 'sample-rec', on: false }); m.port.postMessage = post0;
check('SAMPLE takes the input in, its level brought up', sampled && sampled.data.length > 0.9 * sr && Math.max(...sampled.data.slice(1000, 5000)) > 0.6, sampled && sampled.data.length);
send({ type: 'sampler', on: true, track: 1, root: 57, start: 0, end: 1, loop: true, attack: 0, release: 0.2, tune: 0.5 });
send({ type: 'note-on', note: 69 });   // A4: an octave up
const heard = run(0.5)[0];
let zc = 0; for (let i = sr * 0.1 + 1; i < sr * 0.5; ++i) if ((heard[i - 1] < 0) !== (heard[i] < 0)) ++zc;
const f0 = zc / 2 / 0.4;
check('a key an octave above the root plays it an octave up', Math.abs(f0 - 440) < 8, f0.toFixed(1) + ' Hz');
run(1.2);
check('LOOP holds the note past the sound\'s end', Math.max(...run(0.2)[0].map(Math.abs)) > 0.05);
send({ type: 'note-off', note: 69 }); run(1.0);
check('let go, it fades away', Math.max(...run(0.2)[0].map(Math.abs)) < 0.01);
// played onto track 2 while the tape runs: it lands where it was played (no delay taken out)
send({ type: 'latency', seconds: 0.08 });
send({ type: 'rtz' }); run(0.3); send({ type: 'arm', track: 1 });
send({ type: 'rec' }); run(0.5); send({ type: 'note-on', note: 57 }); const at = m.pos; run(0.3); send({ type: 'note-off', note: 57 }); run(0.4); send({ type: 'stop' }); run(0.3);
let first = -1; for (let i = 0; i < 2 * sr; ++i) if (Math.abs(m.tracks[1].get(i)) > 300) { first = i; break; }
check('the sampler goes to tape on time', first >= 0 && Math.abs(first - at) < 0.006 * sr, ((first - at) / sr * 1000).toFixed(1) + ' ms');
send({ type: 'sampler', on: false }); send({ type: 'arm', track: -1 }); send({ type: 'latency', seconds: 0 });
// the direction: FWD plays the trimmed sound from the start marker, REV from the end marker backwards, ALT back and forth
{
  const S = new m.sampler.constructor(sr); const ramp = new Float32Array(sr); for (let i = 0; i < sr; ++i) ramp[i] = i / sr;
  S.buf = ramp; S.bufSr = sr; S.root = 60; S.attack = 0; S.release = 0; S.start = 0.2; S.end = 0.8;
  const play = (dir, loop, secs) => { S.dir = dir; S.loop = loop; S.voices = []; S.noteOn(60); const o = []; for (let i = 0; i < secs * sr; ++i) o.push(Math.atanh(Math.min(0.999, S.render())) / 0.6); return o; };
  const f = play(0, false, 0.3), r = play(1, false, 0.3);
  check('FWD plays from the start marker, forward', Math.abs(f[100] - 0.2) < 0.01 && f[sr * 0.2] > f[100], f[100].toFixed(3));
  check('REV plays from the end marker, backwards', Math.abs(r[100] - 0.8) < 0.01 && r[sr * 0.2] < r[100], r[100].toFixed(3));
  const rr = play(1, false, 0.8);
  check('REV without LOOP ends at the start marker', Math.abs(rr[Math.round(0.7 * sr)]) < 1e-3);
  const a = play(2, false, 2.0); let turns = 0, prev = 0;
  for (let i = 1000; i < a.length; i += 1000) { const d = Math.sign(a[i] - a[i - 1000]); if (prev && d && d !== prev) ++turns; if (d) prev = d; }
  check('ALT goes back and forth between the markers while held', turns >= 2 && Math.max(...a) < 0.81 && Math.min(...a.slice(200)) > 0.19, turns + ' turns');
}

// time per second of audio
const t0 = performance.now(); send({ type: 'play' }); run(5); const ms = performance.now() - t0;
check('runs faster than real time', ms < 5000, (ms / 5).toFixed(1) + ' ms per second of audio');
console.log(ok ? 'ALL OK' : 'SOME FAILED');
process.exit(ok ? 0 : 1);
