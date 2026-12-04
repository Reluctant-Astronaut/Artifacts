/*
 * Deck RA-1 — Mac bridge (Reluctant Astronaut · Artifacts)
 * Serves the transport panel to the iPhone and turns taps into MIDI for Cubase.
 *
 * Creates two virtual MIDI ports (no IAC setup needed):
 *   "RA Deck"          bridge -> Cubase   (button presses)
 *   "RA Deck Feedback" Cubase -> bridge   (lamp states, the display's texts, the fader and pan)
 *
 * To the app over the WebSocket (/ws), JSON:
 *   {t:'cc', cc, v}     a key (7-bit), both ways; CC 80 / 81 from Cubase are the selected channel's meters (left / right)
 *   {t:'cc14', cc, v}   the fader (70) and pan (71), 0..16383, both ways (MIDI: 14-bit pitch bend on channel 1 and 2);
 *                       the channel screen: EQ band frequencies 72-75 and gains 76-79, send levels 80-82 (pitch bend on channels 3-13)
 *   {t:'time', s}       the song position
 *   {t:'text', k, s}    the display: 3 track name, 4 volume, 5 pan, 7 sends on ('10100000'), 8 the time format,
 *                       9 MONO / STEREO, 10 the channel's kind as Cubase names it,
 *                       11 the secondary time display, 12 its format, 13 the meter check (raw and Cubase's dB);
 *                       the channel screen: 0x20-0x2F the EQ bands' texts (frequency, gain, Q, type), 0x30-0x32 insert names,
 *                       0x33-0x35 send names, 0x36-0x38 send levels, 0x39 the script's report
 *   {t:'status', midi, cubase}
 *   {t:'cal', pts}      the fader's scale as Cubase really has it: [[position 0..16383, dB], ...], learned as the fader moves
 */
'use strict';

const http = require('http');
const fs = require('fs');
const path = require('path');
const os = require('os');
const { WebSocketServer } = require('ws');

const PORT = Number(process.env.DECK_PORT || 8080);
const PUBLIC = path.join(__dirname, 'public');
const CHANNEL = 0; // MIDI channel 1
const DEMO = process.env.DECK_DEMO === '1';   // test without Cubase: the bridge answers as Cubase would

// ---------- MIDI ----------
let midiOut = null, midiIn = null, midiOk = false;
try {
  const midi = require('@julusian/midi');
  midiOut = new midi.Output();
  midiOut.openVirtualPort('RA Deck');
  midiIn = new midi.Input();
  midiIn.ignoreTypes(false, true, true); // keep sysex (time display), drop clock + active sensing
  midiIn.openVirtualPort('RA Deck Feedback');
  midiIn.on('message', (_dt, msg) => onMidiFromCubase(msg));
  midiOk = true;
} catch (err) {
  console.error('\n  ! MIDI not available: ' + err.message);
  console.error('    The panel will load, but nothing reaches Cubase. (The MIDI module in bridge/node_modules did not load.)\n');
}

// What Cubase last told us, so a freshly opened iPhone shows the right lamps at once.
const lampState = {};
let lastTime = null;
const texts = {};          // the display's last texts, by type
const msb = {}, lsb = {};  // halves of the 14-bit fader and pan
const cc14State = {};

// ---------- The fader's scale, learned from Cubase ----------
// Cubase doesn't publish its volume curve, but it tells us the dB of every position the fader reaches.
// Each pair is kept (one per 1/256 of the travel, the latest wins) and saved, so the Deck's dB marks sit where Cubase puts them.
const CAL_DIR = path.join(os.homedir(), 'Library', 'Application Support', 'Deck RA-1');
const CAL_FILE = path.join(CAL_DIR, 'fader-scale.json');
let cal = {};
try { cal = JSON.parse(fs.readFileSync(CAL_FILE, 'utf8')) || {}; } catch (e) {}
let volPos = null, volPosAt = 0, calTimer = null;
function noteVolPos(v) { volPos = v; volPosAt = Date.now(); }
function calPoints() { return Object.keys(cal).map(Number).sort((a, b) => a - b).map(b => cal[b]); }
// Cubase may send a new track's volume text just before its fader position, or just after: a text waits 60 ms
// for a position from Cubase, and is paired with that if one comes, otherwise with the position it arrived at.
let pendingText = null;
function heardVolText(text) {
  if (pendingText) { clearTimeout(pendingText.timer); learn(pendingText.text, pendingText.pos); }
  const p = { text, pos: volPos };
  p.timer = setTimeout(() => { if (pendingText === p) { pendingText = null; learn(p.text, p.pos); } }, 60);
  pendingText = p;
}
function heardVolPosFromCubase(v) {
  if (pendingText) { clearTimeout(pendingText.timer); const t = pendingText.text; pendingText = null; learn(t, v); }
}
function learn(dbText, pos) {
  const m = /^\s*([+-]?\d+(?:[.,]\d+)?)/.exec(dbText || '');
  if (!m || pos === null || pos === undefined || Date.now() - volPosAt > 1500) return;
  const db = parseFloat(m[1].replace(',', '.'));
  if (!isFinite(db) || db < -100 || db > 12) return;
  const bin = pos >> 6;
  if (cal[bin] && cal[bin][0] === pos && cal[bin][1] === db) return;
  cal[bin] = [pos, db];
  if (!calTimer) calTimer = setTimeout(() => {   // tell the app, and save, at most twice a second
    calTimer = null;
    broadcast({ t: 'cal', pts: calPoints() });
    fs.mkdir(CAL_DIR, { recursive: true }, () => fs.writeFile(CAL_FILE, JSON.stringify(cal), () => {}));
  }, 500);
}
let cubaseSeen = 0; // timestamp of the last message from Cubase

function onMidiFromCubase(msg) {
  cubaseSeen = Date.now();
  const status = msg[0];
  if ((status & 0xf0) === 0xe0 && (status & 0x0f) <= 12) {   // the fader, pan, EQ and send levels: pitch bend on channels 1-13
    const base = 70 + (status & 0x0f), val = (msg[2] << 7) | msg[1];
    if (base === 70) { noteVolPos(val); heardVolPosFromCubase(val); }
    if (cc14State[base] === val) return;
    cc14State[base] = val;
    return broadcast({ t: 'cc14', cc: base, v: val });
  }
  if ((status & 0xf0) === 0xb0) {
    const cc = msg[1], v = msg[2];
    if (cc !== 80 && cc !== 81) lampState[cc] = v;
    broadcast({ t: 'cc', cc, v });
  } else if (status === 0xf0 && msg[1] === 0x7d && msg[2] === 0x52 && msg[3] === 0x41) {
    // F0 7D 'R' 'A' <type> <ascii...> F7
    const type = msg[4];
    const text = Buffer.from(msg.slice(5, msg.length - 1)).toString('latin1');
    if (type === 0x01) { lastTime = text; broadcast({ t: 'time', s: text }); }
    if (type === 0x02) { sendStatus(); const v = text.replace(/^hello\s*/, '') || 'old'; if (texts[14] !== v) { texts[14] = v; broadcast({ t: 'text', k: 14, s: v }); } } // hello from the Cubase script (with its version)
    if (type === 0x04) heardVolText(text.trim());
    if (type === 0x0a && texts[10] !== text.trim()) console.log('  Selected: "' + (texts[3] || '') + '", channel kind "' + text.trim() + '"');
    if ((type >= 0x03 && type <= 0x0d) || (type >= 0x20 && type <= 0x3f)) { texts[type] = text.trim(); broadcast({ t: 'text', k: type, s: texts[type] }); }
  }
}

function sendCC14(cc, v) {
  v = Math.max(0, Math.min(16383, v | 0));
  if (cc === 70) { noteVolPos(v); cc14State[70] = v; }
  if (DEMO) return demoCubase14(cc, v);
  if (!midiOk) return;
  midiOut.sendMessage([0xe0 | (cc - 70), v & 0x7f, v >> 7]);
}

function sendCC(cc, v) {
  if (DEMO) return demoCubase(cc, v);
  if (!midiOk) return;
  midiOut.sendMessage([0xb0 | CHANNEL, cc & 0x7f, v & 0x7f]);
}

// Demo: the channel EQ's types per band (a guess at Cubase's lists)
const DEMO_TYPES = [['Parametric I', 'Parametric II', 'Low Shelf I', 'Low Shelf II', 'Low Shelf III', 'Low Shelf IV', 'High Pass I', 'High Pass II'],
  ['Parametric I', 'Parametric II'], ['Parametric I', 'Parametric II'],
  ['Parametric I', 'Parametric II', 'High Shelf I', 'High Shelf II', 'High Shelf III', 'High Shelf IV', 'Low Pass I', 'Low Pass II']];
// Demo: Play and Record latch, Stop clears them, Rewind/Forward follow the finger
const demoState = { 23: 0, 24: 0 };
function demoCubase(cc, v) {
  const echo = (c, val) => onMidiFromCubase([0xb0, c, val]);
  if (cc === 119) return sysex(0x02, 'hello demo');
  if (cc === 65 && v === 127) { demoSecs = !demoSecs; sysex(0x08, demoSecs ? 'Seconds' : 'Bars+Beats'); return; }
  if (v !== 127 && cc !== 20 && cc !== 21 && !(cc >= 85 && cc <= 93)) return;
  if (cc === 23) { demoState[23] = demoState[23] ? 0 : 127; echo(23, demoState[23]); }
  else if (cc === 24) { demoState[24] = demoState[24] ? 0 : 127; echo(24, demoState[24]); if (demoState[24]) { demoState[23] = 127; echo(23, 127); } }
  else if (cc === 22) { demoState[23] = demoState[24] = 0; echo(23, 0); echo(24, 0); }
  else if (cc === 20 || cc === 21) echo(cc, v);
  else if ([25, 26, 41, 58, 59, 63, 64, 102, 103, 104, 105, 107, 108, 109, 110, 111, 112].indexOf(cc) >= 0) { demoState[cc] = demoState[cc] ? 0 : 127; echo(cc, demoState[cc]); }
  else if (cc >= 85 && cc <= 88) { const L = DEMO_TYPES[cc - 85], i = Math.min(L.length - 1, Math.floor(v / 128 * L.length)); echo(cc, v); sysex(0x2c + cc - 85, L[i]); }
  else if (cc >= 90 && cc <= 93) { echo(cc, v); sysex(0x28 + cc - 90, (0.5 * Math.pow(24, v / 127)).toFixed(2)); }
  else if (cc === 61 || cc === 62) { demoTrack = (demoTrack + (cc === 62 ? 1 : DEMO_TRACKS.length - 1)) % DEMO_TRACKS.length; demoTexts(); }
}
// Demo: a handful of tracks, a running clock, a meter that moves while playing
// [name, fader, pan, stereo, sends on]
const DEMO_TRACKS = [['Kick', 0.70, 0.5, 0, '00000000'], ['Bass DI', 0.66, 0.5, 0, '00000000'], ['Lead Vox', 0.72, 0.42, 0, '10100000'],
  ['Gtr L', 0.6, 0.2, 0, '01000000'], ['Keys', 0.64, 0.62, 1, '11000000'], ['Drums Grp', 0.7, 0.5, 1, '00000000']];
let demoSecs = false, demoTrack = 2, demoPos = 0, demoMono = { same: 0, apart: 0 };
const sysex = (type, s) => onMidiFromCubase([0xf0, 0x7d, 0x52, 0x41, type].concat(Array.from(Buffer.from(s, 'latin1'))).concat([0xf7]));
// (a made-up curve, deliberately unlike the app's first guess, so the learning can be seen)
function volText(p) { const db = p >= 0.7 ? (p - 0.7) / 0.3 * 6 : p <= 0.001 ? -Infinity : 40 * Math.log10(p / 0.7); return db === -Infinity ? '-oo' : (db > 0 ? '+' : '') + db.toFixed(2) + ' dB'; }
function panText(p) { const v = Math.round((p - 0.5) * 200); return v === 0 ? 'C' : (v < 0 ? 'L ' + (-v) : 'R ' + v); }
function demoTexts() {
  const t = DEMO_TRACKS[demoTrack];
  sysex(0x03, t[0]);
  demoCubase14(70, Math.round(t[1] * 16383)); demoCubase14(71, Math.round(t[2] * 16383));
  sysex(0x07, t[4]);
  sysex(0x0a, t[0] === 'Keys' ? 'Instrument' : /Grp$/.test(t[0]) ? 'Group' : 'Audio');
  sysex(0x09, '');
  demoMono = { same: 0, apart: 0 };
}
function demoCubase14(cc, v) {
  const t = DEMO_TRACKS[demoTrack];
  const n = v / 16383;
  if (cc >= 72 && cc <= 75) { const f = 20 * Math.pow(1000, Math.pow(n, 1.25)); /* a scale unlike the app's first guess, so its learning shows */ sysex(0x20 + cc - 72, f >= 1000 ? (f / 1000).toFixed(2) + ' kHz' : f.toFixed(0) + ' Hz'); }
  if (cc >= 76 && cc <= 79) sysex(0x24 + cc - 76, (n * 48 - 24 > 0 ? '+' : '') + (n * 48 - 24).toFixed(1) + ' dB');
  if (cc >= 80 && cc <= 82) sysex(0x36 + cc - 80, (n <= 0.001 ? '-oo' : (40 * Math.log10(n / 0.75)).toFixed(1)) + ' dB');
  if (cc === 70) { t[1] = v / 16383; sysex(0x04, volText(t[1])); }
  if (cc === 71) { t[2] = v / 16383; sysex(0x05, panText(t[2])); }
  onMidiFromCubase([0xe0 | (cc - 70), v & 0x7f, v >> 7]);
}
if (DEMO) {
  setTimeout(() => {
    sysex(0x08, 'Bars+Beats'); demoTexts();
    // the channel screen: a vocal's EQ, three inserts, three sends
    [[56.6, 4.3, 0, 'High Pass I'], [217.8, 2.1, 2.2, 'Parametric II'], [966, 2.6, 0.9, 'Parametric II'], [3857, 2.0, 12, 'High Shelf I']].forEach((b, i) => {
      demoCubase14(72 + i, Math.round(Math.pow(Math.log(b[0] / 20) / Math.log(1000), 0.8) * 16383)); demoCubase14(76 + i, Math.round((b[1] + 24) / 48 * 16383));
      const qv = Math.round(Math.log(Math.max(0.5, b[2]) / 0.5) / Math.log(24) * 127); onMidiFromCubase([0xb0, 90 + i, qv]); sysex(0x28 + i, b[2].toFixed(2));
      sysex(0x2c + i, b[3]); demoState[102 + i] = 127; onMidiFromCubase([0xb0, 102 + i, 127]);
    });
    ['Equanimity', 'Kintsugi', 'Pro-Q 3'].forEach((n, i) => sysex(0x30 + i, n));
    ['Duality FX', 'Anemoia FX', 'Vox Bus'].forEach((n, i) => sysex(0x33 + i, n));
    [0.68, 0.55, 0.72].forEach((l, i) => demoCubase14(80 + i, Math.round(l * 16383)));
    [110, 112].forEach(c => { demoState[c] = 127; onMidiFromCubase([0xb0, c, 127]); });
    sysex(0x39, 'demo');
  }, 300);
  setInterval(() => {
    if (demoState[23]) demoPos += 0.05;
    const beats = demoPos * 2, bar = Math.floor(beats / 4) + 1, beat = Math.floor(beats % 4) + 1, six = Math.floor((beats * 4) % 4) + 1;
    const sec = demoPos * 1.0;
    if (!demoSecs) sysex(0x01, bar + '. ' + beat + '. ' + six + '.   0');
    else sysex(0x01, Math.floor(sec / 3600) + ':' + String(Math.floor(sec / 60) % 60).padStart(2, '0') + ':' + String(Math.floor(sec) % 60).padStart(2, '0') + '.' + String(Math.floor(sec * 1000) % 1000).padStart(3, '0'));
    const t = DEMO_TRACKS[demoTrack];
    const lvl = demoState[23] ? 0.55 + 0.25 * Math.abs(Math.sin(demoPos * 3.1)) * Math.random() + 0.1 * t[1] : 0;
    const r = !demoState[23] ? 0 : t[3] ? Math.max(0, lvl - 0.08 + 0.16 * Math.random()) : 0;   // a mono track has no right meter
    onMidiFromCubase([0xb0, 80, Math.round(lvl * 127)]);
    onMidiFromCubase([0xb0, 81, Math.round(r * 127)]);
    if (lvl > 0) { if (r === 0) demoMono.same++; else demoMono.apart++; }
    if (demoMono.same + demoMono.apart === 40) sysex(0x09, demoMono.same > 12 ? 'MONO' : 'STEREO');
  }, 50);
}

// ---------- HTTP ----------
const TYPES = {
  '.html': 'text/html; charset=utf-8', '.js': 'application/javascript', '.css': 'text/css',
  '.png': 'image/png', '.jpg': 'image/jpeg', '.ttf': 'font/ttf', '.json': 'application/json',
  '.webmanifest': 'application/manifest+json', '.svg': 'image/svg+xml'
};
const server = http.createServer((req, res) => {
  let p = decodeURIComponent(req.url.split('?')[0]);
  if (p === '/') p = '/index.html';
  const file = path.normalize(path.join(PUBLIC, p));
  if (!file.startsWith(PUBLIC)) { res.writeHead(403); return res.end(); }
  fs.readFile(file, (err, data) => {
    if (err) { res.writeHead(404); return res.end('not found'); }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store, must-revalidate' });   // the iPad must never show an old panel
    res.end(data);
  });
});

// ---------- WebSocket ----------
const wss = new WebSocketServer({ server, path: '/ws' });
function broadcast(obj) {
  const s = JSON.stringify(obj);
  wss.clients.forEach(c => { if (c.readyState === 1) c.send(s); });
}
function cubaseAlive() { return Date.now() - cubaseSeen < 6000; }
function sendStatus(ws) {
  const msg = { t: 'status', midi: midiOk, cubase: cubaseAlive() };
  if (ws) ws.send(JSON.stringify(msg)); else broadcast(msg);
}

wss.on('connection', ws => {
  console.log('  iPhone connected');
  sendStatus(ws);
  Object.keys(lampState).forEach(cc => ws.send(JSON.stringify({ t: 'cc', cc: Number(cc), v: lampState[cc] })));
  if (lastTime && cubaseAlive()) ws.send(JSON.stringify({ t: 'time', s: lastTime }));
  Object.keys(cc14State).forEach(cc => ws.send(JSON.stringify({ t: 'cc14', cc: Number(cc), v: cc14State[cc] })));
  ws.send(JSON.stringify({ t: 'cal', pts: calPoints() }));
  Object.keys(texts).forEach(k => ws.send(JSON.stringify({ t: 'text', k: Number(k), s: texts[k] })));
  ws.on('message', data => {
    let m; try { m = JSON.parse(data); } catch (e) { return; }
    if (m.t === 'cc' && Number.isInteger(m.cc) && Number.isInteger(m.v)) sendCC(m.cc, m.v);
    if (m.t === 'cc14' && Number.isInteger(m.cc) && m.cc >= 70 && m.cc <= 82 && Number.isInteger(m.v)) sendCC14(m.cc, m.v);
  });
  ws.on('close', () => console.log('  iPhone disconnected'));
});

// Ping the Cubase script on CC 119 (alternating value so Cubase sees a change); it answers with a sysex hello.
let pingFlip = false;
setInterval(() => { pingFlip = !pingFlip; sendCC(119, pingFlip ? 1 : 2); }, 2000);

// Keep the LINK lamp honest.
let lastAlive = false;
setInterval(() => {
  const alive = cubaseAlive();
  if (alive !== lastAlive) { lastAlive = alive; sendStatus(); console.log(alive ? '  Cubase linked' : '  Cubase not responding'); }
}, 1000);

server.listen(PORT, '0.0.0.0', () => {
  const addrs = [];
  Object.values(os.networkInterfaces()).forEach(list => (list || []).forEach(a => {
    if (a.family === 'IPv4' && !a.internal) addrs.push(a.address);
  }));
  // The Mac's Bonjour name (e.g. Oivinds-Mac-mini.local) stays the same when the router hands out a new IP address,
  // so a Home Screen icon made from it keeps working. Use that one.
  let local = os.hostname().replace(/\.(local|home|lan)$/, '') + '.local';
  try { local = require('child_process').execSync('scutil --get LocalHostName', { stdio: ['ignore', 'pipe', 'ignore'] }).toString().trim() + '.local'; } catch (e) {}
  const best = 'http://' + local + ':' + PORT;
  console.log('\n  Reluctant Astronaut · Deck RA-1');
  console.log('  ----------------------------------------');
  console.log('  MIDI ports: ' + (midiOk ? '"RA Deck" (out)  /  "RA Deck Feedback" (in)' : (DEMO ? 'demo (no Cubase)' : 'NOT AVAILABLE')));
  console.log('  On the iPad or iPhone, open this in Safari (or point the camera at the code below):');
  console.log('     ' + best);
  addrs.forEach(a => console.log('     http://' + a + ':' + PORT + '   (if the address above doesn\'t open)'));
  try { require('qrcode-terminal').generate(best, { small: true }, q => console.log('\n' + q.replace(/^/gm, '     '))); } catch (e) {}
  console.log('  Then tap Share > Add to Home Screen. From then on, the Deck icon opens it full screen.');
  console.log('\n  Leave this window open while you work. Ctrl+C to stop.\n');
});

process.on('SIGINT', () => {
  try { midiOut && midiOut.closePort(); midiIn && midiIn.closePort(); } catch (e) {}
  process.exit(0);
});
