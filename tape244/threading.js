// Tape-244: how the endless loops are threaded, and the tape drawn round them.
// Shared by the app and the threading workbench (threader.html).
//
// A loop cassette's parts: the two head posts at the bottom (fixed), its two reels (fixed) and its rollers (free).
// Positions are relative to the cassette's shell: x as a share of its width, y and r as shares of its height.
// The path lists the parts in the order the tape meets them, each with the way the tape wraps it:
// dir 1 clockwise, -1 anticlockwise. The tape runs left to right past the head, along the bottom.
// Each part the tape wraps turns that way, at the speed the tape passes it (the smaller, the faster); a part the
// tape does not touch stands still. Posts are fixed pins and never turn.

const TAPE_OFFSET = 0.006;   // (the tape lies on a part's rim: a hair outside it)

const FIXED_PARTS = () => [
  { id: 'postL', kind: 'post', x: 0.1, y: 0.916, r: 0.028 },
  { id: 'postR', kind: 'post', x: 0.9, y: 0.916, r: 0.028 },
  { id: 'reelL', kind: 'reel', x: 0.338, y: 0.554, r: 0.123 },
  { id: 'reelR', kind: 'reel', x: 0.662, y: 0.554, r: 0.123 },
];

const THREADING_DEFAULT = {   // (threaded by Øivind on the workbench)
  // LOOP 4: up round the right reel, over the big roller, down round the left reel
  11: {"rollers": [{"id": "r1", "x": 0.489, "y": 0.266, "r": 0.14}], "path": [["postL", -1], ["postR", -1], ["reelR", -1], ["r1", -1], ["reelL", 1]]},
  // LOOP 10: round the right reel, over both top rollers, down past a little roller on the left
  12: {"rollers": [{"id": "r1", "x": 0.228, "y": 0.28, "r": 0.112}, {"id": "r2", "x": 0.772, "y": 0.28, "r": 0.112}, {"id": "r3", "x": 0.122, "y": 0.559, "r": 0.051}], "path": [["postL", -1], ["postR", -1], ["reelR", 1], ["r2", -1], ["r1", -1], ["r3", 1]]},
  // LOOP 30: an M, over the corners and the top middle, under both reels
  13: {"rollers": [{"id": "r1", "x": 0.144, "y": 0.305, "r": 0.084}, {"id": "r2", "x": 0.856, "y": 0.305, "r": 0.084}, {"id": "r3", "x": 0.5, "y": 0.28, "r": 0.084}], "path": [["postL", -1], ["postR", -1], ["r2", -1], ["reelR", 1], ["r3", -1], ["reelL", 1], ["r1", -1]]},
};

// the threading in use: one tried out on the workbench (kept on this phone), else the built-in one
function threadingFor(look) {
  try {
    const mine = JSON.parse(localStorage.getItem('tape244.threading') || 'null');
    if (mine && mine[look]) return mine[look];
  } catch (e) {}
  return THREADING_DEFAULT[look] || null;
}

function threadParts(th) { return [...FIXED_PARTS(), ...th.rollers.map((r) => Object.assign({ kind: 'roller' }, r))]; }

// the tape's way round, on a shell at (sx, sy, sw, sh): for each part, the circle the tape lies on, where it comes
// in and goes out, and the straight runs between. Returns { parts, runs, arcs, length }.
function threadGeom(th, S) {
  const [sx, sy, sw, sh] = S, byId = {};
  for (const p of threadParts(th)) byId[p.id] = { ...p, cx: sx + p.x * sw, cy: sy + p.y * sh, R: p.r * sh, rt: (p.r + TAPE_OFFSET) * sh };
  const path = th.path.filter(([id]) => byId[id]).map(([id, dir]) => ({ p: byId[id], dir }));
  const n = path.length, runs = [], arcs = [];
  if (n < 2) return { parts: byId, path, runs, arcs, length: 0 };
  // the straight run from one part to the next: the line touching both, on the sides the wraps call for
  const tangent = (a, b) => {
    const s1 = a.dir * a.p.rt, s2 = b.dir * b.p.rt;   // (signed: the side of each circle the tape lies on)
    const dx = b.p.cx - a.p.cx, dy = b.p.cy - a.p.cy, d = Math.hypot(dx, dy) || 1e-6;
    const ux = dx / d, uy = dy / d, k = Math.max(-1, Math.min(1, (s1 - s2) / d)), h = Math.sqrt(1 - k * k);
    let best = null;
    for (const sg of [1, -1]) {
      const nx = ux * k - uy * h * sg, ny = uy * k + ux * h * sg;   // the normal from each centre to its touching point
      const p1 = [a.p.cx + s1 * nx, a.p.cy + s1 * ny], p2 = [b.p.cx + s2 * nx, b.p.cy + s2 * ny];
      const tx = -ny, ty = nx;   // (the way the tape must run there, for these wraps)
      const along = (p2[0] - p1[0]) * tx + (p2[1] - p1[1]) * ty;
      if (!best || along > best.along) best = { p1, p2, along };
    }
    return best;
  };
  const t = [];
  for (let i = 0; i < n; ++i) t.push(tangent(path[i], path[(i + 1) % n]));
  let length = 0;
  for (let i = 0; i < n; ++i) {
    const cur = path[i], inn = t[(i - 1 + n) % n].p2, out = t[i].p1;
    let a0 = Math.atan2(inn[1] - cur.p.cy, inn[0] - cur.p.cx), a1 = Math.atan2(out[1] - cur.p.cy, out[0] - cur.p.cx);
    let sweep = cur.dir > 0 ? a1 - a0 : a0 - a1; while (sweep < 0) sweep += 2 * Math.PI; while (sweep >= 2 * Math.PI) sweep -= 2 * Math.PI;
    arcs.push({ part: cur.p, dir: cur.dir, a0, a1, sweep, len: sweep * cur.p.rt });
    runs.push({ from: out, to: t[i].p2, len: Math.hypot(t[i].p2[0] - out[0], t[i].p2[1] - out[1]) });
    length += sweep * cur.p.rt + runs[i].len;
  }
  return { parts: byId, path, runs, arcs, length };
}

// how far each part has turned when the tape has moved by 'travel' (in the shell's units): its wrap's way, by its size
function partAngle(geom, id, travel) {
  const hit = geom.path.find((q) => q.p.id === id);
  if (!hit || hit.p.kind === 'post') return null;   // (untouched, or a fixed pin: it stands still)
  return hit.dir * travel / hit.p.rt;
}

// the tape itself: dark brown, a soft shadow under it; 'travel' moves faint marks along it (for the workbench)
function drawLoopTape(ctx, geom, opts = {}) {
  if (geom.path.length < 2) return;
  const trace = () => {
    ctx.beginPath();
    geom.arcs.forEach((a, i) => {
      const p = a.part;
      ctx.arc(p.cx, p.cy, p.rt, a.a0, a.a1, a.dir < 0);
      ctx.lineTo(geom.runs[i].to[0], geom.runs[i].to[1]);
    });
    ctx.closePath();
  };
  const w = opts.width || 1.4;
  ctx.save(); ctx.lineJoin = 'round'; ctx.lineCap = 'round';
  ctx.translate(0.4, 0.7); trace(); ctx.strokeStyle = 'rgba(0,0,0,0.22)'; ctx.lineWidth = w * 1.3; ctx.stroke();
  ctx.translate(-0.4, -0.7); trace(); ctx.strokeStyle = opts.colour || '#2e2420'; ctx.lineWidth = w; ctx.stroke();
  if (opts.marks) {   // marks riding on the tape, to see it run
    ctx.setLineDash([2, 14]); ctx.lineDashOffset = -(opts.travel || 0); ctx.strokeStyle = 'rgba(255,220,150,0.8)'; ctx.lineWidth = w; trace(); ctx.stroke();
  }
  ctx.restore();
}

// a roller, drawn: white, a ring of holes, a pink tab to see it turn (sized to the part, turned by 'angle')
function drawRoller(ctx, x, y, R, angle, tab) {
  ctx.save(); ctx.translate(x, y); ctx.rotate(angle);
  ctx.fillStyle = 'rgba(0,0,0,0.18)'; ctx.beginPath(); ctx.arc(0.5, 0.9, R, 0, 7); ctx.fill();
  const g = ctx.createLinearGradient(-R, -R, R, R); g.addColorStop(0, '#f7f7f4'); g.addColorStop(1, '#cfd2d3');
  ctx.fillStyle = g; ctx.beginPath(); ctx.arc(0, 0, R, 0, 7); ctx.fill();
  ctx.strokeStyle = '#9aa0a4'; ctx.lineWidth = 0.5; ctx.stroke();
  ctx.fillStyle = '#b9bec1';
  for (let i = 0; i < 14; ++i) { const a = i / 14 * Math.PI * 2; ctx.beginPath(); ctx.arc(Math.cos(a) * R * 0.78, Math.sin(a) * R * 0.78, R * 0.08, 0, 7); ctx.fill(); }
  ctx.fillStyle = '#e9ebec'; ctx.beginPath(); ctx.arc(0, 0, R * 0.45, 0, 7); ctx.fill(); ctx.strokeStyle = '#aab0b4'; ctx.stroke();
  if (tab) { ctx.fillStyle = tab; ctx.save(); ctx.rotate(2.2); ctx.fillRect(R * 0.5, -R * 0.11, R * 0.25, R * 0.22); ctx.restore(); }
  ctx.restore();
}
const ROLLER_TAB = { 11: '#d0464a', 12: '#e07a86', 13: null };
