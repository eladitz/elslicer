// Half birds for the Mirror Birds maker. A bird is the same on both sides, so half of one with its flat side on a
// mirror shows whole. Load it after lampkit.js.
//
// x runs from the tail to the beak, y from belly to back, z out of the mirror: the cut is z = 0, which is also the bed.
// So the body is a low dome and the wing stands up out of it, and nothing needs supports as long as the wing leans
// less than LEAN from upright and no feather lies flatter than FLAT. Each part is a closed sheet; they overlap and the
// app joins them.
'use strict';

const BirdKit = (() => {
  const PI = Math.PI, TAU = 2 * PI, clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v)), lerp = (a, b, t) => a + (b - a) * t;
  const smooth = t => { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); }, rad = d => d * PI / 180;
  const LEAN = rad(47), FLAT = Math.sin(rad(39));

  // Lengths are parts of the body's, which is 1 from the front of the head to the tail. head, neck, breast, rump: half
  // heights there; up: how high the head is held; deep: how wide the body is for its height.
  // beak {len, r, hook}; tail {kind, len, spread, n, w}; wing {len, arm, sec, prim, w, n, point, gaps}: the feathers by
  // the body and at the tip, how narrow they are, how pointed the wing is, and how far its tips stand apart.
  const BIRDS = {
    swallow: {name: 'Swallow', head: 0.12, neck: 0.118, breast: 0.145, rump: 0.05, up: 0.035, deep: 0.95, beak: {len: 0.09, r: 0.04, hook: 0.15}, tail: {kind: 'fork', len: 0.95, spread: 17, n: 6, w: 0.055}, wing: {arm: 0.62, sec: 0.46, prim: 0.98, w: 0.044, n: 14, point: 1}},
    dove: {name: 'Dove', head: 0.108, neck: 0.108, breast: 0.185, rump: 0.07, up: 0.075, deep: 0.95, beak: {len: 0.1, r: 0.03, hook: 0.2}, tail: {kind: 'fan', len: 0.62, spread: 36, n: 9, w: 0.085}, wing: {arm: 0.6, sec: 0.58, prim: 0.8, w: 0.052, n: 14, point: 0.45}},
    hummingbird: {name: 'Hummingbird', head: 0.135, neck: 0.122, breast: 0.155, rump: 0.065, up: 0.06, deep: 0.95, beak: {len: 0.58, r: 0.03, hook: 0.06}, tail: {kind: 'fan', len: 0.42, spread: 26, n: 7, w: 0.075}, wing: {arm: 0.42, sec: 0.36, prim: 0.95, w: 0.046, n: 12, point: 1}},
    robin: {name: 'Robin', head: 0.165, neck: 0.172, breast: 0.22, rump: 0.075, up: 0.07, deep: 0.95, beak: {len: 0.12, r: 0.035, hook: 0.1}, tail: {kind: 'fan', len: 0.55, spread: 15, n: 6, w: 0.07}, wing: {arm: 0.5, sec: 0.5, prim: 0.68, w: 0.055, n: 12, point: 0.4}},
    raven: {name: 'Raven', head: 0.128, neck: 0.132, breast: 0.175, rump: 0.075, up: 0.04, deep: 0.95, beak: {len: 0.22, r: 0.06, hook: 0.3}, tail: {kind: 'wedge', len: 0.68, spread: 26, n: 9, w: 0.085}, wing: {arm: 0.72, sec: 0.62, prim: 0.92, w: 0.052, n: 15, point: 0.5, gaps: 1}},
    eagle: {name: 'Eagle', head: 0.128, neck: 0.132, breast: 0.185, rump: 0.085, up: 0.035, deep: 0.95, beak: {len: 0.17, r: 0.07, hook: 0.75}, tail: {kind: 'fan', len: 0.56, spread: 30, n: 9, w: 0.1}, wing: {arm: 0.95, sec: 0.68, prim: 0.98, w: 0.056, n: 16, point: 0.35, gaps: 1}},
    gull: {name: 'Gull', head: 0.122, neck: 0.12, breast: 0.165, rump: 0.065, up: 0.045, deep: 0.95, beak: {len: 0.17, r: 0.04, hook: 0.3}, tail: {kind: 'fan', len: 0.44, spread: 22, n: 7, w: 0.085}, wing: {arm: 1.05, sec: 0.42, prim: 0.92, w: 0.046, n: 17, point: 0.95}},
    parrot: {name: 'Parrot', head: 0.15, neck: 0.142, breast: 0.175, rump: 0.07, up: 0.05, deep: 0.95, beak: {len: 0.15, r: 0.095, hook: 0.95}, tail: {kind: 'wedge', len: 1.35, spread: 7, n: 7, w: 0.07}, wing: {arm: 0.66, sec: 0.56, prim: 0.88, w: 0.052, n: 14, point: 0.6}},
  };
  // lift: how far up the wing is from level, curl: how much further its tip is, sweep: how far back it points, all in
  // degrees; spread: how far its feathers fan out, 1 for all the way.
  const POSES = {
    up: {name: 'Wings up', lift: 36, curl: 4, sweep: 4, spread: 1}, high: {name: 'High and folded', lift: 42, curl: -14, sweep: 26, spread: 0.45},
    glide: {name: 'Gliding', lift: 6, curl: 8, sweep: 0, spread: 1}, down: {name: 'Wings down', lift: -34, curl: -11, sweep: 4, spread: 1},
    dive: {name: 'Swept back', lift: 14, curl: -8, sweep: 40, spread: 0.35}, reach: {name: 'Reaching forward', lift: 30, curl: 10, sweep: -18, spread: 1},
  };
  const STYLES = {feathers: 'Feathered', smooth: 'Smooth', facets: 'Faceted', ribs: 'Ribbed'};

  // A smooth curve through [x, y] points that never overshoots.
  function curve(pts) {
    const n = pts.length, d = [], m = [];
    for (let i = 0; i + 1 < n; ++i) d.push((pts[i + 1][1] - pts[i][1]) / (pts[i + 1][0] - pts[i][0]));
    for (let i = 0; i < n; ++i) m.push(i === 0 ? d[0] : i === n - 1 ? d[n - 2] : d[i - 1] * d[i] <= 0 ? 0 : 2 * d[i - 1] * d[i] / (d[i - 1] + d[i]));
    return x => {
      if (x <= pts[0][0]) return pts[0][1];
      if (x >= pts[n - 1][0]) return pts[n - 1][1];
      let i = 0; while (x > pts[i + 1][0]) ++i;
      const h = pts[i + 1][0] - pts[i][0], t = (x - pts[i][0]) / h, t2 = t * t, t3 = t2 * t;
      return (2 * t3 - 3 * t2 + 1) * pts[i][1] + (t3 - 2 * t2 + t) * h * m[i] + (3 * t2 - 2 * t3) * pts[i + 1][1] + (t3 - t2) * h * m[i + 1];
    };
  }
  // A sheet, turned the right way out.
  function solid(nu, nv, wrap, at) {
    const s = Lamp.sheet(nu, nv, wrap, at), P = s.pos, I = Lamp.sheetIndices(nu, nv, wrap);
    let v = 0;
    for (let k = 0; k < I.length; k += 3) { const a = 3 * I[k], b = 3 * I[k + 1], c = 3 * I[k + 2];
      v += P[a] * (P[b + 1] * P[c + 2] - P[b + 2] * P[c + 1]) - P[a + 1] * (P[b] * P[c + 2] - P[b + 2] * P[c]) + P[a + 2] * (P[b] * P[c + 1] - P[b + 1] * P[c]); }
    return v < 0 ? swap(s) : s;
  }
  const swap = s => { const n = s.pos.length / 2, pos = new Float32Array(2 * n); pos.set(s.pos.subarray(n)); pos.set(s.pos.subarray(0, n), n); return {...s, pos}; };
  const moved = (sheets, f) => sheets.map(s => { const pos = new Float32Array(s.pos.length); for (let k = 0; k < pos.length; k += 3) { const q = f(s.pos[k], s.pos[k + 1], s.pos[k + 2]); pos[k] = q[0]; pos[k + 1] = q[1]; pos[k + 2] = q[2]; } return {...s, pos}; });

  // How wide a feather is along its length, 0 to 1, of 1 at its widest; start: at its root.
  const vane = (t, sharp, start = 0.5) => { const end = sharp ? 0.6 : 0.8; return (start + (1 - start) * smooth(t / 0.45)) * (t > end ? Math.sqrt(Math.max(0, 1 - ((t - end) / (1 - end)) ** 2)) : 1); };
  // What stands out on a feather, in mm: a shaft down the middle and barbs off it. t along it, c across it from -1 to 1.
  function relief(style, t, c, len) {
    if (style === 'feathers') { const s = t * len - Math.abs(c) * 2.2; return 0.3 * Math.exp(-((c / 0.13) ** 2)) + 0.13 * (Math.cos(TAU * s / 2.3) - 1) * smooth((1 - Math.abs(c)) / 0.15) * smooth((0.93 - t) / 0.1); }
    if (style === 'ribs') return 0.22 * (Math.cos(3 * PI * c) - 1) * smooth((0.95 - t) / 0.1);
    return 0;
  }

  // One half bird. o: {bird, style, size: mm from the beak to the end of the tail, lift, curl, sweep, spread, tail: how
  // far the tail is spread (1 as it usually is), wing: how long the wing is (1 as usual), thick: the feathers', mm}.
  // Gives {main, trim: the beak and eye, problems}.
  function half(o) {
    const b = BIRDS[o.bird], style = o.style, S = o.size / (1 + b.beak.len + b.tail.len), main = [], trim = [], facets = style === 'facets';
    // The body: [along it from the head, half its height there] and the height of its middle.
    const hh = curve([[0, 0.28 * b.head], [0.03, 0.62 * b.head], [0.085, 0.9 * b.head], [0.15, b.head], [0.25, b.neck], [0.43, b.breast], [0.74, lerp(b.rump, b.breast, 0.5)], [1, b.rump]]);
    const mid = curve([[0, b.up * 0.72], [0.13, b.up], [0.28, b.up * 0.7], [0.5, 0], [0.8, 0.012], [1, 0.02]]);
    const X = u => (1 - u) * S, scale = clamp(0.055 * S, 2.4, 5);
    const coat = (u, c) => { // scales like small feathers, or ribs, over the body
      if (style === 'ribs') return 0.35 * (Math.cos(TAU * 3.5 * c) - 1) * smooth((1 - Math.abs(c)) / 0.2) * smooth((u - 0.2) / 0.1);
      if (style !== 'feathers') return 0;
      const x = u * S / scale, y = Math.asin(clamp(c, -1, 1)) * hh(u) * S / scale;
      let out = 0;
      for (let k = Math.floor(x) - 1; k <= Math.floor(x) + 1; ++k) { const w = y - (k % 2 ? 0.5 : 0), e = w - Math.round(w), t = x - k - 0.35 * (1 - 4 * e * e); if (t > -1.1 && t <= 0.25) out = Math.max(out, (t + 1.1) / 1.35); }
      return 0.42 * out * smooth((1 - Math.abs(c)) / 0.35) * smooth((u - 0.2) / 0.12) * smooth((1.02 - u) / 0.1);
    };
    const nu = facets ? 12 : style === 'smooth' ? 70 : Math.min(230, Math.ceil(S / 0.42)), nv = facets ? 7 : style === 'smooth' ? 33 : 65;
    const stops = [0, 0.04, 0.11, 0.19, 0.28, 0.38, 0.49, 0.6, 0.71, 0.82, 0.92, 1.06];
    const dome = (u, c) => hh(Math.min(u, 1)) * b.deep * S * Math.sqrt(Math.max(0, 1 - c * c));
    main.push(solid(nu, nv, false, (i, j, front) => {
      const u = facets ? stops[i] : 1.06 * i / (nu - 1), c = facets ? Math.sin(PI / 2 * (2 * j / (nv - 1) - 1)) : Math.sin(PI / 2 * (2 * j / (nv - 1) - 1)), h = hh(Math.min(u, 1));
      return [X(u), (mid(u) + h * c) * S, front ? dome(u, c) + (Math.abs(c) < 0.9999 ? coat(u, c) + 0.02 : 0) : 0];
    }));
    // The beak, half a cone that curves down, from inside the head.
    const k = b.beak, r0 = Math.max(0.9, k.r * S), bl = k.len * S, back = 0.07 * S, bn = facets ? 5 : 22, bm = facets ? 5 : 17;
    trim.push(solid(bn, bm, false, (i, j, front) => {
      const t = i / (bn - 1), c = Math.sin(PI / 2 * (2 * j / (bm - 1) - 1)), l = t * (bl + back) - back, f = Math.max(0, l) / bl, r = r0 * (l < 0 ? 1 : lerp(1, 0.16, f ** (k.hook > 0.5 ? 1.5 : 0.85)));
      return [S + l * (1 - 0.18 * k.hook * f), b.up * 0.72 * S - 0.08 * r0 - k.hook * bl * 0.62 * f * f * f ** (k.hook > 0.5 ? 0.6 : 0) + r * c, front ? Math.max(r, 0.6) * 0.95 * Math.sqrt(Math.max(0, 1 - c * c)) : 0];
    }));
    const er = Math.max(0.75, 0.2 * b.head * S), eu = 0.105, ec = 0.3, en = facets ? 6 : 20, em = facets ? 4 : 11, ez = dome(eu, ec) - 0.25 * er;
    trim.push(solid(en, em, true, (i, j, front) => { const a = TAU * i / en, f = PI * j / (em - 1), q = front ? er * Math.sin(f) : 0; return [X(eu) + q * Math.cos(a), (mid(eu) + hh(eu) * ec) * S + q * Math.sin(a), ez - er * Math.cos(f)]; }));

    // A feather by its middle line: at(l) the point l along it, side the direction across it, in the flat; then place()
    // puts the flat point and the height above it in space.
    // The side that faces the bed, under, is left plain but for its shaft.
    const feather = (nl, nc, len, wid, thick, sharp, at, place, under = null) => solid(nl, nc, false, (i, j, front) => {
      const t = i / (nl - 1), c = 2 * j / (nc - 1) - 1, [x, y, sx, sy] = at(t), w = wid * Math.max(0.02, vane(t, sharp, under === null ? 0.5 : clamp(1 - 0.04 * len / wid, 0.5, 0.9))) * c;
      const h = Math.max(0.35, thick * (1 - 0.35 * c * c) * (1 - 0.3 * t)) + ((front ? 1 : -1) * under > 0 ? style === 'feathers' ? 0.2 * Math.exp(-((c / 0.13) ** 2)) : 0 : relief(style, t, c, len));
      // A wing feather grows out of the bones from nothing, so its root is no shelf.
      const grow = under === null ? 1 : Math.min(1, (t * len + 0.02) / (2 * thick + 0.8));
      return place(x + sx * w, y + sy * w, (front ? h : -h) * grow, t, c, grow);
    });

    // The tail, lying on the mirror: the middle feathers on top.
    const T = b.tail, tn = T.n, spread = rad(T.spread) * o.tail, tl = T.len * S, root = [X(0.97), 0.02 * S], fans = [];
    for (let i = 0; i < tn; ++i) fans.push(tn > 1 ? 2 * i / (tn - 1) - 1 : 0);
    fans.sort((p, q) => Math.abs(q) - Math.abs(p));
    const tail = (q, share, up, wide) => {
      const a = q * spread, len = tl * share * (T.kind === 'fork' ? 0.42 + 0.58 * Math.abs(q) ** 1.4 : T.kind === 'wedge' ? 1 - (T.len > 1 ? 0.62 : 0.3) * Math.abs(q) ** 1.1 : 1 - 0.1 * q * q), bow = T.kind === 'fork' ? 0.22 * q : 0.05 * q;
      const top = up + o.thick * (1.5 - 0.7 * Math.abs(q)), w = Math.max(1.1, T.w * S * wide * (0.6 + 0.4 * Math.min(o.tail, 1.3)));
      main.push(feather(facets ? 4 : 44, facets ? 3 : 13, len, w, 1, T.kind === 'fork' || T.len > 1,
        t => { const e = a + bow * t, l = len * t; return [root[0] - Math.cos(a + bow * t / 2) * l, root[1] - Math.sin(a + bow * t / 2) * l * -1, Math.sin(e), Math.cos(e)]; },
        (x, y, h, t, c) => [x, y, h > 0 ? top * (1 - 0.35 * t) * (1 - 0.3 * c * c) + relief(style, t, c, len) + 0.25 : 0]));
    };
    for (const q of fans) tail(q, 1, 0, 1);
    for (const q of fans) if (Math.abs(q) < 0.95 || tn < 7) tail(q * 0.8, T.kind === 'fork' ? 0.5 : Math.min(0.45, 0.4 / T.len), o.thick * 0.9, 1.05);

    // The wing, worked out flat first: u back from its front edge, v out along it. It is then bent along v and set in
    // the body, lifted from level.
    const W = b.wing, wl = o.wing, l0 = clamp(rad(o.lift), -LEAN, LEAN), l1 = clamp(l0 + rad(o.curl), -LEAN, LEAN);
    const arm = W.arm * S * wl, reach = arm + W.prim * S * wl, steep = Math.max(Math.abs(l0), Math.abs(l1)), most = Math.acos(clamp(FLAT / Math.cos(steep), 0, 1));
    const lift = v => lerp(l0, l1, smooth(v / reach)), N = 120, C = [[0, 0]];
    for (let i = 0; i < N; ++i) { const a = lift(reach * 1.3 * (i + 0.5) / N), d = reach * 1.3 / N; C.push([C[i][0] + Math.sin(a) * d, C[i][1] + Math.cos(a) * d]); }
    const su = 0.36, base = [X(su), (mid(su) + hh(su) * 0.35 * Math.sign(Math.sin(l0) + 0.2)) * S, 0.3 * hh(su) * S];
    const place = (u, v, h) => {
      const f = clamp(v / reach / 1.3 * N, 0, N - 1e-6), i = Math.floor(f), a = lift(v), q = v < 0 ? [v * Math.sin(l0), v * Math.cos(l0)] : [lerp(C[i][0], C[i + 1][0], f - i), lerp(C[i][1], C[i + 1][1], f - i)];
      return [base[0] - u, base[1] + q[0] + Math.cos(a) * h, Math.max(0, base[2] + q[1] - Math.sin(a) * h)]; };
    // The bones: out and forward to the wrist, then out and back. Pulled in, the wrist goes further forward.
    const tuck = 1 - o.spread, joints = [[0, -0.03 * arm], [-0.1 * arm, 0.3 * arm], [-(0.16 + 0.1 * tuck) * arm, 0.58 * arm], [(0.02 + 0.12 * tuck) * arm, arm]];
    let bu = curve(joints.map(([u, v]) => [v, u])), lean = [0, 0];
    for (let i = 0; i < 60; ++i) { const v = lerp(joints[0][1], arm, i / 60), a = Math.atan((bu(v + arm / 60) - bu(v)) * 60 / arm); lean = [Math.min(lean[0], a), Math.max(lean[1], a)]; }
    // No bone may lie flatter than a feather either, so the wing is straightened, and swept, only as far as that.
    const bent = Math.min(1, Math.tan(most * 0.8) / Math.tan(Math.max(-lean[0], lean[1]))), full = bu; bu = v => full(v) * bent;
    const sweep = clamp(rad(o.sweep), -most - Math.atan(bent * Math.tan(lean[0])), most - Math.atan(bent * Math.tan(lean[1])));
    const turn = (u, v) => [u * Math.cos(sweep) + v * Math.sin(sweep), v * Math.cos(sweep) - u * Math.sin(sweep)];
    const bone = q => { const v = lerp(joints[0][1], arm, q); return turn(bu(v), v); };
    // The wing's front edge at v: nothing but the bones sticks out in front of it.
    const edge = Array.from({length: 61}, (_, i) => bone(i / 60)), front = v => { if (v <= edge[0][1]) return edge[0][0]; if (v >= edge[60][1]) return edge[60][0] - 0.1 * (v - edge[60][1]); let i = 0; while (v > edge[i + 1][1]) ++i; return lerp(edge[i][0], edge[i + 1][0], (v - edge[i][1]) / (edge[i + 1][1] - edge[i][1])); };
    const n = W.n, inner = rad(lerp(38, 72, o.spread)), outer = rad(lerp(16, 2, o.spread));
    // A row of feathers along the bones: share of the full length, how thick, how wide, from where to where.
    const row = (count, share, thick, wide, from, to, flat) => {
      for (let i = 0; i < count; ++i) {
        const q = lerp(from, to, count > 1 ? i / (count - 1) : 0), p = bone(q), hand = smooth((q - 0.42) / 0.5);
        const shape = lerp(1 - 0.28 * smooth((q - 0.78) / 0.22), 0.72 + 0.28 * smooth((q - 0.4) / 0.6), W.point);
        const len = S * wl * share * lerp(W.sec, W.prim, hand) * lerp(1, shape, hand), dir = clamp(lerp(inner, outer, q ** 0.85) + sweep, -most, most), bow = (W.gaps ? -0.1 : 0.16) * hand;
        const wid = Math.max(1, W.w * S * wl * wide * (W.gaps && share === 1 ? lerp(1, 0.72, hand) : 1)), tilt = flat ? 0 : 0.28;
        const path = t => { const a = clamp(dir + bow * t, -most, most), m = clamp(dir + bow * t / 2, -most, most); return [p[0] + Math.sin(m) * len * t, p[1] + Math.cos(m) * len * t, Math.cos(a), -Math.sin(a)]; };
        main.push(feather(facets ? 4 : share === 1 ? 46 : 24, facets ? 3 : share === 1 ? 13 : 9, len, wid, thick, W.point > 0.8 && hand > 0.6 && share === 1, path, (u, v, h, t, c, grow) => place(Math.max(u, front(v)), v, h + tilt * c * grow), Math.abs(l0 + l1) < 0.2 ? 0 : l0 + l1));
      }
    };
    const th = o.thick / 2;
    row(n, 1, th, 1, 0.02, 1, false);
    row(n, 0.5, th * 1.75, 1.05, 0.02, 0.95, false);
    row(Math.round(n * 0.9), 0.27, th * 2.5, 1.05, 0, 0.9, true);
    const ra = Math.max(1.2, 0.031 * S * Math.sqrt(wl)), an = facets ? 6 : 24, al = facets ? 8 : 50;
    main.push(solid(an, al, true, (i, j, front) => {
      const q = 1.06 * j / (al - 1), p = bone(q), g = TAU * i / an, r = front ? ra * lerp(1.35, 0.4, Math.min(1, q) ** 1.5) * Math.sqrt(Math.max(0, 1 - Math.max(0, (q - 0.93) / 0.13) ** 2)) : 0;
      return place(p[0] + 1.25 * r * Math.cos(g), p[1], Math.max(0.9, 1) * r * Math.sin(g));
    }));
    return {main, trim, scale: S, reach};
  }
  return {BIRDS, POSES, STYLES, half, swap, moved, LEAN};
})();
if (typeof module !== 'undefined') module.exports = BirdKit;
