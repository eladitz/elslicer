// A preview lit like a photograph of a wall piece: one low light from the upper left that casts shadows, soft fill
// from the room, and a wall behind. Load it after lampkit.js and sharpview.js. The pieces lie in x and y with their
// relief rising in z, y up the wall.
class StudioViewer extends SharpViewer {
  constructor(canvas) {
    super(canvas);
    this.pitch = 1.05; this.yaw = -1.85;
    const gl = this.gl;
    if (!gl) return;
    const shader = (type, text) => { const s = gl.createShader(type); gl.shaderSource(s, text); gl.compileShader(s); return s; };
    const link = (vs, fs) => { const p = gl.createProgram(); gl.attachShader(p, shader(gl.VERTEX_SHADER, vs)); gl.attachShader(p, shader(gl.FRAGMENT_SHADER, fs)); gl.linkProgram(p); return p; };
    this.program = link(`#version 300 es
      layout(location = 0) in vec3 p; layout(location = 1) in vec3 n; layout(location = 2) in vec3 c;
      uniform mat4 m; uniform mat4 lm; out vec3 vn; out vec3 vc; out vec3 vp; out vec4 vl;
      void main() { gl_Position = m * vec4(p, 1.0); vn = n; vc = c; vp = p; vl = lm * vec4(p, 1.0); }`, `#version 300 es
      precision highp float; precision highp sampler2DShadow;
      in vec3 vn; in vec3 vc; in vec3 vp; in vec4 vl; uniform vec3 eye; uniform vec3 light; uniform sampler2DShadow shadow;
      uniform float texel; out vec4 o;
      void main() {
        vec3 nn = normalize(vn), v = normalize(eye - vp);
        if (dot(nn, v) < 0.0) nn = -nn;
        vec3 s = vl.xyz / vl.w * 0.5 + 0.5;
        float lit = 0.0;
        for (int i = -2; i <= 2; ++i) for (int j = -2; j <= 2; ++j)
          lit += texture(shadow, vec3(s.xy + vec2(float(i), float(j)) * texel, s.z - 0.0015));
        lit /= 25.0;
        float d = max(dot(nn, light), 0.0);
        float sky = 0.5 + 0.5 * nn.z;
        vec3 base = pow(vc, vec3(2.2));
        vec3 col = base * (0.16 + 0.22 * sky + 1.05 * d * lit) + vec3(0.04) * pow(max(dot(reflect(-light, nn), v), 0.0), 24.0) * lit;
        o = vec4(pow(col, vec3(1.0 / 2.2)), 1.0);
      }`);
    this.depth = link(`#version 300 es
      layout(location = 0) in vec3 p; uniform mat4 lm; void main() { gl_Position = lm * vec4(p, 1.0); }`, `#version 300 es
      precision highp float; void main() {}`);
    this.size = 2048;
    this.tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, this.tex);
    gl.texStorage2D(gl.TEXTURE_2D, 1, gl.DEPTH_COMPONENT24, this.size, this.size);
    for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE],
      [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE], [gl.TEXTURE_COMPARE_MODE, gl.COMPARE_REF_TO_TEXTURE], [gl.TEXTURE_COMPARE_FUNC, gl.LEQUAL]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
    this.fbo = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, this.tex, 0);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    this.wallColour = [0.34, 0.34, 0.36];
  }

  // wall: false leaves out the wall behind.
  show(parts, glow, flip, wall = true) {
    let lo = Infinity, x0 = Infinity, x1 = -Infinity, y0 = Infinity, y1 = -Infinity;
    for (const part of parts) {
      const [a, b] = Lamp.bounds(part.sheets);
      if (!isFinite(a[0])) continue;
      lo = Math.min(lo, flip ? -b[2] : a[2]);
      x0 = Math.min(x0, a[0]); x1 = Math.max(x1, b[0]);
      y0 = Math.min(y0, flip ? -b[1] : a[1]); y1 = Math.max(y1, flip ? -a[1] : b[1]);
    }
    super.show(parts, glow, flip);
    const gl = this.gl;
    if (!gl || !wall || !isFinite(lo)) return;
    // The wall: a little bigger than the piece, just behind it, drawn as one more part.
    const m = Math.max(x1 - x0, y1 - y0) * 0.35, z = lo - 0.3;
    const P = new Float32Array([x0 - m, y0 - m, z, x1 + m, y0 - m, z, x1 + m, y1 + m, z, x0 - m, y1 + m, z]);
    const N = new Float32Array([0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1]);
    const C = new Float32Array([...this.wallColour, ...this.wallColour, ...this.wallColour, ...this.wallColour]);
    const vao = gl.createVertexArray(), buffers = [];
    gl.bindVertexArray(vao);
    [P, N, C].forEach((data, loc) => {
      const buf = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, buf); gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
      gl.enableVertexAttribArray(loc); gl.vertexAttribPointer(loc, 3, gl.FLOAT, false, 0, 0); buffers.push(buf);
    });
    const ib = gl.createBuffer(); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ib); gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint32Array([0, 1, 2, 0, 2, 3]), gl.STATIC_DRAW);
    buffers.push(ib);
    gl.bindVertexArray(null);
    this.parts.push({vao, buffers, count: 6});
    this.draw();
  }

  draw() {
    const gl = this.gl, c = this.canvas;
    if (!gl || !this.depth) return super.draw();
    const w = Math.max(1, Math.round(c.clientWidth * devicePixelRatio)), h = Math.max(1, Math.round(c.clientHeight * devicePixelRatio));
    if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
    gl.clearColor(0.13, 0.135, 0.15, 1);
    if (!this.parts.length || !this.centre) { gl.viewport(0, 0, w, h); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT); return; }
    const M = StudioViewer.math, ctr = this.centre, r = this.radius * 1.5;
    // The light: low, from the upper left.
    const L = M.norm([-0.55, 0.6, 0.58]);
    const lm = M.mul(M.ortho(-r, r, -r, r, 0, 4 * r), M.lookAt([ctr[0] + L[0] * 2 * r, ctr[1] + L[1] * 2 * r, ctr[2] + L[2] * 2 * r], ctr, [0, 0, 1]));
    gl.enable(gl.DEPTH_TEST);
    gl.bindFramebuffer(gl.FRAMEBUFFER, this.fbo);
    gl.viewport(0, 0, this.size, this.size);
    gl.clear(gl.DEPTH_BUFFER_BIT);
    gl.useProgram(this.depth);
    gl.uniformMatrix4fv(gl.getUniformLocation(this.depth, 'lm'), false, lm);
    gl.enable(gl.POLYGON_OFFSET_FILL); gl.polygonOffset(2, 4);
    for (const part of this.parts) { gl.bindVertexArray(part.vao); gl.drawElements(gl.TRIANGLES, part.count, gl.UNSIGNED_INT, 0); }
    gl.disable(gl.POLYGON_OFFSET_FILL);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);

    gl.viewport(0, 0, w, h);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    const dist = this.radius * 2.6 * this.zoom, cp = Math.cos(this.pitch);
    const eye = [ctr[0] + dist * cp * Math.cos(this.yaw), ctr[1] + dist * cp * Math.sin(this.yaw), ctr[2] + dist * Math.sin(this.pitch)];
    const m = M.mul(M.perspective(0.7, w / h, dist / 20, dist * 4), M.lookAt(eye, ctr, [0, 0, 1]));
    const pr = this.program;
    gl.useProgram(pr);
    gl.uniformMatrix4fv(gl.getUniformLocation(pr, 'm'), false, m);
    gl.uniformMatrix4fv(gl.getUniformLocation(pr, 'lm'), false, lm);
    gl.uniform3f(gl.getUniformLocation(pr, 'eye'), ...eye);
    gl.uniform3f(gl.getUniformLocation(pr, 'light'), ...L);
    gl.uniform1f(gl.getUniformLocation(pr, 'texel'), 1 / this.size);
    gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, this.tex);
    gl.uniform1i(gl.getUniformLocation(pr, 'shadow'), 0);
    for (const part of this.parts) { gl.bindVertexArray(part.vao); gl.drawElements(gl.TRIANGLES, part.count, gl.UNSIGNED_INT, 0); }
    gl.bindVertexArray(null);
  }
}
// Column-major 4x4 matrices.
StudioViewer.math = (() => {
  const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
  const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
  const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
  const norm = a => { const l = Math.hypot(...a) || 1; return [a[0] / l, a[1] / l, a[2] / l]; };
  return {
    norm,
    perspective(fov, aspect, near, far) {
      const f = 1 / Math.tan(fov / 2), d = near - far;
      return [f / aspect, 0, 0, 0, 0, f, 0, 0, 0, 0, (far + near) / d, -1, 0, 0, 2 * far * near / d, 0];
    },
    ortho(l, r, b, t, n, f) {
      return [2 / (r - l), 0, 0, 0, 0, 2 / (t - b), 0, 0, 0, 0, -2 / (f - n), 0, -(r + l) / (r - l), -(t + b) / (t - b), -(f + n) / (f - n), 1];
    },
    lookAt(eye, at, up) {
      const z = norm(sub(eye, at)), x = norm(cross(up, z)), y = cross(z, x);
      return [x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0, -dot(x, eye), -dot(y, eye), -dot(z, eye), 1];
    },
    mul(a, b) {
      const o = new Array(16).fill(0);
      for (let c = 0; c < 4; ++c) for (let r = 0; r < 4; ++r) for (let k = 0; k < 4; ++k) o[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
      return o;
    },
  };
})();
