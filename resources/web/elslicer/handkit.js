// Tiny hands for a cat to wear on its paws: fingers, palm and the cuff a paw slides into.
//
// A hand is described by round-ended bones, blended into one smooth surface. Each finger and the palm is its own
// closed sheet, whose points are found by going outwards from its middle line until that surface is met, so where the
// sheets overlap they lie on the same skin and the slicer joins them.
//
// In the hand's own space x is across it (the thumb at -x), y is the way the palm faces and z runs to the fingertips,
// from the wrist at 0, for a right hand. Sizes there are shares of the hand's size. As printed z is up. Every pose is
// shaped so that nothing leans further over than prints without supports.
'use strict';

const HandKit = (() => {
  const PI = Math.PI, RAD = PI / 180, TAU = 2 * PI;
  const add = (a, b, k = 1) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k];
  const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
  const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const norm = a => { const l = Math.hypot(...a) || 1; return [a[0] / l, a[1] / l, a[2] / l]; };
  const lerp = (a, b, t) => a + (b - a) * t, clamp = (v, a, b) => Math.max(a, Math.min(b, v));
  const smooth = t => { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); };
  const smin = (a, b, k) => { const h = Math.max(0, k - Math.abs(a - b)) / k; return Math.min(a, b) - h * h * k / 4; };

  // The distance from q to a bone [a, b, ra, rb], negative inside.
  function bone(q, s) {
    const [a, b, ra, rb] = s, ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = q[0] - a[0], vy = q[1] - a[1], vz = q[2] - a[2];
    const t = Math.max(0, Math.min(1, (vx * ux + vy * uy + vz * uz) / (ux * ux + uy * uy + uz * uz || 1)));
    return Math.sqrt((vx - ux * t) ** 2 + (vy - uy * t) ** 2 + (vz - uz * t) ** 2) - (ra + (rb - ra) * t);
  }
  const nearest = (q, list) => { let d = Infinity; for (const s of list) d = Math.min(d, bone(q, s)); return d; };
  const blend = (q, list, k) => { let d = Infinity; for (const s of list) d = d === Infinity ? bone(q, s) : smin(d, bone(q, s), k); return d; };
  // From o, which is inside, along v to the surface of field, at most far.
  function reach(field, o, v, far) {
    let t = 0;
    for (let n = 0; n < 40; ++n) {
      const d = field(add(o, v, t));
      if (d > -0.0008) break;
      t += Math.max(0.002, -d * 0.95);
      if (t >= far) return add(o, v, far);
    }
    return add(o, v, t);
  }

  const STYLES = {human: {name: 'Human'}, cartoon: {name: 'Cartoon glove'}, bones: {name: 'Skeleton'}};
  // How the pair is held. together: how the two are posed as a pair; otherwise fingers: which of the four are up.
  const POSES = {
    pray: {name: 'Praying', together: 'pray', thumb: 'along'},
    clasp: {name: 'Clasped', together: 'clasp', thumb: 'clasp'},
    steeple: {name: 'Plotting', together: 'steeple', thumb: 'steeple'},
    open: {name: 'Hello', fingers: '1111', thumb: 'side'},
    point: {name: 'Pointing', fingers: '1000', thumb: 'across'},
    peace: {name: 'Peace', fingers: '1100', thumb: 'across'},
    rock: {name: 'Rock on', fingers: '1001', thumb: 'across'},
    thumb: {name: 'Thumbs up', fingers: '0000', thumb: 'up'},
    fist: {name: 'Fist', fingers: '0000', thumb: 'across'},
    grab: {name: 'Grabby', fingers: '2222', thumb: 'grab'},
  };
  // The thumb's joints after its first, which is at THUMB.
  const THUMB = [-0.33, 0.07, 0.40];
  const THUMBS = {
    side: [[-0.53, 0.11, 0.63], [-0.66, 0.12, 0.90]], along: [[-0.41, 0.02, 0.66], [-0.40, 0.00, 0.92]],
    up: [[-0.55, 0.09, 0.62], [-0.78, 0.06, 0.92]], across: [[-0.38, 0.25, 0.62], [-0.19, 0.36, 0.89]],
    grab: [[-0.50, 0.22, 0.60], [-0.50, 0.40, 0.82]], steeple: [[-0.44, 0.15, 0.66], [-0.40, 0.25, 0.92]], clasp: [[-0.42, 0.13, 0.64], [-0.36, 0.20, 0.90]],
  };
  // Index, middle, ring, little: where the knuckle is, the length, how thick at the knuckle and at the tip.
  const FINGERS = [[-0.295, 0.84, 0.78, 0.102, 0.083], [-0.098, 0.88, 0.87, 0.105, 0.086], [0.097, 0.85, 0.80, 0.100, 0.082], [0.28, 0.77, 0.62, 0.088, 0.071]];
  const GLOVE = [[-0.27, 0.82, 0.66, 0.150, 0.150], [0.0, 0.86, 0.72, 0.152, 0.152], [0.27, 0.80, 0.60, 0.142, 0.140]];
  // How far each joint bends, in degrees. A folded finger leans out, then comes back down onto the palm steeply enough
  // to print over nothing.
  const BENDS = {0: [34, 173, 10], 1: [3, 5, 4], 2: [22, 18, 14], steeple: [8, 14, 10], clasp: [38, 62, 24], pray: [0, 0, 0]};

  // A finger's middle line: points, the directions along and out of its back, and its thickness.
  function finger(from, dir, side, L, r0, r1, bends, style, back = 0.22) {
    const n = 44, pts = [], joints = [0, 0.46, 0.76], turn = bends.reduce((a, b) => a + b, 0);
    let q = add(from, dir, -back);
    const palmward = norm(cross(dir, side)); // out of the palm when the hand is flat
    const step = (L + back) / n;
    for (let i = 0; i <= n; ++i) {
      const s = i * step - back, t = s / L;
      let a = 0;
      joints.forEach((j, k) => { a += bends[k] * smooth((t - j) / (k ? 0.13 : 0.16) + 0.5); });
      const T = add([dir[0] * Math.cos(a * RAD), dir[1] * Math.cos(a * RAD), dir[2] * Math.cos(a * RAD)], palmward, Math.sin(a * RAD)), N = cross(T, side).map(v => -v);
      if (i) q = add(q, T, step);
      pts.push({q, T, N, B: side, s, t, r: thick(t)});
    }
    function thick(t) {
      if (style === 'bones') {
        // Three bones, each wide at its ends, with a notch between them.
        const k = t < 0 ? null : t < 0.46 ? [0, 0.46] : t < 0.76 ? [0.46, 0.76] : [0.76, 1.02];
        if (!k) return r0 * lerp(0.6, 0.3, clamp(-t / 0.08, 0, 1));
        const v = Math.abs(2 * (t - k[0]) / (k[1] - k[0]) - 1);
        return lerp(r0, r1, t) * lerp(0.62, 1, k[0] ? 1 : smooth(t / 0.1)) * (0.62 + 0.34 * v ** 3 - (k[1] < 1 || t < (k[0] + k[1]) / 2 ? 0.2 * smooth((v - 0.86) / 0.14) * (t > 0.03 ? 1 : 0) : 0.1 * v ** 4));
      }
      const plain = lerp(r0, r1, clamp(t, 0, 1));
      if (style === 'cartoon') return plain * (1 - 0.06 * Math.sin(PI * clamp(t / 0.8, 0, 1)));
      return plain * (1 + 0.06 * (Math.exp(-(((t - 0.46) / 0.07) ** 2)) + 0.7 * Math.exp(-(((t - 0.76) / 0.06) ** 2))) + 0.03 * Math.exp(-(((t - 0.92) / 0.07) ** 2)));
    }
    const bones = [];
    for (let i = 0; i < n; ++i) bones.push([pts[i].q, pts[i + 1].q, pts[i].r, pts[i + 1].r]);
    return {pts, bones, turn};
  }

  const at = (pts, f) => { const i = Math.min(pts.length - 2, Math.floor(f)), k = f - i, a = pts[i], b = pts[i + 1], m = (u, v) => u.map((x, j) => lerp(x, v[j], k)); return {q: m(a.q, b.q), T: norm(m(a.T, b.T)), N: norm(m(a.N, b.N)), B: a.B, r: lerp(a.r, b.r, k)}; };
  // Rings of points round a middle line, each end drawn together to one point, as a sheet.
  function closed(nu, rows) {
    const nv = rows.length, half = nu / 2;
    // The front runs one way round and the back the other, meeting along two seams.
    return Lamp.sheet(half + 1, nv, false, (i, j, front) => rows[j][front ? i : (nu - i) % nu]);
  }
  // The skin of a finger: rings along its middle line, and a round tip.
  // swell(q): how much further out the skin is at q, which fills the crease where a finger meets the palm. Going out to
  // a blended surface instead would jump between one finger and the next in the webs and leave teeth there.
  const fillet = (other, k) => q => { const h = Math.max(0, k - Math.max(0, other(q))); return h * h / (4 * k); };
  function tube(f, field, far = 1.75, nu = 36, swell = null) {
    const n = f.pts.length, tip = 9, rows = [];
    for (let j = 0; j <= n + tip; ++j) {
      const p = f.pts[clamp(j - 1, 0, n - 1)], up = j > n ? (j - n) / tip * PI / 2 : 0, row = [];
      if (j === 0) { rows.push(Array(nu).fill(add(p.q, p.T, -p.r * 0.5))); continue; }
      if (j === n + tip) { rows.push(Array(nu).fill(reach(field, p.q, p.T, p.r * 1.3))); continue; }
      // The buried end draws in under the palm's skin, so its rim doesn't show.
      const draw = swell ? lerp(0.7, 1, smooth((p.t - f.pts[0].t) / 0.2)) : 1;
      for (let i = 0; i < nu; ++i) {
        const a = TAU * i / nu, v = add(add(p.B.map(x => x * Math.cos(a) * Math.cos(up)), p.N, Math.sin(a) * Math.cos(up)), p.T, Math.sin(up)), q0 = reach(field, p.q, v, p.r * far), q = swell ? add(q0, v, swell(q0)) : q0;
        row.push(draw < 1 ? p.q.map((x, k) => lerp(x, q[k], draw)) : q);
      }
      rows.push(row);
    }
    return closed(nu, rows);
  }

  // A fingernail: a thin rounded patch on the back of the fingertip.
  function nail(f, field) {
    const m = 15, n = f.pts.length - 1, end = f.pts[n];
    const point = (a, b, lift) => {
      const x = a * Math.sqrt(1 - b * b * 0.38), y = b * Math.sqrt(1 - a * a * 0.38), t = lerp(0.80, 1.045, (y + 1) / 2), ang = PI / 2 + x * 52 * RAD;
      const fr = at(f.pts, clamp((t * (end.s) + -f.pts[0].s) / (end.s - f.pts[0].s) * n, 0, n - 1e-6)), over = Math.max(0, t - 1) / 0.045 * 40 * RAD;
      const v = add(add(fr.B.map(k => k * Math.cos(ang) * Math.cos(over)), fr.N, Math.sin(ang) * Math.cos(over)), fr.T, Math.sin(over));
      return add(reach(field, fr.q, v, fr.r * 1.4), v, lift);
    };
    return Lamp.sheet(m, m, false, (i, j, front) => point(2 * i / (m - 1) - 1, 2 * j / (m - 1) - 1, front ? 0.012 * smooth(j / (m - 1) / 0.3) : -0.016));
  }

  // The bare hand in its own space, sizes as shares: {sheets, nails, lines, tips}.
  function bare(o, left) {
    const style = o.style, glove = style === 'cartoon', bony = style === 'bones', pose = POSES[o.pose];
    const list = glove ? GLOVE : FINGERS, wide = o.pose === 'clasp' ? 1.32 : 1, slim = o.pose === 'clasp' ? 0.87 : bony ? 0.94 : 1;
    const fan = {pray: 0.1, clasp: 0, steeple: 0.9}[pose.together] ?? 1;
    const wants = i => pose.together || (o.fingers || pose.fingers)[glove && i === 2 ? 3 : i];
    const palmBones = [];
    if (!bony) {
      for (const [x, z, , r] of list) palmBones.push([[x * 0.42, 0, 0.1], [x * wide, 0, z - 0.03], 0.15, Math.max(0.118, r * 1.08) * (glove ? 1.12 : 1)]);
      palmBones.push([[-0.08, 0.03, 0.12], [...THUMB], 0.15, glove ? 0.165 : 0.132], [[0.15, 0.03, 0.14], [0.255 * wide, 0.025, 0.52], 0.14, 0.13]);
      palmBones.push([[-0.08, 0, -0.3], [-0.06, 0, 0.2], 0.19, 0.17], [[0.08, 0, -0.3], [0.06, 0, 0.2], 0.19, 0.17]);
      if (glove) palmBones.push([[-0.1, 0, 0.45], [0.1, 0, 0.5], 0.2, 0.2]);
    }
    const fingers = list.map(([x, z, L, r0, r1], i) => {
      const w = wants(i), up = w === '1' || pose.together || w === '2', mid = glove ? 0 : -0.01, a = (up ? (x - mid) * (glove ? 36 : 30) * fan * (o.spread ?? 1) : 0) * RAD
        // Clasped, the outer fingers turn in, so their tips rest on the other hand instead of hanging beside it.
        + (o.pose !== 'clasp' ? 0 : i === 0 ? (left ? 10 : 15) : i === list.length - 1 ? (left ? -23 : -12) : 0) * RAD;
      const dir = [Math.sin(a), 0, Math.cos(a)], side = [Math.cos(a), 0, -Math.sin(a)];
      let b = BENDS[w] || BENDS[pose.together];
      if (glove && w === '0') b = [32, 173, 12];
      if (w === '0') L *= [1, 0.94, 0.98, 1.08][glove && i === 2 ? 3 : i];
      return finger([x * wide, 0, z], dir, side, L, r0 * slim, r1 * slim, b, style, bony ? 0.07 : 0.22);
    });
    const T = THUMBS[(!pose.together && o.thumb) || pose.thumb], th = glove ? [0.148, 0.148] : [0.112, 0.092];
    const chain = [THUMB, ...T], before = add(THUMB, norm(sub(THUMB, [-0.08, 0.03, 0.12])), -0.16), pts = [];
    {
      // The thumb runs through its joints on a smooth curve, and its nail looks away from the palm and the fingers.
      const c = [before, ...chain], n = 34, look = T === THUMBS.across ? [0, -1, 0].map((v, i) => [-0.35, 1, 0.1][i]) : [-0.75, -0.65, 0];
      const P = t => { const k = Math.min(2, Math.floor(t * 3)), u = t * 3 - k, g = i => c[clamp(i, 0, 3)], a = g(k - 1), b = g(k), d = g(k + 1), e = g(k + 2);
        return b.map((_, i) => 0.5 * (2 * b[i] + (d[i] - a[i]) * u + (2 * a[i] - 5 * b[i] + 4 * d[i] - e[i]) * u * u + (3 * b[i] - a[i] - 3 * d[i] + e[i]) * u ** 3)); };
      let s = 0, q0 = null;
      for (let i = 0; i <= n; ++i) {
        const t = i / n, q = P(t), D = norm(sub(P(Math.min(1, t + 0.01)), P(Math.max(0, t - 0.01))));
        if (q0) s += Math.hypot(...sub(q, q0)); q0 = q;
        const B = norm(cross(D, look)), N = norm(cross(B, D));
        pts.push({q, T: D, B, N, s, t: (t - 1 / 3) * 1.5});
      }
      const v0 = pts.find(k => k.t >= 0).s;
      for (const k of pts) {
        k.s -= v0; const u = clamp(k.t, 0, 1), plain = lerp(...th, u);
        k.r = bony ? plain * (0.6 + 0.34 * Math.abs(2 * ((u * 2) % 1) - 1) ** 4) : plain * (1 + (glove ? 0 : 0.07 * Math.exp(-(((u - 0.5) / 0.1) ** 2)) + 0.05 * Math.exp(-(((u - 0.9) / 0.1) ** 2)))) * slim;
      }
    }
    const thumb = {pts, bones: pts.slice(1).map((k, i) => [pts[i].q, k.q, pts[i].r, k.r])};
    const sheets = [], nails = [], digits = [...fingers, thumb];
    if (bony) {
      // The long bones of the hand, the wrist's small ones as a knobbly lump, and two arm bones.
      const wrist = [[[-0.14, 0, 0.12], 0.10], [[0, 0.01, 0.10], 0.115], [[0.13, 0, 0.12], 0.10], [[-0.08, 0, 0.23], 0.10], [[0.07, 0, 0.23], 0.10], [[0, 0, -0.04], 0.13], [[0, 0, -0.2], 0.17]].map(([c, r]) => [c, add(c, [0, 0, 0.001]), r, r]);
      const field = q => blend(q, wrist, 0.05), meta = (a, b, r) => finger(a, norm(sub(b, a)), norm(cross([0, 1, 0], sub(b, a))), Math.hypot(...sub(b, a)), r, r, [0, 0, 0], 'human', 0);
      sheets.push(lump(field, [0, 0, -0.18], [0, 0, 0.2], 44, 40, 0.5));
      const long = [...list.map(([x, z], i) => [[x * 0.38, 0, 0.24], [x * wide, 0, z + 0.01], 0.07]), [[-0.13, 0.02, 0.16], THUMB, 0.07]];
      for (const [a, b, r] of long) {
        const f = meta(a, b, r);
        for (const k of f.pts) k.r = r * (0.78 + 0.42 * Math.abs(2 * clamp(k.t, 0, 1) - 1) ** 3);
        f.bones = f.pts.slice(1).map((k, i) => [f.pts[i].q, k.q, f.pts[i].r, k.r]);
        sheets.push(tube(f, q => nearest(q, f.bones), 1.3, 20));
      }
      for (const f of digits) sheets.push(tube(f, q => nearest(q, f.bones), 1.3, 24));
    } else {
      const palm = q => blend(q, palmBones, glove ? 0.12 : 0.085), roots = digits.flatMap(f => f.bones.filter((_, i) => i % 1 === 0 && f.pts[i].t < 0.35));
      const k = glove ? 0.06 : 0.045;
      sheets.push(lump(palm, [0, 0.01, -0.24], [0, 0.01, 0.74], 96, 84, 0.8, fillet(q => nearest(q, roots), k * 1.6)));
      for (const f of digits) {
        const field = q => nearest(q, f.bones);
        sheets.push(tube(f, field, 1.12, 36, fillet(palm, k * 1.6)));
        if (!glove && o.nails) nails.push(nail(f, field));
      }
    }
    const lines = [];
    if (glove && o.nails) {
      // Three seams down the back of a cartoon glove.
      const palm = q => blend(q, palmBones, 0.12);
      for (const x of [-0.17, 0, 0.17]) {
        const pts = [], n = 20;
        for (let i = 0; i <= n; ++i) { const t = i / n, o1 = [x * (0.8 + 0.35 * t), 0, lerp(0.3, 0.68, t)], q = reach(palm, o1, [0, -1, 0], 0.6); pts.push({q, r: 0.034 * Math.sqrt(Math.max(0.12, 1 - (2 * t - 1) ** 6))}); }
        const f = {pts: pts.map((k, i) => { const D = norm(sub(pts[Math.min(n, i + 1)].q, pts[Math.max(0, i - 1)].q)); return {...k, T: D, B: [1, 0, 0], N: norm(cross([1, 0, 0], D))}; })};
        f.bones = pts.slice(1).map((k, i) => [pts[i].q, k.q, pts[i].r, k.r]);
        lines.push(tube(f, q => nearest(q, f.bones), 1.2, 14));
      }
    }
    return {sheets, nails: nails.concat(lines), tips: digits.map(f => f.pts[f.pts.length - 1])};
  }
  // A closed skin round the line from a to b.
  function lump(field, a, b, nu, nv, far, swell = null) {
    const T = norm(sub(b, a)), B = [1, 0, 0], N = norm(cross(T, B)), L = Math.hypot(...sub(b, a)), cap = Math.round(nv * 0.2), rows = [];
    for (let j = 0; j <= nv; ++j) {
      const up = j < cap ? (j / cap - 1) * PI / 2 : j > nv - cap ? (1 - (nv - j) / cap) * PI / 2 : 0, o = add(a, T, L * clamp((j - cap) / (nv - 2 * cap), 0, 1));
      if (j === 0 || j === nv) { rows.push(Array(nu).fill(reach(field, o, T.map(v => j ? v : -v), far))); continue; }
      const row = [];
      for (let i = 0; i < nu; ++i) { const w = TAU * i / nu; const v = add(add(B.map(x => x * Math.cos(w) * Math.cos(up)), N, Math.sin(w) * Math.cos(up)), T, Math.sin(up)), q = reach(field, o, v, far); row.push(swell ? add(q, v, swell(q)) : q); }
      rows.push(row);
    }
    return closed(nu, rows);
  }

  // The cuff a paw slides into, opening onto the bed, as level rings: straight for `deep`, then closing in a cone that
  // prints over nothing. lean: how far it leans along x. {sheet, over(x, y): the lowest the hand may reach, ...}
  const WALL = 1.8, SLOPE = 1.12;
  function cuffDown(R, deep, lean, wall = WALL) {
    const tan = Math.tan(lean), wx = 1 / Math.cos(lean), nu = 96, mid = z => tan * Math.min(z, deep), top = R / SLOPE;
    const rin = z => z <= deep ? R : Math.max(0, R - (z - deep) * SLOPE), lift = wall * 1.35;
    const rout = z => { const a = R + wall, b = R + wall - (z - deep - lift * 0.35) * SLOPE, k = 5; return Math.max(0, smin(a, b, k) + (z < deep - 6 ? 0 : 0)); };
    let end = deep + top; while (rout(end) > 0.02) end += 0.1;
    const n = 46, zi = j => (j / (n - 1)) * (deep + top), zo = j => (j / (n - 1)) * end;
    const sheet = Lamp.sheet(nu, n, true, (i, j, front) => {
      const a = TAU * i / nu, last = j === n - 1, z = front ? zo(j) : zi(j), round = j === 0 && 0, r = last ? 0 : (front ? rout(z) : rin(z)) + round;
      return [mid(z) + r * wx * Math.cos(a), r * Math.sin(a), z];
    });
    const over = (x, y) => { const d = Math.hypot((x - mid(deep)) / wx, y); return d < R + wall * 0.6 ? deep + Math.max(0, R - d) / SLOPE + 1.1 : deep; };
    return {sheet, over, end, mid, rout, wx, R, deep, wall};
  }
  // A cuff standing on its closed end, opening upwards.
  function cuffUp(R, deep, wall = WALL) {
    const nu = 96, floor = 2, n = 12, H = floor + deep;
    return {sheet: Lamp.sheet(nu, n, true, (i, j, front) => {
      const a = TAU * i / nu, t = j / (n - 1), r0 = R + wall;
      // From the middle of the floor out and up to the rim.
      const [r, z] = front ? (j < 2 ? [r0 * j * 0.94, 0] : [r0 - 0.06 * r0 * Math.max(0, 1 - (j - 1) / 2), lerp(0, H, ((j - 1) / (n - 2)) ** 1.3)]) : (j < 2 ? [(R - 2.5) * j, floor] : [R - 2.5 * Math.max(0, 1 - (j - 1) / 3), lerp(floor, H, ((j - 1) / (n - 2)) ** 1.3)]);
      return [r * Math.cos(a), r * Math.sin(a), z];
    }), H, R, wall};
  }
  const TRIMS = {none: {name: 'Bare'}, shirt: {name: 'Shirt cuff'}, frill: {name: 'Frill'}, stripes: {name: 'Stripes'}};
  // What goes round a cuff between the heights z0 and z1: ring(z) gives its middle, radius and stretch there.
  function trim(kind, ring, z0, z1) {
    const nu = 192, band = (a, b, out, wave = 0) => {
      const n = 22;
      return Lamp.sheet(nu, n, true, (i, j, front) => {
        const w = TAU * i / nu, t = j / (n - 1), z = lerp(a, b, t), q = ring(z);
        // Whichever way up it prints, its underside slopes out.
        const slope = 0.95 * (b - a) / (1 + wave), edge = Math.min(out, slope * (1 - t), a === z0 ? out : slope * t);
        const r = q.r + (front ? Math.max(0.05, edge * (1 + wave * Math.cos(w * 14)) + 0) : -0.9);
        return [q.x + r * q.w * Math.cos(w), r * Math.sin(w), z];
      });
    };
    const h = z1 - z0;
    if (kind === 'shirt') {
      const q = ring((z0 + z1) / 2), c = [q.x, -(q.r + 1.2), (z0 + z1) / 2];
      const knob = Lamp.sheet(28, 8, true, (i, j, front) => { const a = TAU * i / 28, u = j / 7, r = 2.2 * Math.sin(u * PI / 2); return front ? [c[0] + r * Math.cos(a), c[1] - 1.2 * Math.cos(u * PI / 2) - 0.02, c[2] + r * Math.sin(a)] : [c[0] + r * Math.cos(a), c[1] + 1, c[2] + r * Math.sin(a)]; });
      return {trim: [band(z0, z1, 1.4)], knob: [knob]};
    }
    if (kind === 'frill') return {trim: [band(z0, z0 + h * 0.8, 1.9, 0.75)], knob: []};
    if (kind === 'stripes') return {trim: [0.12, 0.42, 0.72].map(k => band(z0 + h * k, z0 + h * (k + 0.16), 0.7)), knob: []};
    return {trim: [], knob: []};
  }

  const map = (sheets, f) => sheets.map(s => { const pos = new Float32Array(s.pos.length); for (let k = 0; k < pos.length; k += 3) pos.set(f([s.pos[k], s.pos[k + 1], s.pos[k + 2]]), k); return {...s, pos}; });
  const lowest = (sheets, a) => { let v = Infinity; for (const s of sheets) for (let k = a; k < s.pos.length; k += 3) v = Math.min(v, s.pos[k]); return v; };

  // A whole right hand as printed, or its mirror image, the left: {skin, nails, trim, knob}, each a list of sheets.
  // o: {pose, style, fingers, thumb, spread, nails, paw (the cuff's inside width), deep, size (mm), trim, solid}
  function hand(o, left) {
    const kind = POSES[o.pose].together, b = bare(o, left), u = o.size, R = o.paw / 2;
    let out;
    if (kind === 'pray') {
      // Palm down on the bed, cut flat, with the cuff standing on its closed end at the wrist.
      const cut = o.style === 'bones' ? 0.045 : 0.05, c = cuffUp(R, o.deep), x0 = -R * 0.72;
      const lay = q => [q[2] * u + (R + x0) - 0.02 * u, -q[0] * u, Math.max(0, (cut - q[1]) * u)];
      // The wrist ends flat inside the cup's wall.
      const inside = q => Math.hypot(q[0] - x0, q[1]) < R + 0.7 && q[2] > 1 ? [x0 + Math.sqrt((R + 0.7) ** 2 - q[1] ** 2), q[1], q[2]] : q;
      const cup = Lamp.moved([c.sheet], x0);
      const ring = () => ({x: 0, r: R + WALL, w: 1}), H = c.H, tr = trim(o.trim, ring, 0.6, o.deep * 0.62), flip = s => map(s, q => [x0 - q[0], q[1], H - q[2]]);
      out = {skin: map(b.sheets, q => inside(lay(q))).concat(cup), nails: map(b.nails, lay), trim: flip(tr.trim), knob: flip(tr.knob)};
      if (o.solid) out.skin.push(plug(R, o.deep + 2 - 0.4, x0, 0));
    } else {
      const lean = {clasp: 34, steeple: 26}[kind] || 0, a = {clasp: 40, steeple: 17}[kind] || 0, c = cuffDown(R, o.deep, -lean * RAD);
      const x1 = c.mid(o.deep), cs = Math.cos(a * RAD), sn = Math.sin(a * RAD);
      // The wrist sits where the cone is as wide as the wrist.
      let z0 = o.deep; while (c.rout(z0) > 0.27 * u) z0 += 0.1;
      z0 += 0.02 * u;
      const raw = kind ? q => [x1 + (-q[1] * cs - q[2] * sn) * u, q[0] * u, z0 + (-q[1] * sn + q[2] * cs) * u] : q => [q[0] * u, q[1] * u, z0 + q[2] * u];
      const place = q => { const v = raw(q), low = c.over(v[0], v[1]); return [v[0], v[1], Math.max(v[2], low)]; };
      const tr = trim(o.trim, z => ({x: c.mid(z), r: c.rout(z), w: c.wx}), 0, o.deep * 0.62);
      out = {skin: map(b.sheets, place).concat(c.sheet), nails: map(b.nails, raw), trim: tr.trim, knob: tr.knob};
      if (o.solid) out.skin.push(cone(c));
      if (kind) {
        // The pair meets at x = 0: the fingertips touch, or the fingers lie between each other over the backs.
        const by = kind === 'steeple' ? -lowest(out.skin.slice(0, -1), 0) - (o.joined ? 0.5 : 0) : 0.115 * u - (x1 - 0.86 * sn * u), along = kind === 'clasp' ? (left ? 0.0665 : -0.0665) * u : 0;
        for (const k of Object.keys(out)) out[k] = Lamp.moved(out[k], by, along);
      }
    }
    if (left) for (const k of Object.keys(out)) out[k] = map(out[k], q => kind === 'pray' ? [q[0], -q[1], q[2]] : [-q[0], q[1], q[2]]);
    return out;
  }
  // What fills a cuff that isn't for a paw.
  const plug = (R, H, x, y) => Lamp.sheet(72, 2, true, (i, j, front) => { const a = TAU * i / 72, r = j ? R + 0.6 : 0; return [x + r * Math.cos(a), y + r * Math.sin(a), front ? H : 1]; });
  const cone = c => Lamp.sheet(72, 24, true, (i, j, front) => { const a = TAU * i / 72, top = c.deep + c.R / SLOPE, z = front ? Math.min(1, j / 22) * top : 0, r = !front ? (j === 0 ? c.R + 0.6 : (c.R + 0.6) * (1 - j / 23)) : j === 23 ? 0 : z <= c.deep ? c.R + 0.6 : Math.max(0, c.R + 0.6 - (z - c.deep) * SLOPE); return [c.mid(z) + r * c.wx * Math.cos(a), r * Math.sin(a), z]; });

  return {STYLES, POSES, THUMBS, TRIMS, WALL, hand, map, lowest};
})();
