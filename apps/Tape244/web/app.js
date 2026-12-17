// Tape-244: the panel (two pages drawn from the suite's own renders), the songs, and the bridge to the tape machine.

// the design, in points: an iPhone 15 on its side; on an iPad (a squarer screen) the same pages on a taller plate,
// drawn from their own set of pictures (assets/ipad). ?ipad=1 or ?ipad=0 to choose by hand
const IPAD = (() => {
  const q = new URLSearchParams(location.search).get('ipad'); if (q !== null) return q === '1';
  return Math.max(innerWidth, innerHeight) / Math.min(innerWidth, innerHeight) < 1.75;
})();
const W = 852, H = IPAD ? 592 : 393;
const ASSETS = IPAD ? 'assets/ipad/' : 'assets/';
const PLATE = 8;                      // the plate's offset in the screen
const canvas = document.getElementById('panel');
const ctx = canvas.getContext('2d');
let layout, img = {};
let scale = 1, ox = 0, oy = 0, dpr = 1;

// ------------------------------------------------------------------ the song (what is saved)
const defaultTrack = () => ({ mute: 0, echo: 0, time: 0.4, gain: 0.5, drive: 0.15, comp: 0, high: 0.5, mid: 0.5, freq: 0.5, low: 0.5, reverb: 0.2, pan: 0.5, fader: 0.82 });
const newSong = () => ({ id: 's' + Date.now().toString(36), name: '', cassette: 0, side: 'A', bRegions: [], names: ['', '', '', ''],
  params: [0, 1, 2, 3].map(defaultTrack), master: { plate: 0.5, pitch: 0.5, master: 0.82 }, created: Date.now(), modified: Date.now(), length: 0 });
let song = newSong();
let page = 1, current = 0, armed = -1;
let tape = { pos: 0, playing: false, recording: false, wind: 0, side: 'A', undo: 0, length: 0, peaks: [0, 0, 0, 0], master: [0, 0], inPeak: 0 };
let meters = [0, 0, 0, 0, 0, 0];      // the four tracks and the master, falling slowly
let reelAngle = 0, lastPos = 0, tapeTravel = 0;
let flipAnim = 0;                     // the cassette turning over (0..1)

// ------------------------------------------------------------------ storage (IndexedDB)
let db;
// (the songs' store is closed whenever the page is left, and opened again when it is back: iPhone can keep a left
// page alive with its store still open, and a fresh one then waits on it for ever. Should opening hang all the
// same, the page loads once more, which frees it.)
// iOS sometimes leaves the first opening of the phone's storage hanging, just after the app is opened. So it
// asks again, every second and a half (the first to answer wins; the others are closed), and only if none has
// answered after eight seconds does the page start again (at most twice in two minutes)
function openDB() {
  return new Promise((res, rej) => {
    let done = false, tries = 0, timer = 0;
    const attempt = () => {
      ++tries;
      let r; try { r = indexedDB.open('tape244', 1); } catch (e) { return; }
      r.onupgradeneeded = () => { const d = r.result; if (!d.objectStoreNames.contains('songs')) d.createObjectStore('songs', { keyPath: 'id' }); if (!d.objectStoreNames.contains('audio')) d.createObjectStore('audio'); };
      r.onsuccess = () => { if (done) { try { r.result.close(); } catch (e) {} return; } done = true; clearInterval(timer); res(r.result); };
      r.onerror = () => { if (!done && tries >= 5) { done = true; clearInterval(timer); rej(r.error); } };
      r.onblocked = () => {};
    };
    attempt();
    timer = setInterval(() => {
      if (done) return clearInterval(timer);
      if (tries < 5) attempt(); else { clearInterval(timer); startAgain('storage'); }
    }, 1500);
  });
}
function startAgain(why) {
  const now = Date.now(), recent = JSON.parse(localStorage.getItem('tape244.restarts') || '[]').filter((t) => now - t < 120000);
  if (recent.length >= 2) { flash = { text: 'TAP TO WAKE THE TAPE', until: performance.now() + 4000 }; return; }
  localStorage.setItem('tape244.restarts', JSON.stringify([...recent, now]));
  console.warn('Tape-244 starting again:', why); location.reload();
}
async function tx(store, mode, fn) {
  if (!db) db = await openDB();
  return new Promise((res, rej) => {
    const t = db.transaction(store, mode); const s = t.objectStore(store); const out = fn(s);
    t.oncomplete = () => res(out instanceof IDBRequest ? out.result : undefined); t.onerror = () => rej(t.error);
  });
}
window.addEventListener('pagehide', () => { try { if (db) db.close(); } catch (e) {} db = null; });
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
  // the sound went elsewhere (Bluetooth on or off, headphones in or out): iOS can leave a running machine playing
  // to where the sound no longer goes. Built again here, in the touch, so it plays where the sound is now; the tape
  // stays where it was, and keeps playing if it was (not while recording: that waits for STOP)
  else if (routeMoved && ac && node && !tape.recording) {
    routeMoved = false; resumeAt = { pos: tape.pos, playing: tape.playing };
    rebuildAudio();
  }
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
let engineGen = 0, wakeTimer = 0, lastStateAt = 0, routeMoved = false, resumeAt = null;
function soundMoved() {
  routeMoved = true;
  if (mic) dropMic();
  if (armed < 0) sessionTo('playback');   // (nothing being recorded: the speaker, not the earpiece)
  if (ac) ac.resume().catch(() => {});
  if (started && !tape.recording) flash = { text: 'TAP ANYWHERE FOR SOUND', until: performance.now() + 3000 };
}
function rebuildAudio() {
  try { if (mic) mic.getTracks().forEach((t) => t.stop()); } catch (e) {}
  try { ac.close(); } catch (e) {}
  ac = null; node = null; starting = null; engineReady = false; waiting = []; mic = null; micSource = null; lastStateAt = 0;
  const wasArmed = armed; armed = -1;
  if (page === 5) armed = wasArmed;   // (the sampler's track: armed again with the new machine, which is given the sound again)
  else if (wasArmed >= 0) setTimeout(() => pressKey('rec' + wasArmed), 50);   // (arm it again, with a fresh microphone)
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
    ++engineGen;
    node = new AudioWorkletNode(ac, 'tape-machine', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2] });
    node.connect(ac.destination);
    node.port.onmessage = (e) => onEngine(e.data);
    await loadIntoEngine(song);
    node.port.postMessage({ type: 'latency', seconds: latencyGuess() });
    restoreSampler(node.port);
    if (resumeAt) { node.port.postMessage({ type: 'locate', pos: resumeAt.pos }); if (resumeAt.playing) node.port.postMessage({ type: 'play' }); resumeAt = null; }   // (a machine built again, after iOS took the sound away a moment, keeps the sampled sound)
    engineReady = true;
    for (const m of waiting.splice(0)) node.port.postMessage(m);
  })();
  return starting;
}
function onEngine(m) {
  if (m.type === 'sampled') { sampled(m); return; }
  if (m.type === 'state') {
    tape = m; lastStateAt = performance.now();
    if (page === 5 && smpBuf && m.smp === false && performance.now() - smpResentAt > 500) restoreSampler();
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
  node.port.postMessage({ type: 'load', song: { tracks, params: s.params, master: s.master, side: s.side, bRegions: s.bRegions, cassette: s.cassette || 0, noises: noisesOf(s.cassette || 0) } });
  node.port.postMessage({ type: 'arm', track: armed });
}
// (a tap while the engine is still starting, or its song still loading, waits for it: otherwise the loading
// song would undo it, and a flip would turn the cassette on screen but not the tape)
let engineReady = false, waiting = [];
const send = (m) => { if (node && engineReady) node.port.postMessage(m); else waiting.push(m); };
let micPending = null, micError = '';
// ---- which input records. On its own: anything plugged in over USB-C that sends sound (a synth, an interface) first,
// else the phone's own microphone, never a headset's (it hears the singer's breath, not the guitar). In SONGS the
// inputs are listed and one can be chosen instead (AUTO goes back to choosing on its own).
let inputKind = 'phone', inputName = '';
const kindOf = (label) => /iphone|built-?in|internal/i.test(label) ? 'phone'
  : /headset|headphone|earpods|airpods|bluetooth|hands-?free|beats/i.test(label) ? 'headset' : 'usb';
async function listInputs() {
  try {
    return (await navigator.mediaDevices.enumerateDevices())
      .filter((d) => d.kind === 'audioinput' && d.deviceId && !/^(default|communications)$/.test(d.deviceId))
      .map((d) => ({ id: d.deviceId, label: d.label || 'Microphone', kind: kindOf(d.label || '') }));
  } catch (e) { return []; }
}
function chooseInput(list) {
  const mine = localStorage.getItem('tape244.input') || 'auto';
  if (mine !== 'auto') { const m = list.find((d) => d.label === mine); if (m) return m; }
  return list.find((d) => d.kind === 'usb') || list.find((d) => d.kind === 'phone') || list.find((d) => d.kind !== 'headset') || list[0] || null;
}
const micOptions = (id) => ({ audio: Object.assign({ echoCancellation: false, noiseSuppression: false, autoGainControl: false, channelCount: 1 }, id ? { deviceId: { exact: id } } : {}) });
// (Safari on iPhone often hides a USB sound device from web pages, but follows iPhone's own route to it once its
// audio session is set to record: so it is set so, and when only 1 input is listed, iPhone's route is left as it is)
const sessionTo = (type) => { try { if (navigator.audioSession) navigator.audioSession.type = type; } catch (e) {} };
async function openInput() {
  sessionTo('play-and-record');
  let list = await listInputs(), want = chooseInput(list);
  const named = (w, l) => w && w.label !== 'Microphone' && l.length > 1 && (w.kind !== 'phone' || l.some((d) => d.kind === 'headset'));
  let stream = null;
  try { stream = await navigator.mediaDevices.getUserMedia(micOptions(named(want, list) ? want.id : null)); }
  catch (e) { if (e.name === 'NotAllowedError') throw e; stream = await navigator.mediaDevices.getUserMedia(micOptions(null)); }
  // (the first time, the inputs' names are only known once the microphone is allowed: look again, and switch if need be)
  if (!want || want.label === 'Microphone') {
    list = await listInputs(); want = chooseInput(list);
    const now = stream.getAudioTracks()[0].getSettings().deviceId;
    if (named(want, list) && now && want.id !== now) {
      try { const s2 = await navigator.mediaDevices.getUserMedia(micOptions(want.id)); stream.getTracks().forEach((t) => t.stop()); stream = s2; } catch (e) {}
    }
  }
  const got = stream.getAudioTracks()[0], lab = (got && got.label) || (want && want.label) || 'Microphone';
  const kind = kindOf(lab);
  if (lab !== inputName) flash = { text: 'INPUT: ' + (kind === 'phone' ? "THE PHONE'S MICROPHONE" : lab.toUpperCase()), until: performance.now() + 1800 };
  inputName = lab; inputKind = kind;
  return stream;
}
async function openMic(quiet) {
  if (micSource) return true;
  if (!micPending) micPending = (async () => {
    try {
      mic = await openInput();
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
  if (track === -3) { smp[name] = value; sendSmp(); saveSmpSoon(); return; }
  if (track === -2) { tuner[name] = value; saveTuner(); if (name === 'tone' && tone) tone.gain.gain.setTargetAtTime(toneLevel(), ac.currentTime, 0.03); if (name === 'ref') flash = { text: `A = ${refHz()} HZ`, until: performance.now() + 700 }; return; }
  if (track >= 0) song.params[track][name] = value; else song.master[name] = value;
  send({ type: 'param', track, name, value });
  saveMetaSoon();
}

// ------------------------------------------------------------------ assets
// a picture: if it doesn't come within four seconds (or fails), asked for once more, past the phone's cache; if it
// still doesn't come, an empty one stands in, so the machine starts all the same
const blank = (() => { const c = document.createElement('canvas'); c.width = c.height = 1; return c; })();
const loadOnce = (url, ms) => new Promise((res) => {
  const i = new Image(); const t = setTimeout(() => res(null), ms);
  i.onload = () => { clearTimeout(t); res(i); }; i.onerror = () => { clearTimeout(t); res(null); }; i.src = url;
});
const load = async (src) => (await loadOnce(ASSETS + src + '?v=' + BUILD, 4000)) || (await loadOnce(ASSETS + src + '?v=' + BUILD + '&r=' + Date.now(), 5000)) || blank;
async function fetchJSON(url) {
  for (let k = 0; k < 3; ++k) {
    try {
      const c = new AbortController(), t = setTimeout(() => c.abort(), 5000);
      const r = await fetch(url + (k ? '&r=' + Date.now() : ''), { signal: c.signal }); clearTimeout(t);
      if (r.ok) return await r.json();
    } catch (e) {}
  }
  throw new Error('layout');
}
const BUILD = (document.querySelector('meta[name=build]') || {}).content || 'dev';
async function loadAssets() {
  const lay = await fetchJSON(ASSETS + 'layout.json?v=' + BUILD);
  const want = ['bg-p1.jpg', 'bg-p2.jpg', 'bg-p3.jpg', 'bg-p5.jpg', 'fadercap.png', 'tuner-face.png', 'lamp-on.png', 'lamp-off.png', 'sample-face.png', 'piano-up.webp', 'piano-down.webp'];
  lay.pages.p1.cassette.looks.forEach((l, t) => {
    want.push(`cassette-${t}-A.webp`, `cassette-${t}-B.webp`, `hub-${t}.png`);
  });
  for (const n of new Set(INSTRUMENTS.flatMap((i) => i.strings))) want.push(`skey-${noteName(n)}-up.png`, `skey-${noteName(n)}-down.png`);
  for (const p of ['p1', 'p2', 'p3', 'p5']) {
    const P = lay.pages[p];
    for (const k of P.keys) want.push(`key-${p}-${k.id}-up.png`, `key-${p}-${k.id}-down.png`);
    for (const k of P.knobs) want.push(k.strip + '.webp');
    (P.tapes || []).forEach((_, i) => want.push(`tape-${p}-${i}.png`));
    if (P.counter) want.push(`drum-strip-${p}.png`, `drum-shade-${p}.png`, `counter-${p}.png`);
  }
  await Promise.all([...new Set(want)].map(async (n) => { img[n] = await load(n); }));
  layout = lay;   // (drawing starts once everything is here)
  // the rack's pictures follow quietly, after the machine is up
  const later = ['bg-p4.jpg', 'rack.webp', 'key-p4-back-up.png', 'key-p4-back-down.png'];
  lay.pages.p4.rack.cells.forEach((_, t) => later.push(`spine-${t}.webp`, `cassette-big-${t}.webp`));
  for (const k of lay.pages.p4.rack.keys) later.push(`key-p4-${k.id}-up.png`, `key-p4-${k.id}-down.png`);
  Promise.all(later.map(async (n) => { img[n] = await load(n); })).then(() => { rackReady = true; }).catch(() => {});
  await document.fonts.load('bold 12px "Old Standard"').catch(() => {});
}

// ------------------------------------------------------------------ what each control is
const P = () => layout.pages['p' + page];
const knobParam = (id) => {
  if (page === 3) return [-2, id];
  if (page === 5) return smpKnob(id) ? [-3, id] : [smp.track, id];   // (the sound's own; reverb, echo, time: its track's)
  if (page === 1) {
    if (id.startsWith('gain')) return [+id.slice(4), 'gain'];
    if (id === 'pitch' || id === 'plate') return [-1, id];
  }
  return [current, id];
};
const faderParam = (id) => id === 'master' ? [-1, 'master'] : id === 'fader' ? [current, 'fader'] : [+id.slice(5), 'fader'];
const getParam = ([t, n]) => t === -3 ? smp[n] : t === -2 ? tuner[n] : t >= 0 ? song.params[t][n] : song.master[n];

function keyLit(id) {
  if (id.startsWith('rec') && id.length === 4) return armed === +id[3];
  if (id === 'play') return tape.playing && !tape.recording;
  if (id === 'rec') return tape.recording;
  if (id === 'rew') return tape.wind < 0;
  if (id === 'ffw') return tape.wind > 0;
  if (page === 5) {
    if (id === 'sample') return sampling;
    if (id === 'loop') return smp.loop;
    if (id[0] === 't' && id.length === 2) return smp.track === +id[1];
  }
  if (id[0] === 't' && id.length === 2) return current === +id[1];
  if (id[0] === 'i' && id.length === 2) return tuner.inst === +id[1];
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
  if (id === 'back') { if (page === 3) leaveTuner(); if (page === 5) leaveSampler(); lifted = -1; page = 1; return; }
  if (id === 'rack') { if (!rackReady) { flash = { text: 'THE RACK IS STILL LOADING', until: performance.now() + 1200 }; return; } lifted = -1; page = 4; return; }
  if (id === 'tuner') { page = 3; enterTuner(); return; }
  if (id === 'sampler') { page = 5; enterSampler(); return; }
  if (page === 5) {
    if (id === 'sample') { if (sampling) stopSampling(); else startSampling(); return; }
    if (id === 'loop') { smp.loop = !smp.loop; saveSmp(); sendSmp(); return; }
    if (id.startsWith('dir-')) { smp.dir = (smp.dir + 1) % 3; saveSmp(); sendSmp(); return; }   // FWD, REV, ALT, round
    if (id === 'octdn' || id === 'octup') { smp.octave = Math.max(-2, Math.min(2, smp.octave + (id === 'octup' ? 1 : -1))); saveSmp(); return; }
    if (id[0] === 't' && id.length === 2) { smp.track = +id[1]; saveSmp(); sendSmp(); armed = smp.track; send({ type: 'arm', track: smp.track }); return; }
    if (id === 'rec') {   // (straight from the sampler: no microphone needed)
      if (armed !== smp.track) { armed = smp.track; send({ type: 'arm', track: smp.track }); }
      if (song.params[armed].phoneMic !== false) setParam(armed, 'phoneMic', false);
      send({ type: 'rec' }); return;
    }
  }
  if (id[0] === 'i' && id.length === 2) { stopTone(); tuner.inst = +id[1]; saveTuner(); reading = null; return; }
  if (id[0] === 't' && id.length === 2) { current = +id[1]; return; }
  if (id === 'rec') {
    if (armed < 0) {
      if (page === 2) { if (!(await openMic())) return; armed = current; send({ type: 'arm', track: current }); }   // (on a track's own page: that track)
      else { flash = { text: 'ARM A TRACK FIRST', until: performance.now() + 1400 }; return; }
    }
    if (!(await openMic())) return;
    if (armed >= 0 && (song.params[armed].phoneMic !== false) !== (inputKind === 'phone')) setParam(armed, 'phoneMic', inputKind === 'phone');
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
let wasIpad = IPAD;
function resize() {
  // (the screen changed shape, from a phone's to an iPad's or back, as in Split View: start again, with the other set)
  const nowIpad = new URLSearchParams(location.search).get('ipad') !== null ? IPAD : Math.max(innerWidth, innerHeight) / Math.min(innerWidth, innerHeight) < 1.75;
  if (nowIpad !== wasIpad && started && !(tape && tape.recording)) { wasIpad = nowIpad; location.reload(); return; }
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
const DIRS = ['dir-fwd', 'dir-rev', 'dir-alt'];
function drawKey(p, k) {
  if (k.id.startsWith('dir-') && k.id !== DIRS[smp.dir]) return;   // (one key, drawn as the mode it is in)
  const pressed = pointerKey === k.id || (k.id.startsWith('dir-') && pointerKey && pointerKey.startsWith('dir-'));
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
  const a = C.area, sideB = tape.side === 'B', look = song.cassette || 0, colours = C.looks[look] || C.looks[0];
  const sx = flipAnim > 0 ? Math.abs(Math.cos(flipAnim * Math.PI)) : 1;   // turning over
  ctx.save();
  if (sx < 1) { const cx = a[0] + a[2] / 2; ctx.translate(cx, 0); ctx.scale(Math.max(0.02, sx), 1); ctx.translate(-cx, 0); }
  ctx.drawImage(img[`cassette-${look}-${sideB ? 'B' : 'A'}.webp`], a[0], a[1], a[2], a[3]);
  // the tape packs and the reels, in the label's window
  const rw = C.rw, total = Math.max(60, tape.length + 30), done = Math.min(1, tape.pos / total);
  const fills = sideB ? [done, 1 - done] : [1 - done, done];
  ctx.save(); ctx.beginPath(); ctx.roundRect(rw[0], rw[1], rw[2], rw[3], 2.5); ctx.clip();
  if (!colours.loop) C.hubs.forEach((h, i) => {
    const R = rw[3] * (0.55 + 0.55 * fills[i]);
    const g = ctx.createRadialGradient(h[0], h[1], 0, h[0], h[1], R);
    g.addColorStop(0, colours.packA); g.addColorStop(1, colours.packB);
    ctx.fillStyle = g; ctx.beginPath(); ctx.arc(h[0], h[1], R, 0, Math.PI * 2); ctx.fill();
    ctx.strokeStyle = 'rgba(255,255,255,0.05)'; ctx.lineWidth = 0.4;
    for (let rr = R * 0.5; rr < R; rr += 1.6) { ctx.beginPath(); ctx.arc(h[0], h[1], rr, 0, Math.PI * 2); ctx.stroke(); }
  });
  ctx.restore();
  if (colours.loop) drawLoopThreading(look, C.sh, C.hubArea[2] / (2 * C.sh[3] * 0.123 + 4) || 1, tapeTravel);
  else {
    const hub = img[`hub-${look}.png`], ha = C.hubArea;
    C.hubs.forEach((h, i) => {
      ctx.save(); ctx.translate(h[0], h[1]); ctx.rotate(reelAngle + i * 0.5);
      ctx.drawImage(hub, ha[0], ha[1], ha[2], ha[3]); ctx.restore();
    });
  }
  // the song, in pen on the label's line
  if (song.name) {
    const k = C.win[3] / 112;   // (the cassette's own scale)
    ctx.save(); ctx.translate(C.lab[0] + 7 * k, C.ly - 1 * k); ctx.rotate(-0.025);
    ctx.fillStyle = '#1d2c58'; ctx.font = `${(10 * k).toFixed(1)}px "Noteworthy", "Marker Felt", "Comic Sans MS", cursive`; ctx.textBaseline = 'bottom';
    ctx.fillText(song.name, 0, 0, C.lab[2] - 14 * k); ctx.restore();
  }
  // the glass
  if (!colours.loop) { ctx.fillStyle = 'rgba(255,255,255,0.08)'; ctx.fillRect(rw[0], rw[1], rw[2], rw[3] * 0.35); }
  const w = C.sh, g = ctx.createLinearGradient(w[0], w[1], w[0] + w[2] * 0.45, w[1] + w[3]);
  g.addColorStop(0, 'rgba(255,255,255,0.12)'); g.addColorStop(1, 'rgba(255,255,255,0)');
  ctx.fillStyle = g; ctx.beginPath(); ctx.roundRect(w[0], w[1], w[2], w[3], 4 * C.win[3] / 112); ctx.fill();
  ctx.restore();
}

// a loop cassette, as it is threaded (threading.js): the tape round its parts, each roller and reel turning the way
// the tape wraps it and as fast as it passes (a part the tape does not touch stands still)
function drawLoopThreading(look, S, hubScale, travel) {
  const th = threadingFor(look); if (!th) return;
  const geom = threadGeom(th, S);
  drawLoopTape(ctx, geom, { width: 1.3 * S[3] / 143 });
  const hub = img[`hub-${look}.png`];
  for (const id of Object.keys(geom.parts)) {
    const p = geom.parts[id], ang = partAngle(geom, id, travel);
    if (p.kind === 'reel') {
      const w = (p.R + 2 * S[3] / 143) * 2;
      ctx.save(); ctx.translate(p.cx, p.cy); ctx.rotate((ang || 0) + (id === 'reelR' ? 0.5 : 0));
      ctx.drawImage(hub, -w / 2, -w / 2, w, w); ctx.restore();
    } else if (p.kind === 'roller') drawRoller(ctx, p.cx, p.cy, p.R, (ang || 0) + p.x * 7, ROLLER_TAB[look]);
  }
}

function draw(now) {
  requestAnimationFrame(draw);   // (first: whatever happens in one picture, the next one comes)
  try { drawFrame(now); } catch (e) { if (!drawErr) { drawErr = true; console.error(e); } }
}
let drawErr = false, started = false;
function drawFrame(now) {
  // the reels turn with the tape
  let dp = tape.pos - lastPos; lastPos = tape.pos;
  if (tape.loop && Math.abs(dp) > tape.loop / 2) dp -= Math.sign(dp) * tape.loop;   // (a loop coming round: no jump)
  reelAngle += dp * 2.4;
  tapeTravel += dp * 2.4 * 17.65;   // (how far the tape has run, in the plate's units: as a reel's rim moves)
  if (flipAnim > 0) { flipAnim += 0.06; if (flipAnim >= 1) flipAnim = 0; }
  ctx.setTransform(1, 0, 0, 1, 0, 0);
  ctx.fillStyle = '#0c0f0d'; ctx.fillRect(0, 0, canvas.width, canvas.height);
  if (!layout) return;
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
  } else if (page === 3) {
    drawTuner(Pg, now);
  } else if (page === 5) {
    drawSampler(Pg);
  } else if (page === 4) {
    drawRack(Pg);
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
    ctx.fillText(IPAD ? 'TURN THE IPAD ON ITS SIDE' : 'TURN THE PHONE ON ITS SIDE', innerWidth / 2, innerHeight / 2); ctx.textAlign = 'start';
  }
}

// ------------------------------------------------------------------ touch
// a double tap puts a knob or fader back where it started: faders and Gain at 0 dB, EQ and Pan in the middle,
// Drive, Comp and Reverb off, Pitch at normal speed
// (the speed knob's curve, as the tape machine has it)
const speedOf = (v) => v >= 0.5 ? 1 + 0.24 * (v - 0.5) : 1 - 0.96 * Math.pow((0.5 - v) / 0.5, 1.6);
let smpSaveT = 0; const saveSmpSoon = () => { clearTimeout(smpSaveT); smpSaveT = setTimeout(saveSmp, 400); };
const home = { attack: 0.1, release: 0.45, ref: 0.5, tone: 0.4, echo: 0, time: 0.4, gain: 0.5, drive: 0, comp: 0, high: 0.5, mid: 0.5, freq: 0.5, low: 0.5, reverb: 0, pan: 0.5, fader: 0.82, plate: 0.5, pitch: 0.5, master: 0.82 };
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
  if (!layout || !started) return;
  const pt = toPlate(e), Pg = P();
  wakeAudio();
  for (const k of Pg.keys) if (inRect(pt, k.r, 4)) {
    pointerKey = k.id;
    if (k.id !== 'rew' && k.id !== 'ffw') setTimeout(() => { if (pointerKey === k.id) pointerKey = null; }, 160);
    else { canvas.setPointerCapture(e.pointerId); held = { id: k.id, play: tape.playing && !tape.recording }; }
    pressKey(k.id); return;
  }
  if (page === 3) {
    const sk = stringKeys(Pg).find((k) => inRect(pt, k.r, 4));
    if (sk) { pointerKey = 's' + sk.i; setTimeout(() => { if (pointerKey === 's' + sk.i) pointerKey = null; }, 160); toggleTone(sk.i); return; }
  }
  if (page === 4) { rackTouch(pt, Pg); return; }
  if (page === 5 && samplerDown(pt, e, Pg)) return;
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
  } else if (page === 2 && inRect(pt, Pg.tapes[0].area)) renameTrack(current);
});
function renameTrack(i) {
  const n = prompt(`Track ${i + 1}:`, song.names[i] || '');
  if (n !== null) { song.names[i] = n.trim().slice(0, 14); saveMetaSoon(); }
}
canvas.addEventListener('pointermove', (e) => {
  if (page === 5 && layout) samplerMove(toPlate(e), e, P());
  if (!drag || e.pointerId !== drag.id) return;
  const dy = (drag.y - e.clientY) / scale;
  const v = Math.max(0, Math.min(1, drag.v + dy / (drag.kind === 'knob' ? 170 : drag.len)));
  setParam(drag.param[0], drag.param[1], v);
});
const endDrag = (e) => { samplerUp(e); if (drag && e.pointerId === drag.id) drag = null; releaseHeld(); };
canvas.addEventListener('pointerup', endDrag); canvas.addEventListener('pointercancel', endDrag);

// ------------------------------------------------------------------ the tuner (page 3)
// It listens all the time: the pitch is found from the microphone (YIN), the nearest string of the chosen instrument
// lights by itself and the needle shows how far off it is. A string key plays that string's reference tone, only
// when tapped (tap again to stop). While the tone plays the microphone rests, so the phone plays it through its speaker.
const NOTE = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const noteName = (m) => NOTE[((m % 12) + 12) % 12] + (Math.floor(m / 12) - 1);
const INSTRUMENTS = [
  { name: 'Guitar', strings: [40, 45, 50, 55, 59, 64] },   // E2 A2 D3 G3 B3 E4
  { name: 'Bass', strings: [28, 33, 38, 43] },             // E1 A1 D2 G2
  { name: 'Ukulele', strings: [67, 60, 64, 69] },          // G4 C4 E4 A4
  { name: 'Violin', strings: [55, 62, 69, 76] },           // G3 D4 A4 E5
];
const tuner = Object.assign({ inst: 0, ref: 0.5, tone: 0.4 }, (() => { try { return JSON.parse(localStorage.getItem('tape244.tuner')) || {}; } catch (e) { return {}; } })());
const saveTuner = () => localStorage.setItem('tape244.tuner', JSON.stringify(tuner));
const refHz = () => Math.round(432 + 16 * tuner.ref);         // 432..448, 440 in the middle
const midiHz = (m) => refHz() * Math.pow(2, (m - 69) / 12);
const toneLevel = () => 0.32 * tuner.tone * tuner.tone;   // (the overtones make it louder than the level says)
const toneOctave = () => tuner.inst === 1 ? 2 : 1;          // the bass's reference tones sound an octave up
let analyser = null, analysedSrc = null, inTuner = false, lastDetect = 0;
let reading = null;        // { f, m, string, note, cents, at }
let hist = [], needle = -50, tone = null;

function stringKeys(Pg) {
  const S = Pg.strings, list = INSTRUMENTS[tuner.inst].strings, n = list.length;
  const x0 = (S.plateW - (n * S.w + (n - 1) * S.gap)) / 2;
  return list.map((m, i) => ({ i, m, r: [x0 + i * (S.w + S.gap), S.y, S.w, S.h] }));
}
function enterTuner() { inTuner = true; reading = null; hist = []; openMic(); }
function leaveTuner() {
  inTuner = false; stopTone();
  if (analyser && analysedSrc) { try { analysedSrc.disconnect(analyser); } catch (e) {} }
  analysedSrc = null;
  restMic();
}
// the microphone off while nothing needs it (no armed track, not listening): the phone's sound goes back to its speaker
function restMic() {
  if (armed >= 0 || !mic) return;
  sessionTo('auto');
  try { if (micSource) micSource.disconnect(); } catch (e) {}
  try { mic.getTracks().forEach((t) => t.stop()); } catch (e) {}
  mic = null; micSource = null; analysedSrc = null;
}
function listen() {
  if (!ac || !micSource || tone) return false;
  if (!analyser || analyser.context !== ac) { analyser = ac.createAnalyser(); analyser.fftSize = 4096; analysedSrc = null; }
  if (analysedSrc !== micSource) { micSource.connect(analyser); analysedSrc = micSource; }
  return true;
}
const buf = new Float32Array(4096);
let work = new Float32Array(4096), diff = new Float32Array(2048);
// YIN, on the signal taken down to a rate that suits the instrument
function detect() {
  analyser.getFloatTimeDomainData(buf);
  const list = INSTRUMENTS[tuner.inst].strings;
  const lo = midiHz(Math.min(...list)) * 0.6, hi = midiHz(Math.max(...list)) * 2.4;
  const dec = lo < 60 ? 4 : 2, sr = ac.sampleRate / dec, n = Math.floor(buf.length / dec);
  let rms = 0;
  for (let i = 0; i < n; ++i) { let a = 0; for (let k = 0; k < dec; ++k) a += buf[i * dec + k]; work[i] = a / dec; rms += work[i] * work[i]; }
  rms = Math.sqrt(rms / n);
  if (rms < 0.0025) return 0;
  const tauMax = Math.min(Math.floor(sr / lo), Math.floor(n / 2)), tauMin = Math.max(2, Math.floor(sr / hi)), W = n - tauMax;
  if (diff.length < tauMax + 2) diff = new Float32Array(tauMax + 2);
  let run = 0; diff[0] = 1;
  for (let t = 1; t <= tauMax; ++t) {
    let d = 0; for (let i = 0; i < W; ++i) { const e = work[i] - work[i + t]; d += e * e; }
    run += d; diff[t] = run > 0 ? d * t / run : 1;
  }
  let tau = -1;
  for (let t = tauMin; t < tauMax; ++t) if (diff[t] < 0.15) { while (t + 1 < tauMax && diff[t + 1] < diff[t]) ++t; tau = t; break; }
  if (tau < 0) { let best = 1; for (let t = tauMin; t < tauMax; ++t) if (diff[t] < best) { best = diff[t]; tau = t; } if (best > 0.35) return 0; }
  const a = diff[tau - 1], b = diff[tau], c = diff[tau + 1] ?? b, den = a - 2 * b + c;
  const t = tau + (den > 0 ? 0.5 * (a - c) / den : 0);
  return sr / t;
}
function updateReading(now) {
  if (now - lastDetect < 45 || !listen()) return;
  lastDetect = now;
  const f = detect();
  if (!f) { if (reading && now - reading.at > 1200) { reading = null; hist = []; } return; }
  const m = 69 + 12 * Math.log2(f / refHz());
  if (hist.length && Math.abs(m - hist[hist.length - 1]) > 0.7) hist = [];   // a new note: start again
  hist.push(m); if (hist.length > 5) hist.shift();
  const mm = [...hist].sort((p, q) => p - q)[Math.floor(hist.length / 2)];
  const list = INSTRUMENTS[tuner.inst].strings;
  let si = 0; list.forEach((s, i) => { if (Math.abs(mm - s) < Math.abs(mm - list[si])) si = i; });
  const near = Math.abs(mm - list[si]) < 0.75;
  const target = near ? list[si] : Math.round(mm);
  reading = { f: midiHz(mm), m: mm, string: near ? si : -1, note: target, cents: (mm - target) * 100, at: now, steady: hist.length >= 3 };
}
function toggleTone(i) {
  wakeAudio();
  if (tone && tone.i === i) { stopTone(); return; }
  stopTone();
  if (!ac) return;
  restMic();
  const m = INSTRUMENTS[tuner.inst].strings[i];
  const osc = ac.createOscillator(), gain = ac.createGain();
  // rich in overtones, so the note is heard even where a phone's speaker cannot play its fundamental; the bass's
  // strings an octave up (E1 at 41 Hz is below what the speaker can make at all)
  const imag = new Float32Array([0, 1, 0.8, 0.6, 0.45, 0.32, 0.22, 0.15, 0.1, 0.06]), real = new Float32Array(imag.length);
  osc.setPeriodicWave(ac.createPeriodicWave(real, imag));
  osc.frequency.value = midiHz(m) * toneOctave();
  gain.gain.value = 0; gain.gain.setTargetAtTime(toneLevel(), ac.currentTime, 0.02);
  osc.connect(gain).connect(ac.destination); osc.start();
  tone = { i, osc, gain, timer: setTimeout(stopTone, 20000) };
  reading = null; hist = [];
}
function stopTone() {
  if (!tone) return;
  const t = tone; tone = null; clearTimeout(t.timer);
  try { t.gain.gain.setTargetAtTime(0, ac.currentTime, 0.03); t.osc.stop(ac.currentTime + 0.2); } catch (e) {}
  if (inTuner) openMic(true);   // (and listen again)
}
function drawTuner(Pg, now) {
  if (inTuner) updateReading(now);
  const T = Pg.tuner, face = T.face, r = reading;
  // the strings: the one being played lights by itself; the one sounding its tone stays down
  for (const k of stringKeys(Pg)) {
    ctx.fillStyle = 'rgba(0,0,0,0.55)'; ctx.beginPath(); ctx.roundRect(k.r[0] - 1.8, k.r[1] - 1.8, k.r[2] + 3.6, k.r[3] + 3.6, 5.5); ctx.fill();
    const lit = tone ? tone.i === k.i : (r && r.string === k.i) || pointerKey === 's' + k.i;
    const s = img[`skey-${noteName(k.m)}-${lit ? 'down' : 'up'}.png`], pad = Pg.strings.pad;
    ctx.drawImage(s, k.r[0] - pad, k.r[1] - pad, s.width / 3, s.height / 3);
  }
  ctx.drawImage(img['tuner-face.png'], T.area[0], T.area[1], T.area[2], T.area[3]);
  const cx = face[0] + face[2] / 2, bottom = face[1] + face[3];
  ctx.save(); ctx.beginPath(); ctx.rect(face[0], face[1], face[2], face[3]); ctx.clip();
  ctx.fillStyle = '#1d1a16'; ctx.textBaseline = 'middle';
  if (tone) {   // the reference tone's note, while it sounds
    const m = INSTRUMENTS[tuner.inst].strings[tone.i];
    drawNote(NOTE[((m % 12) + 12) % 12], Math.floor(m / 12) - 1, cx, bottom, toneOctave() > 1 ? `REFERENCE, AN OCTAVE UP  ·  ${(midiHz(m) * 2).toFixed(1)} HZ` : `REFERENCE  ·  ${midiHz(m).toFixed(1)} HZ`);
  } else if (r) {
    drawNote(NOTE[((r.note % 12) + 12) % 12], Math.floor(r.note / 12) - 1, cx, bottom, `${r.f.toFixed(1)} HZ` + (refHz() !== 440 ? `  ·  A = ${refHz()}` : ''));
  } else {
    ctx.font = '10px "Old Standard", Georgia, serif'; ctx.textAlign = 'center';
    ctx.fillText(tone ? '' : (refHz() !== 440 ? `PLAY A STRING  ·  A = ${refHz()}` : 'PLAY A STRING'), cx, bottom - 10);
  }
  // the needle: damped, as a real meter's; at rest on the left when nothing is heard
  const goal = tone ? -50 : r ? Math.max(-52, Math.min(52, r.cents)) : -50;
  needle += (goal - needle) * (r && !tone ? 0.22 : 0.08);
  const [px, py] = T.pivot, at = (c, rad) => { const a = c / 50 * T.span; return [px + Math.sin(a) * rad, py - Math.cos(a) * rad]; };
  const tip = at(needle, T.R + 2), base = at(needle, T.R - face[3] * 1.2);
  ctx.lineCap = 'round';
  ctx.strokeStyle = 'rgba(0,0,0,0.18)'; ctx.lineWidth = 1.6; ctx.beginPath(); ctx.moveTo(base[0] + 1.5, base[1] + 1.5); ctx.lineTo(tip[0] + 1.5, tip[1] + 1.5); ctx.stroke();
  ctx.strokeStyle = '#141210'; ctx.lineWidth = 1.4; ctx.beginPath(); ctx.moveTo(base[0], base[1]); ctx.lineTo(tip[0], tip[1]); ctx.stroke();
  ctx.restore();
  // the glass
  const g = ctx.createLinearGradient(face[0], face[1], face[0] + face[2] * 0.5, bottom);
  g.addColorStop(0, 'rgba(255,255,255,0.16)'); g.addColorStop(1, 'rgba(255,255,255,0)');
  ctx.fillStyle = g; ctx.fillRect(face[0], face[1], face[2], face[3]);
  ctx.strokeStyle = 'rgba(0,0,0,0.25)'; ctx.lineWidth = 1; ctx.strokeRect(face[0], face[1], face[2], face[3]);
  // in tune: within 3 cents, held steady
  const inTune = !tone && r && r.steady && Math.abs(r.cents) < 3 && Math.abs(needle - r.cents) < 2;
  const L = T.lamp; ctx.drawImage(img[inTune ? 'lamp-on.png' : 'lamp-off.png'], L[0], L[1], L[2], L[3]);
}
function drawNote(letter, octave, cx, bottom, line) {
  ctx.font = 'bold 54px "Old Standard", Georgia, serif'; ctx.textAlign = 'center';
  const y = bottom - 46, w = ctx.measureText(letter).width;
  ctx.fillText(letter, cx - 6, y);
  ctx.font = 'bold 18px "Old Standard", Georgia, serif'; ctx.textAlign = 'left';
  ctx.fillText(String(octave), cx - 6 + w / 2 + 3, y + 14);
  ctx.font = '10px "Old Standard", Georgia, serif'; ctx.textAlign = 'center';
  ctx.fillText(line, cx, bottom - 10);
  ctx.textAlign = 'start';
}

// ------------------------------------------------------------------ the cassette rack (page 4)
// every cassette stands in the rack, the one in the machine missing; tap one to take it out and look at it,
// then put it back or load it. Each has its own sound (applied as the tape plays: nothing is printed).
let rackReady = false, lifted = -1;
const isLoop = (t) => !!(layout && layout.pages.p1.cassette.looks[t] || {}).loop;
const noisesOf = (t) => { try { const n = JSON.parse(localStorage.getItem('tape244.noises') || '{}'); return n[t] !== false; } catch (e) { return true; } };
function setNoises(t, on) {
  let n = {}; try { n = JSON.parse(localStorage.getItem('tape244.noises') || '{}'); } catch (e) {}
  n[t] = on; localStorage.setItem('tape244.noises', JSON.stringify(n));
  if ((song.cassette || 0) === t) send({ type: 'noises', on });
}
const ABOUT = [
  ['TYPE I, NORMAL BIAS.', 'WARM AND ROUND:', "THE TAPE-244'S OWN SOUND."],
  ['TYPE II, CHROME.', 'A TOUCH BRIGHTER', 'AND TIGHTER.'],
  ['TYPE IV, METAL.', 'OPEN AND CLEAN,', 'THE MOST HEADROOM.'],
  ['A BARGAIN-BIN C-90.', 'DULL ON TOP, THIN,', 'IT WOBBLES. LO-FI.'],
  ['CHROME. BRIGHT,', 'WITH A LITTLE', 'FORWARD MIDDLE.'],
  ['NORMAL BIAS.', 'WARM, WITH A', 'ROUNDER BOTTOM.'],
  ['CHROME. AIRY ON TOP,', 'A LIGHTER LOW END.'],
  ['WORN OUT. THE DULLEST,', 'IT WOBBLES, DROPS OUT', 'AND CRUNCHES. LO-FI.'],
  ['COFFEE-STAINED. MUFFLED,', 'IT WOBBLES AND DROPS', 'OUT NOW AND THEN. LO-FI.'],
  ['METAL. PUNCHY', 'AND CLEAR.'],
  ['NORMAL BIAS. DARK AND', 'VINTAGE, SATURATES', 'A LITTLE SOONER.'],
  ['AN ENDLESS LOOP, 4 SECONDS.', 'LAYERS PILE UP AS IT GOES', 'ROUND, EACH WEARING A LITTLE.'],
  ['AN ENDLESS LOOP, 10 SECONDS.', 'LAYERS PILE UP AS IT GOES', 'ROUND, EACH WEARING A LITTLE.'],
  ['AN ENDLESS LOOP, 30 SECONDS.', 'LAYERS PILE UP AS IT GOES', 'ROUND, EACH WEARING A LITTLE.'],
];
function drawRack(Pg) {
  const R = Pg.rack, a = R.area, loaded = song.cassette || 0;
  ctx.drawImage(img['rack.webp'], a[0], a[1], a[2], a[3]);
  R.cells.forEach((c, t) => {
    if (t === loaded || t === lifted) return;   // (the one in the machine, and the one in your hand)
    ctx.drawImage(img[`spine-${t}.webp`], c.area[0], c.area[1], c.area[2], c.area[3]);
  });
  if (lifted < 0) return;
  ctx.fillStyle = 'rgba(12,16,13,0.72)'; ctx.fillRect(0, 70, 836, H - 2 * PLATE - 70);
  const b = R.big; ctx.drawImage(img[`cassette-big-${lifted}.webp`], b[0], b[1], b[2], b[3]);
  if (isLoop(lifted)) {   // (its shell: the cassette's own proportions within the picture's margin)
    const wx = b[0] + 12, wy = b[1] + 12, ww = b[2] - 24, wh = b[3] - 24, k = wh / 112;
    drawLoopThreading(lifted, [wx + 3 * k, wy + 2.5 * k, ww - 6 * k, wh - 5 * k], 1, 0);
  }
  const look = layout.pages.p1.cassette.looks[lifted];
  ctx.fillStyle = '#e9e1c3'; ctx.textBaseline = 'middle'; ctx.textAlign = 'left';
  const [tx, ty] = R.text || [40, 120], nk = R.keys.find((k) => k.id === 'noises');
  ctx.font = 'bold 22px "Old Standard", Georgia, serif'; ctx.fillText(look.name, tx, ty + 14, 250);
  ctx.font = '11px "Old Standard", Georgia, serif';
  (ABOUT[lifted] || []).forEach((line, i) => ctx.fillText(line, tx, ty + 43 + i * 16, 250));
  if (isLoop(lifted)) {
    ctx.fillStyle = 'rgba(233,225,195,0.7)'; ctx.font = '9px "Old Standard", Georgia, serif';
    ctx.fillText('THE SPLICE TICKING, THE MOTOR', tx, nk ? nk.r[1] + nk.r[3] + 12 : 268, 250);
  }
  for (const k of R.keys) {
    if (k.id === 'noises' && !isLoop(lifted)) continue;
    ctx.fillStyle = 'rgba(0,0,0,0.55)'; ctx.beginPath(); ctx.roundRect(k.r[0] - 1.8, k.r[1] - 1.8, k.r[2] + 3.6, k.r[3] + 3.6, 5.5); ctx.fill();
    const down = k.id === 'noises' ? noisesOf(lifted) : pointerKey === k.id;
    const sp = img[`key-p4-${k.id}-${down ? 'down' : 'up'}.png`];
    ctx.drawImage(sp, k.r[0] - k.pad, k.r[1] - k.pad, sp.width / 3, sp.height / 3);
  }
}
function rackTouch(pt, Pg) {
  const R = Pg.rack;
  if (lifted >= 0) {
    const k = R.keys.find((k) => (k.id !== 'noises' || isLoop(lifted)) && inRect(pt, k.r, 4));
    if (k && k.id === 'noises') { setNoises(lifted, !noisesOf(lifted)); return; }
    if (k) { pointerKey = k.id; setTimeout(() => { if (pointerKey === k.id) pointerKey = null; }, 160); }
    if (k && k.id === 'load') {
      song.cassette = lifted; send({ type: 'cassette', index: lifted }); send({ type: 'noises', on: noisesOf(lifted) }); saveMeta();
      setTimeout(() => { lifted = -1; page = 1; }, 180);
      return;
    }
    if (k || (!inRect(pt, R.big) && !inRect(pt, [30, 120, 260, 160]))) setTimeout(() => { lifted = -1; }, k ? 160 : 0);   // PUT IT BACK (or a tap beside it)
    return;
  }
  const t = R.cells.findIndex((c, i) => i !== (song.cassette || 0) && inRect(pt, c.cell));
  if (t >= 0) lifted = t;
}

// ------------------------------------------------------------------ the sampler (page 5)
// SAMPLE takes a few seconds from the input (the microphone it records with); its root note is found by the tuner's
// pitch finder, so the keys play in tune. The keys play it (up to 8 notes); what is played is heard through the
// chosen track's channel (so its reverb and echo too, which are that track's own and not printed), and REC puts it on
// that track, straight from the sampler (no delay to take out). The sound is kept on this phone between visits.
const smp = Object.assign({ attack: 0.1, release: 0.45, tune: 0.5, start: 0, end: 1, loop: false, dir: 0, octave: 0, root: 57, track: 0 },
  (() => { try { return JSON.parse(localStorage.getItem('tape244.sampler')) || {}; } catch (e) { return {}; } })());
const saveSmp = () => localStorage.setItem('tape244.sampler', JSON.stringify(smp));
let smpBuf = null, smpPeaks = null, smpSr = 48000, sampling = false, samplingTimer = 0, smpMicOpened = false;
const pressed = new Map();   // pointer id -> the note it holds
let trimDrag = null;
let smpResentAt = 0;
function restoreSampler(port) {
  smpResentAt = performance.now();
  const post = port ? (m) => port.postMessage(m) : send;
  if (smpBuf) post({ type: 'sample-buf', data: smpBuf, sr: smpSr });
  if (page === 5) post({ type: 'sampler', on: true, track: smp.track, root: smp.root, start: smp.start, end: smp.end, loop: smp.loop, dir: smp.dir, attack: smp.attack, release: smp.release, tune: smp.tune });
}
const sendSmp = () => send({ type: 'sampler', on: page === 5, track: smp.track, root: smp.root, start: smp.start, end: smp.end, loop: smp.loop, dir: smp.dir, attack: smp.attack, release: smp.release, tune: smp.tune });
function peaksOf(b) { const n = 200, out = new Float32Array(n), step = b.length / n; for (let i = 0; i < n; ++i) { let a = 0; for (let k = Math.floor(i * step); k < Math.floor((i + 1) * step); ++k) a = Math.max(a, Math.abs(b[k])); out[i] = a; } return out; }
// the root: the pitch of the steady part of the sound, by the tuner's method (YIN), as the nearest note
function rootOf(b, sr) {
  let loud = 0, at = 0; const w = 2048;
  for (let i = Math.floor(0.05 * sr); i + w < b.length; i += w) { let e = 0; for (let k = 0; k < w; ++k) e += b[i + k] * b[i + k]; if (e > loud) { loud = e; at = i; } }
  const n = 4096, x = b.subarray(at, Math.min(b.length, at + n)); if (x.length < n) return smp.root;
  const tauMin = Math.floor(sr / 1500), tauMax = Math.floor(sr / 40), W = n - tauMax, d = new Float32Array(tauMax + 2);
  let run = 0; d[0] = 1;
  for (let t = 1; t <= tauMax; ++t) { let s = 0; for (let i = 0; i < W; ++i) { const e = x[i] - x[i + t]; s += e * e; } run += s; d[t] = run > 0 ? s * t / run : 1; }
  let tau = -1; for (let t = tauMin; t < tauMax; ++t) if (d[t] < 0.15) { while (t + 1 < tauMax && d[t + 1] < d[t]) ++t; tau = t; break; }
  if (tau < 0) return smp.root;
  const f = sr / tau; return Math.round(69 + 12 * Math.log2(f / 440));
}
async function loadSample() {
  if (smpBuf) return;
  try {
    const a = await tx('audio', 'readonly', (s) => s.get('sampler'));
    if (a && a.data) { smpBuf = Float32Array.from(a.data, (v) => v / 32768); smpSr = a.sr; smpPeaks = peaksOf(smpBuf); send({ type: 'sample-buf', data: smpBuf, sr: smpSr }); }
  } catch (e) {}
}
async function enterSampler() {
  await loadSample(); sendSmp();
  if (smp.track >= 0 && armed !== smp.track) { armed = smp.track; send({ type: 'arm', track: smp.track }); }
}
function leaveSampler() {
  for (const n of pressed.values()) send({ type: 'note-off', note: n }); pressed.clear();
  if (sampling) stopSampling();
  send({ type: 'sampler', on: false });
  if (smpMicOpened) { smpMicOpened = false; restMic(); }
}
async function startSampling() {
  if (!(await openMic())) return;
  smpMicOpened = true; sampling = true; send({ type: 'sample-rec', on: true });
  samplingTimer = setTimeout(stopSampling, 8000);   // (8 seconds at most)
}
function stopSampling() { clearTimeout(samplingTimer); if (!sampling) return; sampling = false; send({ type: 'sample-rec', on: false }); }
async function sampled(m) {
  smpBuf = m.data; smpSr = m.sr; smpPeaks = peaksOf(smpBuf);
  smp.root = rootOf(smpBuf, smpSr); smp.start = 0; smp.end = 1; saveSmp(); sendSmp();
  flash = { text: 'SAMPLED: ROOT ' + noteName(smp.root), until: performance.now() + 1600 };
  const q = Int16Array.from(smpBuf, (v) => Math.max(-32767, Math.min(32767, Math.round(v * 32767))));
  try { await tx('audio', 'readwrite', (s) => s.put({ data: q, sr: smpSr }, 'sampler')); } catch (e) {}
}
// the keys: 15 white keys from C (C3, an octave up or down with OCT), the black ones over them
function pianoNote(pt, S) {
  const [x0, y0, w, h] = S.piano, ww = w / S.whites; if (pt.x < x0 || pt.x > x0 + w || pt.y < y0 || pt.y > y0 + h) return null;
  const base = 48 + 12 * smp.octave, WHITE = [0, 2, 4, 5, 7, 9, 11], SHARP_AFTER = [0, 1, 3, 4, 5];
  if (pt.y < y0 + h * 0.6) {   // a black key?
    for (let k = 0; k < S.whites - 1; ++k) if (SHARP_AFTER.includes(k % 7)) {
      const cx = x0 + (k + 1) * ww; if (Math.abs(pt.x - cx) < ww * 0.3) return base + 12 * Math.floor(k / 7) + WHITE[k % 7] + 1;
    }
  }
  const k = Math.min(S.whites - 1, Math.floor((pt.x - x0) / ww)); return base + 12 * Math.floor(k / 7) + WHITE[k % 7];
}
function keyRect(note, S) {   // where a note's key is drawn, and whether it is black
  const [x0, y0, w, h] = S.piano, ww = w / S.whites, rel = note - (48 + 12 * smp.octave), o = Math.floor(rel / 12), pc = ((rel % 12) + 12) % 12;
  const WHITE = [0, 2, 4, 5, 7, 9, 11], wi = WHITE.indexOf(pc);
  if (wi >= 0) return { black: false, r: [x0 + (o * 7 + wi) * ww, y0 - 3, ww, h + 3] };
  const k = o * 7 + WHITE.indexOf(pc - 1); return { black: true, r: [x0 + (k + 1) * ww - ww * 0.3 - 1, y0 - 1, ww * 0.6 + 3, h * 0.6 + 4] };
}
function samplerDown(pt, e, Pg) {
  const S = Pg.sampler, W = S.wave;
  if (smpBuf && pt.y >= W[1] - 10 && pt.y <= W[1] + W[3] + 4 && pt.x >= W[0] - 8 && pt.x <= W[0] + W[2] + 8) {   // a trim marker
    const xs = W[0] + smp.start * W[2], xe = W[0] + smp.end * W[2];
    trimDrag = { which: Math.abs(pt.x - xs) < Math.abs(pt.x - xe) ? 'start' : 'end', id: e.pointerId };
    canvas.setPointerCapture(e.pointerId); samplerMove(pt, e, Pg); return true;
  }
  const n = pianoNote(pt, S); if (n === null) return false;
  if (smpBuf && tape.smp === false) restoreSampler();   // (the machine lost the sound: given again, before the note)
  if (!smpBuf) { flash = { text: 'TAP SAMPLE FIRST', until: performance.now() + 1400 }; return true; }
  pressed.set(e.pointerId, n); send({ type: 'note-on', note: n }); canvas.setPointerCapture(e.pointerId); return true;
}
function samplerMove(pt, e, Pg) {
  const S = Pg.sampler;
  if (trimDrag && e.pointerId === trimDrag.id) {
    const v = Math.max(0, Math.min(1, (pt.x - S.wave[0]) / S.wave[2]));
    if (trimDrag.which === 'start') smp.start = Math.min(v, smp.end - 0.02); else smp.end = Math.max(v, smp.start + 0.02);
    sendSmp(); return;
  }
  if (!pressed.has(e.pointerId)) return;
  const n = pianoNote(pt, S), was = pressed.get(e.pointerId);   // (a finger sliding along the keys plays each one it reaches)
  if (n !== null && n !== was) { send({ type: 'note-off', note: was }); send({ type: 'note-on', note: n }); pressed.set(e.pointerId, n); }
}
function samplerUp(e) {
  if (trimDrag && e.pointerId === trimDrag.id) { trimDrag = null; saveSmp(); }
  if (pressed.has(e.pointerId)) { send({ type: 'note-off', note: pressed.get(e.pointerId) }); pressed.delete(e.pointerId); }
}
function drawSampler(Pg) {
  const S = Pg.sampler, a = S.area, f = S.face, W = S.wave, ink = '#2a2116';
  ctx.drawImage(img['sample-face.png'], a[0], a[1], a[2], a[3]);
  ctx.save(); ctx.beginPath(); ctx.rect(f[0], f[1], f[2], f[3]); ctx.clip();
  ctx.fillStyle = 'rgba(42,33,22,0.18)'; ctx.fillRect(W[0], W[1] + W[3] / 2 - 0.3, W[2], 0.6);
  if (smpPeaks) {
    ctx.fillStyle = 'rgba(42,33,22,0.85)';
    const bw = W[2] / smpPeaks.length;
    smpPeaks.forEach((p, i) => { const hh = Math.max(0.6, p * W[3] * 0.62); ctx.fillRect(W[0] + i * bw, W[1] + W[3] / 2 - hh / 2, Math.max(0.6, bw * 0.8), hh); });
    const xs = W[0] + smp.start * W[2], xe = W[0] + smp.end * W[2];
    ctx.fillStyle = 'rgba(220,203,156,0.7)'; ctx.fillRect(W[0], W[1], xs - W[0], W[3]); ctx.fillRect(xe, W[1], W[0] + W[2] - xe, W[3]);
    ctx.fillStyle = '#d2601e';
    for (const x of [xs, xe]) { ctx.fillRect(x - 0.6, W[1] - 4, 1.2, W[3] + 8); ctx.beginPath(); ctx.moveTo(x - 4, W[1] - 6); ctx.lineTo(x + 4, W[1] - 6); ctx.lineTo(x, W[1] - 1); ctx.fill(); }
    // the playheads: one for each note sounding, moving the way it plays,
    // fading as the note fades. Between the engine's reports (30 a second) each moves on by its own speed, kept
    // within the markers
    if (tape.smpV && tape.smpV.length) {
      const dt = Math.min(0.06, (performance.now() - lastStateAt) / 1000);
      for (const [p0, v, env] of tape.smpV) {
        const p = Math.max(smp.start, Math.min(smp.end, p0 + v * dt)), x = W[0] + p * W[2], a = Math.min(1, env * 1.4);
        ctx.fillStyle = `rgba(42,33,22,${0.9 * a})`; ctx.fillRect(x - 0.7, W[1] - 2, 1.4, W[3] + 4);
      }
    }
  }
  ctx.fillStyle = ink; ctx.textBaseline = 'middle';
  ctx.font = 'bold 9px "Old Standard", Georgia, serif'; ctx.textAlign = 'left';
  ctx.fillText(sampling ? 'SAMPLING…' : smpBuf ? 'ROOT ' + noteName(smp.root) : 'TAP SAMPLE TO TAKE A SOUND', f[0] + 10, f[1] + f[3] - 7);
  ctx.font = '9px "Old Standard", Georgia, serif'; ctx.textAlign = 'right';
  if (smpBuf) ctx.fillText(((smp.end - smp.start) * smpBuf.length / smpSr).toFixed(1) + ' S', f[0] + f[2] - 10, f[1] + f[3] - 7);
  if (smp.octave) { ctx.textAlign = 'center'; ctx.fillText('OCTAVE ' + (smp.octave > 0 ? '+' : '') + smp.octave, f[0] + f[2] / 2, f[1] + f[3] - 7); }
  ctx.textAlign = 'start';
  const g = ctx.createLinearGradient(f[0], f[1], f[0] + f[2] / 2, f[1] + f[3]); g.addColorStop(0, 'rgba(255,255,255,0.16)'); g.addColorStop(1, 'rgba(255,255,255,0)');
  ctx.fillStyle = g; ctx.fillRect(f[0], f[1], f[2], f[3]);
  ctx.restore();
  // the keys: as they are, then each pressed one from the picture of them all pressed (white first, then the black over them)
  const pa = S.pianoArea, up = img['piano-up.webp'], down = img['piano-down.webp'];
  ctx.drawImage(up, pa[0], pa[1], pa[2], pa[3]);
  const notes = [...new Set(pressed.values())].map((n) => ({ n, ...keyRect(n, S) })).filter((k) => k.r[0] >= S.piano[0] - 1 && k.r[0] < S.piano[0] + S.piano[2]);
  const from = (pic, r) => { ctx.save(); ctx.beginPath(); ctx.rect(r[0], r[1], r[2], r[3]); ctx.clip(); ctx.drawImage(pic, pa[0], pa[1], pa[2], pa[3]); ctx.restore(); };
  for (const k of notes) if (!k.black) from(down, k.r);
  if (notes.some((k) => !k.black)) for (let n = 48 + 12 * smp.octave; n < 48 + 12 * smp.octave + 25; ++n) { const k = keyRect(n, S); if (k.black) from(notes.some((q) => q.n === n) ? down : up, k.r); }
  for (const k of notes) if (k.black) from(down, k.r);
}
const smpKnob = (id) => ['attack', 'release', 'tune'].includes(id);

// ------------------------------------------------------------------ songs
const songsEl = document.getElementById('songs');
async function showInputs() {
  const row = document.getElementById('inputs'); if (!row) return;
  row.innerHTML = '<span class="label">INPUT</span>';
  const list = await listInputs(), mine = localStorage.getItem('tape244.input') || 'auto';
  const add = (label, key, on) => {
    const b = document.createElement('button'); b.textContent = label; if (on) b.className = 'on';
    b.onclick = async () => {
      localStorage.setItem('tape244.input', key);
      if (mic) {   // (the new input straight away, and shown once it is open)
        try { if (micSource) micSource.disconnect(); } catch (e) {}
        try { mic.getTracks().forEach((t) => t.stop()); } catch (e) {}
        micSource = null; mic = null;
        await openMic(true);
      }
      showInputs();
    };
    row.appendChild(b);
  };
  add('AUTO', 'auto', mine === 'auto');
  for (const d of list) add(d.kind === 'phone' ? "PHONE'S MIC" : d.label.toUpperCase().slice(0, 28), d.label, mine === d.label);
  const note = document.createElement('span'); note.className = 'label';
  note.textContent = inputName ? ' NOW: ' + (inputKind === 'phone' ? "THE PHONE'S MIC" : inputName.toUpperCase()) : '';
  row.appendChild(note);
}
async function openSongs() {
  showInputs();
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
const loopSamples = () => { const lk = (layout.pages.p1.cassette.looks[song.cassette || 0] || {}).loop; return lk ? Math.round(lk * ac.sampleRate) : 0; };
async function printOffline(tracks, only) {
  const n = Math.max(...tracks.map((t) => t.length));
  const sr = ac.sampleRate, rate = speedOf(song.master.pitch), LL = loopSamples();
  const once = Math.round(LL / rate);   // (a loop: one time round, at the speed it plays)
  const len = LL ? 2 * once : Math.ceil(n / rate) + sr * 3;   // (three seconds for the echoes and the plate to ring out)
  const off = new OfflineAudioContext(2, len, sr);
  await off.audioWorklet.addModule('tape-worklet.js?v=' + BUILD);
  const nd = new AudioWorkletNode(off, 'tape-machine', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2],
    processorOptions: { offline: true, play: true, only, song: { tracks, params: song.params, master: song.master, side: song.side, bRegions: [], cassette: song.cassette || 0, noises: noisesOf(song.cassette || 0) } } });
  nd.connect(off.destination);
  const b = await off.startRendering();
  if (LL) return [b.getChannelData(0).slice(once, 2 * once), b.getChannelData(1).slice(once, 2 * once)];   // exactly one loop, seamless
  return [b.getChannelData(0), b.getChannelData(1)];
}
const rawStems = () => localStorage.getItem('tape244.rawStems') === '1';
async function exportStems() {
  await wakeAudio();
  const d = await requestDump([0, 1, 2, 3]);
  const n = loopSamples() || Math.max(...d.tracks.map((t) => t.length));
  if (!Math.max(...d.tracks.map((t) => t.length))) { alert('Nothing on the tape yet.'); return; }
  const files = [];
  const name = (i, tag) => `${safe(song.name)} - ${i + 1} ${safe(song.names[i] || 'Track')}${tag}.wav`;
  if (rawStems()) {   // the takes as recorded: mono, dry, at the tape's own speed
    d.tracks.forEach((t, i) => { if (!t.length) return; const full = new Int16Array(n); full.set(t.subarray(0, n)); files.push(new File([wav([full], ac.sampleRate)], name(i, ' raw'), { type: 'audio/wav' })); });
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

// ---- the screen stays on while the machine is open (else the phone locks, and a locked phone stops the tape).
// iPhone grants this only after a touch, and may let go of it: so it is asked for again at every touch until it
// holds, and again whenever it is let go. Should it be refused, a tiny silent video playing on a loop keeps the
// screen on instead (the old way, and a sure one).
let wakeSentinel = null, wakeVideo = null, wakeAsking = false;
async function keepAwake() {
  if (document.visibilityState !== 'visible' || wakeAsking) return;
  if (wakeSentinel && !wakeSentinel.released) return;
  if (navigator.wakeLock) {
    wakeAsking = true;
    try {
      wakeSentinel = await navigator.wakeLock.request('screen');
      wakeSentinel.addEventListener('release', () => { wakeSentinel = null; if (document.visibilityState === 'visible') setTimeout(keepAwake, 500); });
      if (wakeVideo) wakeVideo.pause();
      return;
    } catch (e) { wakeSentinel = null; } finally { wakeAsking = false; }
  }
  if (!wakeVideo) {
    wakeVideo = document.createElement('video');
    Object.assign(wakeVideo, { muted: true, loop: true, playsInline: true, src: 'keepawake.mp4' });
    wakeVideo.setAttribute('playsinline', ''); wakeVideo.setAttribute('muted', '');
    wakeVideo.style.cssText = 'position:fixed;width:1px;height:1px;opacity:0.01;pointer-events:none;left:0;top:0';
    document.body.appendChild(wakeVideo);
  }
  if (wakeVideo.paused) wakeVideo.play().catch(() => {});
}
document.addEventListener('pointerdown', () => keepAwake(), { capture: true, passive: true });

// (for the tests)
window.__t244 = { ipad: IPAD, get engineId() { return engineGen; }, soundMoved: () => soundMoved(), get started() { return started; }, rebuild: () => rebuildAudio(), get held() { return [...pressed.values()]; }, get smp() { return smp; }, get sampleLen() { return smpBuf ? smpBuf.length : 0; }, get awake() { return !!(wakeSentinel && !wakeSentinel.released) || !!(wakeVideo && !wakeVideo.paused); }, get lifted() { return lifted; }, get rackReady() { return rackReady; }, get reading() { return reading; }, get page() { return page; }, get toneOn() { return tone ? tone.i : -1; }, get audio() { return ac ? ac.state : 'none'; }, get song() { return song; }, get tape() { return tape; }, get armed() { return armed; }, dump: (t) => requestDump([t]).then((d) => Array.from(d.tracks[0].slice(0, d.tracks[0].length))) };

// ------------------------------------------------------------------ start
(async () => {
  resize(); addEventListener('resize', resize);
  requestAnimationFrame(draw);
  // the storage and the pictures at the same time; and if the machine isn't up after twenty seconds, start again
  const watchdog = setTimeout(() => { if (!layout || !started) startAgain(layout ? 'songs' : 'pictures'); }, 20000);
  const assets = loadAssets().catch(() => startAgain('layout'));
  db = await openDB();
  await assets;
  const id = localStorage.getItem('tape244.song');
  const songs = await allSongs();
  const s = songs.find((x) => x.id === id) || songs.sort((a, b) => b.modified - a.modified)[0];
  if (s) song = Object.assign(newSong(), s); else await saveMeta();
  song.params = song.params.map((p) => Object.assign(defaultTrack(), p));
  localStorage.setItem('tape244.song', song.id);
  started = true; clearTimeout(watchdog);
  keepAwake(); document.addEventListener('visibilitychange', () => {
    keepAwake();
    if (document.visibilityState === 'hidden') { send({ type: 'stop' }); stopTone(); saveMeta(); }
    else if (ac) { ac.resume().catch(() => {}); checkMic(); }
  });
  if (navigator.mediaDevices) navigator.mediaDevices.addEventListener('devicechange', soundMoved);
  if (navigator.audioSession) {   // (iOS 17+: the sound taken away and given back, a route change among them)
    let was = navigator.audioSession.state;
    navigator.audioSession.addEventListener('statechange', () => { const now = navigator.audioSession.state; if (was === 'interrupted' && now !== 'interrupted') soundMoved(); was = now; });
  }
  if ('serviceWorker' in navigator) navigator.serviceWorker.register('sw.js').catch(() => {});
})();
