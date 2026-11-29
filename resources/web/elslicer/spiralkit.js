// Spirals, shared by the Ornaments and Earrings makers: the outlines they are cut from, with modifiers that make
// more shapes from each, and the spiral twisted on a rod.
//
// Twisted on a rod: thin closed rings, one inside the next,
// joined by a spine down the middle line; a hub in the middle with a hole for the rod's hook and a tab on the top
// edge with a hole for its catch. Turn the rod and hook it in, and the rings stay turned round it, each a little
// more than the one outside it.
//
// Uses the page's canvasFor, rawAlpha and fittedSheet (the same in every maker that loads this) and lampkit.js.
'use strict';

// Exact distance in mm from each pixel inside (raw > 127) to the nearest one outside, by the lower envelope of
// parabolas, one row and then one column at a time (Felzenszwalb and Huttenlocher).
function exactDistanceIn(raw, W, H, k) {
  const big = 1e12, f = new Float64Array(W * H), line = new Float64Array(Math.max(W, H)), out = new Float64Array(Math.max(W, H));
  const v = new Int32Array(Math.max(W, H)), z = new Float64Array(Math.max(W, H) + 1);
  const pass = len => { let q = 0; v[0] = 0; z[0] = -big; z[1] = big;
    for (let i = 1; i < len; ++i) { let s;
      while ((s = ((line[i] + i * i) - (line[v[q]] + v[q] * v[q])) / (2 * i - 2 * v[q])) <= z[q]) --q;
      v[++q] = i; z[q] = s; z[q + 1] = big; }
    q = 0; for (let i = 0; i < len; ++i) { while (z[q + 1] < i) ++q; out[i] = (i - v[q]) ** 2 + line[v[q]]; } };
  for (let n = 0; n < f.length; ++n) f[n] = raw[n] > 127 ? big : 0;
  for (let i = 0; i < W; ++i) { for (let j = 0; j < H; ++j) line[j] = f[j * W + i]; pass(H); for (let j = 0; j < H; ++j) f[j * W + i] = out[j]; }
  for (let j = 0; j < H; ++j) { for (let i = 0; i < W; ++i) line[i] = f[j * W + i]; pass(W); for (let i = 0; i < W; ++i) f[j * W + i] = out[i]; }
  const d = new Float32Array(W * H);
  for (let n = 0; n < d.length; ++n) d[n] = f[n] ? (Math.sqrt(f[n]) - 0.5) / k : 0;
  return d;
}

const Spiral = (() => {
  // As measured on ornaments of this kind: the bar 1.1 mm wide and 1.9 mm tall, hooks 1 mm thick that reach 1.4 mm
  // out (through the rings) and turn up 0.8 mm; a 1.8 mm hole in the middle, 3 mm in the tab; a 1.2 mm spine.
  const ROD = {bar: 1.1, tall: 1.9, leg: 1.4, tip: 0.8, hookZ: 1.0, hole: 1.8, tabHole: 3, spine: 1.2};
  const clamp = v => Math.max(0, Math.min(255, v));

  // outline: [[x, y], …] in mm, or a picture's shape from pictureShape(). o: {ring, gap, thick, hub (across), twist (whole turns), open, loop: 'leaf' or {ro, ri},
  // reach: how far past the top of the tab's hole the rod's catch sits (mm), so hooking it stretches the rings and they
  // stay taut}.
  // Gives {body, rod, look, problems, rings, size: [w, h]}: body is the rings' sheet, rod the rod's sheets as it
  // prints, look the sheets as it hangs (twisted, the rod in place), with the top up the z axis.
  function build(outline, o, res) {
    res = Math.min(res, 0.2);  // the rings are only about a millimetre wide
    const k = 1 / res, problems = [], shape = Array.isArray(outline) ? polygonShape(outline) : outline;
    const cv = canvasFor(k, shape.x0 - 1, shape.x1 + 1, shape.y0 - 1, shape.y1 + 8);
    const [c, g] = cv.make(); shape.draw(g);
    const raw = rawAlpha(c), N = cv.W * cv.H, d = exactDistanceIn(raw, cv.W, cv.H, k);
    // The middle: the deepest point inside, the one nearest the middle of the deepest ones when there are several.
    let dmax = 0; for (let n = 0; n < N; ++n) dmax = Math.max(dmax, d[n]);
    let sx = 0, sy = 0, cnt = 0;
    for (let n = 0; n < N; ++n) if (d[n] >= dmax - 0.5) { sx += n % cv.W; sy += Math.floor(n / cv.W); ++cnt; }
    sx /= cnt; sy /= cnt;
    let best = 1e18, cn = 0;
    for (let n = 0; n < N; ++n) if (d[n] >= dmax - 0.5) { const e = (n % cv.W - sx) ** 2 + (Math.floor(n / cv.W) - sy) ** 2; if (e < best) { best = e; cn = n; } }
    const cx = (cn % cv.W - cv.ox) / k, cy = (cv.oy - Math.floor(cn / cv.W)) / k;
    const pitch = o.ring + o.gap, hubR = Math.min(o.hub / 2, dmax - pitch);
    // The tab on the top edge, straight above the middle.
    const ic = Math.round(cv.ox + cx * k); let jt = 0; while (jt < cv.H - 1 && raw[jt * cv.W + ic] < 128) ++jt;
    const top = (cv.oy - jt) / k, ty0 = top + ROD.tabHole / 2 + 1.0, half = ROD.tabHole / 2 + 1.6;
    const [tc, tg] = cv.make(); tg.beginPath(); tg.roundRect(cx - half, top - o.ring, 2 * half, ty0 - top + o.ring + half, 1.5); tg.fill();
    const tabRaw = rawAlpha(tc);
    const LO = new Float32Array(N), HI = new Float32Array(N), RAW = new Uint8Array(N);
    for (let j = 0; j < cv.H; ++j)
      for (let i = 0; i < cv.W; ++i) {
        const n = j * cv.W + i;
        if (!raw[n] && !tabRaw[n]) continue;
        const x = (i - cv.ox) / k - cx, y = (cv.oy - j) / k - cy, r = Math.hypot(x, y);
        // The gaps run where turn is whole: the outer ring is a full ring wide.
        const turn = Math.max(-0.5, (d[n] - o.ring - o.gap / 2) / pitch), hub = r < hubR || d[n] > dmax - pitch / 2;
        let cov = Math.min(raw[n], hub ? 255 : clamp(127.5 + (Math.abs(turn - Math.round(turn)) * pitch - o.gap / 2) * k * 255));
        cov = Math.max(cov, Math.min(raw[n], clamp(127.5 + (ROD.spine / 2 - Math.abs(x)) * k * 255)));
        cov = Math.min(cov, clamp(127.5 + (Math.max(Math.abs(x), Math.abs(y)) - ROD.hole / 2) * k * 255));
        cov = Math.max(cov, tabRaw[n]);
        cov = Math.min(cov, clamp(127.5 + (Math.max(Math.abs(x), Math.abs(y + cy - ty0)) - ROD.tabHole / 2) * k * 255));
        RAW[n] = cov;
        if (cov > 127) HI[n] = o.thick;
      }
    // Keep only what joins the middle, so no crumb falls loose.
    const kept = new Uint8Array(N), start = Math.round(cv.oy - cy * k) * cv.W + Math.round(cv.ox + (cx + (ROD.hole / 2 + hubR) / 2) * k), stack = [start];
    kept[start] = 1;
    while (stack.length) { const q = stack.pop(), i = q % cv.W;
      for (const e of [i > 0 ? q - 1 : -1, i < cv.W - 1 ? q + 1 : -1, q - cv.W, q + cv.W]) if (e >= 0 && e < N && !kept[e] && RAW[e] > 127) { kept[e] = 1; stack.push(e); } }
    let x0 = Infinity, x1 = -Infinity, y0 = Infinity, y1 = -Infinity;
    for (let n = 0; n < N; ++n) {
      if (!kept[n]) { if (RAW[n] > 127) RAW[n] = 127; HI[n] = 0; continue; }
      const x = (n % cv.W - cv.ox) / k, y = (cv.oy - Math.floor(n / cv.W)) / k;
      x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y);
    }
    const body = fittedSheet(cv, LO, HI, RAW);

    // The rod as it prints, lying flat along y: a thin bar on edge, a J hook at its foot for the middle, the same catch
    // higher up for the tab, and a loop at the top. The hooks are lower than the bar, so they pass through the holes.
    const {bar: b, tall: h, leg, tip, hookZ} = ROD, D = ty0 - cy;
    const loop = o.loop === 'leaf' ? {ro: 6, ri: 3.3} : o.loop, yl = D + ROD.tabHole / 2 + (o.reach ?? 1.5) + 3 + (o.loop === 'leaf' ? 1 : loop.ri);
    // A hook: a leg out through the hole, its tip turned along the rod, down at the foot (the rings pull the middle up
    // against it) and up at the catch (they pull the tab down onto it).
    const hook = (y, down) => [Lamp.box(b / 2 - 0.1, b / 2 + leg, y, y + 1, 0, hookZ),
      Lamp.box(b / 2 + leg - 0.05, b / 2 + leg + tip, down ? y - 1.2 : y, down ? y + 1 : y + 2.2, 0, hookZ)];
    // The catch's leg sits against the top of the tab's hole, and reach beyond it.
    const yc = D + ROD.tabHole / 2 - 0.5 + (o.reach ?? 1.5);  // the foot's leg is 0.5 below the middle's centre
    const end = () => o.loop === 'leaf'
      ? Lamp.sheet(96, 2, true, (i, j, front) => { const a = 2 * Math.PI * i / 96, s = j ? 1 : 0.55;
          return [2.3 * s * Math.sin(a) * (1 - 0.35 * Math.cos(a)), yl + 6 + 6 * s * -Math.cos(a), front ? h : 0]; })
      : Lamp.sheet(72, 2, true, (i, j, front) => { const a = 2 * Math.PI * i / 72, r = j ? loop.ro : loop.ri;
          return [r * Math.cos(a), yl + loop.ri + r * Math.sin(a) - 0.3, front ? h : 0]; });
    const rodAt = map => [Lamp.box(-b / 2, b / 2, 0, yl + 0.6, 0, h), ...hook(0, true), ...hook(yc), end()]
      .map(sh => { const pos = sh.pos; for (let q = 0; q < pos.length; q += 3) { const v = map(pos[q], pos[q + 1], pos[q + 2]); pos[q] = v[0]; pos[q + 1] = v[1]; pos[q + 2] = v[2]; } return sh; });
    const rod = rodAt((x, y, z) => [x, y, z]);

    // As it hangs: the rings turned round the rod, the outer one not at all and the middle the full turns, so the
    // rod's two hooks line up again. Each ring turns as one, the gaps with the nearer ring.
    let look = null;
    if (o.open) {
      const span = Math.max(1, Math.floor((dmax - hubR) / pitch) * pitch), ax = o.thick / 2;
      const turned = (x, y, z) => { const i = Math.max(0, Math.min(cv.W - 1, Math.round(cv.ox + x * k))), j = Math.max(0, Math.min(cv.H - 1, Math.round(cv.oy - y * k)));
        const t = Math.max(0, Math.min(1, Math.floor((d[j * cv.W + i] + o.gap / 2) / pitch) * pitch / span)), th = 2 * Math.PI * o.twist * t, dx = x - cx, dz = z - ax;
        return [cx + dx * Math.cos(th) - dz * Math.sin(th), ax + dx * Math.sin(th) + dz * Math.cos(th), y]; };
      const pos = new Float32Array(body.pos);
      for (let e = 0; e < pos.length; e += 3) { const v = turned(pos[e], pos[e + 1], pos[e + 2]); pos[e] = v[0]; pos[e + 1] = v[1]; pos[e + 2] = v[2]; }
      // The rod stands on edge in front of the rings, along the spine, its hooks through the holes.
      look = {body: {...body, pos}, rod: rodAt((x, y, z) => [cx + z - hookZ / 2, -(x - b / 2 - 0.15), cy + y - 0.5])};
    }
    if (hubR < 2.2) problems.push('The middle is too small for the hook: make it bigger.');
    if (o.thick > 1.2) problems.push('Thick rings are stiff to twist: 0.8 mm or thinner turns easily.');
    if (o.gap < 0.6) problems.push('A gap under 0.6 mm may close up as it prints, joining the rings: make it wider.');
    if (hubR < o.hub / 2 - 0.1) problems.push('The middle is as big as the shape allows: make it smaller or the rings narrower.');
    return {body, rod, look, problems, holes: {middle: [cx, cy], tab: [cx, ty0]}, rings: Math.max(0, Math.round((dmax - hubR) / pitch)), size: [x1 - x0, y1 - y0], rodLength: yl + (o.loop === 'leaf' ? 12 : 2 * loop.ri)};
  }

  const polygonShape = pts => { const xs = pts.map(q => q[0]), ys = pts.map(q => q[1]);
    return {x0: Math.min(...xs), x1: Math.max(...xs), y0: Math.min(...ys), y1: Math.max(...ys),
      draw: g => { g.beginPath(); g.moveTo(...pts[0]); for (const q of pts.slice(1)) g.lineTo(...q); g.closePath(); g.fill(); }}; };

  // ---------------------------------------------------------------------------------------------------------------
  // A picture as a shape: its subject as one solid silhouette, smoothed, with its holes filled, so the rings follow
  // the outside of it. The subject is what is opaque in a picture with a clear background, otherwise what is darker
  // than threshold (0 to 100; lighter with invert). smooth: how much to round it, in hundredths of its size.
  const silhouettes = new WeakMap();
  function silhouette(img, threshold, invert, smooth) {
    const key = `${threshold}|${invert}|${smooth}`, kept = silhouettes.get(img);
    if (kept && kept.key === key) return kept.mask;
    const most = 500, sc = Math.min(1, most / Math.max(img.width, img.height)), W = Math.max(8, Math.round(img.width * sc)) + 4, H = Math.max(8, Math.round(img.height * sc)) + 4;
    const c = document.createElement('canvas'); c.width = W; c.height = H;
    const g = c.getContext('2d', {willReadFrequently: true}); g.drawImage(img, 2, 2, W - 4, H - 4);
    const d = g.getImageData(0, 0, W, H).data, N = W * H;
    let clear = 0; for (let n = 0; n < N; ++n) if (d[4 * n + 3] < 128) ++clear;
    const byAlpha = clear > 0.05 * (W - 4) * (H - 4) + 4 * (W + H), t = threshold / 100 * 255;
    let v = new Float32Array(N);
    for (let n = 0; n < N; ++n) { const a = d[4 * n + 3], l = 0.3 * d[4 * n] + 0.59 * d[4 * n + 1] + 0.11 * d[4 * n + 2];
      v[n] = byAlpha ? (a > 127 ? 1 : 0) : a > 127 && (invert ? l > t : l < t) ? 1 : 0; }
    // Smooth: a few box blurs, then cut at half again.
    const r = Math.round(smooth / 100 * Math.max(W, H));
    if (r > 0) { const tmp = new Float32Array(N);
      for (let pass = 0; pass < 3; ++pass) {
        for (let j = 0; j < H; ++j) { let s = 0; for (let i = -r; i <= r; ++i) s += v[j * W + Math.max(0, Math.min(W - 1, i))];
          for (let i = 0; i < W; ++i) { tmp[j * W + i] = s / (2 * r + 1); s += v[j * W + Math.min(W - 1, i + r + 1)] - v[j * W + Math.max(0, i - r)]; } }
        for (let i = 0; i < W; ++i) { let s = 0; for (let j = -r; j <= r; ++j) s += tmp[Math.max(0, Math.min(H - 1, j)) * W + i];
          for (let j = 0; j < H; ++j) { v[j * W + i] = s / (2 * r + 1); s += tmp[Math.min(H - 1, j + r + 1) * W + i] - tmp[Math.max(0, j - r) * W + i]; } } }
      for (let n = 0; n < N; ++n) v[n] = v[n] > 0.5 ? 1 : 0; }
    // The biggest piece only, with its holes filled: the background is what joins the border.
    const label = new Int32Array(N).fill(-1), stack = [];
    let biggest = -1, most2 = 0;
    for (let n = 0; n < N; ++n) if (v[n] && label[n] < 0) {
      let size = 0; label[n] = n; stack.push(n);
      while (stack.length) { const q = stack.pop(), i = q % W; ++size;
        for (const e of [i > 0 ? q - 1 : -1, i < W - 1 ? q + 1 : -1, q - W, q + W]) if (e >= 0 && e < N && v[e] && label[e] < 0) { label[e] = n; stack.push(e); } }
      if (size > most2) { most2 = size; biggest = n; } }
    if (biggest < 0) { silhouettes.set(img, {key, mask: null}); return null; }
    const out = new Uint8Array(N);
    for (let n = 0; n < N; ++n) out[n] = label[n] === biggest ? 1 : 0;
    const outside = new Uint8Array(N);
    for (let n = 0; n < N; ++n) { const i = n % W, j = Math.floor(n / W);
      if ((i === 0 || j === 0 || i === W - 1 || j === H - 1) && !out[n]) { outside[n] = 1; stack.push(n); } }
    while (stack.length) { const q = stack.pop(), i = q % W;
      for (const e of [i > 0 ? q - 1 : -1, i < W - 1 ? q + 1 : -1, q - W, q + W]) if (e >= 0 && e < N && !out[e] && !outside[e]) { outside[e] = 1; stack.push(e); } }
    // Cropped to the subject, white, its edge softened a pixel so the rings' outline is smooth.
    let i0 = W, i1 = 0, j0 = H, j1 = 0;
    for (let n = 0; n < N; ++n) if (!outside[n]) { const i = n % W, j = Math.floor(n / W); i0 = Math.min(i0, i); i1 = Math.max(i1, i); j0 = Math.min(j0, j); j1 = Math.max(j1, j); }
    const mw = i1 - i0 + 3, mh = j1 - j0 + 3, m = document.createElement('canvas'); m.width = mw; m.height = mh;
    const mg = m.getContext('2d'), id = mg.createImageData(mw, mh);
    for (let j = 0; j < mh; ++j) for (let i = 0; i < mw; ++i) {
      let s = 0; for (let dj = -1; dj <= 1; ++dj) for (let di = -1; di <= 1; ++di) { const x = i0 - 1 + i + di, y = j0 - 1 + j + dj;
        s += x >= 0 && y >= 0 && x < W && y < H && !outside[y * W + x] ? 1 : 0; }
      const o = 4 * (j * mw + i); id.data[o] = id.data[o + 1] = id.data[o + 2] = 255; id.data[o + 3] = Math.round(255 * s / 9); }
    mg.putImageData(id, 0, 0);
    silhouettes.set(img, {key, mask: m});
    return m;
  }
  // The picture's silhouette fitted in a square R from the middle each way, stretched to wide % across.
  function pictureShape(img, R, {threshold = 50, invert = false, smooth = 2, wide = 100} = {}) {
    const mask = silhouette(img, threshold, invert, smooth);
    if (!mask) return null;
    const s = 2 * R / Math.max(mask.width, mask.height), w = mask.width * s * wide / 100, h = mask.height * s;
    return {x0: -w / 2, x1: w / 2, y0: -h / 2, y1: h / 2,
      draw: g => { g.save(); g.translate(-w / 2, h / 2); g.scale(w / mask.width, -h / mask.height); g.drawImage(mask, 0, 0); g.restore(); }};
  }

  // ---------------------------------------------------------------------------------------------------------------
  // Outlines, R the size's half, the top up and left and right alike, so the spine runs down the middle. points and
  // inner: how many points, petals or sides and how deep between them (a fraction), for the shapes that have them.
  const SHAPES = {
    round: {name: 'Round'}, heart: {name: 'Heart'}, star: {name: 'Star', points: 5, inner: 0.5}, bell: {name: 'Bell'},
    tree: {name: 'Tree'}, flake: {name: 'Snowflake', points: 6, inner: 0.62}, flower: {name: 'Flower', points: 6, inner: 0.55},
    polygon: {name: 'Polygon', points: 6}, drop: {name: 'Drop'}, leaf: {name: 'Leaf'}, diamond: {name: 'Diamond'},
    egg: {name: 'Egg'}, bauble: {name: 'Bauble'}, picture: {name: 'Your picture', picture: true},
  };
  const around = (n, f) => Array.from({length: n}, (_, i) => f(2 * Math.PI * i / n));
  const starPts = (n, R, r) => around(2 * n, a => { const q = Math.round(a / Math.PI * n) % 2 ? r : R; return [q * Math.sin(a), q * Math.cos(a)]; });
  function base(shape, R, n, inner) {
    switch (shape) {
      case 'round': return around(180, a => [R * Math.sin(a), R * Math.cos(a)]);
      case 'star': case 'flake': return starPts(n, R, R * inner);
      case 'flower': return around(360, a => { const r = R * (inner + (1 - inner) * Math.abs(Math.cos(n * a / 2)) ** 0.7); return [r * Math.sin(a), r * Math.cos(a)]; });
      case 'polygon': { const off = n % 2 ? 0 : Math.PI / n; return around(n, a => [R * Math.sin(a + off), R * Math.cos(a + off)]); }
      case 'diamond': return [[0, R], [R * 0.68, 0], [0, -R], [-R * 0.68, 0]];
      case 'drop': return around(240, a => [R * 0.95 * Math.sin(a) * Math.sin(a / 2), R * Math.cos(a)]);
      case 'egg': return around(200, a => [R * 0.78 * Math.sin(a) * (1 - 0.14 * Math.cos(a)), R * Math.cos(a)]);
      case 'leaf': { const w = R * 0.55, rho = (R * R + w * w) / (2 * w), c = rho - w, top = Math.asin(R / rho), out = [];
        for (let i = 0; i <= 60; ++i) { const a = top - 2 * top * i / 60; out.push([rho * Math.cos(a) - c, rho * Math.sin(a)]); }
        for (let i = 1; i < 60; ++i) { const a = top - 2 * top * i / 60; out.push([-(rho * Math.cos(a) - c), -rho * Math.sin(a)]); }
        return out; }
      case 'bauble': { const r = R * 0.88, cy = -R * 0.1, cw = R * 0.22, f = Math.acos(cw / r), out = [];
        for (let i = 0; i <= 160; ++i) { const a = f - (2 * Math.PI - (Math.PI - 2 * f)) * i / 160; out.push([r * Math.cos(a), cy + r * Math.sin(a)]); }
        return [...out, [-cw, R * 0.98], [cw, R * 0.98]]; }
      case 'tree': { const w = R * 0.95, t = [[0, R], [w * 0.45, R * 0.42], [w * 0.28, R * 0.42], [w * 0.72, -R * 0.15], [w * 0.48, -R * 0.15], [w, -R * 0.72],
          [R * 0.16, -R * 0.72], [R * 0.16, -R], [-R * 0.16, -R], [-R * 0.16, -R * 0.72]];
        return [...t, ...t.slice(1, 6).reverse().map(([x, y]) => [-x, y])]; }
      case 'heart': return around(200, t => { const x = 16 * Math.sin(t) ** 3, y = 13 * Math.cos(t) - 5 * Math.cos(2 * t) - 2 * Math.cos(3 * t) - Math.cos(4 * t);
        return [x * R / 17, (y + 2.5) * R / 17]; });
      default: { // bell
        const pts = [];
        for (let i = 0; i <= 60; ++i) { const u = i / 60, y = R * (0.85 - 1.7 * u), w = R * (0.32 + 0.45 * u ** 2.2 + (u > 0.9 ? (u - 0.9) * 2.5 : 0)); pts.push([w, y]); }
        const cap = around(60, a => [R * 0.32 * Math.sin(a), R * 0.85 + R * 0.32 * Math.cos(a)]).filter(q => q[1] >= R * 0.85);
        return [...pts.slice().reverse(), ...cap.sort((a, b) => b[0] - a[0]), ...pts.map(([x, y]) => [-x, y])]; }
    }
  }
  // Modifiers that make more shapes from each: m = {points, inner (%), wide (%), soft (rounding passes), waves (how
  // many round the edge), waveD (mm)}.
  const MODS = [['points', 'Points', 3, 16, 1], ['inner', 'Point depth %', 15, 90, 1], ['wide', 'Width %', 50, 160, 1],
    ['soft', 'Rounded', 0, 5, 1], ['waves', 'Waves round the edge', 0, 40, 1], ['waveD', 'Wave depth mm', 0, 6, 0.1]];
  const hasPoints = shape => SHAPES[shape] && SHAPES[shape].points != null, hasInner = shape => SHAPES[shape] && SHAPES[shape].inner != null;
  function outline(shape, R, m = {}) {
    const S = SHAPES[shape] || SHAPES.round;
    let pts = base(shape, R, Math.round(m.points ?? S.points ?? 5), (m.inner ?? (S.inner ?? 0.5) * 100) / 100);
    if (m.wide && m.wide !== 100) pts = pts.map(([x, y]) => [x * m.wide / 100, y]);
    // Rounded: Chaikin's corner cutting, each pass taking a quarter off both ends of every edge.
    for (let s = 0; s < (m.soft || 0); ++s) pts = pts.flatMap((a, i) => { const b = pts[(i + 1) % pts.length];
      return [[0.75 * a[0] + 0.25 * b[0], 0.75 * a[1] + 0.25 * b[1]], [0.25 * a[0] + 0.75 * b[0], 0.25 * a[1] + 0.75 * b[1]]]; });
    if (m.waves && m.waveD) pts = wavy(pts, m.waves, m.waveD);
    return pts;
  }
  // The edge pushed in and out along its normal, starting from the top point, so it stays alike left and right.
  function wavy(pts, n, depth) {
    // Start where the edge crosses the middle line highest up.
    let top = -1, best = -Infinity, at = null;
    for (let i = 0; i < pts.length; ++i) { const a = pts[i], b = pts[(i + 1) % pts.length];
      if ((a[0] <= 0) === (b[0] <= 0) && a[0] !== 0) continue;
      const f = a[0] === b[0] ? 0 : a[0] / (a[0] - b[0]), y = a[1] + (b[1] - a[1]) * f;
      if (y > best) { best = y; top = i; at = [0, y]; } }
    if (top >= 0) pts = [at, ...pts.slice(top + 1), ...pts.slice(0, top + 1)];
    const len = [0]; for (let i = 1; i <= pts.length; ++i) { const a = pts[i - 1], b = pts[i % pts.length]; len.push(len[i - 1] + Math.hypot(b[0] - a[0], b[1] - a[1])); }
    const L = len[pts.length], M = Math.max(240, Math.ceil(L / 0.25)), even = [];
    for (let s = 0, i = 0; s < M; ++s) { const at = L * s / M; while (len[i + 1] < at) ++i;
      const a = pts[i], b = pts[(i + 1) % pts.length], f = (at - len[i]) / Math.max(1e-9, len[i + 1] - len[i]); even.push([a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f]); }
    let area = 0; for (let i = 0; i < M; ++i) { const a = even[i], b = even[(i + 1) % M]; area += a[0] * b[1] - b[0] * a[1]; }
    const out = area > 0 ? 1 : -1;
    return even.map((q, i) => { const a = even[(i + M - 1) % M], b = even[(i + 1) % M], tx = b[0] - a[0], ty = b[1] - a[1], l = Math.hypot(tx, ty) || 1;
      const w = depth / 2 * Math.cos(2 * Math.PI * n * i / M); return [q[0] + out * ty / l * w, q[1] - out * tx / l * w]; });
  }

  // The shape to cut: a picture's silhouette for 'picture' (null until there is a picture), an outline otherwise.
  // pic: {img, threshold, invert, smooth}.
  function shapeFor(shape, R, m = {}, pic = null) {
    if (shape === 'picture') return pic && pic.img ? pictureShape(pic.img, R, {...pic, wide: m.wide ?? 100}) : null;
    return outline(shape, R, m);
  }
  const isPicture = shape => shape === 'picture';

  const shapeOf = x => Array.isArray(x) ? polygonShape(x) : x;

  return {ROD, build, SHAPES, MODS, hasPoints, hasInner, isPicture, outline, shapeFor, shapeOf, pictureShape};
})();
