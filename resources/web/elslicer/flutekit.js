// The solids of the Flutes maker. Load it after lampkit.js.
//
// Every flute stands on its foot (z = 0) with the mouth at the top, so the blade, the sharp edge the air is split on,
// is printed as a clean slope and nothing needs supports: every ceiling, inside and out, rises at RISE or more, or is a
// straight bridge one line deep. A wall is one sheet round the bore: for each angle and
// height an outside and an inside radius, and where both are the same there is no wall, which is how finger holes,
// the window and the mouth are cut. Angle 0 faces front, where the window and the finger holes are.
const FluteKit = (() => {
  const PI = Math.PI, TAU = 2 * PI, EPS = 1e-5;
  const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));
  const smooth = t => { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); };
  const RISE = 0.84, TIP = 0.698; // a ceiling's least slope, 40 degrees, as mm up per mm across, and as an angle
  const STEEP = 0.88, BLUNTED = 0.3, LIP = 0.44; // a finger hole's top, steeper still, as an angle; what is cut off a point; how deep the straight edges over a window are
  const near = a => a - TAU * Math.round(a / TAU); // -pi..pi

  // Points from lo to hi no more than step(v) apart. At each break there are two points in one place, one read from
  // each side of it, so what changes there changes as a clean step. Gives [[where, where to read]].
  function axis(lo, hi, breaks, step) {
    const b = [lo, ...[...new Set(breaks)].filter(v => v > lo + 1e-3 && v < hi - 1e-3).sort((x, y) => x - y), hi], out = [];
    for (let k = 0; k + 1 < b.length; ++k) {
      const pts = [b[k]];
      for (let v = b[k]; ;) { v += typeof step === 'number' ? step : step(v); if (v >= b[k + 1] - 1e-3) break; pts.push(v); }
      pts.push(b[k + 1]);
      // Even out the last, short step.
      if (pts.length > 2 && typeof step === 'number') for (let i = 1; i + 1 < pts.length; ++i) pts[i] = b[k] + (b[k + 1] - b[k]) * i / (pts.length - 1);
      pts.forEach((v, i) => out.push([v, i === 0 ? v + EPS : i === pts.length - 1 ? v - EPS : v]));
    }
    return out;
  }
  const around = (breaks, nu, half) => {
    if (half) return axis(half > 0 ? 0 : -PI, half > 0 ? PI : 0, breaks, TAU / nu);
    if (!breaks.length) return Array.from({length: nu}, (_, i) => [TAU * i / nu, TAU * i / nu]);
    const b = [...breaks].sort((x, y) => x - y);
    return axis(b[0], b[0] + TAU, b, TAU / nu);
  };

  // How far a hole's edge is from its middle, in the direction u across and v up. Its top comes to a point so it
  // prints without supports, and it is as big as a round one; tip: 1, -1 when it prints the other way up, 0 for round;
  // notch: open all the way down; lean: how far from upright it prints, as an angle.
  const rim = (h, u, v) => {
    if (h.edge) return h.edge(u, v * (h.tip || 1));
    if (h.tip === 0) return h.r;
    if (h.notch && v < 0) return 0.951 * h.r * Math.hypot(u, v) / Math.max(Math.abs(u), 1e-3);
    const g = Math.atan2(u, v * (h.tip || 1)) + (h.lean || 0), f = Math.abs(g), r = 0.951 * h.r;
    return f < STEEP ? Math.min(r / Math.cos(STEEP - f), (r / Math.cos(STEEP) - BLUNTED) / Math.cos(f)) : r; };
  const far = h => h.far || 1.57 * h.r;
  // A wall round the z axis. o: outer(a, z), inner(a, z); gap(a, z): the radius to close up on where there is no wall,
  // or 0; holes [{a, z, r, tip}], or edge(u, v) and far for another shape; end(a): how high the wall goes there; breaks of angle (at) and height (zt); half: 1 or -1 for one half only;
  // flush: the holes' rims follow the wall, where it isn't round;
  // point(a, z, r): where that is, when it isn't a circle, and then metric(h): mm per radian and per mm of height.
  function wall(o) {
    const cols = around(o.at || [], o.nu, o.half), holes = o.holes || [];
    const fine = 0.45, rows = axis(o.z0, o.z1, o.zt || [], v => holes.some(h => Math.abs(v - h.z) < far(h) + 1.2) ? fine : holes.some(h => v < h.z && v + o.step > h.z - far(h) - 1) ? Math.min(o.step, fine) : o.step);
    return Lamp.sheet(cols.length, rows.length, !o.half, (i, j, front) => {
      let [a, ae] = cols[i], [z, ze] = rows[j], r = 0;
      for (const h of holes) {
        if (Math.abs(z - h.z) > far(h) + 3) continue;
        // Round in the middle of the wall: a little wider outside, a little narrower inside.
        const rm = (o.outer(h.a, h.z) + o.inner(h.a, h.z)) / 2, [su, sv] = o.metric ? o.metric(h, rm) : [rm, 1], cell = Math.max(fine * sv, TAU / o.nu * su);
        const u = near(a - h.a) * su, v = (z - h.z) * sv, d = Math.hypot(u, v), edge = rim(h, u, v), open = d < edge, reach = 1.5 * cell * Math.max(1, edge / h.r);
        if (d > edge + reach || d < 1e-9 && !open) continue;
        if (!open || d > edge - reach) { const s = (open ? edge + 0.2 : edge) / (d || 1); a = ae = h.a + u * s / su; z = ze = clamp(h.z + v * s / sv, o.z0, o.z1); }
        if (open) r = o.flush ? (o.outer(ae, ze) + o.inner(ae, ze)) / 2 : rm;
        break;
      }
      if (!r && o.gap) r = o.gap(ae, ze);
      const open = r, at = z => open || (front ? o.outer(ae, z) : o.inner(ae, z));
      r = at(ze);
      if (o.lid) for (let k = 0; k < 2; ++k) { const top = o.lid(r * Math.cos(a)); if (z > top) { z = top; r = at(z); } }
      if (o.end) z = Math.min(z, o.end(a));
      return o.point ? [...o.point(a, z, r), z] : [r * Math.cos(a), r * Math.sin(a), z];
    });
  }
  // A solid round the z axis out to outer(a, z), with a hole inner(a, z) up it where that isn't 0. under(a, z):
  // how much lower its underside starts.
  function core(o) {
    const cols = around(o.at || [], o.nu, o.half), rows = axis(o.z0, o.z1, o.zt || [], o.step || 4);
    return Lamp.sheet(cols.length, rows.length, !o.half, (i, j, front) => {
      const [a, ae] = cols[i], [z0, ze] = rows[j], r = front ? o.outer(ae, ze) : o.inner ? o.inner(ae, ze) : 0;
      const z = j === 0 && front && o.under ? z0 - o.under(ae) : z0;
      return [r * Math.cos(a), r * Math.sin(a), o.lid ? Math.min(z, o.lid(r * Math.cos(a))) : z];
    });
  }
  // The plug that closes the bore above the window. Its underside is a vault: it rises from the bore's wall, a little lower so that it holds the lip's ends, and from a
  // straight lip over the window, so only the first line of that lip is a bridge. o: {rb, aw half the window's angle,
  // face: how far off the lip is, z the lip's height, fall: how much lower it is to lie on average, most: how far it
  // may come down at the back, z1, zt, at, lid, outer, inner, k(a): what the shape will be multiplied by, rise: its slope}.
  function vault(o) {
    const deep = LIP, rise = Math.max(1.25, o.rise || 0), k = o.k || (() => 1), walls = [], half = o.face * Math.tan(o.aw);
    for (let i = 0; i <= 300; ++i) { const a = o.aw + (TAU - 2 * o.aw) * i / 300; const r = (o.rb + 0.25) * k(a); walls.push([r * Math.cos(a), r * Math.sin(a), smooth((Math.abs(near(a)) - o.aw) / 0.9)]); }
    const under = (x, y, drop) => {
      const z0 = o.z - clamp(Math.abs(y) - half + 1.2, 0, 1.2); // the lip's ends come down a little, for a firm hold
      if (x > o.face - deep - 1e-3 && Math.abs(y) < half + 1e-3) return z0;
      let z = Infinity;
      for (const q of walls) z = Math.min(z, o.z - 1.2 - rise - drop * q[2] + rise * Math.hypot(x - q[0], y - q[1]));
      return Math.min(z, z0 + rise * Math.hypot(x - o.face + deep, Math.max(0, Math.abs(y) - half))); };
    const spots = []; for (let i = 0; i < 24; ++i) for (let j = 0; j < 5; ++j) { const a = near(TAU * i / 24), r = o.rb * k(a) * Math.sqrt((j + 0.5) / 5); if (Math.abs(a) > o.aw || r * Math.cos(a) < o.face) spots.push([r * Math.cos(a), r * Math.sin(a)]); }
    let drop = 0, top = o.most;
    for (let n = 0; n < 9; ++n) { const mid = (drop + top) / 2; if (spots.reduce((v, q) => v + under(q[0], q[1], mid) - o.z, 0) / spots.length > -o.fall) drop = mid; else top = mid; }
    const cols = around(o.at, 216), rows = axis(o.z, o.z1, o.zt, o.lid ? 1 : 4), ring = [...Array.from({length: 40}, (_, i) => i / 41), 1 - deep / o.face, 1].sort((a, b) => a - b), peak = under(0, 0, drop);
    return Lamp.sheet(cols.length, ring.length + rows.length, true, (i, j, front) => {
      const [a, ae] = cols[i], low = j < ring.length, [z0, ze] = low ? [o.z, o.z + EPS] : rows[j - ring.length];
      const full = front ? o.outer(ae, ze) : 0, r = front ? (low ? ring[j] * full : full) : !low && o.inner ? o.inner(ae, ze) : 0;
      const lies = q => under(q * k(a) * Math.cos(a), q * k(a) * Math.sin(a), drop);
      const z = low ? (front ? lies(r) : peak) : front ? (j === ring.length ? lies(r) : z0) : Math.max(z0, peak);
      return [r * Math.cos(a), r * Math.sin(a), o.lid ? Math.min(z, o.lid(r * Math.cos(a))) : z];
    });
  }
  const turned = (prof, segs = 72) => Lamp.sheet(segs, prof.length, true, (i, j, front) => {
    const a = TAU * i / segs, [z, r, q = 0] = prof[j], R = front ? r : q; return [R * Math.cos(a), R * Math.sin(a), z]; });
  const xf = (sheets, f) => sheets.map(s => { const pos = new Float32Array(s.pos.length);
    for (let k = 0; k < pos.length; k += 3) { const q = f(s.pos[k], s.pos[k + 1], s.pos[k + 2]); pos[k] = q[0]; pos[k + 1] = q[1]; pos[k + 2] = q[2]; } return {...s, pos}; });
  const turn = (sheets, a) => { const c = Math.cos(a), s = Math.sin(a); return xf(sheets, (x, y, z) => [x * c - y * s, x * s + y * c, z]); };
  // A rounded square, as a radius at each angle.
  const square = (h, a) => h / (Math.abs(Math.cos(a)) ** 5 + Math.abs(Math.sin(a)) ** 5) ** 0.2;
  // A regular shape with n sides, as a multiple of the distance to the middle of a side.
  const sides = (n, a) => { const seg = TAU / n, b = a - seg * Math.round(a / seg); return 1 + 0.92 * (1 / Math.cos(b) - 1); };
  // The same with rounded corners, for what slides: a hole's edge would cut a sharp one off, into the gap.
  const soft = (n, a) => { const seg = TAU / n, b = Math.abs(a - seg * Math.round(a / seg)), q = Math.min(0.16, 0.2 * seg), x = seg / 2 - b; return 1 + 0.92 * (1 / Math.cos(x < q ? seg / 2 - q / 2 - x * x / 2 / q : b) - 1); };
  const sidesArea = n => { let s = 0; for (let i = 0; i < 90; ++i) s += sides(n, TAU / n * i / 90) ** 2 / 90; return Math.sqrt(s); };

  // ---------------------------------------------------------------------------------------------------------------
  // What stands out from the plain round outside, 0 or more mm, at angle a and height z; R is the plain radius.
  // Nothing juts out downwards by more than 45 degrees.
  const STYLES = {
    plain: {depth: () => 0, step: 12},
    twist: {depth: (s, R) => R * (1.0 * (1 / Math.cos(PI / s.n) - 1)), step: 2, at: (s, R, a, z) => R * (sides(s.n, a - s.twist * z) - 1)},
    waves: {depth: () => 1.8, step: 2, at: (s, R, a, z) => 0.9 + 0.9 * Math.cos(s.n * (a - s.twist * z))},
    bamboo: {depth: () => 1.5, step: 1.5, at: (s, R, a, z) => { const u = Math.abs(z / 46 - Math.round(z / 46)) * 46; return 1.5 * Math.max(0, 1 - u / 3.5) + 0.5 * smooth((u - 10) / 13 * -1 + 1); }},
    scales: {depth: () => 1.5, step: 0.6, at: (s, R, a, z) => {
      // Rows of scales with their tips up, each lying over the row above it.
      const h = 5, m = Math.max(8, Math.round(TAU * R / 6.5)), k0 = Math.floor(z / h) - 2;
      for (let k = k0; k <= k0 + 2; ++k) {
        const v = (z - k * h) / (2.1 * h), t = a / TAU * m + (k & 1 ? 0.5 : 0), u = 2 * Math.abs(t - Math.round(t));
        if (v >= 0 && v <= 1 && v < 0.45 + 0.55 * Math.sqrt(Math.max(0, 1 - u * u))) return 0.15 + v * (0.95 + 0.4 * (1 - u));
      }
      return 0; }},
    carved: {depth: () => 0, step: 0.6, at: (s, R, a, z, holes) => {
      // Lines cut 0.7 mm deep: a curl round each hole, and a vine winding from one to the next.
      let d = 9;
      for (const h of holes) {
        const u = near(a - h.a) * R, v = z - h.z, q = Math.hypot(u, v);
        if (q < h.r + 8) d = Math.min(d, Math.abs(q - (h.r + 2.6 + 0.35 * near(Math.atan2(v, u)))));
      }
      const vine = near(a - (s.vine || 0) - 0.95 * Math.sin(z / 17)) * R, back = near(a - (s.vine || 0) - PI - 0.9 * Math.sin(z / 23 + 1)) * R;
      d = Math.min(d, Math.abs(vine) / Math.hypot(1, 0.95 * R / 17 * Math.cos(z / 17)), Math.abs(back) / Math.hypot(1, 0.9 * R / 23 * Math.cos(z / 23 + 1)));
      return -0.75 * smooth(1.6 - d / 0.55); }},
  };

  // ---------------------------------------------------------------------------------------------------------------
  // One straight pipe and its head. o: {rb, wall, L (blade to foot), w, H (the window), head: 'end', 'side' or
  // 'across', key, holes [{x, r, a}], style {kind, n, twist}, cuts [z], nu, gap, amp: how much of the
  // style's depth to use, bare: a plain foot this long, extra: a longer windway, short: a short head,
  // slope: of the blade, am: the side mouth's angle, tip: which way up its holes print, plane: its sides will be made flat later, faces: it will be made that many sided by faceted(), join: another
  // pipe goes on its end, flatPlug: for printing with the foot up, square: no slope for the chin, step: the longest step}.
  const WAY = 1.1, JOINT = 14; // the windway's height; how far a joint goes in
  function pipe(o) {
    const {rb, L, w, H} = o, R = rb + o.wall, S = STYLES[o.style.kind], B = L, shaped = o.faces || o.plane;
    // The window, the windway and the blade are flat, across a chord of the bore: face is how far off that is.
    const aw = shaped ? Math.atan(w / 2 / rb) : Math.asin(w / 2 / rb), face = o.faces ? rb * sides(o.faces, aw) * Math.cos(aw) : shaped ? rb : rb * Math.cos(aw);
    const k = a => o.faces ? sides(o.faces, a) : 1, flat = (x, a) => o.plane ? x : x / Math.cos(near(a)) / k(a);
    const floor = face - 0.35, roof = floor + WAY, zw = B + H, blade = 0.45;
    const holes = o.holes.map(h => ({a: h.a, z: B - h.x, r: h.r, tip: o.tip}));
    const side = o.head === 'side', across = o.head === 'across';
    const run = (side ? (o.short ? 11 : 17) : o.short ? 21 : 25) + (o.extra || 0), zp = zw + run, zc = zp + (o.short ? 12 : 14), slope = o.slope || 0.27, top = across ? B + 2.2 * rb + 5 : side ? zc + 1.8 : zp;
    const ramp = (R - face - blade) / slope, fat = side ? Math.max(0, rb + 3.4 + 2.4 - R) : 0;
    const am = o.am || PI / 2, mouthHalf = 6.5 / (R + fat), lip = 3, far1 = am + 1.25 * mouthHalf;
    const ways = across ? [] : [-aw, aw], all = side ? [...ways, am, far1] : ways;
    // Where the outside is kept plain: round the holes for the fingers, and round the window and the mouth.
    const calm = (a, z) => {
      let k = o.bare ? smooth((z - o.bare - 1) / 4) : 1;
      for (const h of holes) if (Math.abs(z - h.z) < h.r + 6) k = Math.min(k, smooth((Math.hypot(near(a - h.a) * R, z - h.z) - h.r - 1.6) / 3.5));
      if (!across) k = Math.min(k, Math.max(smooth((Math.abs(near(a)) * R - w / 2 - 2) / 3), smooth((B - ramp - z) / 5)));
      k = Math.min(k, smooth(((across ? top + 99 : zw - 4) - z) / 9));
      if (across) k = Math.min(k, smooth((Math.hypot(near(a) * R, z - B) - 8) / 5));
      return k;
    };
    const skin = (a, z) => {
      const depth = S.at ? S.at(o.style, R, a, z, holes) * (o.amp || 1) : 0;
      let r = R + depth * (depth < 0 ? Math.min(smooth((B - ramp - 2 - z) / 3), o.cuts.some(c => z > c - 2 && z < c + JOINT + 4) ? 0 : 1, o.bare && z < o.bare + 2 ? 0 : 1, holes.some(h => Math.hypot(near(a - h.a) * R, z - h.z) < h.r + 1) ? 0 : 1) : calm(a, z));
      if (side) {
        r += fat * smooth((z - zw - 1) / (fat * 1.6 + 1));
        r += lip * smooth((mouthHalf * (R + fat) + 5.5 - Math.abs(near(a - am)) * (R + fat)) / 5.5) * smooth((z - zp + 5) / 6);
        r -= o.key || o.join ? 0 : Math.max(0, z - top + 1.2);
      } else if (across) r -= Math.max(0, z - top + 1.5);
      else if (!o.plane) r -= Math.min(R - rb - 1.9, (R - rb - 1.9) * smooth((z - zw - 4) / 12)) + Math.max(0, z - top + 0.9);
      if (!across && Math.abs(near(a)) < aw && z > B - ramp) r = z < zw ? Math.min(r, flat(face + blade + Math.max(0, B - z) * slope, a)) : Math.min(r, flat(roof + LIP + (z - zw) / RISE + (o.rise ? 0 : Math.max(0, Math.abs(near(a)) - aw + 1.2 / R) * R), a));
      return r;
    };
    const channel = a => { const t = near(a); return t > -aw && t < far1; };
    // The air chamber behind a side mouth, its floor and its ceiling sloped.
    const room = (a, z, from) => Math.max(rb, Math.min(rb + 3.4, from + (z - zp) / RISE, rb + (zc - z) / RISE));
    const bore = (a, z) => {
      const t = Math.abs(near(a));
      if (across) return rb;
      if (z < zw) return t < aw && z > B - ramp ? Math.min(rb, flat(face + (rb - face) * smooth((B - 4 - z) / Math.max(3, ramp - 5)), a)) : rb;
      if (side && z > zp) return z < zc && channel(a) ? room(a, z, t < aw ? flat(roof, a) : rb) : rb;
      return t < aw ? flat(roof, a) : rb; };
    const gap = (a, z) => {
      const t = Math.abs(near(a));
      return !across && t < aw && z > B && z < zw ? z < B + H / 2 ? flat(face + blade / 2, a) : (flat(roof, a) + skin(a, zw + 0.5)) / 2 : 0;
    };
    // The side mouth, with a gable for its top.
    const foot = zp + 1.5, peak = zc - 0.8, mid = foot + Math.max(1, (peak - foot - 6.5 * Math.tan(STEEP)) / 2), lintel = (peak - mid) * Math.cos(STEEP);
    const mouth = {a: am, z: o.flatPlug ? foot + peak - mid : mid, r: 6.5, far: peak - mid + 0.5, tip: o.flatPlug ? -1 : 1, edge: (u, v) => {
      const d = Math.hypot(u, v) || 1, x = Math.abs(u) / d, y = v / d, up = x * Math.sin(STEEP) + y * Math.cos(STEEP);
      return Math.min(x > 1e-6 ? 6.5 / x : 99, y > 1e-6 ? (peak - mid) / y : 99, y < -1e-6 ? (mid - foot) / -y : 99, up > 1e-6 ? lintel / up : 99); }};
    const all_holes = across ? [...holes, {a: 0, z: B, r: o.mouth}] : side ? [...holes, mouth] : holes;
    // A slope off the back of the mouth, to rest on the chin.
    const lid = o.head === 'end' && !o.square ? x => top - Math.max(0, rb - 1.75 - x) * 0.95 : null;
    // The plug that closes the bore above the window, its front cut back for the windway.
    const key = o.key ? keySize(rb) : 0, fall = Math.min(H, 0.7 * rb), zs = [zp, zp + 1, zp + 3.4 * RISE, zc - 3.4 * RISE, zc - 1.25 * RISE, zc];
    const plugged = (a, z) => {
      const t = Math.abs(near(a));
      if (across) return rb + 0.25;
      const low = flat(floor, a);
      if (side && z > zp && z < zc && channel(a)) { const f = t < aw ? low : rb - 0.35; return Math.max(Math.min(rb - 1, f), f - (z - zp), rb + 0.25 - (zc - z) / RISE); }
      return t < aw && !(side && z > zp) ? low : rb + 0.25;
    };
    const hollow = key ? (a, z) => z > top - 9 ? square(key + o.gap, a) / k(a) : 0 : null;
    const zt = [...zs, ...(key ? [top - 9] : [])], at = across ? [] : all;
    const plug = across ? core({z0: B + 2.2 * rb + (RISE * rb - fall) * 2 / 3, z1: top, nu: 96, outer: plugged, under: () => RISE * rb})
      : o.flatPlug ? core({z0: zw, z1: top, zt, at, nu: 96, outer: plugged, inner: hollow})
      : vault({rb, aw, face: floor, z: zw, fall: fall * 2 / 3 * (1 - aw / PI), most: H + 0.5 * rb, z1: top, zt, at, lid, outer: plugged, inner: hollow, k, rise: o.rise});
    const tj = (o.wall - 0.1) / 2, pieces = [], ends = [0, ...o.cuts, top];
    for (let k = 0; k + 1 < ends.length; ++k) {
      const lo = ends[k], hi = ends[k + 1], last = k + 2 === ends.length, zt = [B - ramp, B - 4, B, zw, ...(side ? zs : [zp, zp + 2, zc])];
      const reach = last ? hi : hi + JOINT - 0.5, sheets = [];
      const outer = (a, z) => !last && z > hi ? rb + tj - Math.max(0, z - reach + 0.6) : z < lo + 0.5 && k === 0 ? skin(a, z) - 0.3 : skin(a, z);
      const inner = (a, z) => { const d = k ? z - lo : 99; return Math.max(bore(a, z), d < JOINT ? rb + tj + o.gap + Math.max(0, 0.5 - d) * 0.6 : rb + tj + o.gap - (d - JOINT)); };
      sheets.push(wall({z0: lo, z1: reach, zt: [...zt.filter(z => last), ...(last ? [] : [hi]), ...(k ? [lo + JOINT, lo + JOINT + tj + o.gap] : [])],
        at: last ? all : [], nu: o.nu, step: Math.min(S.step, o.step || 99), holes: all_holes.filter(h => h.z > lo && h.z < hi), outer, inner, gap: last ? gap : null, lid}));
      if (last) {
        sheets.push(plug);
      }
      pieces.push({lo, hi, reach, sheets});
    }
    return {pieces, top, R, skin, zw, zp, zc, zs: side ? zs : [zp, zp + 2, zc], mouth: side ? [mouth] : [], ramp, at: all, bore, gap, lid, plug, depth: S.depth(o.style, R) * (o.amp || 1), holes};
  }
  const keySize = rb => Math.min(5, (rb - 1 - 1) / 1.24);
  const keyPin = rb => { const k = keySize(rb); return [core({z0: 0, z1: 17, nu: 48, zt: [0.6, 16.4], step: 20, outer: (a, z) => square(k, a) - (z < 0.6 || z > 16.4 ? 0.3 : 0)})]; };
  // A band of another colour round a pipe, sloped underneath so it prints without supports.
  const band = (r0, r1, z, h) => Lamp.sheet(96, 4, true, (i, j, front) => {
    const a = TAU * i / 96, d = r1 - r0, p = [[0, r0 + 0.02], [d * 0.8, r1], [h - 0.5, r1], [h, r1 - 0.5]][j], r = front ? p[1] : r0; return [r * Math.cos(a), r * Math.sin(a), z + p[0]]; });

  // ---------------------------------------------------------------------------------------------------------------
  // A flute that collapses: twisted sections, each inside the next, printed together in one go. Pulled out with a
  // turn, the swollen top of each section wedges in the narrowed foot of the one round it.
  // The swelling is steep enough that 0.1 mm too much plastic stops a section less than 2 mm early.
  const SLIDE = {wall: 1.2, swell: 0.6, seat: 10, slope: 0.36};
  // The pocket one: straight sections in a case with faces, thinner so that more of them fit.
  const POCKET = {wall: 1.0, swell: 0.45, seat: 8, faces: 6, shell: 5.8, slope: 0.36, neck: 13, rim: 2.2};
  const slideStep = (gap, S = SLIDE) => S.wall + S.swell + 2 * gap;
  // How far under the blade the sections inside must end, to touch neither the wall behind the blade nor the plug.
  const headroom = (o, pocket) => {
    const L = 200, P = POCKET, head = pipe({holes: [], style: {kind: 'plain'}, cuts: [], nu: 48, gap: 0.15, ...o, L, ...(pocket ? {wall: P.shell, short: true, slope: P.slope, am: TAU / 3, faces: P.faces} : {wall: 3, slope: SLIDE.slope})});
    let low = pocket ? L - 2 : L - head.ramp;
    for (let i = 2; i < head.plug.pos.length; i += 3) low = Math.min(low, head.plug.pos[i]);
    return L - low + 1;
  };
  // What was drawn round, with n flat faces, angle 0 in the middle of one.
  const faceted = (sheets, n) => xf(sheets, (x, y, z) => { const k = sides(n, Math.atan2(y, x)); return [x * k, y * k, z]; });
  // o: {r (distance to the side of the innermost bore), n sections, joints [x of each foot, widest first], w, H, head,
  // key, holes, n sides, twist (radians per mm), gap, nu, pocket: straight, in a case whose foot takes a cap,
  // join and flatPlug: as for pipe, feet: they stand on the plug to print}
  function slider(o) {
    const {w, H, gap} = o, S = o.pocket ? POCKET : SLIDE, n = o.joints.length, W = S.wall, h = o.joints[0], step = slideStep(gap, S);
    const inside = k => o.r + (n - 1 - k) * step, shape = (a, z) => o.pocket ? 1 : soft(o.sides, a - o.twist * z);
    const len = k => k ? o.joints[k] - o.joints[k - 1] + S.seat : h;
    // Widens over the seat, so the two surfaces lie on each other when it is pulled out.
    const bore = (k, z) => k === n - 1 ? inside(k) : inside(k) - Math.max(0, gap + S.swell * (1 - Math.min(z, S.seat) / S.seat)) * (z < S.seat ? 1 : Math.max(0, 1 - (z - S.seat) / 1.5));
    const out = (k, z) => { const top = len(k), s = z - (top - S.seat); return inside(k) + W + (k && s > 0 ? gap + S.swell * s / S.seat : 0); };
    // For printing on the plug, foot up: a section stands on small feet that snap off, with sloped arches between.
    const feet = (top, r) => { const m = r > 7 ? 12 : 6; return a => top - Math.max(0, Math.abs(near(m * a)) / m * r - 0.3) * RISE; };
    const turnOf = k => o.twist * (o.joints[0] - o.joints[k]), sections = [];
    const at = (k, x) => ({z: o.joints[k] - x, a: -turnOf(k)});
    for (let k = 0; k < n; ++k) {
      const top = len(k), holes = [];
      for (const q of o.holes) {
        const c = at(k, q.x);
        // A hole on a section's edge is a notch in it. Where two sections lie over each other the outer hole is a little bigger, for when they don't line up exactly.
        if (c.z > -q.r && c.z < top + (k ? q.r : 0)) holes.push({a: c.a + q.a, z: c.z, r: q.r + (k < n - 1 && c.z < S.seat ? 0.6 : 0), tip: o.flatPlug ? -1 : 1, notch: c.z - q.r < 1.2});
      }
      if (k) {
        sections.push({k, top, shift: o.joints[k] - h, turn: turnOf(k), sheets: [wall({z0: 0, z1: top, zt: [0.6, S.seat, top - S.seat], nu: o.nu, step: 2, flush: true, holes, end: o.feet ? feet(top, out(k, top)) : null,
          outer: (a, z) => (out(k, z) - (z < 0.6 ? 0.2 : 0)) * shape(a, z), inner: (a, z) => bore(k, z) * shape(a, z)})]});
        continue;
      }
      sections.push({k, top, shift: 0, turn: 0, holes, bore: (a, z) => bore(0, z) * shape(a, z), skin: (a, z) => out(0, z) * shape(a, z), round: inside(0) / Math.cos(PI / o.sides) + 0.1});
    }
    if (o.pocket) {
      const rr = inside(0), R = rr + S.shell, P = S, cap = R - P.rim;
      const head = pipe({rb: rr, wall: P.shell, L: h, w, H, head: o.head, key: o.key, holes: [], style: {kind: 'plain'}, cuts: [], nu: o.nu, gap: o.joinGap, short: true, slope: P.slope, am: TAU / 3, faces: P.faces, join: o.join, flatPlug: o.flatPlug});
      const f = sections[0], shell = wall({z0: 0, z1: head.top, zt: [0.8, S.seat, P.neck, P.neck + P.rim, h - head.ramp, h, h + H, ...head.zs], at: [...head.at, ...Array.from({length: P.faces}, (_, i) => near(TAU * (i + 0.5) / P.faces))], nu: o.nu, step: 3, holes: [...f.holes, ...head.mouth], lid: head.lid,
        outer: (a, z) => Math.min(head.skin(a, z), cap - o.joinGap + Math.max(0, z - P.neck) * (1 + o.joinGap / P.rim) - Math.max(0, 0.8 - z) * 0.6), inner: (a, z) => z < h - 2 ? f.bore(a, z) : head.bore(a, z), gap: head.gap});
      f.sheets = [shell, head.plug];
      for (const q of sections) q.sheets = faceted(q.sheets, P.faces);
      // The cap, its closed end on the bed; its rim meets the slope on the case.
      const T = 2.4, prof = [[0, R - 1.6, 0], [1.6, R, 0], [T, R, 0], [T, R, cap], [T + P.neck, R, cap], [T + P.neck + P.rim - 0.3, R, R - 0.3]];
      return {sections, head, h, top: head.top, zw: head.zw, round: rr, R, floor: T, cap: faceted([turned(prof, 144)], P.faces)};
    }
    // The widest section turns round towards its top and carries the head.
    const f = sections[0], rr = f.round;
    const head = pipe({rb: rr, wall: 3, L: h, w, H, head: o.head, key: o.key, holes: [], style: {kind: 'plain'}, cuts: [], nu: o.nu, gap: o.joinGap, slope: SLIDE.slope});
    const under = h - Math.max(10, head.ramp + 0.5), mix = z => smooth((z - under + 14) / 14), grow = z => smooth((z - under + 20) / 16);
    // Redrawn with the twisted foot: the same wall, its inside and outside running into the round ones.
    const shell = wall({z0: 0, z1: head.top, zt: [SLIDE.seat, under, h - 4, h, h + H, ...head.zs], at: head.at, nu: o.nu, step: 1.5, flush: true, holes: [...f.holes, ...head.mouth], lid: head.lid,
      outer: (a, z) => z < under ? f.skin(a, z) * (1 - grow(z)) + (rr + 3) * grow(z) : head.skin(a, z) * grow(z) + f.skin(a, Math.min(z, h)) * (1 - grow(z)),
      inner: (a, z) => z < under ? f.bore(a, z) * (1 - mix(z)) + rr * mix(z) : head.bore(a, z), gap: head.gap});
    f.sheets = [shell, head.plug];
    return {sections, head, round: rr, ends: (a, z) => f.skin(a, z), h, top: head.top};
  }

  // ---------------------------------------------------------------------------------------------------------------
  // A closed body under a whistle head: an ocarina or a horn. o: {rb, wall, B (the blade's height), w, H,
  // belly(z) the inside half width under the head, long(a, z) how much longer than wide it is, floor: the inside's
  // lowest point, holes [{a, z, r}], style, nu, rise: the slope over the window, when it leans}.
  const BLUNT = 0.42; // its blade's slope, steeper so that the belly starts close to the window
  const rampOf = (rb, t, w) => (t + rb - Math.sqrt(rb * rb - w * w / 4) - 0.45) / BLUNT;
  function closed(o) {
    const {rb, wall: t, B} = o, S = STYLES[o.style.kind], long = o.long || (() => 0);
    const head = pipe({rb, wall: t, L: B, w: o.w, H: o.H, head: 'end', holes: [], style: {kind: 'plain'}, cuts: [], nu: o.nu, gap: 0.2, slope: BLUNT, rise: o.rise});
    const under = B - head.ramp - 1, R = z => o.belly(z) + t;
    const skin = (a, z) => {
      if (z > under) return head.skin(a, z);
      const d = S.at ? S.at(o.style, R(z) + long(a, z) * 0.6, a, z, o.holes) : 0;
      return R(z) + d * smooth((under - 2 - z) / 4) * smooth((z - 1) / 3);
    };
    const inner = (a, z) => z > under ? head.bore(a, z) : o.cone ? Math.min(o.belly(z), 0.3 + Math.max(0, z - o.floor) * 0.6) : o.belly(z); // cone: it closes up as a cone
    const point = (a, z, r) => [r * Math.cos(a), (r + long(a, z)) * Math.sin(a)];
    const metric = (h, rm) => {
      const P = (a, z) => point(a, z, (skin(a, z) + inner(a, z)) / 2), e = 0.02, p = P(h.a - e, h.z), q = P(h.a + e, h.z), u = P(h.a, h.z - 0.5), v = P(h.a, h.z + 0.5);
      return [Math.hypot(p[0] - q[0], p[1] - q[1]) / 2 / e, Math.hypot(1, u[0] - v[0], u[1] - v[1])];
    };
    // Between two heights: the wall, the plug when the head is in it, and the solid end when the floor is.
    const part = (z0, z1, inside = inner, breaks = []) => {
      const low = o.floor - 0.01, out = [wall({z0: Math.max(z0, low - t), z1, zt: [low, under, B - 4, B, head.zw, head.zp, ...breaks], at: z1 > under ? head.at : [], nu: o.nu, step: Math.min(S.step, 1.5),
        holes: o.holes.filter(h => h.z > z0 && h.z < z1), outer: skin, inner: (a, z) => z < low ? 0 : inside(a, z), gap: z1 > under ? head.gap : null, lid: head.lid, point, metric})];
      if (z0 < low - t) out.push(Lamp.sheet(o.nu, Math.ceil((low - t - z0) / 1.5) + 2, true, (i, j, front) => {
        const n = Math.ceil((low - t - z0) / 1.5) + 1, z = z0 + (low - t + 0.05 - z0) * j / n, a = TAU * i / o.nu; return front ? [...point(a, z, skin(a, z)), z] : [0, 0, z]; }));
      if (z1 >= head.top) out.push(head.plug);
      return out;
    };
    return {part, head, skin, inner, point, top: head.top, R};
  }
  // A round pipe made into one that prints lying down, its top towards x: a gable inside, as big as the round bore,
  // and a flat top outside over it. Both its sides are flat. aside: the side
  // its window is on, aw half the window's angle: the upper edge of the window slopes up on its way out.
  function house(sheets, rb, wall, aside, aw) {
    const planes = list => a => Math.min(...list.map(([t, d]) => { const c = Math.cos(near(a - t)); return c > 1e-6 ? d / c : Infinity; }));
    const q = PI / 4, shape = planes([[TIP, 1], [-TIP, 1], [2 * q, 1], [-2 * q, 1], [3 * q, 1], [-3 * q, 1], [4 * q, 1]]);
    let area = 0; for (let i = 0; i < 720; ++i) area += shape(TAU * i / 720) ** 2 / 720;
    const m = 1 / Math.sqrt(area), raise = rb * m / Math.cos(TIP) - rb, R = rb + wall;
    const skin = planes([[0, R + raise], [q, R + raise * Math.SQRT1_2], [-q, R + raise * Math.SQRT1_2], [2 * q, R], [-2 * q, R], [3 * q, R], [-3 * q, R], [4 * q, R]]);
    return {top: R + raise, sheets: xf(sheets, (x, y, z) => { const a = Math.atan2(y, x), r = Math.hypot(x, y), inn = rb * m * shape(a), to = r <= rb ? r / rb * inn : inn + (skin(a) - inn) * (r - rb) / wall, t = PI / 2 - Math.abs(a);
      const up = a * aside > 0 && t > 0 ? Math.max(0, to - inn) * (RISE + 0.1 - Math.tan(aw)) * smooth(t / aw) * smooth((aw + 0.5 - t) / 0.45) : 0; return [to * Math.cos(a) + up, to * Math.sin(a), z]; })};
  }
  // A standing pipe top tall laid flat along a path that runs down, back up and so on, s apart, from the mouth: the
  // first leg is first long, the others leg. Its front faces up. side: 1 or -1, which way it goes.
  function snake(sheets, top, first, leg, s, side) {
    const turn = PI * s / 2, at = (u, y) => {
      let k = 0, v = u, len = first;
      while (v > len + turn) { v -= len + turn; ++k; len = leg; }
      const down = k % 2 === 0, x0 = k * s, from = down ? (k ? -first + leg : 0) : -first;
      if (v <= len) return [x0 + (down ? y : -y), from + (down ? -v : v)];
      // Round the bend; a wall on its inside stops at the middle.
      const f = (v - len) / (s / 2), r = Math.max(0.05, s / 2 + (down ? -y : y)), end = from + (down ? -len : len);
      return [x0 + s / 2 - r * Math.cos(f), end + (down ? -1 : 1) * r * Math.sin(f)];
    };
    return xf(sheets, (x, y, z) => { const q = at(Math.max(0, top - z), y); return [side * q[0], q[1], x]; });
  }
  // A curve: what is above z = flat leans over towards y, round a circle of radius rho.
  const bend = (sheets, rho, flat) => xf(sheets, (x, y, z) => { if (z <= flat) return [x, y, z]; const f = (z - flat) / rho; return [x, rho - (rho - y) * Math.cos(f), flat + (rho - y) * Math.sin(f)]; });
  // A solid along a path of points [x, y, z, radius].
  const along = (path, segs = 20) => Lamp.sheet(segs, path.length, true, (i, j, front) => {
    const p = path[j], a = path[Math.max(0, j - 1)], b = path[Math.min(path.length - 1, j + 1)];
    if (!front) return p.slice(0, 3);
    let d = [b[0] - a[0], b[1] - a[1], b[2] - a[2]]; const l = Math.hypot(...d); d = d.map(v => v / l);
    const up = Math.abs(d[2]) < 0.9 ? [0, 0, 1] : [1, 0, 0];
    let u = [d[1] * up[2] - d[2] * up[1], d[2] * up[0] - d[0] * up[2], d[0] * up[1] - d[1] * up[0]]; const m = Math.hypot(...u); u = u.map(v => v / m);
    const v = [d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0]], t = TAU * i / segs, c = p[3] * Math.cos(t), s = p[3] * Math.sin(t);
    return [p[0] + c * u[0] + s * v[0], p[1] + c * u[1] + s * v[1], p[2] + c * u[2] + s * v[2]]; });

  // A dragon's head that slides over the foot of a pipe R wide outside, len long, its throat the pipe's own end. Its
  // collar is at z = 0 and the open jaws at the top; it prints the other way up, standing on its jaws, so the horns
  // sweep back without supports. Angle 0 is the top of its head. Returns its body, and its eyes and horns.
  function dragon(R, len, gap) {
    const inn = R + gap, snout = 17, T = len + snout, bump = (a, at, w) => Math.exp(-((near(a - at) / w) ** 2)), hump = (z, at, w) => Math.exp(-(((z - at) / w) ** 2));
    const both = (a, at, w) => bump(a, at, w) + bump(a, -at, w), eyeZ = len * 0.62;
    const skin = (a, z) => {
      const u = z / len;
      let r = inn + 1.7 + 1.6 * smooth(u * 1.4);
      r += 5.5 * bump(a, 0, 0.75) * smooth((z - len * 0.25) / 14) * (1 - 0.45 * smooth((z - eyeZ - 3) / 13)); // brow and snout
      r += 3.2 * both(a, 0.62, 0.24) * hump(z, eyeZ - 1, 5.5);               // ridges over the eyes
      r += 2.4 * both(a, 0.3, 0.2) * hump(z, T - 5.5, 3.6);                   // nostrils
      r += 3.4 * both(a, 1.45, 0.4) * hump(z, len * 0.42, len * 0.2);         // cheeks
      r += 2.6 * bump(a, PI, 0.6) * smooth((z - len * 0.5) / 12);             // chin
      r -= 1.1 * bump(a, 0, 0.1) * smooth((z - eyeZ - 4) / 5);                // a groove down the snout
      // Rows of scales on the neck, their tips towards the pipe.
      const v = z / 4.6, k = Math.floor(v), m = Math.round(TAU * R / 6.5), t = a / TAU * m + (k & 1 ? 0.5 : 0), q = 2 * Math.abs(t - Math.round(t));
      r += 1.1 * (1 - v + k) * (1 - 0.8 * q * q) * (1 - smooth((z - len * 0.36) / 5));
      return r - 1.4 * smooth((z - T + 3) / 3);
    };
    // The mouth: open wider towards the lips, with teeth along both jaws.
    const open = (a, z) => { const d = z - len + 5; if (d < 0) return false; const half = Math.min(0.12 + 0.42 * smooth(d / (snout + 5)), d / 1.1 / inn), v = d / 4.4, tooth = 0.12 * (1 - 2 * Math.abs(v - Math.floor(v) - 0.5)); return Math.abs(Math.abs(near(a)) - 1.62) < half - (d > 3 ? tooth : 0); };
    const body = wall({z0: 0, z1: T, zt: [len], nu: 216, step: 0.5, outer: skin, inner: (a, z) => inn + (z > len ? Math.min(1.4, (z - len) * 0.4) : 0), gap: (a, z) => open(a, z) ? inn + 2 : 0});
    const on = (a, z, out) => { const r = skin(a, z) + out; return [r * Math.cos(a), r * Math.sin(a), z]; };
    const ball = (a, z, r) => { const c = on(a, z, -r * 0.35), n = 12; return Lamp.sheet(24, n, true, (i, j, front) => { const t = TAU * i / 24, end = j === n - 1, f = (PI - TIP) * j / (n - 2), q = front && !end ? r * Math.sin(f) : 0; return [c[0] + q * Math.cos(t), c[1] + q * Math.sin(t), c[2] + (end ? r / Math.cos(TIP) : -r * Math.cos(f))]; }); };
    // Out of the head, then back along the neck.
    const horn = (a, z, back, r, out) => along(Array.from({length: 15}, (_, k) => { const t = k / 14, b = on(a, z, -2), e = out * Math.sin(PI / 2 * Math.min(1, t * 1.25)) + 2 * t * t; return [b[0] + e * Math.cos(a * (1 + 0.15 * t)), b[1] + e * Math.sin(a * (1 + 0.15 * t)), z - back * t, (r * (1 - t) ** 0.7 + 0.3) * Math.min(1, 0.45 + 3 * t)]; }));
    const horns = [];
    for (const k of [1, -1]) horns.push(horn(0.5 * k, len * 0.5, len * 0.95, 2.9, 7), horn(1.15 * k, len * 0.42, len * 0.6, 2.1, 5.5), horn(1.75 * k, len * 0.4, len * 0.45, 1.7, 4.5));
    return {body: [body], trim: [...horns, ball(0.86, eyeZ + 1, 2.9), ball(-0.86, eyeZ + 1, 2.9)], top: T};
  }

  // A pan pipe, its blowing edge on the bed: a tube closed by a cone, which holds as much air as a third its height
  // of tube. len is the length it should sound as. Its front touches y = 0.
  function panTube(x, y, r, t, len) {
    const L = len - r / 3, R = r + t;
    return {top: L + r + 1.4 * t, sheets: [Lamp.sheet(64, 5, true, (i, j, front) => {
      const a = TAU * i / 64, q = front ? [[0, R - 0.5], [0.7, R], [L + 0.4 * t, R], [L + R * 0.55, R * 0.55], [L + r + 1.4 * t, 0.8]][j] : [[0, r], [0.7, r], [L, r], [L + r * 0.5, r * 0.5], [L + r, 0]][j];
      return [x + q[1] * Math.cos(a), y + q[1] * Math.sin(a), q[0]]; })]};
  }

  return {closed, rampOf, house, RISE, TIP, bend, snake, along, dragon, panTube, wall, core, turned, xf, turn, rim, square, sides, sidesArea, near, smooth, STYLES, pipe, band, keyPin, keySize, slider, SLIDE, POCKET, slideStep, headroom, faceted, JOINT, WAY, axis, TAU, PI};
})();
if (typeof module !== 'undefined') module.exports = FluteKit;
