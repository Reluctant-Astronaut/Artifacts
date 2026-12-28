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
 *   {t:'keys', setup, catalogue, apps, shortcuts}   the iPad's KEYS screen: its pages of keys (both ways: the iPad sends a changed
 *                       setup back, the bridge keeps it and tells every other Deck), and what a key can do
 *   {t:'run', steps}    a KEYS key pressed: its steps, run here one after another ({k:'cmd', id} a Cubase command,
 *                       {k:'app', name} open an app, {k:'sc', name} run a shortcut from the Shortcuts app)
 *   {t:'keyerr', s}     a step that couldn't run (a shortcut or an app that isn't there)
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

// ---------- KEYS: the iPad's own Stream Deck ----------
// The Cubase commands a key can run are listed in the Cubase script itself (between DECK-CATALOGUE-START and -END), each
// on a note of its own: its place in the list is the note, on MIDI channel 15 for the first 128 and 16 for the next.
const { execFile } = require('child_process');
const SCRIPT_FILE = path.join(__dirname, '..', 'cubase', 'ReluctantAstronaut', 'DeckRA1', 'ReluctantAstronaut_DeckRA1.js');
let catalogue = [];
function loadCatalogue() {
  try {
    const src = fs.readFileSync(SCRIPT_FILE, 'utf8');
    const m = /DECK-CATALOGUE-START([\s\S]*?)DECK-CATALOGUE-END/.exec(src);
    const list = new Function(m[1].replace(/^\s*var\s+CATALOGUE\s*=\s*/m, 'return ').replace(/\]\s*$/, ']'))();
    // a command is known by what the Deck shows (its label), so a corrected name never loses a key
    catalogue = list.map((c, i) => ({ id: c[2] || c[1], cat: c[0], cmd: c[1], label: c[2] || c[1], note: i }));
  } catch (e) { console.error('  ! The KEYS command list could not be read from the Cubase script: ' + e.message); }
}
loadCatalogue();
// Steps saved before commands were known by their labels ('Edit/Split At Cursor'): found again by the command's name
function stepCommand(id) {
  let c = catalogue.find(x => x.id === id);
  if (c || id.indexOf('/') < 0) return c;
  const norm = (t) => String(t).toLowerCase().replace(/[^a-z0-9]/g, '');
  const OLD = { 'selectall': 'Select All', 'selectnone': 'Select None', 'locatorstoselection': 'Locators to Selection', 'exportaudiomixdown': 'Export Audio Mixdown',
    'groupchannel': 'Add Group Track', 'fxchannel': 'Add FX Track', 'instrument': 'Add Instrument Track', 'audio': 'Add Audio Track', 'rendercurrentsettings': 'Render in Place',
    'renderwithcurrentsettings': 'Render in Place', 'mastechannelsettings': 'Master Bus Channel', 'masterchannelsettings': 'Master Bus Channel', 'deactivateallsolostates': 'Unsolo All',
    'deactivateallmutestates': 'Unmute All', 'muteunmuteobjects': 'Mute / Unmute Events' };
  const n = norm(id.slice(id.indexOf('/') + 1));
  return catalogue.find(x => x.label === OLD[n]) || catalogue.find(x => norm(x.cmd) === n || norm(x.label) === n);
}
// Cubase knows its commands by names that are not always the ones its Key Commands window shows ("AddTrack", not
// "Add Track"). Its own Key Commands.xml has them all: the names in the script are checked against it, and the copy of
// the script Cubase runs is put right where they differ (Cubase then needs Reload Scripts, once).
const INSTALLED_SCRIPT = path.join(os.homedir(), 'Documents', 'Steinberg', 'Cubase', 'MIDI Remote', 'Driver Scripts', 'Local', 'ReluctantAstronaut', 'DeckRA1', 'ReluctantAstronaut_DeckRA1.js');
let scriptFixed = '';
function cubaseCommands() {
  const prefs = path.join(os.homedir(), 'Library', 'Preferences');
  let best = null;
  try {
    fs.readdirSync(prefs).filter(d => /^(Cubase|Nuendo)/.test(d)).forEach(d => {
      const f = path.join(prefs, d, 'Key Commands.xml');
      try { const st = fs.statSync(f); if (!best || st.mtimeMs > best.t) best = { f, t: st.mtimeMs }; } catch (e) {}
    });
  } catch (e) {}
  if (!best) return null;
  const xml = fs.readFileSync(best.f, 'utf8');
  // the categories, each with its commands: <item><string name="Name" value="AddTrack"/><list name="Commands">...
  const cats = {};
  const re = xml;
  const tok = /<item>|<\/item>|<list name="([^"]+)"[^>]*>|<\/list>|<string name="Name" value="([^"]*)"\s*\/>/g;
  let m, depth = 0, inCats = false, cat = null, lists = [];
  while ((m = tok.exec(re))) {
    const t = m[0];
    if (t.startsWith('<list')) { lists.push(m[1]); if (m[1] === 'Categories') inCats = true; }
    else if (t === '</list>') { const l = lists.pop(); if (l === 'Categories') inCats = false; }
    else if (!inCats) continue;
    else if (t === '<item>') depth++;
    else if (t === '</item>') depth--;
    else if (m[2] !== undefined) {
      const v = m[2].replace(/&amp;/g, '&').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&apos;/g, "'");
      if (lists[lists.length - 1] === 'Categories' && depth === 1) { cat = v; cats[cat] = cats[cat] || []; }
      else if (lists[lists.length - 1] === 'Commands' && cat) cats[cat].push(v);
    }
  }
  return Object.keys(cats).length ? { file: best.f, cats } : null;
}
function fixScriptNames() {
  try {
    const kc = cubaseCommands(); if (!kc) { console.log('  KEYS: Cubase\'s Key Commands.xml not found; the command names are used as they are'); return; }
    const norm = (t) => String(t).toLowerCase().replace(/\.\.\.|…/g, '').replace(/[^a-z0-9]/g, '');
    const catByNorm = {}; Object.keys(kc.cats).forEach(c => { catByNorm[norm(c)] = c; });
    let src = fs.readFileSync(SCRIPT_FILE, 'utf8'), changed = [], missing = [];
    catalogue.forEach(c => {
      if (c.cat === 'Deck') return;
      const cat = catByNorm[norm(c.cat)];
      const cmd = cat && (kc.cats[cat].find(x => x === c.cmd) || kc.cats[cat].find(x => norm(x) === norm(c.cmd)));
      if (!cat || !cmd) { missing.push(c.cat + ' / ' + c.cmd); return; }
      if (cat !== c.cat || cmd !== c.cmd) {
        const q = (t) => "'" + t.replace(/\\/g, '\\\\').replace(/'/g, "\\'") + "'";
        src = src.replace('[' + q(c.cat) + ', ' + q(c.cmd) + ', ' + q(c.label) + ']', '[' + q(cat) + ', ' + q(cmd) + ', ' + q(c.label) + ']');
        changed.push(c.cat + ' / ' + c.cmd + '  ->  ' + cat + ' / ' + cmd);
      }
    });
    if (missing.length) console.log('  KEYS: not in Cubase\'s list (these keys may do nothing): ' + missing.join(', '));
    if (!changed.length) return;
    console.log('  KEYS: command names put right from ' + kc.file + ':\n    ' + changed.join('\n    '));
    let old = ''; try { old = fs.readFileSync(INSTALLED_SCRIPT, 'utf8'); } catch (e) {}
    if (old !== src) {
      fs.mkdirSync(path.dirname(INSTALLED_SCRIPT), { recursive: true });
      fs.writeFileSync(INSTALLED_SCRIPT, src);
      scriptFixed = 'CUBASE: RELOAD SCRIPTS ONCE (MIDI REMOTE), FOR THE KEYS';
      setTimeout(() => { scriptFixed = ''; }, 30 * 60000);   // (said for half an hour after it was put right)
    }
  } catch (e) { console.error('  ! KEYS: the command names could not be checked: ' + e.message); }
}
fixScriptNames();
// The apps a key can open, and the shortcuts it can run, as this Mac has them (looked up again now and then)
let apps = [], shortcuts = [];
function lookAround() {
  const found = new Set();
  ['/Applications', '/Applications/Utilities', '/System/Applications', path.join(os.homedir(), 'Applications')].forEach(dir => {
    try { fs.readdirSync(dir).forEach(f => { if (f.endsWith('.app')) found.add(f.slice(0, -4)); }); } catch (e) {}
  });
  apps = Array.from(found).sort((a, b) => a.localeCompare(b));
  execFile('shortcuts', ['list'], { timeout: 8000 }, (err, out) => {
    if (!err) shortcuts = out.split('\n').map(s => s.trim()).filter(Boolean).sort((a, b) => a.localeCompare(b));
  });
}
lookAround();
setInterval(lookAround, 60000);
// The setup: three pages of 15 keys. Kept on the Mac, so every Deck shows the same and nothing is lost with the iPad.
const KEYS_FILE = path.join(CAL_DIR, 'keys.json');
const cmd = (id) => ({ k: 'cmd', id });
const DEFAULT_KEYS = {
  pages: [
    { name: 'Session', keys: [
      { label: 'INSTR TRACK', colour: 'cream', steps: [cmd('Add Instrument Track')] },
      { label: 'GROUP TRACK', colour: 'cream', steps: [cmd('Add Group Track')] },
      { label: 'DUPLICATE', colour: 'cream', steps: [cmd('Duplicate Tracks')] },
      { label: 'TIDAL', colour: 'cream', steps: [{ k: 'app', name: 'TIDAL' }] },
      null,
      { label: 'UNSOLO ALL', colour: 'red', steps: [cmd('Unsolo All')] },
      { label: 'UNMUTE ALL', colour: 'red', steps: [cmd('Unmute All')] },
      { label: 'MASTER', colour: 'red', icon: 'mixer', steps: [cmd('Master Bus Channel')] },
      { label: 'BOUNCE', colour: 'red', steps: [cmd('Select All'), cmd('Locators to Selection'), cmd('Export Audio Mixdown')] },
      null, null, null, null, null, null] },
    { name: 'Edit', keys: [
      { label: 'SPLIT', colour: 'red', steps: [cmd('Split at Cursor')] },
      { label: 'MUTE EVENT', colour: 'red', steps: [cmd('Mute / Unmute Events')] },
      { label: 'REVERSE', colour: 'red', steps: [cmd('Reverse')] },
      { label: 'RENDER', colour: 'red', steps: [cmd('Render in Place')] },
      null, null, null, null, null, null, null, null, null, null, null] },
    { name: 'Lights', keys: [
      { label: 'BRIGHT', colour: 'cream', steps: [{ k: 'sc', name: 'Studio Bright' }] },
      { label: 'RECORD', colour: 'cream', steps: [{ k: 'sc', name: 'Studio Record' }] },
      { label: 'MIX', colour: 'cream', steps: [{ k: 'sc', name: 'Studio Mix' }] },
      { label: 'EVENING', colour: 'cream', steps: [{ k: 'sc', name: 'Studio Evening' }] },
      { label: 'LIGHTS OFF', colour: 'red', steps: [{ k: 'sc', name: 'Studio Lights Off' }] },
      null, null, null, null, null, null, null, null, null, null] }
  ]
};
let keysSetup = null;
try { keysSetup = JSON.parse(fs.readFileSync(KEYS_FILE, 'utf8')); } catch (e) {}
function cleanSetup(s) {   // what the iPad sends back is checked: three pages of 15, each key a label, a colour, a symbol and its steps
  if (!s || !Array.isArray(s.pages)) return null;
  const str = (v, n) => String(v === undefined || v === null ? '' : v).slice(0, n);
  return { pages: s.pages.slice(0, 3).map(p => ({ name: str(p && p.name, 24), keys: Array.from({ length: 15 }, (_, i) => {
    const k = p && Array.isArray(p.keys) ? p.keys[i] : null;
    if (!k) return null;
    const steps = (Array.isArray(k.steps) ? k.steps : []).slice(0, 8).map(st => st && (st.k === 'cmd' ? { k: 'cmd', id: str(st.id, 120) }
      : st.k === 'app' ? { k: 'app', name: str(st.name, 120) } : st.k === 'sc' ? { k: 'sc', name: str(st.name, 120) }
      : st.k === 'hue' ? Object.assign({ k: 'hue', group: str(st.group, 8), name: str(st.name, 120) }, st.scene ? { scene: str(st.scene, 40) } : { on: !!st.on }) : null)).filter(Boolean);
    return { label: str(k.label, 24), colour: k.colour === 'cream' ? 'cream' : 'red', icon: str(k.icon, 16), steps };
  }) })) };
}
keysSetup = cleanSetup(keysSetup) || DEFAULT_KEYS;
keysSetup.pages.forEach(p => p.keys.forEach(k => k && k.steps.forEach(st => { if (st.k === 'cmd') { const c = stepCommand(st.id); if (c) st.id = c.id; } })));
while (keysSetup.pages.length < 3) keysSetup.pages.push(DEFAULT_KEYS.pages[keysSetup.pages.length]);
// ---------- Hue: the lights, straight from the Hue Bridge on the home network (no Home app, no Shortcuts) ----------
// Linked once: the round button on the Hue Bridge pressed, then LINK on the Deck. The bridge's address and its key for
// the Deck are kept beside the KEYS setup. A Hue step recalls a room's scene, or turns a room on or off.
const HUE_FILE = path.join(CAL_DIR, 'hue.json');
let hue = {}; try { hue = JSON.parse(fs.readFileSync(HUE_FILE, 'utf8')) || {}; } catch (e) {}
let hueItems = [], hueRooms = {};
function hueReq(method, p, body) {
  return new Promise((resolve, reject) => {
    if (!hue.ip) return reject(new Error('no bridge'));
    const data = body ? JSON.stringify(body) : null;
    const req = http.request({ host: hue.ip, port: 80, path: p, method, timeout: 5000, headers: data ? { 'Content-Type': 'application/json', 'Content-Length': Buffer.byteLength(data) } : {} }, res => {
      let out = ''; res.on('data', d => out += d); res.on('end', () => { try { resolve(JSON.parse(out)); } catch (e) { reject(e); } });
    });
    req.on('timeout', () => req.destroy(new Error('timeout'))); req.on('error', reject);
    if (data) req.write(data); req.end();
  });
}
async function hueFind() {   // the Hue Bridge's address: Philips' discovery service, then the Mac's own Bonjour
  try { const r = await fetch('https://discovery.meethue.com', { signal: AbortSignal.timeout(6000) }); const l = await r.json(); if (l && l[0] && l[0].internalipaddress) return l[0].internalipaddress; } catch (e) {}
  return await new Promise(resolve => {
    const p = require('child_process').spawn('dns-sd', ['-G', 'v4', 'Philips-hue.local']);
    let done = false; const fin = (v) => { if (!done) { done = true; try { p.kill(); } catch (e) {} resolve(v); } };
    p.stdout.on('data', d => { const m = /(\d+\.\d+\.\d+\.\d+)/.exec(String(d)); if (m) fin(m[1]); });
    p.on('error', () => fin(null)); setTimeout(() => fin(null), 4000);
  });
}
async function hueLink() {
  if (!hue.ip) hue.ip = await hueFind();
  if (!hue.ip) return 'NO HUE BRIDGE FOUND ON THE NETWORK';
  try {
    const r = await hueReq('POST', '/api', { devicetype: 'deck_ra1#mac' });
    if (r[0] && r[0].success) {
      hue.user = r[0].success.username;
      fs.mkdir(CAL_DIR, { recursive: true }, () => fs.writeFile(HUE_FILE, JSON.stringify(hue), () => {}));
      await hueLoad(true);
      return 'HUE LINKED';
    }
    return r[0] && r[0].error && r[0].error.type === 101 ? 'PRESS THE ROUND BUTTON ON THE HUE BRIDGE, THEN LINK' : 'THE HUE BRIDGE SAID NO';
  } catch (e) { hue.ip = null; return 'THE HUE BRIDGE DID NOT ANSWER'; }
}
async function hueLoad(fill) {   // its rooms and zones, and their scenes, as keys can use them
  if (!hue.ip || !hue.user) return;
  try {
    const groups = await hueReq('GET', '/api/' + hue.user + '/groups'), scenes = await hueReq('GET', '/api/' + hue.user + '/scenes');
    if (Array.isArray(groups)) { if (groups[0] && groups[0].error && groups[0].error.type === 1) { hue.user = null; } return; }
    const items = []; hueRooms = {};
    Object.keys(groups).forEach(g => {
      const G = groups[g]; if (G.type !== 'Room' && G.type !== 'Zone') return;
      hueRooms[g] = G.name;
      Object.keys(scenes).filter(sc => scenes[sc].group === g).sort((a, b) => scenes[a].name.localeCompare(scenes[b].name)).forEach(sc =>
        items.push({ label: G.name + ' \u00b7 ' + scenes[sc].name, scene: scenes[sc].name, room: G.name, step: { k: 'hue', group: g, scene: sc, name: G.name + ' \u00b7 ' + scenes[sc].name } }));
      items.push({ label: G.name + ' \u00b7 On', room: G.name, step: { k: 'hue', group: g, on: true, name: G.name + ' \u00b7 On' } });
      items.push({ label: G.name + ' \u00b7 Off', room: G.name, step: { k: 'hue', group: g, on: false, name: G.name + ' \u00b7 Off' } });
    });
    hueItems = items;
    if (fill) fillLights();
    broadcast(keysMessage());
  } catch (e) {}
}
// Just linked, with the Lights page still as it came: it fills itself with the studio's scenes (a room called studio,
// or One Bright Pearl), then the room's On and Off
function fillLights() {
  const page = keysSetup.pages[2]; if (!page) return;
  const untouched = page.keys.every(k => !k || k.steps.every(st => st.k === 'sc' && /^Studio /.test(st.name)));
  if (!untouched) return;
  const room = Object.values(hueRooms).find(n => /studio|pearl|obp|kama/i.test(n)); if (!room) return;
  const mine = hueItems.filter(it => it.room === room);
  const scenes = mine.filter(it => it.scene).slice(0, 13), on = mine.find(it => it.step.on === true), off = mine.find(it => it.step.on === false);
  const keys = scenes.map(it => ({ label: it.scene.toUpperCase().slice(0, 24), colour: 'cream', icon: '', steps: [it.step] }));
  if (on) keys.push({ label: 'LIGHTS ON', colour: 'cream', icon: '', steps: [on.step] });
  if (off) keys.push({ label: 'LIGHTS OFF', colour: 'red', icon: '', steps: [off.step] });
  while (keys.length < 15) keys.push(null);
  page.keys = keys.slice(0, 15); saveKeys();
}
hueLoad(false);
setInterval(() => hueLoad(false), 120000);
function keysMessage() { return { t: 'keys', setup: keysSetup, catalogue: catalogue.map(c => ({ id: c.id, cat: c.cat, label: c.label })), apps, shortcuts,
  hue: { linked: !!(hue.ip && hue.user), items: hueItems.map(it => ({ label: it.label, step: it.step })) } }; }
function saveKeys() { fs.mkdir(CAL_DIR, { recursive: true }, () => fs.writeFile(KEYS_FILE, JSON.stringify(keysSetup, null, 1), () => {})); }
// A key's steps, one after another, a moment apart (Cubase finishes one command before the next arrives)
let running = Promise.resolve();
function runSteps(steps) {
  running = running.then(async () => {
    for (const st of steps) {
      await runStep(st);
      await new Promise(r => setTimeout(r, 300));
    }
  }).catch(() => {});
}
function runStep(st) {
  return new Promise(resolve => {
    if (st.k === 'cmd') {
      const c = stepCommand(st.id);
      if (!c) { broadcast({ t: 'keyerr', s: 'NOT IN THE LIST: ' + st.id }); return resolve(); }
      if (DEMO) { console.log('  KEYS: ' + c.id); return resolve(); }
      if (!midiOk) return resolve();
      const ch = 14 + (c.note >> 7), n = c.note & 127;
      midiOut.sendMessage([0x90 | ch, n, 127]);
      setTimeout(() => { midiOut.sendMessage([0x80 | ch, n, 0]); resolve(); }, 60);
    } else if (st.k === 'app') {
      if (apps.indexOf(st.name) < 0) { broadcast({ t: 'keyerr', s: 'NO APP CALLED ' + st.name.toUpperCase() }); return resolve(); }
      if (DEMO) { console.log('  KEYS: open ' + st.name); return resolve(); }
      execFile('open', ['-a', st.name], () => resolve());
    } else if (st.k === 'sc') {
      if (shortcuts.indexOf(st.name) < 0) { broadcast({ t: 'keyerr', s: 'NO SHORTCUT CALLED ' + st.name.toUpperCase() }); lookAround(); return resolve(); }
      if (DEMO) { console.log('  KEYS: shortcut ' + st.name); return resolve(); }
      execFile('shortcuts', ['run', st.name], { timeout: 30000 }, (err) => { if (err) broadcast({ t: 'keyerr', s: 'THE SHORTCUT ' + st.name.toUpperCase() + ' FAILED' }); resolve(); });
    } else if (st.k === 'hue') {
      if (!hue.ip || !hue.user) { broadcast({ t: 'keyerr', s: 'HUE IS NOT LINKED: EDIT, A KEY, HUE, LINK' }); return resolve(); }
      if (DEMO) { console.log('  KEYS: hue ' + st.name); return resolve(); }
      hueReq('PUT', '/api/' + hue.user + '/groups/' + st.group + '/action', st.scene ? { scene: st.scene } : { on: !!st.on })
        .then(r => { if (r && r[0] && r[0].error) broadcast({ t: 'keyerr', s: 'HUE: ' + String(r[0].error.description || 'NO').toUpperCase().slice(0, 40) }); resolve(); })
        .catch(() => { broadcast({ t: 'keyerr', s: 'THE HUE BRIDGE DID NOT ANSWER' }); resolve(); });
    } else resolve();
  });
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
  ws.send(JSON.stringify(keysMessage()));
  if (scriptFixed) setTimeout(() => { try { ws.send(JSON.stringify({ t: 'keyerr', s: scriptFixed })); } catch (e) {} }, 1500);
  ws.on('message', data => {
    let m; try { m = JSON.parse(data); } catch (e) { return; }
    if (m.t === 'cc' && Number.isInteger(m.cc) && Number.isInteger(m.v)) sendCC(m.cc, m.v);
    if (m.t === 'cc14' && Number.isInteger(m.cc) && m.cc >= 70 && m.cc <= 82 && Number.isInteger(m.v)) sendCC14(m.cc, m.v);
    if (m.t === 'keys') {   // the iPad changed its keys: keep them, and show every other Deck
      const s = cleanSetup(m.setup); if (!s) return;
      keysSetup = s; saveKeys();
      const out = JSON.stringify(keysMessage());
      wss.clients.forEach(c => { if (c !== ws && c.readyState === 1) c.send(out); });
    }
    if (m.t === 'keys?') { ws.send(JSON.stringify(keysMessage())); hueLoad(false); }
    if (m.t === 'hueLink') hueLink().then(msg => { ws.send(JSON.stringify({ t: 'keyerr', s: msg })); ws.send(JSON.stringify(keysMessage())); });   // (the iPad asks again: the Mac's apps and shortcuts, looked up afresh)
    if (m.t === 'run' && Array.isArray(m.steps)) runSteps(m.steps.slice(0, 8));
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
