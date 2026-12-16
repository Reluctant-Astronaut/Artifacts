// Tape-244's threading workbench: thread the endless loops by eye (see threading.js for how a threading is held).
const LOOKS = { 11: 'LOOP 4', 12: 'LOOP 10', 13: 'LOOP 30' };
const NAMES = { postL: 'left head post', postR: 'right head post', reelL: 'left reel', reelR: 'right reel' };
const canvas = document.getElementById('c'), ctx = canvas.getContext('2d');
const img = {};
let look = 11, work = {}, sel = null, playing = false, travel = 0, drag = null, last = 0;

const clone = (o) => JSON.parse(JSON.stringify(o));
function loadWork() {
  let mine = null; try { mine = JSON.parse(localStorage.getItem('tape244.threading') || 'null'); } catch (e) {}
  for (const t of Object.keys(LOOKS)) work[t] = clone((mine && mine[t]) || THREADING_DEFAULT[t]);
}
const th = () => work[look];
const nameOf = (id) => NAMES[id] || ('roller ' + id.replace('r', ''));

// the picture: the cassette's shell, big, within the stage; its shell's edges (where the parts are measured from)
let pic = null, S = null, k = 1;
function layoutStage() {
  const w = Math.min(document.getElementById('stage').clientWidth, 952);
  const aspect = 244.78 / 364;   // (the big picture's own proportions)
  const dpr = window.devicePixelRatio || 1;
  canvas.width = Math.round(w * dpr); canvas.height = Math.round(w * aspect * dpr);
  canvas.style.height = (w * aspect) + 'px';
  k = canvas.width / 364;   // (the picture's units: the rack's big view, 364 wide)
  pic = [0, 0, 364, 244.78];
  const wx = 12, wy = 12, ww = 364 - 24, wh = 244.78 - 24, kk = wh / 112;
  S = [wx + 3 * kk, wy + 2.5 * kk, ww - 6 * kk, wh - 5 * kk];
}

function draw(now) {
  const dt = Math.min(0.05, (now - last) / 1000 || 0); last = now;
  if (playing) travel += dt * 60;
  ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.clearRect(0, 0, canvas.width, canvas.height);
  ctx.setTransform(k, 0, 0, k, 0, 0);
  const shell = img['cassette-big-' + look]; if (shell) ctx.drawImage(shell, pic[0], pic[1], pic[2], pic[3]);
  const geom = threadGeom(th(), S);
  drawLoopTape(ctx, geom, { width: 1.6, marks: playing, travel });
  const hub = img['hub-' + look];
  for (const id of Object.keys(geom.parts)) {
    const p = geom.parts[id], ang = partAngle(geom, id, travel);
    if (p.kind === 'reel' && hub) {
      const w = (p.R + 2.5) * 2;
      ctx.save(); ctx.translate(p.cx, p.cy); ctx.rotate((ang || 0) + (id === 'reelR' ? 0.5 : 0)); ctx.drawImage(hub, -w / 2, -w / 2, w, w); ctx.restore();
    } else if (p.kind === 'roller') drawRoller(ctx, p.cx, p.cy, p.R, (ang || 0) + p.x * 7, ROLLER_TAB[look] || '#888');
    // the way it turns, marked on it, when the tape wraps it
    const inPath = geom.path.find((q) => q.p.id === id);
    if (inPath && p.kind !== 'post') {
      ctx.save(); ctx.strokeStyle = 'rgba(240,160,60,0.9)'; ctx.fillStyle = 'rgba(240,160,60,0.9)'; ctx.lineWidth = 1.2;
      const r = p.R * 0.62, a0 = -2.2, a1 = a0 + 1.6 * inPath.dir;
      ctx.beginPath(); ctx.arc(p.cx, p.cy, r, a0, a1, inPath.dir < 0); ctx.stroke();
      const ex = p.cx + r * Math.cos(a1), ey = p.cy + r * Math.sin(a1), tx = -Math.sin(a1) * inPath.dir, ty = Math.cos(a1) * inPath.dir;
      ctx.beginPath(); ctx.moveTo(ex + tx * 3, ey + ty * 3); ctx.lineTo(ex - ty * 1.8, ey + tx * 1.8); ctx.lineTo(ex + ty * 1.8, ey - tx * 1.8); ctx.fill();
      ctx.restore();
    }
    if (sel === id) { ctx.save(); ctx.strokeStyle = '#f3c27a'; ctx.setLineDash([3, 2]); ctx.lineWidth = 1.2; ctx.beginPath(); ctx.arc(p.cx, p.cy, p.R + 4, 0, 7); ctx.stroke(); ctx.restore(); }
  }
  requestAnimationFrame(draw);
}

// ---- picking, dragging
function toPic(e) { const r = canvas.getBoundingClientRect(); return [(e.clientX - r.left) / r.width * 364, (e.clientY - r.top) / r.height * 244.78]; }
canvas.addEventListener('pointerdown', (e) => {
  const [x, y] = toPic(e), geom = threadGeom(th(), S);
  let best = null, bd = 1e9;
  for (const id of Object.keys(geom.parts)) { const p = geom.parts[id], d = Math.hypot(x - p.cx, y - p.cy) - p.R; if (d < 8 && d < bd) { bd = d; best = id; } }
  sel = best; refresh();
  if (best && geom.parts[best].kind === 'roller') { drag = { id: best }; canvas.setPointerCapture(e.pointerId); }
});
canvas.addEventListener('pointermove', (e) => {
  if (!drag) return;
  const [x, y] = toPic(e), r = th().rollers.find((q) => q.id === drag.id);
  r.x = Math.max(0.03, Math.min(0.97, (x - S[0]) / S[2])); r.y = Math.max(0.05, Math.min(0.95, (y - S[1]) / S[3]));
  r.x = Math.round(r.x * 1000) / 1000; r.y = Math.round(r.y * 1000) / 1000;
});
canvas.addEventListener('pointerup', () => { drag = null; refresh(); });

// ---- the panel
function refresh() {
  const t = th(), inPath = t.path.find(([id]) => id === sel), isRoller = sel && sel.startsWith('r') && !sel.startsWith('reel');
  document.getElementById('selName').textContent = sel ? nameOf(sel).toUpperCase() : 'TAP A PART';
  for (const b of document.querySelectorAll('#wrapRow button')) {
    b.disabled = !sel; const d = +b.dataset.dir;
    b.classList.toggle('on', !!sel && (inPath ? inPath[1] === d : d === 0));
  }
  document.getElementById('earlier').disabled = !inPath; document.getElementById('later').disabled = !inPath;
  for (const id of ['smaller', 'bigger', 'remove']) document.getElementById(id).disabled = !isRoller;
  document.getElementById('play').classList.toggle('on', playing);
  document.getElementById('play').textContent = playing ? 'STOP' : 'PLAY';
  const pe = document.getElementById('path'); pe.innerHTML = '';
  const add = (txt, id) => { const s = document.createElement('span'); s.textContent = txt; if (id) { s.className = 'part' + (id === sel ? ' sel' : ''); s.onclick = () => { sel = id; refresh(); }; } pe.appendChild(s); };
  add('THE HEAD → ');
  t.path.forEach(([id, dir], i) => { add(`${nameOf(id)} ${dir > 0 ? '↻' : '↺'}`, id); add(i < t.path.length - 1 ? ' → ' : ' → back to the head'); });
  const untouched = threadParts(t).map((p) => p.id).filter((id) => !t.path.find(([q]) => q === id));
  if (untouched.length) { add('\n'); const s = document.createElement('div'); s.className = 'note'; s.textContent = 'Not touched (they stand still): ' + untouched.map(nameOf).join(', '); pe.appendChild(s); }
}
for (const b of document.querySelectorAll('#wrapRow button')) b.onclick = () => {
  if (!sel) return; const t = th(), d = +b.dataset.dir, i = t.path.findIndex(([id]) => id === sel);
  if (d === 0) { if (i >= 0) t.path.splice(i, 1); }
  else if (i >= 0) t.path[i][1] = d;
  else {   // (into the path after the part nearest to it; EARLIER and LATER move it along)
    const geom = threadGeom(t, S), me = geom.parts[sel];
    let at = t.path.length, bd = 1e9;
    t.path.forEach(([id], j) => { const p = geom.parts[id]; const dd = Math.hypot(p.cx - me.cx, p.cy - me.cy); if (dd < bd) { bd = dd; at = j + 1; } });
    t.path.splice(at, 0, [sel, d]);
  }
  refresh();
};
document.getElementById('earlier').onclick = () => { const t = th(), i = t.path.findIndex(([id]) => id === sel); if (i > 0) { const [x] = t.path.splice(i, 1); t.path.splice(i - 1, 0, x); } refresh(); };
document.getElementById('later').onclick = () => { const t = th(), i = t.path.findIndex(([id]) => id === sel); if (i >= 0 && i < t.path.length - 1) { const [x] = t.path.splice(i, 1); t.path.splice(i + 1, 0, x); } refresh(); };
const resize = (f) => { const r = th().rollers.find((q) => q.id === sel); if (r) r.r = Math.round(Math.max(0.04, Math.min(0.22, r.r * f)) * 1000) / 1000; };
document.getElementById('smaller').onclick = () => resize(1 / 1.1);
document.getElementById('bigger').onclick = () => resize(1.1);
document.getElementById('remove').onclick = () => { const t = th(); t.rollers = t.rollers.filter((q) => q.id !== sel); t.path = t.path.filter(([id]) => id !== sel); sel = null; refresh(); };
document.getElementById('addRoller').onclick = () => {
  const t = th(); let n = 1; while (t.rollers.find((q) => q.id === 'r' + n)) ++n;
  t.rollers.push({ id: 'r' + n, x: 0.5, y: 0.5, r: 0.09 }); sel = 'r' + n; refresh();
  say('A new roller in the middle: drag it into place, then choose how the tape goes round it.');
};
document.getElementById('reset').onclick = () => { work[look] = clone(THREADING_DEFAULT[look]); sel = null; refresh(); say(LOOKS[look] + ' is back as it was built.'); };
document.getElementById('play').onclick = () => { playing = !playing; refresh(); };
document.getElementById('try').onclick = () => { localStorage.setItem('tape244.threading', JSON.stringify(work)); say('Saved here: open Tape-244 on this phone or computer to see it.'); };
document.getElementById('useBuiltIn').onclick = () => { localStorage.removeItem('tape244.threading'); loadWork(); sel = null; refresh(); say('Back to the built-in threading, here and in the app.'); };
document.getElementById('copy').onclick = async () => {
  const text = 'Tape-244 threading:\n' + JSON.stringify(work);
  document.getElementById('out').value = text;
  try { await navigator.clipboard.writeText(text); say('Copied: paste it into the chat with Claude.'); }
  catch (e) { document.getElementById('out').select(); say('Select the text below and copy it.'); }
};
let sayT = 0; function say(t) { const m = document.getElementById('msg'); m.textContent = t; clearTimeout(sayT); sayT = setTimeout(() => { m.textContent = ''; }, 6000); }

function tabs() {
  const el = document.getElementById('tabs'); el.innerHTML = '';
  for (const t of Object.keys(LOOKS)) {
    const b = document.createElement('button'); b.textContent = LOOKS[t]; b.classList.toggle('on', +t === look);
    b.onclick = () => { look = +t; sel = null; tabs(); refresh(); }; el.appendChild(b);
  }
}

(async () => {
  loadWork(); layoutStage(); tabs(); refresh();
  window.addEventListener('resize', layoutStage);
  const load = (n) => new Promise((res) => { const i = new Image(); i.onload = () => res(i); i.onerror = () => res(null); i.src = 'assets/' + n; });
  for (const t of Object.keys(LOOKS)) { img['cassette-big-' + t] = await load(`cassette-big-${t}.webp`); img['hub-' + t] = await load(`hub-${t}.png`); }
  requestAnimationFrame(draw);
})();
