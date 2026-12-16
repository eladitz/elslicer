// How long a flute is and where its finger holes go, for the Flutes maker.
//
// The air in the bore is followed from the open foot up to the mouth as a wave in a tube (the transmission line model
// used for woodwinds): each stretch of bore has its own width, an open hole lets air out through its short chimney, a
// closed one adds a little room. The note is the lowest pitch at which what arrives at the mouth fits the air moving
// in the window. Lengths are mm, measured from the blade (the sharp edge) towards the foot; pitches are Hz.
const FluteMath = (() => {
  const C = 349500, RHO = 1.16e-9; // mm/s and t/mm3, for air at the warmth of breath
  const area = r => Math.PI * r * r;

  // The air in the mouth of the flute as extra length of bore, for a window w wide and h high: the form Ingerslev and
  // Frobenius found for organ pipes, its factor fitted to a whistle in D known to play in tune (Guido Gonzato's plan).
  const windowLength = (r, w, h) => 3.15 * r * r / Math.sqrt(w * h);

  // The mismatch at the mouth at f: zero at a note. d = {length, r(x, length), even? (one bore all along), closed?, holes: [{x, r, t, open}], mouth}.
  function mismatch(d, f) {
    const w = 2 * Math.PI * f, k = w / C, holes = d.holes.filter(h => h.x < d.length).sort((a, b) => b.x - a.x);
    let P, U;
    if (d.closed) { P = -1; U = 0; }
    else { const r = d.r(d.length - 1e-6, d.length); P = RHO * C / area(r) * Math.tan(k * 0.65 * r); U = 1; }
    const along = (from, to) => { // towards the mouth
      const n = d.even ? 1 : Math.max(1, Math.ceil((from - to) / 3)), s = (from - to) / n;
      for (let i = 0; i < n; ++i) {
        const Z = RHO * C / area(d.r(from - (i + 0.5) * s, d.length)), c = Math.cos(k * s), q = Math.sin(k * s), p = P;
        P = p * c + Z * U * q; U = U * c - p * q / Z;
      }
    };
    let x = d.length;
    for (const h of holes) {
      along(x, h.x); x = h.x;
      const q = h.r / d.r(h.x, d.length);
      if (h.open) U += P * area(h.r) / (RHO * w * (h.t + h.r * (0.7 + 0.82 - 1.4 * q * q + 0.75 * q ** 2.7)));
      else U -= P * w * area(h.r) * h.t / (RHO * C * C);
    }
    along(x, 0);
    const Z0 = RHO * C / area(d.r(0, d.length));
    // A closed one sounds low for its size, so the air in its mouth only moves as a lump.
    return d.closed ? P + Z0 * U * k * d.mouth : P * Math.cos(k * d.mouth) + Z0 * U * Math.sin(k * d.mouth);
  }
  // Its lowest note.
  function pitch(d, near = 0) {
    let a = near ? near * 0.6 : 60, fa = mismatch(d, a);
    for (let b = a * 1.04; b < 6000; a = b, b *= 1.04) {
      const fb = mismatch(d, b);
      if (fa > 0 !== fb > 0) {
        let lo = a, hi = b;
        for (let i = 0; i < 30; ++i) { const m = (lo + hi) / 2; mismatch(d, m) > 0 === fa > 0 ? lo = m : hi = m; }
        return (lo + hi) / 2;
      }
      fa = fb;
    }
    return NaN;
  }
  // Whether it plays higher than f: no note up to there, so nothing has changed sign on the way.
  const above = (d, f) => mismatch(d, f) > 0 === mismatch(d, 40) > 0;
  const solve = (lo, hi, higher, n = 28) => { // higher(x): the note at x is too high
    for (let i = 0; i < n; ++i) { const m = (lo + hi) / 2; higher(m) ? lo = m : hi = m; }
    return (lo + hi) / 2;
  };

  // The length and the holes for the notes (Hz, lowest first): the first with every hole closed, each next one with
  // one more hole open from the foot up. d gives the bore; make(note) gives each hole's {r, t}.
  function layout(d, notes, make, passes = 5) {
    const holes = notes.slice(1).map((f, i) => ({...make(i, notes.length - 1), open: false, x: 0})), out = {...d, holes};
    const guess = f => C / 2 / f;
    out.length = guess(notes[0]) - d.mouth;
    holes.forEach((h, i) => { h.x = Math.max(5, guess(notes[i + 1]) - d.mouth - 15); });
    for (let pass = 0; pass < passes; ++pass) {
      holes.forEach(h => { h.open = false; });
      out.length = solve(20, guess(notes[0]) * 1.3, L => above({...out, length: L}, notes[0]));
      holes.forEach((h, i) => {
        h.open = true;
        h.x = solve(2, out.length - 1, x => above({...out, holes: holes.map(q => q === h ? {...h, x} : q)}, notes[i + 1]));
      });
      holes.forEach(h => { h.open = false; });
    }
    return out;
  }
  // A closed one: its length for the first note, then the width of each hole, opened in turn at the place spot(i, L).
  function layoutClosed(d, notes, spot, t) {
    const out = {...d, closed: true, holes: []};
    out.length = solve(20, 900, L => above({...out, length: L}, notes[0]));
    for (let i = 1; i < notes.length; ++i) {
      const h = {x: spot(i - 1, out.length), t, open: true, r: 0};
      h.r = solve(0.5, 9, r => !above({...out, holes: [...out.holes, {...h, r}]}, notes[i]));
      out.holes.push(h);
    }
    return out;
  }
  // The mouth length that explains a flute playing `flat` cents below what was asked: the same flute, a longer mouth.
  function mouthFor(d, f, flat) {
    const want = f * 2 ** (-flat / 1200);
    return solve(-20, 80, m => above({...d, mouth: m}, want));
  }

  // A pan pipe, closed at the end: a quarter wave, less the air moving outside its mouth.
  const panLength = (f, r) => C / 4 / f - 0.82 * 2 * r * 0.75;

  // An ocarina: a closed room, its note set by how easily air moves through all that is open. ease is area / thickness.
  const ease = (r, t) => area(r) / (t + 1.7 * r);
  const roomFor = (f, e) => e * (C / (2 * Math.PI * f)) ** 2;
  const holeFor = (e, t) => { let lo = 0, hi = 30; for (let i = 0; i < 40; ++i) { const m = (lo + hi) / 2; ease(m, t) < e ? lo = m : hi = m; } return lo; };

  return {C, pitch, layout, layoutClosed, mouthFor, windowLength, panLength, ease, roomFor, holeFor};
})();
if (typeof module !== 'undefined') module.exports = FluteMath;
