// Tape-244: the panel (two pages drawn from the suite's own renders), the songs, and the bridge to the tape machine.

const W = 852, H = 393;               // the design, in points (an iPhone 15 on its side)
const PLATE = 8;                      // the plate's offset in the screen
const canvas = document.getElementById('panel');
const ctx = canvas.getContext('2d');
let layout, img = {};
let scale = 1, ox = 0, oy = 0, dpr = 1;

// ------------------------------------------------------------------ the song (what is saved)
const defaultTrack = () => ({ mute: 0, echo: 0, time: 0.4, gain: 0.5, drive: 0.15, comp: 0, high: 0.5, mid: 0.5, freq: 0.5, low: 0.5, reverb: 0.2, pan: 0.5, fader: 0.82 });
const newSong = () => ({ id: 's' + Date.now().toString(36), name: '', side: 'A', bRegions: [], names: ['', '', '', ''],
  params: [0, 1, 2, 3].map(defaultTrack), master: { plate: 0.5, pitch: 0.5, master: 0.82 }, created: Date.now(), modified: Date.now(), length: 0 });
let song = newSong();
let page = 1, current = 0, armed = -1;
let tape = { pos: 0, playing: false, recording: false, wind: 0, side: 'A', undo: 0, length: 0, peaks: [0, 0, 0, 0], master: [0, 0], inPeak: 0 };
let meters = [0, 0, 0, 0, 0, 0];      // the four tracks and the master, falling slowly
let reelAngle = 0, lastPos = 0;
let flipAnim = 0;                     // the cassette turning over (0..1)

// ------------------------------------------------------------------ storage (IndexedDB)
let db;
function openDB() {
  return new Promise((res, rej) => {
    const r = indexedDB.open('tape244', 1);
    r.onupgradeneeded = () => { r.result.createObjectStore('songs', { keyPath: 'id' }); r.result.createObjectStore('audio'); };
    r.onsuccess = () => res(r.result); r.onerror = () => rej(r.error);
  });
}
function tx(store, mode, fn) {
  return new Promise((res, rej) => {
    const t = db.transaction(store, mode); const s = t.objectStore(store); const out = fn(s);
    t.oncomplete = () => res(out instanceof IDBRequest ? out.result : undefined); t.onerror = () => rej(t.error);
  });
}
const saveMeta = () => { song.modified = Date.now(); return tx('songs', 'readwrite', (s) => s.put(song)); };
let metaTimer = 0;
const saveMetaSoon = () => { clearTimeout(metaTimer); metaTimer = setTimeout(saveMeta, 800); };
const allSongs = () => tx('songs', 'readonly', (s) => s.getAll());
const getAudio = (id, t) => tx('audio', 'readonly', (s) => s.get(id + ':' + t));
const putAudio = (id, t, data) => tx('audio', 'readwrite', (s) => s.put(data, id + ':' + t));
async function deleteSongData(id) {
  await tx('songs', 'readwrite', (s) => s.delete(id));
  await tx('audio', 'readwrite', (s) => { for (let t = 0; t < 4; ++t) s.delete(id + ':' + t); });
}

// ------------------------------------------------------------------ audio
let ac = null, node = null, mic = null, micSource = null, starting = null;
const dumps = new Map(); let dumpId = 0;
function latencyGuess() {
  const saved = parseFloat(localStorage.getItem('tape244.latency'));
  if (saved > 0) return saved;
  return (ac.baseLatency || 0.005) + (ac.outputLatency || 0.02) + 0.012;
}
// iPhone: Safari only lets sound start inside the touch itself, so the context is made and woken right there,
// synchronously; the rest (the tape machine, the song, the microphone) follows. The microphone is opened from
// the start: with the microphone open the phone plays through the speaker or headphones even with the silent
// switch on, and opening it later (arming a track) does not interrupt the sound.
function wakeAudio() {
  // a machine that has stopped answering (iOS can leave the sound dead after an interruption): built again, here in the touch
  if (ac && node && ac.state === 'running' && lastStateAt && performance.now() - lastStateAt > 1500) rebuildAudio();
  if (!ac) {
    ac = new (window.AudioContext || window.webkitAudioContext)({ latencyHint: 'interactive' });
  }
  if (ac.state !== 'running') {
    ac.resume().catch(() => {});
    clearTimeout(wakeTimer);
    wakeTimer = setTimeout(() => { if (ac.state !== 'running') flash = { text: 'TAP TO WAKE THE TAPE', until: performance.now() + 2000 }; }, 900);
  }
  checkMic();
  return startAudio();
}
let wakeTimer = 0, lastStateAt = 0;
function rebuildAudio() {
  try { if (mic) mic.getTracks().forEach((t) => t.stop()); } catch (e) {}
  try { ac.close(); } catch (e) {}
  ac = null; node = null; starting = null; mic = null; micSource = null; lastStateAt = 0;
  const wasArmed = armed; armed = -1;
  if (wasArmed >= 0) setTimeout(() => pressKey('rec' + wasArmed), 50);   // (arm it again, with a fresh microphone)
}
// the microphone can be taken away (the app in the background, a call, headphones in or out): then it is opened again
function checkMic() {
  if (!mic) return;
  const t = mic.getAudioTracks()[0];
  if (!t || t.readyState === 'ended') dropMic();
}
function dropMic() {
  try { if (micSource) micSource.disconnect(); } catch (e) {}
  try { if (mic) mic.getTracks().forEach((t) => t.stop()); } catch (e) {}
  micSource = null; mic = null;
  if (armed >= 0) openMic(true);
}
async function startAudio() {
  if (starting) return starting;
  if (!ac) return wakeAudio();
  starting = (async () => {
    await ac.audioWorklet.addModule('tape-worklet.js?v=' + BUILD);
    node = new AudioWorkletNode(ac, 'tape-machine', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2] });
    node.connect(ac.destination);
    node.port.onmessage = (e) => onEngine(e.data);
    await loadIntoEngine(song);
    node.port.postMessage({ type: 'latency', seconds: latencyGuess() });
  })();
  return starting;
}
function onEngine(m) {
  if (m.type === 'state') {
    tape = m; lastStateAt = performance.now();
    for (let t = 0; t < 4; ++t) meters[t] = Math.max(m.peaks[t], meters[t] * 0.82);
    if (armed >= 0) meters[armed] = Math.max(m.inPeak, meters[armed] * 0.82);
    meters[4] = Math.max(m.master[0], meters[4] * 0.82); meters[5] = Math.max(m.master[1], meters[5] * 0.82);
    if (m.side !== song.side) { song.side = m.side; saveMetaSoon(); }
    if (Math.abs(m.length - song.length) > 0.5) { song.length = m.length; saveMetaSoon(); }
  } else if (m.type === 'changed') {
    requestDump(m.tracks).then(async (d) => {
      for (let i = 0; i < d.which.length; ++i) await putAudio(song.id, d.which[i], d.tracks[i]);
      song.bRegions = d.bRegions; song.side = d.side; await saveMeta();
    });
  } else if (m.type === 'dump') {
    const r = dumps.get(m.id); if (r) { dumps.delete(m.id); r(m); }
  }
}
function requestDump(tracks) {
  return new Promise((res) => { const id = ++dumpId; dumps.set(id, res); node.port.postMessage({ type: 'dump', id, tracks }); });
}
async function loadIntoEngine(s) {
  const tracks = [];
  for (let t = 0; t < 4; ++t) tracks.push((await getAudio(s.id, t)) || null);
  node.port.postMessage({ type: 'load', song: { tracks, params: s.params, master: s.master, side: s.side, bRegions: s.bRegions } });
  node.port.postMessage({ type: 'arm', track: armed });
}
const send = (m) => { if (node) node.port.postMessage(m); };
let micPending = null, micError = '';
async function openMic(quiet) {
  if (micSource) return true;
  if (!micPending) micPending = (async () => {
    try {
      mic = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false, channelCount: 1 } });
      micSource = ac.createMediaStreamSource(mic);
      micSource.connect(node);
      micError = '';
      mic.getAudioTracks()[0].addEventListener('ended', () => { micSource = null; mic = null; });
      if (ac.state !== 'running') ac.resume().catch(() => {});
      return true;
    } catch (e) { micError = e.name || String(e); return false; } finally { micPending = null; }
  })();
  const ok = await micPending;
  if (!ok && !quiet) alert('Tape-244 needs the microphone to record. Allow it for this app (Settings → Apps → Safari → Microphone), then try again.');
  return ok;
}
function setParam(track, name, value) {
  if (track >= 0) song.params[track][name] = value; else song.master[name] = value;
  send({ type: 'param', track, name, value });
  saveMetaSoon();
}

// ------------------------------------------------------------------ assets
const load = (src) => new Promise((res, rej) => { const i = new Image(); i.onload = () => res(i); i.onerror = rej; i.src = 'assets/' + src + '?v=' + BUILD; });
const BUILD = (document.querySelector('meta[name=build]') || {}).content || 'dev';
async function loadAssets() {
  const lay = await (await fetch('assets/layout.json?v=' + BUILD)).json();
  const want = ['bg-p1.jpg', 'bg-p2.jpg', 'fadercap.png', 'cassette-A.png', 'cassette-B.png', 'hub.png'];
  for (const p of ['p1', 'p2']) {
    const P = lay.pages[p];
    for (const k of P.keys) want.push(`key-${p}-${k.id}-up.png`, `key-${p}-${k.id}-down.png`);
    for (const k of P.knobs) want.push(k.strip + '.webp');
    P.tapes.forEach((_, i) => want.push(`tape-${p}-${i}.png`));
    if (P.counter) want.push(`drum-strip-${p}.png`, `drum-shade-${p}.png`, `counter-${p}.png`);
  }
  await Promise.all([...new Set(want)].map(async (n) => { img[n] = await load(n); }));
  layout = lay;   // (drawing starts once everything is here)
  await document.fonts.load('bold 12px "Old Standard"').catch(() => {});
}

// ------------------------------------------------------------------ what each control is
const P = () => layout.pages['p' + page];
const knobParam = (id) => {
  if (page === 1) {
    if (id.startsWith('gain')) return [+id.slice(4), 'gain'];
    if (id === 'pitch' || id === 'plate') return [-1, id];
  }
  return [current, id];
};
const faderParam = (id) => id === 'master' ? [-1, 'master'] : id === 'fader' ? [current, 'fader'] : [+id.slice(5), 'fader'];
const getParam = ([t, n]) => t >= 0 ? song.params[t][n] : song.master[n];

function keyLit(id) {
  if (id.startsWith('rec') && id.length === 4) return armed === +id[3];
  if (id === 'play') return tape.playing && !tape.recording;
  if (id === 'rec') return tape.recording;
  if (id === 'rew') return tape.wind < 0;
  if (id === 'ffw') return tape.wind > 0;
  if (id[0] === 't' && id.length === 2) return current === +id[1];
  if (id.startsWith('mute')) return song.params[+id.slice(4)].mute > 0;
  return false;
}

async function pressKey(id) {
  await wakeAudio();
  if (id.startsWith('rec') && id.length === 4) {            // arm a track (one at a time: one microphone)
    const t = +id[3];
    if (armed === t) { armed = -1; send({ type: 'arm', track: -1 }); return; }
    if (!(await openMic())) return;
    armed = t; send({ type: 'arm', track: t }); return;
  }
  if (id.startsWith('eq')) { current = +id.slice(2); page = 2; return; }
  if (id.startsWith('mute')) { const t = +id.slice(4); setParam(t, 'mute', song.params[t].mute > 0 ? 0 : 1); return; }
  if (id === 'back') { page = 1; return; }
  if (id[0] === 't' && id.length === 2) { current = +id[1]; return; }
  if (id === 'rec') {
    if (armed < 0) {
      if (page === 2) { if (!(await openMic())) return; armed = current; send({ type: 'arm', track: current }); }   // (on a track's own page: that track)
      else { flash = { text: 'ARM A TRACK FIRST', until: performance.now() + 1400 }; return; }
    }
    if (!(await openMic())) return;
    send({ type: 'rec' }); return;
  }
  if (id === 'undo') { send({ type: 'undo' }); return; }
  if (id === 'songs') { openSongs(); return; }
  if (id === 'rew' || id === 'ffw') {   // they wind only while held; let go and the tape stops (or plays on, if it was playing)
    send({ type: id });
    if (!held || held.id !== id) send({ type: 'windstop', play: false });   // (already let go while the sound woke)
    return;
  }
  if (['play', 'stop', 'rtz'].includes(id)) send({ type: id });
}
let flash = null, held = null;
function releaseHeld() { if (held) { send({ type: 'windstop', play: held.play }); held = null; } pointerKey = null; }

// ------------------------------------------------------------------ drawing
function resize() {
  dpr = Math.min(window.devicePixelRatio || 1, 3);
  canvas.width = Math.round(innerWidth * dpr); canvas.height = Math.round(innerHeight * dpr);
  scale = Math.min(innerWidth / W, innerHeight / H);
  ox = (innerWidth - W * scale) / 2; oy = (innerHeight - H * scale) / 2;
}
const toPlate = (e) => ({ x: (e.clientX - ox) / scale - PLATE, y: (e.clientY - oy) / scale - PLATE });

function drawKnob(k) {
  const v = getParam(knobParam(k.id));
  const strip = img[k.strip + '.webp'], frames = 61, fh = strip.height / frames;
  const f = Math.max(0, Math.min(frames - 1, Math.round(v * (frames - 1))));
  ctx.drawImage(strip, 0, f * fh, strip.width, fh, k.c[0] - k.size / 2, k.c[1] - k.size / 2, k.size, k.size);
}
function faderY(f, v) { const th = layout.thumb; return f.y + th + (1 - v) * (f.h - 2 * th); }
function drawFader(f) {
  const v = getParam(faderParam(f.id)), y = faderY(f, v), a = layout.capArea, cap = img['fadercap.png'];
  ctx.drawImage(cap, f.x + a[0], y + a[1], a[2], a[3]);
}
function drawMeter(x, y0, h, level) {
  const segs = 10, db = 20 * Math.log10(level + 1e-9);
  const lit = Math.round(segs * Math.max(0, Math.min(1, (db + 36) / 39)));   // -36..+3 dB
  for (let k = 0; k < segs; ++k) {
    const y = y0 + h - (k + 1) * (h / segs);
    ctx.fillStyle = k >= segs - 2 ? (k < lit ? '#ff5a3a' : 'rgba(255,90,58,0.16)') : k >= segs - 5 ? (k < lit ? '#ffb648' : 'rgba(255,182,72,0.14)') : (k < lit ? '#f2d98c' : 'rgba(242,217,140,0.12)');
    ctx.fillRect(x - 1.25, y + 0.8, 2.5, h / segs - 1.8);
  }
}
function meterBeside(f, level, dx) {   // clear of the cap, and only the lower two thirds of the travel
  const top = f.y + layout.thumb, len = f.h - 2 * layout.thumb, h = len * 0.66;
  drawMeter(f.x + dx, top + len - h, h, level);
}
function drawKey(p, k) {
  const pressed = pointerKey === k.id;
  const s = img[`key-${p}-${k.id}-${(keyLit(k.id) || pressed) ? 'down' : 'up'}.png`];
  ctx.drawImage(s, k.r[0] - k.pad, k.r[1] - k.pad, s.width / 3, s.height / 3);
}
function drawTape(p, i, t, name, font = 12) {
  const s = img[`tape-${p}-${i}.png`];
  ctx.drawImage(s, t.area[0], t.area[1], s.width / 3, s.height / 3);
  if (!name) return;
  ctx.save(); ctx.translate(t.c[0], t.c[1]); ctx.rotate(t.tilt * Math.PI / 180);
  ctx.fillStyle = '#16130f'; ctx.font = `${font}px "Marker Felt", "Noteworthy", "Comic Sans MS", cursive`;
  ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
  ctx.fillText(name, 0, 1, t.w - 8);
  ctx.restore();
}
function drawCounter(p, Pg) {
  const r = Pg.counter, a = Pg.counterArea, itemH = Pg.drumItemH;
  ctx.drawImage(img[`counter-${p}.png`], a[0], a[1], a[2], a[3]);
  const secs = Math.max(0, tape.pos), whole = Math.floor(secs) % 1000;
  const digits = [Math.floor(whole / 100), Math.floor(whole / 10) % 10, whole % 10];
  const frac = secs - Math.floor(secs);
  const roll = frac > 0.85 ? (frac - 0.85) / 0.15 : 0;   // the last drum turns over at the end of each second
  const dw = r[2] / 3, strip = img[`drum-strip-${p}.png`], shade = img[`drum-shade-${p}.png`];
  for (let i = 0; i < 3; ++i) {
    const ap = [r[0] + i * dw + 1.5, r[1] + 1.5, dw - 3, r[3] - 3];
    let pos = digits[i] + 1;
    const carries = i === 2 || (i === 1 && digits[2] === 9) || (i === 0 && digits[2] === 9 && digits[1] === 9);
    if (carries) pos += roll;
    if (pos >= 11) pos -= 10;
    ctx.save(); ctx.beginPath(); ctx.rect(ap[0], ap[1], ap[2], ap[3]); ctx.clip();
    const y0 = ap[1] + ap[3] / 2 - (pos * itemH + itemH / 2);
    ctx.drawImage(strip, ap[0], y0, ap[2], strip.height / 3);
    if (pos > 10) ctx.drawImage(strip, ap[0], y0 + 10 * itemH, ap[2], strip.height / 3);   // (9 rolling over to 0)
    ctx.restore();
    ctx.drawImage(shade, ap[0], ap[1], ap[2], ap[3]);
  }
}
function drawCassette(C) {
  const a = C.area, sideB = tape.side === 'B';
  const sx = flipAnim > 0 ? Math.abs(Math.cos(flipAnim * Math.PI)) : 1;   // turning over
  ctx.save();
  if (sx < 1) { const cx = a[0] + a[2] / 2; ctx.translate(cx, 0); ctx.scale(Math.max(0.02, sx), 1); ctx.translate(-cx, 0); }
  ctx.drawImage(img[sideB ? 'cassette-B.png' : 'cassette-A.png'], a[0], a[1], a[2], a[3]);
  // the tape packs and the reels, in the label's window
  const rw = C.rw, total = Math.max(60, tape.length + 30), done = Math.min(1, tape.pos / total);
  const fills = sideB ? [done, 1 - done] : [1 - done, done];
  ctx.save(); ctx.beginPath(); ctx.roundRect(rw[0], rw[1], rw[2], rw[3], 2.5); ctx.clip();
  C.hubs.forEach((h, i) => {
    const R = rw[3] * (0.55 + 0.55 * fills[i]);
    const g = ctx.createRadialGradient(h[0], h[1], 0, h[0], h[1], R);
    g.addColorStop(0, '#5a3a22'); g.addColorStop(1, '#2e1d11');
    ctx.fillStyle = g; ctx.beginPath(); ctx.arc(h[0], h[1], R, 0, Math.PI * 2); ctx.fill();
    ctx.strokeStyle = 'rgba(255,255,255,0.05)'; ctx.lineWidth = 0.4;
    for (let rr = R * 0.5; rr < R; rr += 1.6) { ctx.beginPath(); ctx.arc(h[0], h[1], rr, 0, Math.PI * 2); ctx.stroke(); }
  });
  ctx.restore();
  const hub = img['hub.png'], ha = C.hubArea;
  C.hubs.forEach((h, i) => {
    ctx.save(); ctx.translate(h[0], h[1]); ctx.rotate(reelAngle * (i === 0 ? 1 : 1) + i * 0.5);
    ctx.drawImage(hub, ha[0], ha[1], ha[2], ha[3]); ctx.restore();
  });
  // the song, in pen on the label's line
  if (song.name) {
    const k = C.win[3] / 112;   // (the cassette's own scale)
    ctx.save(); ctx.translate(C.lab[0] + 7 * k, C.ly - 1 * k); ctx.rotate(-0.025);
    ctx.fillStyle = '#1d2c58'; ctx.font = `${(10 * k).toFixed(1)}px "Noteworthy", "Marker Felt", "Comic Sans MS", cursive`; ctx.textBaseline = 'bottom';
    ctx.fillText(song.name, 0, 0, C.lab[2] - 14 * k); ctx.restore();
  }
  // the glass
  ctx.fillStyle = 'rgba(255,255,255,0.08)'; ctx.fillRect(rw[0], rw[1], rw[2], rw[3] * 0.35);
  const w = C.win, g = ctx.createLinearGradient(w[0], w[1], w[0] + w[2] * 0.45, w[1] + w[3]);
  g.addColorStop(0, 'rgba(255,255,255,0.12)'); g.addColorStop(1, 'rgba(255,255,255,0)');
  ctx.fillStyle = g; ctx.beginPath(); ctx.roundRect(w[0], w[1], w[2], w[3], 3); ctx.fill();
  ctx.restore();
}

function draw(now) {
  // the reels turn with the tape
  const dp = tape.pos - lastPos; lastPos = tape.pos;
  reelAngle += dp * 2.4;
  if (flipAnim > 0) { flipAnim += 0.06; if (flipAnim >= 1) flipAnim = 0; }
  ctx.setTransform(1, 0, 0, 1, 0, 0);
  ctx.fillStyle = '#0c0f0d'; ctx.fillRect(0, 0, canvas.width, canvas.height);
  if (!layout) { requestAnimationFrame(draw); return; }
  ctx.setTransform(dpr * scale, 0, 0, dpr * scale, ox * dpr, oy * dpr);
  const p = 'p' + page, Pg = P();
  ctx.drawImage(img[`bg-${p}.jpg`], 0, 0, W, H);
  ctx.save(); ctx.translate(PLATE, PLATE);
  for (const f of Pg.faders) drawFader(f);
  for (const k of Pg.knobs) drawKnob(k);
  for (const k of Pg.keys) drawKey(p, k);
  if (page === 1) {
    Pg.tapes.forEach((t, i) => drawTape(p, i, t, song.names[i]));
    Pg.faders.forEach((f, i) => { if (f.id !== 'master') meterBeside(f, meters[i], 24); });
    const m = Pg.faders.find((f) => f.id === 'master');
    meterBeside(m, meters[4], 23); meterBeside(m, meters[5], 28);
    drawCassette(Pg.cassette);
  } else {
    drawTape(p, 0, Pg.tapes[0], song.names[current] || `Track ${current + 1}`, 13);
    meterBeside(Pg.faders[0], meters[current], 24);
  }
  if (Pg.counter) drawCounter(p, Pg);
  ctx.restore();
  if (flash && now < flash.until) {
    ctx.fillStyle = 'rgba(10,12,10,0.75)'; ctx.beginPath(); ctx.roundRect(W / 2 - 110, H / 2 - 18, 220, 36, 8); ctx.fill();
    ctx.fillStyle = '#e9e1c3'; ctx.font = 'bold 13px "Old Standard", Georgia, serif'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
    ctx.fillText(flash.text, W / 2, H / 2 + 1); ctx.textAlign = 'start';
  }
  if (innerHeight > innerWidth) {
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.fillStyle = 'rgba(10,12,10,0.92)'; ctx.fillRect(0, 0, innerWidth, innerHeight);
    ctx.fillStyle = '#e9e1c3'; ctx.font = 'bold 17px "Old Standard", Georgia, serif'; ctx.textAlign = 'center';
    ctx.fillText('TURN THE PHONE ON ITS SIDE', innerWidth / 2, innerHeight / 2); ctx.textAlign = 'start';
  }
  requestAnimationFrame(draw);
}

// ------------------------------------------------------------------ touch
// a double tap puts a knob or fader back where it started: faders and Gain at 0 dB, EQ and Pan in the middle,
// Drive, Comp and Reverb off, Pitch at normal speed
const home = { echo: 0, time: 0.4, gain: 0.5, drive: 0, comp: 0, high: 0.5, mid: 0.5, freq: 0.5, low: 0.5, reverb: 0, pan: 0.5, fader: 0.82, plate: 0.5, pitch: 0.5, master: 0.82 };
let lastTap = { key: '', t: 0 };
function doubleTapped(key) {
  const now = performance.now(), hit = lastTap.key === key && now - lastTap.t < 320;
  lastTap = hit ? { key: '', t: 0 } : { key, t: now };
  return hit;
}
let drag = null, pointerKey = null;
let cassetteTap = 0, cassetteTimer = 0;
const inRect = (pt, r, m = 0) => pt.x >= r[0] - m && pt.x <= r[0] + r[2] + m && pt.y >= r[1] - m && pt.y <= r[1] + r[3] + m;
canvas.addEventListener('pointerdown', async (e) => {
  e.preventDefault();
  if (!layout) return;
  const pt = toPlate(e), Pg = P();
  wakeAudio();
  for (const k of Pg.keys) if (inRect(pt, k.r, 4)) {
    pointerKey = k.id;
    if (k.id !== 'rew' && k.id !== 'ffw') setTimeout(() => { if (pointerKey === k.id) pointerKey = null; }, 160);
    else { canvas.setPointerCapture(e.pointerId); held = { id: k.id, play: tape.playing && !tape.recording }; }
    pressKey(k.id); return;
  }
  for (const k of Pg.knobs) if (Math.hypot(pt.x - k.c[0], pt.y - k.c[1]) < k.size * 0.62) {
    const pr = knobParam(k.id);
    if (doubleTapped('k' + page + k.id)) { setParam(pr[0], pr[1], home[pr[1]]); return; }
    drag = { kind: 'knob', param: knobParam(k.id), y: e.clientY, v: getParam(knobParam(k.id)), id: e.pointerId };
    canvas.setPointerCapture(e.pointerId); return;
  }
  for (const f of Pg.faders) if (Math.abs(pt.x - f.x) < 24 && pt.y > f.y - 10 && pt.y < f.y + f.h + 10) {
    const pr = faderParam(f.id);
    if (doubleTapped('f' + page + f.id)) { setParam(pr[0], pr[1], home[pr[1]]); return; }
    drag = { kind: 'fader', param: faderParam(f.id), y: e.clientY, v: getParam(faderParam(f.id)), len: f.h - 2 * layout.thumb, id: e.pointerId };
    canvas.setPointerCapture(e.pointerId); return;
  }
  if (page === 1) {
    const C = Pg.cassette;
    if (inRect(pt, C.win)) {   // one tap: write the song's name; two: turn the cassette over
      const now = performance.now();
      if (now - cassetteTap < 320) {
        clearTimeout(cassetteTimer); cassetteTap = 0;
        flipAnim = 0.001; send({ type: 'flip' });
      } else {
        cassetteTap = now;
        cassetteTimer = setTimeout(() => {
          const n = prompt('The song, on the cassette:', song.name || '');
          if (n !== null) { song.name = n.trim(); saveMetaSoon(); }
        }, 330);
      }
      return;
    }
    for (let i = 0; i < Pg.tapes.length; ++i) if (inRect(pt, Pg.tapes[i].area)) { renameTrack(i); return; }
  } else if (inRect(pt, Pg.tapes[0].area)) renameTrack(current);
});
function renameTrack(i) {
  const n = prompt(`Track ${i + 1}:`, song.names[i] || '');
  if (n !== null) { song.names[i] = n.trim().slice(0, 14); saveMetaSoon(); }
}
canvas.addEventListener('pointermove', (e) => {
  if (!drag || e.pointerId !== drag.id) return;
  const dy = (drag.y - e.clientY) / scale;
  const v = Math.max(0, Math.min(1, drag.v + dy / (drag.kind === 'knob' ? 170 : drag.len)));
  setParam(drag.param[0], drag.param[1], v);
});
const endDrag = (e) => { if (drag && e.pointerId === drag.id) drag = null; releaseHeld(); };
canvas.addEventListener('pointerup', endDrag); canvas.addEventListener('pointercancel', endDrag);

// ------------------------------------------------------------------ songs
const songsEl = document.getElementById('songs');
async function openSongs() {
  await saveMeta();
  const list = (await allSongs()).sort((a, b) => b.modified - a.modified);
  const ul = document.getElementById('songList'); ul.innerHTML = '';
  for (const s of list) {
    const li = document.createElement('li'); if (s.id === song.id) li.className = 'current';
    const d = new Date(s.modified);
    li.innerHTML = `<span>${(s.name || 'Untitled').replace(/[<&]/g, '')}</span><small>${Math.round(s.length || 0)} s · ${d.toLocaleDateString()}</small>`;
    li.onclick = () => switchSong(s);
    ul.appendChild(li);
  }
  const status = ac ? `Sound: ${ac.state}, ${ac.sampleRate} Hz · microphone: ${micSource ? 'on' : micError ? 'refused (' + micError + ')' : 'off'} · delay taken out: ${Math.round(latencyGuess() * 1000)} ms · build ${BUILD}` : `Sound: not started · build ${BUILD}`;
  updateRawKey();
  document.getElementById('songsNote').innerHTML = 'Stems: one stereo file per track as you hear it (EQ, FX, pan, fader), all from the start, ready to drop into Cubase. Raw stems: the takes as recorded, dry. Stereo mix: the song as you hear it.<br><br>' + status;
  songsEl.classList.add('open');
}
async function switchSong(s) {
  send({ type: 'stop' });
  song = s; song.params = song.params.map((p) => Object.assign(defaultTrack(), p)); armed = -1; localStorage.setItem('tape244.song', s.id);
  if (node) await loadIntoEngine(song);
  songsEl.classList.remove('open');
}
document.getElementById('closeSongs').onclick = () => songsEl.classList.remove('open');
document.getElementById('newSong').onclick = async () => { await saveMeta(); const s = newSong(); song = s; await saveMeta(); await switchSong(s); };
document.getElementById('deleteSong').onclick = async () => {
  if (!confirm(`Delete "${song.name || 'Untitled'}" for good?`)) return;
  await deleteSongData(song.id);
  const rest = (await allSongs()).sort((a, b) => b.modified - a.modified);
  if (rest.length) await switchSong(rest[0]); else { const s = newSong(); song = s; await saveMeta(); await switchSong(s); }
};
function updateRawKey() { const k = document.getElementById('rawStems'); k.textContent = rawStems() ? 'RAW STEMS: ON' : 'RAW STEMS: OFF'; k.className = rawStems() ? 'red' : ''; }
document.getElementById('rawStems').onclick = () => { localStorage.setItem('tape244.rawStems', rawStems() ? '0' : '1'); updateRawKey(); };
document.getElementById('exportStems').onclick = () => exportStems().catch((e) => alert('Export failed: ' + e.message));
document.getElementById('exportMix').onclick = () => exportMix().catch((e) => alert('Export failed: ' + e.message));
document.getElementById('timing').onclick = () => timingCheck().catch((e) => alert('Timing check failed: ' + e.message));

// ---- WAV files and the share sheet
function wav(channels, sr) {
  const n = channels[0].length, nc = channels.length, buf = new ArrayBuffer(44 + n * nc * 2), v = new DataView(buf);
  const str = (o, s) => { for (let i = 0; i < s.length; ++i) v.setUint8(o + i, s.charCodeAt(i)); };
  str(0, 'RIFF'); v.setUint32(4, 36 + n * nc * 2, true); str(8, 'WAVE'); str(12, 'fmt '); v.setUint32(16, 16, true);
  v.setUint16(20, 1, true); v.setUint16(22, nc, true); v.setUint32(24, sr, true); v.setUint32(28, sr * nc * 2, true);
  v.setUint16(32, nc * 2, true); v.setUint16(34, 16, true); str(36, 'data'); v.setUint32(40, n * nc * 2, true);
  let o = 44;
  for (let i = 0; i < n; ++i)
    for (let c = 0; c < nc; ++c) {
      const ch = channels[c];
      const x = ch instanceof Int16Array ? ch[i] : Math.max(-32767, Math.min(32767, Math.round(ch[i] * 32767)));
      v.setInt16(o, x, true); o += 2;
    }
  return new Blob([buf], { type: 'audio/wav' });
}
const safe = (s) => (s || 'Untitled').replace(/[^\w\- ]+/g, '').trim() || 'Untitled';
async function share(files) {
  if (navigator.canShare && navigator.canShare({ files })) {
    try { await navigator.share({ files, title: song.name || 'Tape-244' }); return; } catch (e) { if (e.name === 'AbortError') return; }
  }
  for (const f of files) { const a = document.createElement('a'); a.href = URL.createObjectURL(f); a.download = f.name; a.click(); }
}
// printing: the song through the whole machine, offline (the stereo mix, or one track alone for a stem with its EQ and FX)
async function printOffline(tracks, only) {
  const n = Math.max(...tracks.map((t) => t.length));
  const sr = ac.sampleRate, rate = 0.88 + 0.24 * song.master.pitch;
  const len = Math.ceil(n / rate) + sr * 3;   // (three seconds for the echoes and the plate to ring out)
  const off = new OfflineAudioContext(2, len, sr);
  await off.audioWorklet.addModule('tape-worklet.js?v=' + BUILD);
  const nd = new AudioWorkletNode(off, 'tape-machine', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2],
    processorOptions: { offline: true, play: true, only, song: { tracks, params: song.params, master: song.master, side: song.side, bRegions: [] } } });
  nd.connect(off.destination);
  const b = await off.startRendering();
  return [b.getChannelData(0), b.getChannelData(1)];
}
const rawStems = () => localStorage.getItem('tape244.rawStems') === '1';
async function exportStems() {
  await wakeAudio();
  const d = await requestDump([0, 1, 2, 3]);
  const n = Math.max(...d.tracks.map((t) => t.length));
  if (!n) { alert('Nothing on the tape yet.'); return; }
  const files = [];
  const name = (i, tag) => `${safe(song.name)} - ${i + 1} ${safe(song.names[i] || 'Track')}${tag}.wav`;
  if (rawStems()) {   // the takes as recorded: mono, dry, at the tape's own speed
    d.tracks.forEach((t, i) => { if (!t.length) return; const full = new Int16Array(n); full.set(t); files.push(new File([wav([full], ac.sampleRate)], name(i, ' raw'), { type: 'audio/wav' })); });
  } else {            // each track as you hear it: its EQ, Drive, Comp, Echo, its part of the plate, its pan and fader, the pitch
    for (let i = 0; i < 4; ++i) {
      if (!d.tracks[i].length) continue;
      flash = { text: `PRINTING TRACK ${i + 1}`, until: performance.now() + 60000 };
      files.push(new File([wav(await printOffline(d.tracks, i), ac.sampleRate)], name(i, ''), { type: 'audio/wav' }));
    }
    flash = null;
  }
  await share(files);
}
async function exportMix() {
  await wakeAudio();
  const d = await requestDump([0, 1, 2, 3]);
  if (!Math.max(...d.tracks.map((t) => t.length))) { alert('Nothing on the tape yet.'); return; }
  flash = { text: 'PRINTING THE MIX', until: performance.now() + 60000 };
  const mix = await printOffline(d.tracks, -1);
  flash = null;
  await share([new File([wav(mix, ac.sampleRate)], `${safe(song.name)} - mix.wav`, { type: 'audio/wav' })]);
}

// ---- the timing check: clap along with clicks in the headphones. That is what an overdub is (you play along with
// what you hear), so the time between each click and the clap that answers it is the delay the takes are moved by.
async function timingCheck() {
  await wakeAudio();
  if (!confirm('Timing check: put your headphones on. You will hear 12 clicks: clap along with them, in time, from the fourth click on.')) return;
  if (!(await openMic())) return;
  if (!ac.audioWorklet._tapLoaded) { await ac.audioWorklet.addModule('tap-recorder.js?v=' + BUILD); ac.audioWorklet._tapLoaded = true; }
  const rec = new AudioWorkletNode(ac, 'tap-recorder', { numberOfInputs: 1, numberOfOutputs: 0 });
  micSource.connect(rec);
  const chunks = [];
  rec.port.onmessage = (e) => chunks.push(e.data);
  const sr = ac.sampleRate, beat = 0.6, n = 12, t0 = ac.currentTime + 0.5;
  // a woodblock-ish click: a short burst at 1.5 kHz, the downbeats higher
  const mk = (hz) => { const b = ac.createBuffer(1, Math.round(sr * 0.03), sr), d = b.getChannelData(0); for (let i = 0; i < d.length; ++i) d[i] = Math.sin(2 * Math.PI * hz * i / sr) * Math.exp(-i / (sr * 0.006)) * 0.8; return b; };
  const hi = mk(2000), lo = mk(1500);
  for (let k = 0; k < n; ++k) { const s = ac.createBufferSource(); s.buffer = k % 4 === 0 ? hi : lo; s.connect(ac.destination); s.start(t0 + k * beat); }
  flash = { text: 'CLAP ALONG FROM THE FOURTH CLICK', until: performance.now() + (0.5 + n * beat) * 1000 };
  await new Promise((r) => setTimeout(r, (0.5 + n * beat + 0.6) * 1000));
  micSource.disconnect(rec); rec.port.onmessage = null;
  // the microphone's signal, from the first click on, as one array
  const start = Math.round(t0 * sr), len = Math.round((n * beat + 0.5) * sr), x = new Float32Array(len);
  for (const ch of chunks) for (let i = 0; i < ch.data.length; ++i) { const f = ch.frame + i - start; if (f >= 0 && f < len) x[f] = ch.data[i]; }
  // for each click from the fourth: where the clap begins (the first rise above a third of that clap's peak), near the click
  const offs = [];
  for (let k = 3; k < n; ++k) {
    const c = Math.round(k * beat * sr), a = Math.max(0, c - Math.round(0.2 * sr)), b = Math.min(len, c + Math.round(0.4 * sr));
    let peak = 0, at = -1; for (let i = a; i < b; ++i) { const v = Math.abs(x[i]); if (v > peak) { peak = v; at = i; } }
    let floor = 0; for (let i = a; i < a + Math.round(0.05 * sr); ++i) floor += Math.abs(x[i]); floor /= 0.05 * sr;
    if (peak < Math.max(0.01, floor * 6)) continue;          // no clap heard for this click
    const th = floor + (peak - floor) / 3;
    let on = at; while (on > a && Math.abs(x[on - 1]) > th * 0.5) --on;
    for (let i = a; i < at; ++i) if (Math.abs(x[i]) > th) { on = i; break; }
    offs.push((on - c) / sr);
  }
  if (offs.length < 4) { alert(`I heard ${offs.length} claps. Clap a little louder, close to the phone, and try again.`); return; }
  offs.sort((p, q) => p - q);
  const d = offs[Math.floor(offs.length / 2)];
  if (d < -0.05 || d > 0.5) { alert(`That came out at ${Math.round(d * 1000)} ms, which cannot be right. Try once more, clapping with the clicks.`); return; }
  const use = Math.max(0, d);
  localStorage.setItem('tape244.latency', String(use));
  send({ type: 'latency', seconds: use });
  alert(`Done: your takes will be moved ${Math.round(use * 1000)} ms earlier, so they land with the tape.`);
}

// (for the tests)
window.__t244 = { get audio() { return ac ? ac.state : 'none'; }, get song() { return song; }, get tape() { return tape; }, get armed() { return armed; } };

// ------------------------------------------------------------------ start
(async () => {
  resize(); addEventListener('resize', resize);
  requestAnimationFrame(draw);
  db = await openDB();
  await loadAssets();
  const id = localStorage.getItem('tape244.song');
  const songs = await allSongs();
  const s = songs.find((x) => x.id === id) || songs.sort((a, b) => b.modified - a.modified)[0];
  if (s) song = Object.assign(newSong(), s); else await saveMeta();
  song.params = song.params.map((p) => Object.assign(defaultTrack(), p));
  localStorage.setItem('tape244.song', song.id);
  // keep the screen awake while the machine is open
  const wake = async () => { try { if (navigator.wakeLock && document.visibilityState === 'visible') await navigator.wakeLock.request('screen'); } catch (e) {} };
  wake(); document.addEventListener('visibilitychange', () => {
    wake();
    if (document.visibilityState === 'hidden') { send({ type: 'stop' }); saveMeta(); }
    else if (ac) { ac.resume().catch(() => {}); checkMic(); }
  });
  if (navigator.mediaDevices) navigator.mediaDevices.addEventListener('devicechange', () => { if (mic) dropMic(); });
  if ('serviceWorker' in navigator) navigator.serviceWorker.register('sw.js').catch(() => {});
})();
