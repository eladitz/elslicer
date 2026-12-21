// Horns, and what they screw onto, for the Horns maker. Load it after lampkit.js.
//
// Every horn and every base share one screw, M16 x 2 as cut in metal less a gap for printing (or a 10 mm one for small
// horns), and the threads of each stud start at the same place. So any horn fits any base, and when it is screwed down
// it faces the way it was drawn: groove(angle) = crest(angle) + the play the screw takes up when it is tight.
//
// Stud frame: w out along the stud, f to the back of the head, n = f x w (towards the top of the head on the wearer's
// one side, away from it on the other). Angles round a stud run from n to f. A horn is drawn standing on z = 0 with
// its curve towards +x; the horn for the other side is its mirror image, with a thread that isn't mirrored.
'use strict';

const HornKit = (() => {
  const PI = Math.PI, TAU = 2 * PI, RAD = PI / 180, S = Lamp.sheet;
  const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v)), lerp = (a, b, t) => a + (b - a) * t;
  const smooth = t => { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); }, frac = v => v - Math.floor(v);
  const add = (a, b, k = 1) => [a[0] + k * b[0], a[1] + k * b[1], a[2] + k * b[2]], dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const unit = a => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; };

  // ---------------------------------------------------------------------------------------------------------------
  // The screw. pitch, r: outside radius of the stud's thread, deep: how deep it is cut, flat: half its crest, stud and
  // hole: how long, start: how far above the seat the crest is at angle 0.
  const SCREWS = {
    big:   {name: '16 mm', pitch: 2, r: 7.81, deep: 1.04, flat: 0.14, stud: 13, hole: 16, start: 0.143},
    small: {name: '10 mm', pitch: 1.5, r: 4.85, deep: 0.78, flat: 0.1, stud: 9, hole: 11, start: 0.143},
  };
  // The stud's radius x mm along it from the middle of a crest.
  function cut(k, x) {
    x = Math.abs(x - k.pitch * Math.round(x / k.pitch));
    return k.r - k.deep * clamp((x - k.flat) / (k.deep * 0.5774), 0, 1);
  }
  const crest = (k, a) => k.start + k.pitch * a / TAU;
  const play = (k, gap) => gap * 0.5774; // what a tight screw takes up along its length

  // A stud on a seat at o, along w. low, high: cut flat below and above those heights of the print, for one that lies.
  function stud(k, o, w, f, low = -Infinity, high = Infinity) {
    const n = cross(f, w), step = k.pitch / 16, rows = Math.round((k.stud + 2) / step) + 1, nu = 96;
    const at = (h, a, r) => { const p = add(add(add(o, w, h), n, r * Math.cos(a)), f, r * Math.sin(a)); p[2] = clamp(p[2], low, high); return p; };
    return S(nu, rows, true, (i, j, front) => {
      const a = TAU * i / nu, h = -2 + j * step;
      if (!front) return add(o, w, h);
      // The thread stops short of the seat, in a groove, and thins to nothing at the end so that it starts easily.
      const r = h < 0.6 ? k.r - k.deep : cut(k, h - crest(k, a));
      return at(h, a, Math.min(r, k.r - Math.max(0, h - (k.stud - 1.6)) * 0.9));
    });
  }

  // The hole's radius at height h and angle a round the stud it goes on.
  function hole(k, h, a, gap, turn) {
    const c = crest(k, a) + play(k, gap) - k.pitch * turn / 360;
    return Math.max(cut(k, h - c), h < 1.2 ? k.r + 0.5 - h * 0.9 : 0) + gap;
  }

  // ---------------------------------------------------------------------------------------------------------------
  // Surfaces: how far they stand out, as a share of the horn's radius there. q: {a angle, s mm along, t 0..1, r, n how
  // many, twist turns}.
  const hash = (x, y, z) => { let h = Math.imul(x, 374761393) ^ Math.imul(y, 668265263) ^ Math.imul(z, 1274126177); h = Math.imul(h ^ (h >>> 13), 1103515245); return ((h ^ (h >>> 16)) >>> 0) / 4294967296; };
  function noise(x, y, z) {
    const X = Math.floor(x), Y = Math.floor(y), Z = Math.floor(z), u = smooth(x - X), v = smooth(y - Y), w = smooth(z - Z);
    const e = (b, c) => lerp(hash(X, Y + b, Z + c), hash(X + 1, Y + b, Z + c), u);
    return lerp(lerp(e(0, 0), e(1, 0), v), lerp(e(0, 1), e(1, 1), v), w);
  }
  const round = (a, k) => [Math.cos(a) * k + 9, Math.sin(a) * k + 9];
  // Rings get closer together as the horn gets thinner.
  const along = (t, n) => n * (1 - (1 - t) ** 1.45);
  const TEXTURES = {
    smooth: {name: 'Smooth', at: () => 0},
    rings: {name: 'Rings', at: q => 0.22 * (Math.sqrt(Math.abs(Math.sin(PI * frac(along(q.t, q.n) + 0.12 * Math.cos(q.a))))) - 0.7)},
    layers: {name: 'Layers', at: q => { const x = frac(along(q.t, q.n) + 0.22 * Math.cos(q.a + 0.6) + 0.05 * Math.sin(3 * q.a)); return 0.24 * ((x < 0.86 ? x / 0.86 : (1 - x) / 0.14) - 0.55); }},
    spiral: {name: 'Spiral', at: q => 0.3 * (Math.abs(Math.cos((q.a * 3 - TAU * q.n * 0.35 * q.t * 3) / 2)) ** 0.7 - 0.7)},
    grooves: {name: 'Grooves', at: q => { const c = round(q.a + 0.4 * Math.sin(q.s / 40), 5); return 0.26 * (Math.abs(2 * noise(c[0], c[1], q.s / 45) - 1) * 1.4 - 0.6) + 0.05 * Math.sin(q.a * 14 + q.s / 9); }},
    scales: {name: 'Scales', at: q => {
      const v = along(q.t, q.n), m = 7, k0 = Math.floor(v) - 1; let best = 0;
      for (let k = k0 - 1; k <= k0 + 1; ++k) {
        const x = (v - k) / 2.1, u = 2 * Math.abs(frac(q.a / TAU * m + (k & 1 ? 0.5 : 0) + 0.5) - 0.5);
        if (x >= 0 && x <= 1 && x < 0.4 + 0.6 * Math.sqrt(1 - u * u)) best = 0.1 + 0.25 * x + 0.1 * (1 - u);
      }
      return best - 0.12; }},
    spine: {name: 'Bones', at: q => {
      const x = frac(along(q.t, q.n)), body = Math.abs(2 * x - 1) ** 1.6, wing = Math.max(0, Math.cos(q.a * 3 + PI)) ** 3 * Math.exp(-(((x - 0.12) / 0.16) ** 2)) + Math.max(0, Math.cos(q.a * 3 + PI)) ** 3 * Math.exp(-(((x - 1.12) / 0.16) ** 2));
      return 0.34 * body - 0.3 + 0.42 * wing; }},
    bark: {name: 'Bark', at: q => {
      const w = q.a + 0.5 * Math.sin(q.s / 33), c = round(w, 3.6), d = round(w, 9);
      return 0.34 * (noise(c[0], c[1], q.s / 30) - 0.5) + 0.22 * Math.abs(2 * noise(d[0], d[1], q.s / 38) - 1) - 0.1; }},
    cracked: {name: 'Cracked', at: q => {
      // Plates: near the line half way between two cell centres the surface dips.
      const m = 5, v = along(q.t, q.n), U = q.a / TAU * m, X = Math.floor(U), Y = Math.floor(v); let d1 = 9, d2 = 9;
      for (let y = Y - 1; y <= Y + 1; ++y) for (let x = X - 1; x <= X + 1; ++x) {
        const c = ((x % m) + m) % m, d = Math.hypot(U - x - 0.15 - 0.7 * hash(c, y, 3), v - y - 0.15 - 0.7 * hash(c, y, 7));
        if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d;
      }
      return 0.14 * smooth((d2 - d1) / 0.22) - 0.08; }},
  };

  // ---------------------------------------------------------------------------------------------------------------
  // The horn's middle line and its frames, every STEP mm: straight over the thread, then bending. bend1, bend2: how far
  // it turns in its first and second half, side: how far it leaves that plane, cork: mm of corkscrew, over `turns`.
  function spine(o, k) {
    const n = 400, ds = o.len / n, from = Math.min(0.45, k.hole * 0.8 / o.len), pts = [], w1 = [], w2 = [];
    let s1 = 0, s2 = 0;
    for (let i = 0; i <= n; ++i) {
      const t = clamp((i / n - from) / (1 - from), 0, 1), on = smooth((i / n - from) / 0.08), c = smooth((t - 0.38) / 0.26);
      w1.push(on * (1 - c)); w2.push(on * c); s1 += w1[i]; s2 += w2[i];
    }
    let p = [0, 0, 0], phi = 0, psi = 0;
    for (let i = 0; i <= n; ++i) {
      pts.push(p);
      phi += (o.bend1 * w1[i] / s1 + o.bend2 * w2[i] / s2) * RAD; psi += o.side * (w1[i] + w2[i]) / (s1 + s2) * RAD;
      p = add(p, [Math.cos(psi) * Math.sin(phi), Math.sin(psi), Math.cos(psi) * Math.cos(phi)], ds);
    }
    let T = [0, 0, 1], X = [1, 0, 0];
    const frames = q => { // carried along without twisting
      T = [0, 0, 1]; X = [1, 0, 0];
      return q.map((c, i) => { const v = i === 0 ? [0, 0, 1] : unit(add(q[Math.min(n, i + 1)], q[i - 1], -1)); X = unit(add(X, v, -dot(X, v))); T = v; return {c, T, X, Y: cross(T, X)}; });
    };
    let out = frames(pts);
    if (o.cork) {
      out = frames(out.map((g, i) => { const t = clamp((i / n - from) / (1 - from), 0, 1), e = o.cork * smooth(t / 0.3) * (1 - 0.75 * t), a = TAU * o.turns * t; return add(add(g.c, g.X, e * (Math.cos(a) - 1)), g.Y, e * Math.sin(a)); }));
    }
    return s => { // between two stored frames
      const x = clamp(s / o.len, 0, 1) * n, i = Math.min(n - 1, Math.floor(x)), u = x - i, a = out[i], b = out[i + 1], T = unit(add(a.T, add(b.T, a.T, -1), u)), X = unit(add(add(a.X, add(b.X, a.X, -1), u), T, -dot(add(a.X, add(b.X, a.X, -1), u), T)));
      return {c: add(a.c, add(b.c, a.c, -1), u), T, X, Y: cross(T, X)};
    };
  }

  // What grows from the main stem, all in the plane it bends in: t where, angle from the stem (+ is the side it curves
  // away from), len as a share of the horn, r as a share of the stem there, bend degrees.
  const BRANCHES = {
    none: {name: 'One stem', list: []},
    fork: {name: 'Second prong', list: [{t: 0.2, angle: 34, len: 0.42, r: 0.72, bend: -38}]},
    antler: {name: 'Antlers', list: [{t: 0.1, angle: -62, len: 0.24, r: 0.7, bend: -48}, {t: 0.32, angle: -58, len: 0.36, r: 0.82, bend: -46}, {t: 0.52, angle: -54, len: 0.33, r: 0.85, bend: -42}, {t: 0.7, angle: -50, len: 0.24, r: 0.9, bend: -36}]},
    twigs: {name: 'Twigs', list: [{t: 0.22, angle: 48, len: 0.26, r: 0.5, bend: -30}, {t: 0.4, angle: -46, len: 0.22, r: 0.55, bend: 34}, {t: 0.58, angle: 44, len: 0.24, r: 0.62, bend: 26}, {t: 0.76, angle: -40, len: 0.14, r: 0.7, bend: 24}]},
  };

  const TIP = 0.8;
  // A horn. o: {len, dia, belly, bend1, bend2, side, cork, turns, flat, tex, count, depth, spikes, spike, branch, collar,
  // facing, turn, gap, tips, screw}, left: for the other side, half: 0 or 1 for one of two halves cut along the curve,
  // undefined for a whole one. Gives {body, tips, collar: sheets, line}.
  function horn(o, left, half) {
    const k = SCREWS[o.screw], R = Math.max(o.dia / 2, k.r + 2.8), line = spine(o, k), roof = k.r * 0.8, inner = k.hole + roof;
    const face = (left ? 180 - o.facing : o.facing) * RAD, most = half == null ? 96 : 49;
    const angle = (i, nu) => half == null ? TAU * i / nu : PI * half + PI * i / (nu - 1);
    // Points are drawn for the one side; for the other the angle runs backwards and y is turned over.
    const emit = (nu, nv, front, back, raw) => S(half == null ? nu : (nu >> 1) + 1, nv, half == null, (i, j, f) => {
      const n = half == null ? nu : (nu >> 1) + 1, a = angle(i, n);
      let p;
      if (!f && raw && raw(j)) p = back(a, j);
      else { p = (f ? front : back)(left ? -a : a, j); if (left) p = [p[0], -p[1], p[2]]; }
      if (half != null) { if (i === 0 || i === n - 1) p = [p[0], 0, p[2]]; p = half ? [p[0], p[2], -p[1]] : [p[0], -p[2], p[1]]; }
      return p;
    });
    const texture = TEXTURES[o.tex].at, keep = k.r + o.gap + 1.9;
    const base = s => { const t = s / o.len; return R * Math.max(0, 1 - t ** (0.75 + o.belly)) ** (0.62 + 0.55 * (1 - o.belly)); };
    const radius = (s, a) => {
      const t = s / o.len, r = base(s);
      // Thin across the plane it bends in, once past the thread, with an edge like a blade's.
      let m = 1;
      if (o.flat) {
        const e = o.flat * smooth((s - inner * 0.55) / (inner * 1.1)), b = 1 - 0.72 * e, wide = 1 + 0.42 * e, pw = 2 - 0.75 * e;
        m = (Math.abs(Math.cos(a) / wide) ** pw + Math.abs(Math.sin(a) / b) ** pw) ** (-1 / pw);
      }
      const out = r * m * (1 + o.depth * texture({a, s, t, r, n: o.count}) * smooth((1 - t) / 0.06) * smooth((r - 1) / 2.5));
      // The tip is a little ball: never thinner than a line, or a needle on something worn on the head.
      const end = o.len - s, ball = end < TIP ? Math.sqrt(Math.max(0, TIP * TIP - (TIP - end) ** 2)) : TIP;
      return Math.max(out, ball, keep * (1 - smooth((s - inner + 1) / 5)), 0);
    };
    const put = (s, a, r) => { const g = line(s); return add(add(g.c, g.X, r * Math.cos(a)), g.Y, r * Math.sin(a)); };

    // Rows: close together over the thread, then every 0.7 mm to the tip.
    const rows = [], step = k.pitch / 16;
    for (let s = 0; s < k.hole; s += step) rows.push(s);
    const threads = rows.length;
    rows.push(k.hole, inner);
    const rest = Math.max(24, Math.round((o.len - inner) / (o.len > 260 ? 0.9 : 0.7)));
    for (let j = 1; j <= rest; ++j) rows.push(inner + (o.len - inner) * j / rest);
    const back = (a, j) => {
      if (j < threads) { const r = hole(k, rows[j], a + face, o.gap, o.turn); return [r * Math.cos(a), r * Math.sin(a), rows[j]]; }
      if (j === threads) { const r = k.r - k.deep + o.gap; return [r * Math.cos(a), r * Math.sin(a), k.hole]; }
      return j === threads + 1 ? [0, 0, inner] : line(rows[j]).c;
    };
    const front = (a, j) => j === rows.length - 1 ? line(o.len).c : put(rows[j], a, radius(rows[j], a));
    const part = (j0, j1) => emit(most === 96 ? 96 : 96, j1 - j0 + 1, (a, j) => front(a, j + j0), (a, j) => back(a, j + j0), j => j + j0 <= threads);
    const last = rows.length - 1, split = o.tips ? rows.findIndex(s => s >= o.len * (1 - o.tips)) : last;
    const body = [part(0, split)], tips = split < last ? [part(split, last)] : [];

    // A prong: its middle line stays in the plane of the bend.
    const prong = (c, dir, up, len, r, bend, nu = 32) => {
      const n = Math.max(10, Math.round(len / 1.6)), path = []; let p = c, h = 0;
      const Y = cross(dir, up), side = Y[1] < 0 ? -1 : 1; // the same way round as the stem, so each half gets its own side
      for (let j = 0; j <= n; ++j) { const T = add([dir[0] * Math.cos(h), dir[1] * Math.cos(h), dir[2] * Math.cos(h)], up, Math.sin(h)), X = cross(Y, T); path.push({p, X, Y}); p = add(p, T, len / n); h += bend * RAD / n; }
      return emit(nu, n + 1, (a, j) => {
        const q = path[j], t = j / n, s = t * len, flare = 1 + 0.45 * Math.exp(-(((s - r) / r) ** 2) * 0.7);
        const rr = r * (1 - t) ** 0.8 * flare * (1 + 0.5 * o.depth * texture({a, s, t, r, n: Math.max(3, o.count * len / o.len)}) * smooth((1 - t) / 0.15) * smooth(t / 0.15));
        const m = o.flat ? 1 - 0.55 * o.flat : 1, ball = 0.6 * Math.sqrt(1 - Math.max(0, 1 - (1 - t) * n) ** 2);
        return add(add(q.p, q.X, Math.max(rr, ball) * Math.cos(a)), q.Y, side * Math.max(rr * m, ball) * Math.sin(a));
      }, (a, j) => path[j].p);
    };
    const list = [];
    for (const b of BRANCHES[o.branch].list) {
      const s = Math.max(b.t * o.len, inner * 0.8), g = line(s), sgn = b.angle > 0 ? -1 : 1, an = Math.abs(b.angle) * RAD;
      const out = [g.X[0] * sgn, g.X[1] * sgn, g.X[2] * sgn], dir = add([g.T[0] * Math.cos(an), g.T[1] * Math.cos(an), g.T[2] * Math.cos(an)], out, Math.sin(an)), up = add([-g.T[0] * Math.sin(an), -g.T[1] * Math.sin(an), -g.T[2] * Math.sin(an)], out, Math.cos(an));
      // It starts at the stem's middle; over the thread, where the middle is a hole, at the wall.
      const r0 = base(s), at = s < inner + 2 ? add(g.c, out, (keep + r0) / 2) : g.c;
      list.push(prong(at, dir, up, b.len * o.len * (o.branchLen ?? 1), Math.min(r0 * b.r, s < inner + 2 ? (r0 - k.r - o.gap - 0.6) * 1.6 : 99), b.bend));
    }
    for (let i = 0; i < o.spikes; ++i) {
      const t = lerp(Math.max(0.14, (inner + 4) / o.len), 0.86, o.spikes > 1 ? i / (o.spikes - 1) : 0.4), g = line(t * o.len), r = base(t * o.len), out = [-g.X[0], -g.X[1], -g.X[2]], an = 42 * RAD;
      const wide = 1 + 0.42 * o.flat, dir = unit(add([out[0] * Math.sin(an), out[1] * Math.sin(an), out[2] * Math.sin(an)], g.T, Math.cos(an))), up = unit(add(out, dir, -dot(out, dir)));
      list.push(prong(add(g.c, out, r * wide * 0.45), dir, up, r * (0.55 * wide + 1.3 * o.spike), r * 0.42, -14, 20));
    }
    body.push(...list);

    // A collar round the foot: a rope between two bands.
    const collar = [];
    if (o.collar !== 'none') {
      const h = o.collar === 'rope' ? 8 : 6, n = 25;
      collar.push(emit(192, n, (a, j) => {
        const s = h * j / (n - 1), x = 2 * s / h - 1, edge = clamp(Math.min(s, h - s) / 1.2, 0, 1);
        const up = o.collar === 'rope' ? 1.1 + 0.8 * Math.sqrt(Math.max(0, 1 - x * x)) * Math.abs(Math.cos(9 * a + 2.4 * x)) : 1.3 + (Math.abs(x) > 0.55 ? 0.7 : 0);
        return put(s, a, Math.max(radius(s, a), base(s)) + up * edge);
      }, (a, j) => put(h * j / (n - 1), a, keep - 0.6)));
    }
    return {body, tips, collar, line, inner};
  }
  // Can it be cut along its curve and lie flat?
  const flatHorn = o => !o.side && !o.cork;

  // Where a standing horn hangs out further than it can print: mm2 of its skin leaning more than 52 degrees.
  function hanging(sheets) {
    let area = 0;
    for (const s of sheets) for (let j = 0; j + 2 < s.nv; j += 2) for (let i = 0; i + 1 < s.nu; i += 2) {
      const P = (u, v) => { const o = 3 * (v * s.nu + u % s.nu); return [s.pos[o], s.pos[o + 1], s.pos[o + 2]]; }, a = P(i, j), b = P(i + 2, j), c = P(i, j + 2), n = cross(add(b, a, -1), add(c, a, -1)), l = Math.hypot(...n);
      if (l > 0 && a[2] > 0.5 && n[2] / l < -0.79) area += l;
    }
    return area;
  }

  // ---------------------------------------------------------------------------------------------------------------
  // The band over the head, lying on its side as it prints: x across the head, y up, z = 0 to o.width, its back up.
  // o: {inside: width between the temples, width, thick, teeth, studs: [angle from the top], seat: radius, screw}
  const SHAPE = [[0, 1.085], [25, 1.075], [50, 1.04], [75, 1.01], [95, 0.985], [120, 0.945], [140, 0.945], [155, 0.98], [166, 1.045]];
  function reach(deg) { // the band's inside, as a share of half the inside width
    deg = Math.abs(deg); let i = 0;
    while (i < SHAPE.length - 2 && SHAPE[i + 1][0] < deg) ++i;
    const P = j => SHAPE[clamp(j, 0, SHAPE.length - 1)], a = P(i), b = P(i + 1), m = j => j <= 0 ? 0 : (P(j + 1)[1] - P(j - 1)[1]) / (P(j + 1)[0] - P(j - 1)[0]), h = b[0] - a[0], u = (deg - a[0]) / h;
    return a[1] * (1 + 2 * u) * (1 - u) ** 2 + b[1] * u * u * (3 - 2 * u) + h * (m(i) * u * (1 - u) ** 2 + m(i + 1) * u * u * (u - 1));
  }
  function headband(o) {
    const k = SCREWS[o.screw], half = o.inside / 2, W = o.width, end = 164;
    const at = d => { const r = half * reach(d), a = d * RAD; return [r * Math.sin(a), r * Math.cos(a)]; };
    const normal = d => { const a = at(Math.max(-end, d - 0.5)), b = at(Math.min(end, d + 0.5)), l = Math.hypot(b[0] - a[0], b[1] - a[1]); return [-(b[1] - a[1]) / l, (b[0] - a[0]) / l]; };
    // Teeth inside that hold the hair, from ear to ear, 5 mm apart; a column of the grid at each of their corners.
    const cols = [], per = 5 / (half * 1.03) / RAD;
    if (o.teeth) for (let c = -Math.floor(82 / per); c * per <= 82; ++c) cols.push([c * per - per * 0.17, 0], [c * per - per * 0.07, 1], [c * per + per * 0.07, 1], [c * per + per * 0.17, 0]);
    for (let d = -end; d <= end; d += 2) if (!o.teeth || Math.abs(d) > 83) cols.push([d, 0]);
    cols.sort((a, b) => a[0] - b[0]);
    const c = 0.8, edge = [[0, c], [c, 0], [W - c, 0], [W, c]];
    const band = S(cols.length, 4, false, (i, j, front) => {
      const [d, tooth] = cols[i], p = at(d), n = normal(d), tail = smooth((end - Math.abs(d)) / 5);
      const T = lerp(1.6, o.thick, tail), off = front ? T - edge[j][1] : (edge[j][1]) - (tooth && j > 0 && j < 3 ? o.teeth : 0);
      const z = lerp(W / 2 + (edge[j][0] - W / 2) * 0.55, edge[j][0], Math.sqrt(tail));
      return [p[0] + n[0] * off, p[1] + n[1] * off, Math.abs(d) > end - 5 ? z : edge[j][0]];
    });
    const sheets = [band], studs = [];
    for (const d of o.studs) {
      const n = normal(d), p = at(d), w = [n[0], n[1], 0], t = [-n[1], n[0]], seat = o.thick + 1.6, b = o.seat - 0.8;
      // The seat: a block as deep as the band, widening down into it.
      sheets.push(S(2, 3, false, (i, j, front) => {
        const y = [0.7, o.thick - 0.2, seat][j], x = (i ? 1 : -1) * [b + 6, b + 5, b][j], drop = j === 2 ? 0 : (b + 5) ** 2 / (2 * half) * 0.95;
        return [p[0] + n[0] * (y - drop) + t[0] * x, p[1] + n[1] * (y - drop) + t[1] * x, front ? 0 : W];
      }));
      const O = [p[0] + n[0] * seat, p[1] + n[1] * seat, W / 2];
      sheets.push(stud(k, O, w, [0, 0, 1], 0, W));
      studs.push({o: O, w, f: [0, 0, 1]});
    }
    return {sheets, studs, wear: q => [q[0], -q[2] + W / 2, q[1]]};
  }

  // ---------------------------------------------------------------------------------------------------------------
  // The tiara, standing as it prints and as it is worn: x across, y to the front, z up. It follows an oval the size of
  // the head. o: {round: cm round the head, wrap: degrees each side, style, tall, dip, lean, thick, points, beads,
  // studs: [{at: degrees from the front, out: degrees it leans}], seat, foot: radius of the horns' feet, screw}
  // On thorns a stud takes the place of the nearest one; on the solid styles the top makes room for it.
  const TIARAS = {thorns: {name: 'Thorns'}, points: {name: 'Points'}, waves: {name: 'Waves'}, band: {name: 'Plain band'}};
  function tiara(o) {
    const k = SCREWS[o.screw], A = o.round * 10 / 7.09, B = A * 1.25, end = o.wrap * RAD, lean = Math.tan(o.lean * RAD);
    const E = f => [A * Math.sin(f), B * Math.cos(f)], N = f => unit([Math.sin(f) / A, Math.cos(f) / B, 0]);
    // Length along the oval from the front, both ways round.
    const table = [0]; for (let i = 1; i <= 400; ++i) { const a = E((i - 1) / 400 * end), b = E(i / 400 * end); table.push(table[i - 1] + Math.hypot(b[0] - a[0], b[1] - a[1])); }
    const L = table[400];
    const angleAt = s => { const v = Math.min(L, Math.abs(s)); let i = 1; while (i < 400 && table[i] < v) ++i; const f = (i - 1 + (v - table[i - 1]) / (table[i] - table[i - 1])) / 400 * end; return s < 0 ? -f : f; };
    const sAt = f => { const x = clamp(Math.abs(f) / end, 0, 1) * 400, i = Math.min(399, Math.floor(x)); return Math.sign(f) * lerp(table[i], table[i + 1], x - i); };
    // A place on it: s mm along, h up, d out from the skin.
    const memo = new Map();
    const at = (s, h, d) => { let m = memo.get(s); if (!m) { const f = angleAt(s); memo.set(s, m = [E(f), N(f)]); } const q = d + lean * h; return [m[0][0] + m[1][0] * q, m[0][1] + m[1][1] * q, Math.max(0, h)]; };
    const low = s => o.dip * Math.min(1, (Math.abs(s) / (18 + o.dip * 1.15)) ** 0.85); // the lower edge, dipping to a point
    const T = o.thick, sheets = [], beads = [], wall = [];

    // A rod along (s, h) points, w wide and d deep, square: how flat its sides are.
    const rod = (pts, w, d, square = 2, tip = false, off = 0) => {
      const nu = 20;
      return S(nu, pts.length, true, (i, j, front) => {
        const t = j / (pts.length - 1), p = pts[j], a = pts[Math.max(0, j - 1)], b = pts[Math.min(pts.length - 1, j + 1)], l = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1, n = [-(b[1] - a[1]) / l, (b[0] - a[0]) / l];
        if (!front || (tip && j === pts.length - 1)) return at(p[0], p[1], T / 2 + off);
        const g = -TAU * i / nu, m = (Math.abs(Math.cos(g)) ** square + Math.abs(Math.sin(g)) ** square) ** (-1 / square), x = w(t) / 2 * m * Math.cos(g), y = d(t) / 2 * m * Math.sin(g);
        return at(p[0] + n[0] * x, p[1] + n[1] * x, T / 2 + off + y);
      });
    };
    const curve = (n, f) => Array.from({length: n + 1}, (_, i) => f(i / n));
    const bez = (a, b, c, d, n = 22) => curve(n, t => { const u = 1 - t; return [0, 1].map(q => u * u * u * a[q] + 3 * u * u * t * b[q] + 3 * u * t * t * c[q] + t * t * t * d[q]); });
    const bead = (s, h, r) => { const n = 10, c = at(s, h, T + 0.1); beads.push(S(16, n, true, (i, j, front) => { const e = -PI / 2 + PI * j / (n - 1), a = TAU * i / 16; return !front || j === 0 || j === n - 1 ? [c[0], c[1], c[2] + (j === 0 ? -r : j === n - 1 ? r : r * Math.sin(e))] : [c[0] + r * Math.cos(e) * Math.cos(a), c[1] + r * Math.cos(e) * Math.sin(a), c[2] + r * Math.sin(e)]; })); };

    // Solid styles: a sheet whose top follows the outline.
    const fall = s => 1 - smooth(Math.abs(s) / (L * 0.92)), rim = o.style === 'thorns' ? 7 : 9;
    const n = Math.round(o.points), pitch = L * 0.86 / (n + 0.5);
    const spotOf = q => o.style === 'thorns' ? pitch * Math.sign(q.at) * clamp(Math.round(Math.abs(sAt(q.at * RAD)) / pitch), q.at ? 1 : 0, n) : sAt(q.at * RAD);
    const taken = o.studs.map(spotOf), free = s => taken.every(q => Math.abs(q - s) > pitch * 0.3);
    const room = s => taken.reduce((v, q) => v * smooth((Math.abs(s - q) - o.foot - 1.5) / 9), 1);
    const top = s => {
      const h = rim + (o.style === 'band' ? 4 * fall(s) : 0);
      if (o.style === 'points') return h + (o.tall - rim) * (0.25 + 0.75 * fall(s)) * Math.abs(1 - 2 * Math.abs(frac(s / pitch) - 0.0) ) ** 1.7 * smooth((L * 0.93 - Math.abs(s)) / 14) * room(s);
      if (o.style === 'waves') return h + (o.tall - rim) * fall(s) * (0.45 + 0.55 * (0.5 + 0.5 * Math.cos(TAU * s / pitch))) * room(s);
      return h;
    };
    if (o.style === 'thorns') {
      // The rim, in one from end to end, with an eye over the point when it dips.
      const m = 160;
      sheets.push(rod(curve(m, t => { const s = lerp(-L, L, t); return [s, low(s) + rim / 2]; }), t => rim * lerp(0.75, 1, smooth(Math.min(t, 1 - t) * 8)), () => T, 6));
      const spots = [0]; for (let i = 1; i <= n; ++i) spots.push(i * pitch);
      const peak = i => low(spots[i]) + rim + (o.tall - rim) * (i === 0 ? 0.56 : 0.5 * (0.3 + 0.7 * fall(spots[i])));
      const spike = i => (o.tall - rim) * (i === 0 ? 0.5 : 0.52 * (0.3 + 0.7 * fall(spots[i])));
      const w0 = 5.2, wide = t => lerp(w0, 3.4, smooth(t)), deep = t => lerp(T, T * 0.95, t);
      for (const sg of [1, -1]) for (let i = 0; i <= n; ++i) {
        if (i === 0 && sg < 0) continue;
        const c = sg * spots[i], h = peak(i);
        if (!free(c)) continue;
        // Two sides of a pointed arch, leaving the rim half way to the next one.
        for (const e of [1, -1]) {
          const foot = c + e * pitch / 2, y = low(foot) + rim * 0.55;
          sheets.push(rod(bez([foot, y], [foot + e * pitch * 0.06, lerp(y, h, 0.42)], [c + e * pitch * 0.13, lerp(y, h, 0.68)], [c, h]), wide, deep, 2.4));
        }
        // The thorn from its top: straight in the middle, the others hooked towards it.
        const H = spike(i), hook = i === 0 ? 0 : -sg * H * 0.42;
        const line = bez([c, h - 3], [c + sg * (i ? H * 0.12 : 0), h + H * 0.35], [c + sg * (i ? H * 0.1 : 0), h + H * 0.75], [c + hook, h + H], 18);
        sheets.push(rod(line, t => 5.4 * (1 - t) ** 0.8 + 0.5, t => (T + 0.4) * (1 - 0.72 * t), 2, true));
        if (o.beads) for (const [q, r] of [[2, 1.7], [5, 1.35], [8, 1.05]]) bead(line[q][0], line[q][1], r);
      }
      if (o.dip > 6 && free(0)) { // the eye
        const eye = low(9) + rim + o.dip * 0.75;
        for (const e of [1, -1]) sheets.push(rod(bez([0, rim * 0.5], [e * 15, rim + o.dip * 0.35], [e * 10, eye - 4], [0, eye]), wide, deep, 2.4));
        sheets.push(rod(bez([0, eye - 3], [0, eye + 3], [0, eye + 8], [0, eye + 13], 8), t => 4.6 * (1 - t) + 0.5, t => T * (1 - 0.6 * t), 2, true));
        if (o.beads) { bead(0, rim * 0.55, 1.8); bead(0, eye + 0.5, 1.5); }
      }
    } else {
      const m = Math.round(2 * L / 0.8) & ~1, nv = 12;
      sheets.push(S(m + 1, nv, false, (i, j, front) => {
        const s = lerp(L, -L, i / m), a = low(s), b = a + top(s), h = lerp(a, b, j / (nv - 1)), e = Math.min(h - a, b - h);
        const ridge = front ? (o.style === 'points' ? 0.9 * smooth((h - a - rim) / 6) * Math.max(0, 1 - 6 * Math.abs(frac(s / pitch + 0.5) - 0.5)) : 0) + (e < 2.2 ? 0.7 * smooth(e / 0.6) : 0) - (j === 0 || j === nv - 1 ? 0.6 : 0) : 0;
        return at(s, h, front ? T + ridge : 0);
      }));
      if (o.beads) {
        for (let i = -n; i <= n; ++i) { const s = i * pitch; if (o.style === 'band') bead(s, low(s) + top(s) / 2, 1.8 + 0.8 * fall(s)); else { bead(s, low(s) + rim * 0.5, 1.9); if (top(s) > rim + 0.6 * (o.tall - rim) * fall(s) * 0.5 + 6) { bead(s, low(s) + rim + (top(s) - rim) * 0.32, 1.5); bead(s, low(s) + rim + (top(s) - rim) * 0.52, 1.1); } } }
      }
    }
    // Eyelets at the ends for elastic or a ribbon: a tube standing on the band's lower edge.
    for (const e of [1, -1]) {
      const c = at(e * L, 0, T / 2), f = angleAt(e * L), t = [e * Math.cos(f) * A, -e * Math.sin(f) * B], l = Math.hypot(...t), q = [c[0] + t[0] / l * 3, c[1] + t[1] / l * 3], z = low(L), h = rim * 0.75;
      if (z > 0.6) wall.push(S(40, 2, true, (i, j, front) => { const a = TAU * i / 40, r = j ? 4 : 2.7, u = lean * z; return [q[0] + N(f)[0] * u + r * Math.cos(a), q[1] + N(f)[1] * u + r * Math.sin(a), front ? z - 0.28 : 0]; }));
      sheets.push(S(40, 2, true, (i, j, front) => { const a = TAU * i / 40, r = j ? 4.6 : 2.1, u = lean * (z + (front ? h : 0)); return [q[0] + N(f)[0] * u + r * Math.cos(a), q[1] + N(f)[1] * u + r * Math.sin(a), z + (front ? h : 0)]; }));
    }
    // Studs, each on a horn-shaped bracket that widens as it rises, clear of the head.
    const studs = [];
    o.studs.forEach((q, i) => {
      const s = taken[i], f = angleAt(s), nn = N(f), tilt = q.out * RAD, w = unit([nn[0] * Math.sin(tilt), nn[1] * Math.sin(tilt), Math.cos(tilt)]), b = o.seat, z0 = low(s);
      const off = Math.max(b * Math.cos(tilt) + 0.4, o.foot * Math.cos(tilt) - 2, 6), rise = Math.max(off + b * Math.cos(tilt) - T - 1, rim) * 1.02 + b * Math.sin(tilt), O = add(at(s, z0, off - lean * z0), [0, 0, 1], rise);
      O[0] += nn[0] * lean * z0; O[1] += nn[1] * lean * z0;
      const back = unit(add([0, -1, 0], w, w[1])), u = cross(back, w), foot = at(s, z0, T / 2), t = [nn[1], -nn[0], 0], rows = 14;
      sheets.push(S(48, rows + 1, true, (i, j, front) => {
        const v = Math.min(1, j / (rows - 1)), a = TAU * i / 48, top = add(add(O, u, b * Math.cos(a)), back, b * Math.sin(a));
        if (!front) return j === 0 ? [foot[0], foot[1], z0] : j >= rows - 1 ? O : add(foot, add(O, foot, -1), v);
        // From a slim oval in the band to the round seat; the edge of the seat is square to the stud.
        const d = unit([top[0] - O[0], top[1] - O[1], 0]), x = d[0] * t[0] + d[1] * t[1], y = d[0] * nn[0] + d[1] * nn[1], low0 = add(add([foot[0], foot[1], z0], t, x * 5), nn, y * (T / 2));
        const g = v ** 1.25;
        return [lerp(low0[0], top[0], lerp(v, g, 0.6)), lerp(low0[1], top[1], lerp(v, g, 0.6)), lerp(low0[2], top[2], v)];
      }));
      sheets.push(stud(k, O, w, back));
      studs.push({o: O, w, f: back});
    });
    // Under a lower edge that is off the bed: a thin wall to snap away, a layer's gap below it.
    if (o.dip > 0) {
      const from = 0.45 * (18 + o.dip * 1.15) * 0.1;
      for (const e of [1, -1]) wall.push(S(140, 2, false, (i, j, front) => { const s = lerp(e > 0 ? L + 3 : -from, e > 0 ? from : -L - 3, i / 139), h = low(s) - 0.28; const x = Math.min(Math.abs(s), L) * Math.sign(s), p = at(x, 0, T / 2 + (front ? 0.6 : -0.6) + lean * Math.max(0.3, h)); return [p[0], p[1], j ? Math.max(0.3, h) : 0]; }));
    }
    return {sheets, beads, wall, studs, wear: q => q, size: [A, B], gap: o.style === 'thorns' ? pitch + 2 : Infinity};
  }

  // A disc to sew or glue onto a hat, hood or helmet.
  function disc(o) {
    const k = SCREWS[o.screw], r = o.seat + 2, sheets = [S(72, 4, true, (i, j, front) => { const a = TAU * i / 72, z = [0, 2, 2.4, 2.8][j], q = [r, r, r - 0.4, r - 1.2][j]; return front ? [q * Math.cos(a), q * Math.sin(a), z] : [0, 0, z]; })];
    for (let i = 0; i < 8; ++i) { const a = TAU * i / 8; sheets.push(Lamp.moved([Lamp.ring(() => 1.5, () => 3.6, 0, 2, 32)], (r + 2.1) * Math.cos(a), (r + 2.1) * Math.sin(a))[0]); }
    const O = [0, 0, 2.8];
    sheets.push(stud(k, O, [0, 0, 1], [0, 1, 0]));
    return {sheets, studs: [{o: O, w: [0, 0, 1], f: [0, 1, 0]}]};
  }
  // A nut to try the screw with.
  function nut(o) {
    const k = SCREWS[o.screw], H = 8, step = k.pitch / 16, n = Math.round(H / step) + 1, R = k.r + 4;
    return S(96, n, true, (i, j, front) => { const a = TAU * i / 96, z = j * step, r = front ? R / Math.cos(((a + PI / 6) % (PI / 3)) - PI / 6) * 0.94 : Math.max(hole(k, z, a, o.gap, 0), z > H - 1 ? k.r + 0.5 - (H - z) * 0.9 + o.gap : 0); return [r * Math.cos(a), r * Math.sin(a), z]; });
  }

  // A standing horn's sheets moved onto a stud: its +x turned to face the way it should.
  function onto(sheets, st, facing, left) {
    const a = (left ? 180 - facing : facing) * RAD, n = cross(st.f, st.w), X = add([n[0] * Math.cos(a), n[1] * Math.cos(a), n[2] * Math.cos(a)], st.f, Math.sin(a)), Y = cross(st.w, X);
    return map(sheets, p => add(add(add(st.o, X, p[0]), Y, p[1]), st.w, p[2]));
  }
  function map(sheets, f) { return sheets.map(s => { const pos = new Float32Array(s.pos.length); for (let i = 0; i < pos.length; i += 3) { const q = f([s.pos[i], s.pos[i + 1], s.pos[i + 2]]); pos[i] = q[0]; pos[i + 1] = q[1]; pos[i + 2] = q[2]; } return {...s, pos}; }); }

  return {SCREWS, TEXTURES, BRANCHES, TIARAS, horn, flatHorn, hanging, headband, tiara, disc, nut, onto, map, cut, crest, play, hole};
})();
