// A preview with sharp edges, for makers whose shapes have corners (bricks, wall art). Load it after lampkit.js.
// The preview with sharp edges: each corner of a face is lit by the faces round it that turn less than 40° from it, so
// flat faces stay flat and cylinders stay round. The plain preview blends every face at a point into one shade, which
// smudges a brick's edges.
class SharpViewer extends Lamp.Viewer {
  show(parts, glow, flip) {
    super.show(parts, glow, flip);
    const gl = this.gl;
    if (!gl) return;
    for (const old of this.parts) { gl.deleteVertexArray(old.vao); for (const b of old.buffers) gl.deleteBuffer(b); }
    this.parts = [];
    const cosMax = Math.cos(40 * Math.PI / 180);
    for (const part of parts)
      for (const s of part.sheets) {
        const half = s.nu * s.nv, src = s.pos;
        const flat = v => { const w = v < half ? v + half : v - half;
          return src[3 * v] === src[3 * w] && src[3 * v + 1] === src[3 * w + 1] && src[3 * v + 2] === src[3 * w + 2]; };
        const all = Lamp.sheetIndices(s.nu, s.nv, s.wrap), idx = [];
        for (let k = 0; k < all.length; k += 3) if (!(flat(all[k]) && flat(all[k + 1]) && flat(all[k + 2]))) idx.push(all[k], all[k + 1], all[k + 2]);
        const pos = flip ? new Float32Array(src) : src;
        if (flip) for (let k = 0; k < pos.length; k += 3) { pos[k + 1] = -pos[k + 1]; pos[k + 2] = -pos[k + 2]; }
        const nt = idx.length / 3, fn = new Float32Array(3 * nt), unit = new Float32Array(3 * nt);
        const count = new Uint32Array(2 * half + 1);
        for (let t = 0; t < nt; ++t) {
          const a = 3 * idx[3 * t], b = 3 * idx[3 * t + 1], c = 3 * idx[3 * t + 2];
          const ux = pos[b] - pos[a], uy = pos[b + 1] - pos[a + 1], uz = pos[b + 2] - pos[a + 2];
          const vx = pos[c] - pos[a], vy = pos[c + 1] - pos[a + 1], vz = pos[c + 2] - pos[a + 2];
          const x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx, l = Math.hypot(x, y, z) || 1;
          fn[3 * t] = x; fn[3 * t + 1] = y; fn[3 * t + 2] = z; unit[3 * t] = x / l; unit[3 * t + 1] = y / l; unit[3 * t + 2] = z / l;
          for (let k = 0; k < 3; ++k) ++count[idx[3 * t + k] + 1];
        }
        // The faces at each point.
        for (let v = 0; v < 2 * half; ++v) count[v + 1] += count[v];
        const at = new Uint32Array(idx.length), fill = count.slice(0, 2 * half);
        for (let t = 0; t < nt; ++t) for (let k = 0; k < 3; ++k) at[fill[idx[3 * t + k]]++] = t;
        const P3 = new Float32Array(9 * nt), N3 = new Float32Array(9 * nt), C3 = new Float32Array(9 * nt), I3 = new Uint32Array(3 * nt);
        for (let t = 0; t < nt; ++t)
          for (let k = 0; k < 3; ++k) {
            const v = idx[3 * t + k], o = 9 * t + 3 * k;
            let x = 0, y = 0, z = 0;
            for (let q = count[v]; q < count[v + 1]; ++q) {
              const f = at[q];
              if (unit[3 * f] * unit[3 * t] + unit[3 * f + 1] * unit[3 * t + 1] + unit[3 * f + 2] * unit[3 * t + 2] < cosMax) continue;
              x += fn[3 * f]; y += fn[3 * f + 1]; z += fn[3 * f + 2];
            }
            P3[o] = pos[3 * v]; P3[o + 1] = pos[3 * v + 1]; P3[o + 2] = pos[3 * v + 2];
            N3[o] = x; N3[o + 1] = y; N3[o + 2] = z;
            C3[o] = part.colour[0]; C3[o + 1] = part.colour[1]; C3[o + 2] = part.colour[2];
            I3[3 * t + k] = 3 * t + k;
          }
        const vao = gl.createVertexArray();
        gl.bindVertexArray(vao);
        const buffers = [];
        for (const [name, data] of [['p', P3], ['n', N3], ['c', C3]]) {
          const buf = gl.createBuffer();
          gl.bindBuffer(gl.ARRAY_BUFFER, buf);
          gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
          const loc = gl.getAttribLocation(this.program, name);
          gl.enableVertexAttribArray(loc);
          gl.vertexAttribPointer(loc, 3, gl.FLOAT, false, 0, 0);
          buffers.push(buf);
        }
        const ib = gl.createBuffer();
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ib);
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, I3, gl.STATIC_DRAW);
        buffers.push(ib);
        gl.bindVertexArray(null);
        this.parts.push({vao, buffers, count: I3.length});
      }
    this.draw();
  }
}
