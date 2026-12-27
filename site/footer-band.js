// The footer's orange: one ink on the page's own paper, in square dots. It puts itself together from the middle out,
// turns, and every few seconds it is squeezed to a tenth and comes back. Waves run out from it, and the dots lean away
// from the pointer. 30 pictures a second, only while on screen; reduced motion gets one still picture.
(function () {
  var box = document.querySelector('.word-band'), canvas = box && box.querySelector('canvas'), gl = canvas && canvas.getContext('webgl', { antialias: false, alpha: false });
  if (!gl) return;
  var FRAG = [
    'precision highp float;',
    'uniform vec2 res; uniform float time; uniform float grow; uniform vec3 paper; uniform vec3 ink; uniform vec3 mouse;',
    'float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }',
    'float b2(vec2 a) { a = floor(a); return fract(a.x / 2.0 + a.y * a.y * 0.75); }',
    'float b8(vec2 a) { return b2(0.25 * a) * 0.0625 + b2(0.5 * a) * 0.25 + b2(a); }',          // Bayer's 8 by 8, without a table
    'void main() {',
    '  vec2 id = floor(gl_FragCoord.xy), n = res; float th = b8(id) + 0.008;',
    '  vec2 c = id + 0.5 - n * vec2(0.5, 0.46); c.y -= sin(time * 0.8) * 1.6;',                   // it floats
    '  vec2 m = (id + 0.5) - mouse.xy; float md = length(m), push = mouse.z * exp(-md * md / 260.0);',
    // the squeeze: flat for a moment, then a tenth of the area, then back with a wobble
    '  float s = mod(time, 8.0), down = smoothstep(4.0, 4.35, s) * (1.0 - smoothstep(6.4, 6.7, s)), flat_ = smoothstep(3.6, 4.0, s) * (1.0 - smoothstep(4.0, 4.25, s));',
    '  float wob = s > 6.7 ? exp(-(s - 6.7) * 5.0) * sin((s - 6.7) * 22.0) * 0.12 : 0.0;',
    '  float R = n.y * 0.35, k = mix(1.0, 0.316, down);',
    '  vec2 q = (c - push * normalize(m + 0.001) * 3.0) / (R * k) / vec2(1.0 + flat_ * 0.28 + wob, 1.0 - flat_ * 0.34 - wob);',
    '  float r = length(q), a = atan(q.y, q.x) + time * 0.3 + down * 2.0;',
    '  float when = hash(id) * 0.55 + min(r, 1.4) * 0.35, here = smoothstep(when, when + 0.12, grow * 1.3);',
    '  float seg = 6.28318 / 10.0, w = mod(a, seg), wall = min(w, seg - w) * r, px = 1.0 / (R * k);',
    '  float light = 0.5 + 0.5 * dot(q, vec2(-0.55, 0.65));',
    '  float peel = step(0.91, r) * step(r, 1.0);',
    '  float flesh = step(0.13, r) * step(r, 0.82) * step(max(0.022, px * 1.1), wall);',
    '  float tone = flesh * (0.42 + 0.42 * light - 0.22 * sin(r * 9.0 - time * 1.4) * (1.0 - r));',
    '  float fruit = max(peel, step(th, tone + push * 0.5)) * step(r, 1.0) * here;',
    // a leaf, on the rim
    '  vec2 l = (c / (R * k) - vec2(0.24, 1.10)) * mat2(0.90, 0.43, -0.43, 0.90); float leaf = step(abs(l.y), 0.13 * (1.0 - pow(abs(l.x) / 0.30, 2.0))) * step(abs(l.x), 0.30) * step(0.018, abs(l.y)) * here;',
    // juice: drops thrown out as it is squeezed, falling as they go
    '  float j = s - 4.0, wet = 0.0; if (j > 0.0 && j < 2.4) for (int i = 0; i < 22; i++) { float f = float(i), an = hash(vec2(f, 1.0)) * 6.283, sp = 0.7 + 1.9 * hash(vec2(f, 2.0)); vec2 p = vec2(cos(an) * 1.7, sin(an) + 0.5) * sp * j * R - vec2(0.0, 0.62 * j * j * R); wet = max(wet, step(length(c - p), (1.4 + 3.0 * hash(vec2(f, 3.0))) * (1.0 - j / 2.4))); }',
    // waves in its shape, and one hard ring that leaves with the squeeze
    '  float d = length(c) / R; float wave = pow(0.5 + 0.5 * cos((d * 2.1 - time * 0.36) * 6.2832), 5.0) * exp(-(d - 1.0) * 0.72) * 0.5 * smoothstep(1.04, 1.3, d);',
    '  float hit = j > 0.0 ? exp(-pow((d - 1.0 - j * 2.2) * 7.0, 2.0)) * exp(-j * 1.1) : 0.0;',
    '  vec2 uv = id / n; float rim = smoothstep(0.02, 0.30, uv.x) * smoothstep(0.98, 0.70, uv.x) * smoothstep(0.01, 0.20, uv.y) * smoothstep(0.99, 0.80, uv.y);',
    '  float ring = mouse.z * exp(-md * 0.09) * pow(0.5 + 0.5 * cos(md * 0.45 - time * 7.0), 3.0) * 0.5;',
    '  float air = step(th, (max(wave, hit) + ring) * rim * smoothstep(0.5, 1.0, grow)) * step(1.0, r);',
    '  gl_FragColor = vec4(mix(paper, ink, max(max(fruit, leaf), max(air, wet))), 1.0);',
    '}'].join('\n');
  var prog = gl.createProgram();
  [[gl.VERTEX_SHADER, 'attribute vec2 p; void main() { gl_Position = vec4(p, 0.0, 1.0); }'], [gl.FRAGMENT_SHADER, FRAG]].forEach(function (t) { var s = gl.createShader(t[0]); gl.shaderSource(s, t[1]); gl.compileShader(s); gl.attachShader(prog, s); });
  gl.linkProgram(prog);
  if (!gl.getProgramParameter(prog, gl.LINK_STATUS)) { console.warn('footer: ' + gl.getProgramInfoLog(prog)); return; }     // the still mark stays
  gl.useProgram(prog); gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
  var loc = gl.getAttribLocation(prog, 'p'); gl.enableVertexAttribArray(loc); gl.vertexAttribPointer(loc, 2, gl.FLOAT, false, 0, 0);
  var at = {}; ['res', 'time', 'grow', 'paper', 'ink', 'mouse'].forEach(function (n) { at[n] = gl.getUniformLocation(prog, n); });
  function rgb(name) { return [1, 3, 5].map(function (i) { return parseInt(getComputedStyle(document.documentElement).getPropertyValue(name).trim().slice(i, i + 2), 16) / 255; }); }
  function colours() { gl.uniform3fv(at.paper, rgb('--bg')); gl.uniform3fv(at.ink, rgb('--peel')); }
  var still = matchMedia('(prefers-reduced-motion: reduce)').matches, on = false, last = 0, t = 0, grow = still ? 1 : 0, ptr = { x: -999, y: -999, to: 0, z: 0 };
  function draw() {
    var w = Math.ceil(box.clientWidth / 3), h = Math.ceil(box.clientHeight / 3);             // in dots
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; canvas.style.width = w * 3 + 'px'; canvas.style.height = h * 3 + 'px'; }
    gl.viewport(0, 0, w, h); gl.uniform2f(at.res, w, h); gl.uniform1f(at.time, t); gl.uniform1f(at.grow, grow); gl.uniform3f(at.mouse, ptr.x / 3, h - ptr.y / 3, ptr.z); gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  function loop(now) {
    if (!on || still) return; requestAnimationFrame(loop);
    if (now - last < 30) return;
    var dt = Math.min(.1, (now - last) / 1000); last = now; t += dt; grow = Math.min(1, grow + dt / 1.8); ptr.z += (ptr.to - ptr.z) * Math.min(1, dt * 6); draw();
  }
  if (!still) addEventListener('pointermove', function (e) { if (!on) return; var b = box.getBoundingClientRect(); ptr.to = e.clientY > b.top && e.clientY < b.bottom ? 1 : 0; if (ptr.to) { ptr.x = e.clientX - b.left; ptr.y = e.clientY - b.top; } }, { passive: true });
  colours(); box.classList.add('live'); draw();
  matchMedia('(prefers-color-scheme: dark)').addEventListener('change', function () { colours(); draw(); }); addEventListener('resize', draw);
  new IntersectionObserver(function (es) { var was = on; on = es[es.length - 1].isIntersecting; if (on && !was) { last = performance.now(); requestAnimationFrame(loop); } }).observe(box);
})();
