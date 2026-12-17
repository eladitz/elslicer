// Folded didgeridoos for the Didgeridoos maker. Load it after lampkit.js.
//
// A didgeridoo is a pipe closed at one end by the lips, so its drone is a quarter of a wave long: more than a metre for
// a low one. Here the pipe is folded: up and down in standing legs, or round in a flat coil.
//
// Nothing needs supports, inside or out. Every ceiling leans at least SLOPE: over a turn at the top the bore has a roof
// like a house, where two legs join at the bottom the wall between them starts as a pointed arch, and a lying bore has
// a gable. The pipe is one closed sheet, its outside in front and its bore behind. z = 0 is the bed.
'use strict';

const DidgKit = (() => {
  const PI = Math.PI, TAU = 2 * PI, C = 349500, clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v)), lerp = (a, b, t) => a + (b - a) * t;
  const smooth = t => { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); }, near = a => a - TAU * Math.round(a / TAU);
  const SLOPE = 1.22; // the least a ceiling rises for each mm across

  // ---------------------------------------------------------------------------------------------------------------
  // The notes of a pipe given as [[length, radius], ...] from the lips to the open end: where no air moves at the lips.
  function notes(pipe, count = 4) {
    const at = f => {
      const k = TAU * f / C, end = pipe[pipe.length - 1][1];
      let P = Math.tan(k * 0.61 * end) / (end * end), U = 1; // for rho c = pi: only ratios matter
      for (let i = pipe.length - 1; i >= 0; --i) { const [l, r] = pipe[i], Z = 1 / (r * r), c = Math.cos(k * l), s = Math.sin(k * l), p = P; P = p * c + Z * U * s; U = U * c - p * s / Z; }
      return U; };
    const out = [];
    let a = 20, fa = at(a);
    for (let b = 21; b < 1500 && out.length < count; b += 1) {
      const fb = at(b);
      if (fa > 0 !== fb > 0) { let lo = a, hi = b; for (let i = 0; i < 24; ++i) { const m = (lo + hi) / 2; at(m) > 0 === fa > 0 ? lo = m : hi = m; } out.push((lo + hi) / 2); }
      a = b; fa = fb;
    }
    return out;
  }

  // ---------------------------------------------------------------------------------------------------------------
  // What stands out from the outside, in mm: a angle round it, v mm along it, r its radius.
  const STYLES = {
    plain: {name: 'Smooth', at: () => 0},
    rings: {name: 'Rings', at: (a, v) => 0.65 * (1 + Math.cos(TAU * v / 7))},
    twist: {name: 'Twisted', at: (a, v) => 0.7 * (1 + Math.cos(6 * a - v / 14))},
    scales: {name: 'Snake scales', at: (a, v, r) => {
      const h = 6, m = Math.max(8, Math.round(TAU * r / 8)), k0 = Math.floor(v / h) - 2;
      for (let k = k0; k <= k0 + 2; ++k) {
        const q = (v - k * h) / (2.1 * h), t = a / TAU * m + (k & 1 ? 0.5 : 0), u = 2 * Math.abs(t - Math.round(t));
        if (q >= 0 && q <= 1 && q < 0.45 + 0.55 * Math.sqrt(Math.max(0, 1 - u * u))) return 0.15 + q * (0.95 + 0.4 * (1 - u));
      }
      return 0; }},
  };

  // Where the legs stand, s apart from one to the next, in order from the lips.
  const LAYOUTS = {
    round: (n, s) => { const m = n + 1, R = s / 2 / Math.sin(PI / m); return Array.from({length: n}, (_, i) => [R * Math.cos(TAU * (i + 1) / m), R * Math.sin(TAU * (i + 1) / m)]); },
    row: (n, s) => Array.from({length: n}, (_, i) => [(i - (n - 1) / 2) * s, 0]),
    block: (n, s) => Array.from({length: n}, (_, i) => { const c = Math.floor(i / 2), far = (i % 2 === 1) !== (c % 2 === 1); return [(c - (n / 2 - 1) / 2) * s, (far ? 0.5 : -0.5) * s]; }),
    wave: (n, s) => { const b = PI / 5, p = [[0, 0]]; for (let i = 1; i < n; ++i) { const a = i % 2 ? b : -b; p.push([p[i - 1][0] + s * Math.cos(a), p[i - 1][1] + s * Math.sin(a)]); } const mx = p.reduce((v, q) => v + q[0], 0) / n, my = p.reduce((v, q) => v + q[1], 0) / n; return p.map(q => [q[0] - mx, q[1] - my]); },
  };

  // Sizes the two kinds share. o: {bore: radius, wall, lips: the mouthpiece's inner radius, bell: the open end's}.
  const RIM = 4.2;
  // The rim for the lips, from its top down, as [below the top, outside radius, inside radius].
  function mouth(o, down) {
    const R = o.bore + o.wall, mid = o.lips + RIM, rows = [];
    for (let i = 0; i <= 8; ++i) { const f = PI / 2 * i / 8; rows.push([RIM * (1 - Math.cos(f)), mid + RIM * Math.sin(f), mid - RIM * Math.sin(f)]); }
    const wide = o.lips + 2 * RIM, taper = Math.max(2, wide - R) * 1.15, inner = Math.max(6, Math.abs(o.lips - o.bore) * 2.5), end = Math.max(taper, inner) + RIM + 3;
    for (let z = RIM + 1; z < end; z += 1) { const t = z - RIM; rows.push([z, t < 3 ? wide : Math.max(R, wide - (t - 3) / 1.15), lerp(o.lips, o.bore, smooth(t / inner))]); }
    rows.push([end, R, o.bore]);
    for (let z = end + 2; z < down - 1; z += 2) rows.push([z, R, o.bore]);
    rows.push([down, R, o.bore]);
    return rows;
  }
  // The open end, from where it starts to widen up to its rim, as [above the start, outside radius, inside, shift].
  // lean: how much it moves over as it widens, 1 keeps one side upright.
  function bell(o, lean) {
    const R = o.bore + o.wall, d = Math.max(0, o.bell + o.wall - R), p = 1.7, h = Math.max(10, d * p * (1 + lean) / 1.06), n = Math.ceil(h / 1.5), rows = [];
    for (let i = 0; i <= n; ++i) { const t = i / n, g = d * t ** p; rows.push([h * t, R + g, o.bore + g, lean * g]); }
    const [, ro, ri, sh] = rows[n], half = o.wall / 2;
    for (let i = 1; i <= 5; ++i) { const f = PI / 2 * i / 5; rows.push([h + half * Math.sin(f), ro - half * (1 - Math.cos(f)), ri + half * (1 - Math.cos(f)), sh]); }
    return {rows, h: h + half, length: h};
  }
  const lipsPipe = rows => rows.slice(1).map((q, i) => [q[0] - rows[i][0], (q[2] + rows[i][2]) / 2]);
  const bellPipe = rows => rows.slice(1).map((q, i) => [Math.hypot(q[0] - rows[i][0], q[3] - rows[i][3]), (q[2] + rows[i][2]) / 2]);

  // The rows as closed sheets: the mouthpiece, the body and the open end, which meet exactly. first: how many rows the
  // mouthpiece has; rest: how many the open end has.
  const cut = (rows, NU, first, rest) => [[0, first], [first, rows.length - rest - 1], [rows.length - rest - 1, rows.length - 1]].map(([a, b]) => Lamp.sheet(NU, b - a + 1, true, (c, j, front) => rows[a + j](c, front)));
  const whole = (rows, NU) => Lamp.sheet(NU, rows.length, true, (c, j, front) => rows[j](c, front));

  // ---------------------------------------------------------------------------------------------------------------
  // The standing one. o: {layout, legs (even), bore, wall, lips, bell, neck: how far the mouthpiece stands above the
  // open end, so that nothing is in the way of the face, style, leg: how long the straight part of a leg is, or pitch: the drone to find it for}.
  function standing(o) {
    const b = o.bore, t = o.wall, R = b + t, s = 2 * b + t, n = o.legs, P = LAYOUTS[o.layout](n, s), k = SLOPE;
    // As many columns as make one of them run exactly along the ridge of every turn.
    const fold = {round: 4 * (n + 1), wave: 20}[o.layout] || 8, NU = fold * Math.round(96 / fold);
    // At the top: the walls go up this far over the turn's middle before the roof starts.
    const upOut = k * s / 2 + 0.3 * t, upIn = upOut - 0.25 * t;
    // At the bottom: how far down the walls go, where the arch between two legs starts, and the bed.
    const lowOut = 0.7 * b, arch = 0.2 * b, bed = lowOut + k * 0.5 * R, floor = bed - 1.15 * t;
    // How far inside the outline of two round ends s apart.
    const within = (q, y, r) => r - Math.hypot(Math.max(0, Math.abs(q) - s / 2), y);
    const roof = d => k * d - 0.0; // over the turns, outside
    const tops = upOut + k * R;
    // A point of a turn's wall. c, y: where it is on the leg, towards the next one and across; f: how far round, 0 to PI.
    // Gives how far along from the middle between the legs it is, and how far beyond the turn's middle.
    const turn = (top, c, y, f, out) => {
      const e = -c, r = Math.max(0.05, s / 2 + e), q = -r * Math.cos(f), rad = out ? R : b, d = Math.max(0, within(q, y, rad)), outer = e >= -1e-9;
      if (top) return [q, outer ? (out ? upOut + roof(d) : upIn + k * d) : out ? k * (r - Math.abs(q)) : r * Math.sin(f)];
      if (outer) return [q, out ? Math.min(bed, lowOut + k * d) : Math.min(floor, lowOut - 0.1 * t + k * d)];
      const gable = arch - k * (b - Math.min(b, Math.abs(y)));
      return [q, out ? Math.min(r * Math.sin(f), gable - 1.6 * t) : gable];
    };
    // How much pipe a turn is worth: its room over the bore's area.
    const worth = top => {
      let v = 0; const m = 60, h = 2 * b / m;
      for (let q = -s / 2 - b + h / 2; q < s / 2 + b; q += h) for (let y = -b + h / 2; y < b; y += h) {
        if (within(q, y, b) <= 0) continue;
        const inLeg = Math.hypot(Math.abs(q) - s / 2, y) < b, low = s / 2 - Math.sqrt(b * b - y * y);
        const far = top ? upIn + k * within(q, y, b) : Math.min(floor, lowOut - 0.1 * t + k * within(q, y, b)), nearBy = inLeg ? 0 : top ? Math.sqrt(Math.max(0, low * low - q * q)) : arch - k * (b - Math.abs(y));
        v += Math.max(0, far - nearBy) * h * h;
      }
      return v / (PI * b * b); };
    const under = worth(false), over = worth(true), flare = bell(o, 1);
    // The open end leans away from the mouthpiece; where they stand close, the mouthpiece goes up until its rim is clear.
    const last = P[n - 1], apart = [last[0] - P[0][0], last[1] - P[0][1]], away = Math.atan2(apart[1], apart[0]), room = Math.hypot(...apart) - R;
    const neck = flare.h + mouth(o, 99).reduce((v, [d, ro]) => ro > room + t / 2 && ro > R ? Math.max(v, d + 1) : v, o.neck);
    const lips = mouth(o, neck + tops), straight = flare.rows;
    const pipeOf = leg => { const p = [...lipsPipe(lips)]; for (let i = 0; i < n; ++i) { p.push([leg, b]); if (i + 1 < n) p.push([i % 2 ? over : under, b]); } p.push([tops, b], ...bellPipe(straight)); return p; };
    let leg = o.leg;
    if (o.pitch) { let lo = 2, hi = 900; for (let i = 0; i < 30; ++i) { const m = (lo + hi) / 2; notes(pipeOf(m), 1)[0] > o.pitch ? lo = m : hi = m; } leg = (lo + hi) / 2; }
    const z0 = bed, z1 = bed + leg, rows = [];
    // The angle of each column on each leg: it turns over at each bend.
    const dir = i => Math.atan2(P[i + 1][1] - P[i][1], P[i + 1][0] - P[i][0]), turned = [dir(0)], sign = [1];
    for (let i = 0; i + 1 < n; ++i) { turned.push(2 * dir(i) + PI - turned[i]); sign.push(-sign[i]); }
    const angle = (i, c) => turned[i] + sign[i] * TAU * c / NU;
    // Relief only where no other leg is near.
    const free = P.map((p, i) => { const by = P.filter((q, m) => m !== i && Math.hypot(q[0] - p[0], q[1] - p[1]) < 1.25 * s).map(q => Math.atan2(q[1] - p[1], q[0] - p[0])); return a => by.reduce((v, d) => Math.min(v, smooth((Math.abs(near(a - d)) - 0.95) / 0.35)), 1); });
    const relief = (i, a, z, lo, hi) => STYLES[o.style].at(a, z, R) * free[i](a) * smooth((z - lo) / 6) * smooth((hi - z) / 6);
    const onLeg = (i, a, r, z) => [P[i][0] + r * Math.cos(a), P[i][1] + r * Math.sin(a), z];
    for (const [d, ro, ri] of lips) rows.push((c, out) => { const a = angle(0, c), z = z1 + tops + neck - d, plain = ro === R; return onLeg(0, a, out ? ro + (plain ? relief(0, a, z, z0, z1 + tops + neck - lips.find(q => q[1] === R)[0]) : 0) : ri, z); });
    const fine = o.style === 'scales' ? 0.7 : o.style === 'plain' ? 12 : 1.2, NF = 72;
    const tz = (i, top, c, out, f) => { // a turn's point in space
      const a = angle(i, c), g = dir(i), r = out ? R : b, [q, h] = turn(top, r * Math.cos(a - g), r * Math.sin(a - g), f, out), y = r * Math.sin(a - g), mx = (P[i][0] + P[i + 1][0]) / 2, my = (P[i][1] + P[i + 1][1]) / 2;
      return [mx + q * Math.cos(g) - y * Math.sin(g), my + q * Math.sin(g) + y * Math.cos(g), top ? z1 + h : z0 - h]; };
    const bendEnd = (i, c, out) => { // where column c of leg i meets its turns: [bottom, top]
      const b0 = i % 2 ? i - 1 : i, t0 = i % 2 ? i : i - 1;
      const at = (j, top) => { if (j < 0 || j + 1 >= n) return top ? z1 : z0; const z = tz(j, top, c, out, j === i ? 0 : PI)[2]; return top ? Math.min(z, z1 + upIn) : Math.max(z, z0 - lowOut); };
      return [at(b0, false), at(t0, true)]; };
    for (let i = 0; i < n; ++i) {
      const down = i % 2 === 0, m = Math.max(3, Math.ceil(leg / fine));
      for (let j = 0; j <= m; ++j) rows.push((c, out) => {
        const a = angle(i, c), [lo, hi] = bendEnd(i, c, out), z = lerp(down ? hi : lo, down ? lo : hi, j / m);
        return onLeg(i, a, out ? R - 0.03 + relief(i, a, z, z0 + 2, i === 0 || i === n - 1 ? 1e9 : z1 - 2) : b, z); });
      if (i + 1 < n) for (let j = 0; j <= NF; ++j) { const f = PI * j / NF; rows.push((c, out) => tz(i, !down, c, out, f)); }
    }
    const up = Math.ceil(tops / fine);
    for (let j = 1; j < up; ++j) { const z = z1 + tops * j / up; rows.push((c, out) => { const a = angle(n - 1, c); return onLeg(n - 1, a, out ? R + relief(n - 1, a, z, z0, z1 + tops) : b, z); }); }
    for (const [d, ro, ri, sh] of straight) rows.push((c, out) => { const a = angle(n - 1, c), r = out ? ro : ri; return [last[0] + sh * Math.cos(away) + r * Math.cos(a), last[1] + sh * Math.sin(away) + r * Math.sin(a), z1 + tops + d]; });
    return {sheets: [whole(rows, NU)], cut: () => cut(rows, NU, lips.findIndex(q => q[1] === R), straight.length - 1), pipe: pipeOf(leg), leg, ends: [[...P[0], z1 + tops + neck, o.lips], [last[0] + straight[straight.length - 1][3] * Math.cos(away), last[1] + straight[straight.length - 1][3] * Math.sin(away), z1 + tops + flare.h, o.bell]], short: leg < 4, s, P, z0, z1, R};
  }

  // ---------------------------------------------------------------------------------------------------------------
  // The coil: the pipe lies in a spiral, its gable up. The lips' end stands up at its edge, the open end in its middle.
  // o: {bore, wall, lips, bell, neck, style, pitch}.
  function coil(o) {
    const b = o.bore, t = o.wall, R = b + t, NU = 72, tip = Math.atan(SLOPE), ridge = b * 1.0 / Math.cos(tip);
    // Across the pipe, at an angle from straight up: round, with a gable for its top; flat underneath outside.
    const inner = (a, g) => { const h = Math.abs(near(a)); return h < tip ? lerp(b, Math.min(b / Math.cos(tip - h), (ridge - 0.5) / Math.cos(h)), g) : b; };
    // Underneath: flat on the bed, then cheeks that lean out no more than prints.
    const base = R, lies = h => { const u = PI - h, to = v => R / Math.max(0.2, Math.cos(v)); return u < (tip) / 2 ? to(u) : u < (tip + PI / 2) / 2 ? to(u - tip) : to(u - PI / 2); };
    const outer = (a, g) => { const h = Math.abs(near(a)), up = h < tip ? Math.min(R / Math.cos(tip - h), (ridge + t - 0.5) / Math.cos(h)) : R; return lerp(R, h > PI / 2 ? lies(h) : up, g); };
    const s = 2 * b + t, bendR = ridge + t + 2, r0 = Math.max(bendR + 3, R + 8), grow = s / TAU;
    const flare = bell(o, 0), neck = Math.max(flare.h + o.neck, ridge), lips = mouth(o, neck), q90 = PI / 2 * bendR;
    const area = (() => { let v = 0; for (let i = 0; i < 360; ++i) v += inner(TAU * i / 360, 1) ** 2 / 360; return Math.sqrt(v); })();
    const riser = ridge + t - bendR + 6; // straight up after the turn, to clear the coil
    const rise = Math.max(2, riser, 0.8 * b); // and there the gable turns round
    const pipeOf = len => [...lipsPipe(lips), [rise + q90, b], [len, area], [q90 + rise, b], ...bellPipe(flare.rows)];
    let len = o.len;
    if (o.pitch) { let lo = 5, hi = 3500; for (let i = 0; i < 32; ++i) { const m = (lo + hi) / 2; notes(pipeOf(m), 1)[0] > o.pitch ? lo = m : hi = m; } len = (lo + hi) / 2; }
    // The spiral from the middle out, walked in small steps.
    const path = []; let a = 0, done = 0;
    const step = o.style === 'scales' ? 0.8 : o.style === 'plain' ? 2.2 : 1.2;
    const at = a => { const r = r0 + grow * a; return [r * Math.cos(a), r * Math.sin(a)]; };
    while (done < len) { const p = at(a), r = r0 + grow * a; path.push([...p, a]); a += step / Math.hypot(r, grow); done += step; }
    path.reverse();
    const rows = [], z0 = base, heading = i => { const p = path[Math.max(0, i - 1)], q = path[Math.min(path.length - 1, i + 1)], l = Math.hypot(q[0] - p[0], q[1] - p[1]); return [(q[0] - p[0]) / l, (q[1] - p[1]) / l]; };
    const turns = a / TAU;
    // A point: along the direction d, side to its left; v: forward of p, up: above the middle, w: to the side.
    const put = (p, d, v, w, up) => [p[0] + d[0] * v - d[1] * w, p[1] + d[1] * v + d[0] * w, z0 + up];
    // One end standing up: f from 0, lying, to PI / 2, upright, going away from p along d. Below, the outside goes
    // straight down to the bed at a slope that prints.
    const bentAt = (p, d, f, c, out) => {
      const A = TAU * c / NU, above = Math.cos(A) > 0, g = above ? 1 : smooth(1 - f / 0.9), r = out ? outer(A, g) : inner(A, g), h = r * Math.cos(A), w = r * Math.sin(A);
      const v = (bendR - h) * Math.sin(f); let up = bendR - (bendR - h) * Math.cos(f);
      if (out && h < 0) { const F = 0.9, far = bendR - h, tan = bendR - far * Math.cos(F) + (v - far * Math.sin(F)) * Math.tan(F); if (f < F) up = Math.min(up, Math.max(-base, tan)); up = Math.max(up, -base); }
      return put(p, d, v, w, up); };
    const first = path[0], d0 = heading(0).map(v => -v), end = path[path.length - 1], d1 = heading(path.length - 1);
    const stand = (p, d, up, r, c, sh = 0) => { const A = TAU * c / NU; return put(p, d, bendR - r * Math.cos(A) + sh, r * Math.sin(A), bendR + up); };
    const tall = rise + neck;
    // The first end is walked backwards, so its sides are swapped to keep the columns in line.
    const back = c => (NU - c) % NU;
    const round = (p, d, t, c, out) => { const A = TAU * c / NU, g = Math.cos(A) > 0 ? 1 - t : 0; return stand(p, d, rise * t, out ? outer(A, g) : inner(A, g), c); };
    for (const [d, ro, ri] of lips) rows.push((c, out) => stand(first, d0, tall - d, out ? ro : ri, back(c)));
    for (let j = 11; j >= 1; --j) rows.push((c, out) => round(first, d0, j / 12, back(c), out));
    for (let j = 0; j <= 48; ++j) { const f = Math.max(1e-4, PI / 2 * (1 - j / 48)); rows.push((c, out) => bentAt(first, d0, f, back(c), out)); }
    path.forEach((p, i) => { const d = heading(i); if (i) rows.push((c, out) => {
      const A = TAU * c / NU, h = Math.abs(near(A)), edge = Math.min(i, path.length - 1 - i) * step;
      const r = out ? outer(A, 1) + STYLES[o.style].at(A, i * step, R) * smooth((1.15 - h) / 0.3) * smooth((edge - 4) / 8) : inner(A, 1);
      return put(p, d, 0, r * Math.sin(A), r * Math.cos(A)); }); });
    for (let j = 0; j <= 48; ++j) { const f = Math.max(1e-4, PI / 2 * j / 48); rows.push((c, out) => bentAt(end, d1, f, c, out)); }
    for (let j = 1; j <= 11; ++j) rows.push((c, out) => round(end, d1, j / 12, c, out));
    for (const [d, ro, ri] of flare.rows) rows.push((c, out) => stand(end, d1, rise + d, out ? ro : ri, c));
    return {sheets: [whole(rows, NU)], cut: () => cut(rows, NU, lips.findIndex(q => q[1] === R), flare.rows.length - 1), pipe: pipeOf(len), len, turns, ends: [[...put(first, d0, bendR, 0, bendR + tall), o.lips], [...put(end, d1, bendR, 0, bendR + rise + flare.h), o.bell]], short: turns < 1.1, s, R};
  }
  return {notes, standing, coil, STYLES, LAYOUTS, SLOPE};
})();
if (typeof module !== 'undefined') module.exports = DidgKit;
