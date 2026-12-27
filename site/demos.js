// The demo at the top: one real file of each kind. The site sends the .pith file, try-worker.js unpacks it here with the
// real compressor, and what comes out is shown for what it is: a model turns, a song plays, a game can be played.
// demos/list.js has the files and their sizes, all measured by tools/gen-demos.py.
(function () {
  var box = document.getElementById('demo'), list = window.PITH_DEMOS;
  if (!box || !list) return;
  var stage = document.getElementById('stage'), tabs = document.getElementById('kinds'), bars = document.getElementById('sizes');
  var pct = document.getElementById('pct'), what = document.getElementById('what'), how = document.getElementById('how'), save = document.getElementById('keep');
  var still = matchMedia('(prefers-reduced-motion: reduce)').matches, INK = '#ff7a00';
  var worker, waiting = {}, turn = 0, stop = null, seen = true, link = '', kept = {};

  function size(n) { return n < 1e6 ? Math.round(n / 1e3) + ' KB' : (n / 1e6).toFixed(2) + ' MB'; }
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text) e.textContent = text; return e; }

  // ---- getting a file: fetch it packed, unpack it off the main thread, keep it for next time
  function unpack(d) {
    if (kept[d.id]) return kept[d.id];
    kept[d.id] = fetch('demos/' + d.file + '.pith?v=' + d.pith).then(function (r) { if (!r.ok) throw Error(r.status); return r.arrayBuffer(); }).then(function (packed) {
      if (!worker) {
        worker = new Worker('try-worker.js?v=3');
        worker.onmessage = function (e) { var w = waiting[e.data.id]; delete waiting[e.data.id]; if (w) e.data.failed ? w[1](Error('unpack')) : w[0](e.data); };
        worker.onerror = function () { for (var k in waiting) waiting[k][1](Error('worker')); waiting = {}; worker = null; };
      }
      return new Promise(function (ok, no) { waiting[d.id] = [ok, no]; worker.postMessage({ unpack: packed, id: d.id }, [packed]); });
    });
    kept[d.id].catch(function () { delete kept[d.id]; });
    return kept[d.id];
  }

  // Runs f before each picture while the demo is on screen. Returns the way to stop it.
  function loop(f) {
    var on = true;
    (function step(t) { if (!on) return; if (seen) f(t || 0); requestAnimationFrame(step); })();
    return function () { on = false; };
  }
  function canvas(cls, label) {
    var c = el('canvas', cls); c.setAttribute('role', 'img'); c.setAttribute('aria-label', label); stage.append(c); return c;
  }
  function fit(c) {
    var r = c.getBoundingClientRect(), k = Math.min(devicePixelRatio || 1, 2), w = Math.max(1, Math.round(r.width * k)), h = Math.max(1, Math.round(r.height * k));
    if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
    return k;
  }
  function playButton(label) { var b = el('button', 'play'); b.type = 'button'; b.setAttribute('aria-label', label); b.setAttribute('aria-pressed', 'false'); stage.append(b); return b; }

  // ---- what each kind looks like
  var show = {};
  show.text = function (b) {
    var p = el('pre', 'page', new TextDecoder().decode(b.subarray(0, 6000)).replace(/^\s+/, '')); p.tabIndex = 0; p.setAttribute('aria-label', 'The start of the book'); stage.append(p);
  };
  show.picture = function (b, d) {
    var i = el('img', 'photo'), u = URL.createObjectURL(new Blob([b], { type: 'image/bmp' })); i.alt = d.alt; i.src = u; stage.append(i);
    return function () { URL.revokeObjectURL(u); };
  };
  // An Excel 2 sheet is a plain list of records: kind, length, then row, column and value.
  show.sheet = function (b) {
    var v = new DataView(b.buffer, b.byteOffset, b.byteLength), rows = [], p = 0, R = 60, C = 9, first = 1e9, k;
    var cells = [];
    while (p + 4 <= b.length) {
      var kind = v.getUint16(p, true), n = v.getUint16(p + 2, true), at = p + 4;
      if (kind === 2 || kind === 3 || kind === 4) {
        var r = v.getUint16(at, true), c = v.getUint16(at + 2, true), t;
        if (kind === 2) t = String(v.getUint16(at + 7, true));
        else if (kind === 3) { t = v.getFloat64(at + 7, true); t = String(Math.round(t * 100) / 100); }
        else t = new TextDecoder('latin1').decode(b.subarray(at + 8, at + 8 + b[at + 7]));
        if (c < C && r < 400) { cells.push([r, c, t]); if (kind === 2 && c > 2 && r < first) first = r; }
      }
      p = at + n;
    }
    if (first > 399) first = 0;
    cells.forEach(function (x) { var r = x[0] - first; if (r >= 0 && r < R) (rows[r] = rows[r] || [])[x[1]] = x[2]; });
    var wrap = el('div', 'sheet'), table = el('table'), head = el('tr'); wrap.tabIndex = 0; wrap.setAttribute('aria-label', 'The top of the spreadsheet');
    head.append(el('th')); for (k = 0; k < C; k++) head.append(el('th', '', String.fromCharCode(65 + k))); table.append(head);
    for (var y = 0; y < R; y++) { var tr = el('tr'); tr.append(el('th', '', String(first + y + 1))); for (k = 0; k < C; k++) tr.append(el('td', '', rows[y] && rows[y][k])); table.append(tr); }
    wrap.append(table); stage.append(wrap);
  };
  // A WAV: 44 bytes that say what it is, then the samples.
  show.song = function (b) {
    var s = new Int16Array(b.slice(44).buffer), c = canvas('wave', 'The shape of the sound'), x = c.getContext('2d');
    var u = URL.createObjectURL(new Blob([b], { type: 'audio/wav' })), a = new Audio(u), p = playButton('Play the march');
    p.onclick = function () { a.paused ? a.play() : a.pause(); };
    a.onplay = a.onpause = a.onended = function () { p.setAttribute('aria-pressed', String(!a.paused)); };
    var end = loop(function () {
      var k = fit(c), w = c.width, h = c.height, bar = 3 * k, gap = 2 * k, n = Math.floor(w / (bar + gap)), per = Math.floor(s.length / n), done = a.duration ? a.currentTime / a.duration : 0;
      x.clearRect(0, 0, w, h);
      var rest = getComputedStyle(stage).getPropertyValue('--sub');
      for (var i = 0; i < n; i++) {
        for (var j = 0, sum = 0, m = 0; j < per; j += 8, m++) { var q = s[i * per + j]; sum += q * q; }
        var tall = Math.max(bar, Math.min(1, Math.sqrt(sum / m) / 9000) * h * .8);
        x.fillStyle = i / n < done ? INK : rest; x.fillRect(i * (bar + gap), (h - tall) / 2, bar, tall);
      }
    });
    return function () { end(); a.pause(); a.removeAttribute('src'); URL.revokeObjectURL(u); };
  };
  // Raw film: one line that says the size and speed, then each frame as grey dots.
  show.film = function (b, d) {
    var head = new TextDecoder().decode(b.subarray(0, 200)).split('\n')[0], w = +/ W(\d+)/.exec(head)[1], h = +/ H(\d+)/.exec(head)[1], f = / F(\d+):(\d+)/.exec(head), fps = f[1] / f[2];
    var one = w * h + 6, n = Math.floor((b.length - head.length - 1) / one), c = canvas('reel', d.alt), x = c.getContext('2d'), img = x.createImageData(w, h), last = -1;
    c.width = w; c.height = h;
    function draw(k) {
      if (k === last) return; last = k;
      for (var i = 0, p = head.length + 1 + k * one + 6; i < w * h; i++) { var g = Math.max(0, Math.min(255, (b[p + i] - 16) * 1.164)); img.data[4 * i] = img.data[4 * i + 1] = img.data[4 * i + 2] = g; img.data[4 * i + 3] = 255; }
      x.putImageData(img, 0, 0);
    }
    draw(0);
    var paused = still, p = playButton('Pause the cartoon'), start = 0, at = 0;
    function mark() { p.setAttribute('aria-pressed', String(!paused)); p.setAttribute('aria-label', paused ? 'Play the cartoon' : 'Pause the cartoon'); }
    mark(); p.onclick = function () { paused = !paused; mark(); };
    return loop(function (t) { if (!paused) at += Math.min(t - start, 200); start = t; draw(Math.floor(at / 1000 * fps) % n); });
  };
  // An STL is 80 bytes of header, a count, then 50 bytes a triangle. WebGL draws it, lit from the front.
  show.model = function (b, d) {
    var v = new DataView(b.buffer, b.byteOffset, b.byteLength), n = v.getUint32(80, true), pos = new Float32Array(n * 9), nor = new Float32Array(n * 9), lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9], i, j, k;
    for (i = 0; i < n; i++) for (j = 0; j < 3; j++) for (k = 0; k < 3; k++) {
      var q = v.getFloat32(84 + i * 50 + 12 + j * 12 + k * 4, true); pos[i * 9 + j * 3 + k] = q;
      lo[k] = Math.min(lo[k], q); hi[k] = Math.max(hi[k], q);
    }
    // Many files leave the normals blank, so work each one out from its corners.
    for (i = 0; i < n * 9; i += 9) {
      var ax = pos[i + 3] - pos[i], ay = pos[i + 4] - pos[i + 1], az = pos[i + 5] - pos[i + 2], bx = pos[i + 6] - pos[i], by = pos[i + 7] - pos[i + 1], bz = pos[i + 8] - pos[i + 2];
      for (j = 0; j < 9; j += 3) { nor[i + j] = ay * bz - az * by; nor[i + j + 1] = az * bx - ax * bz; nor[i + j + 2] = ax * by - ay * bx; }
    }
    var c = canvas('model', d.alt + ' Drag to turn it.'), g = c.getContext('webgl', { antialias: true, alpha: true });
    if (!g) { stage.replaceChildren(el('p', 'sorry', 'This browser cannot draw 3D, but the file arrived and matches.')); return; }
    var far = Math.hypot(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]) / 2;
    function shader(kind, src) { var s = g.createShader(kind); g.shaderSource(s, src); g.compileShader(s); g.attachShader(prog, s); }
    var prog = g.createProgram();
    shader(g.VERTEX_SHADER, 'attribute vec3 p,n;uniform vec3 mid;uniform vec4 r;uniform vec2 s;varying vec3 l;vec3 t(vec3 a){a=vec3(a.x*r.x-a.y*r.y,a.x*r.y+a.y*r.x,a.z);return vec3(a.x,a.y*r.z-a.z*r.w,a.y*r.w+a.z*r.z);}void main(){vec3 q=t((p-mid)*s.y);l=t(n);gl_Position=vec4(q.x*s.x,q.z,q.y*.5,1.);}');
    shader(g.FRAGMENT_SHADER, 'precision mediump float;varying vec3 l;void main(){vec3 n=normalize(l);float a=max(dot(n,normalize(vec3(-.5,-.7,.6))),0.),b=max(dot(n,normalize(vec3(.8,-.3,-.2))),0.);gl_FragColor=vec4(mix(vec3(.42,.13,0.),vec3(1.,.56,.12),a)+b*vec3(.16,.07,.02),1.);}');
    g.linkProgram(prog); g.useProgram(prog); g.enable(g.DEPTH_TEST);
    [['p', pos], ['n', nor]].forEach(function (a) { var at = g.getAttribLocation(prog, a[0]); g.bindBuffer(g.ARRAY_BUFFER, g.createBuffer()); g.bufferData(g.ARRAY_BUFFER, a[1], g.STATIC_DRAW); g.enableVertexAttribArray(at); g.vertexAttribPointer(at, 3, g.FLOAT, false, 0, 0); });
    g.uniform3f(g.getUniformLocation(prog, 'mid'), (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2);
    var R = g.getUniformLocation(prog, 'r'), S = g.getUniformLocation(prog, 's'), a = .6, e = .35, held = null, last = 0;
    c.onpointerdown = function (ev) { held = [ev.clientX, ev.clientY]; c.setPointerCapture(ev.pointerId); };
    c.onpointermove = function (ev) { if (!held) return; a += (ev.clientX - held[0]) * .01; e = Math.max(-1.5, Math.min(1.5, e + (ev.clientY - held[1]) * .01)); held = [ev.clientX, ev.clientY]; };
    c.onpointerup = c.onpointercancel = function () { held = null; };
    var end = loop(function (t) {
      if (!held && !still) a += Math.min(t - last, 50) * .0004; last = t;
      fit(c); g.viewport(0, 0, c.width, c.height); g.clearColor(0, 0, 0, 0); g.clear(g.COLOR_BUFFER_BIT | g.DEPTH_BUFFER_BIT);
      g.uniform4f(R, Math.cos(a), Math.sin(a), Math.cos(e), Math.sin(e)); g.uniform2f(S, c.height / c.width, Math.min(1, c.width / c.height) * 1.3 / far); g.drawArrays(g.TRIANGLES, 0, n * 3);
    });
    return function () { end(); var x = g.getExtension('WEBGL_lose_context'); if (x) x.loseContext(); };
  };
  // Ho Ho Horde, our own Christmas game, as one WebAssembly file. It plays itself until someone presses.
  show.game = function (b, d) {
    var c = canvas('game', d.alt), x = c.getContext('2d', { alpha: false }), g, w, h, image, last = 0, owed = 0, mine = false, held = 0, tapped = 0, over = false, audio, node;
    c.tabIndex = 0; c.setAttribute('role', 'application');
    var tip = el('p', 'tip', 'It is playing itself. Press to take over.'); stage.append(tip);
    var KEY = { ArrowUp: 1, KeyW: 1, ArrowDown: 2, KeyS: 2, ArrowLeft: 4, KeyA: 4, ArrowRight: 8, KeyD: 8, Enter: 16, Space: 16, Escape: 32, KeyP: 32, Digit1: 64, Digit2: 128, Digit3: 256, KeyM: 512 };
    function size() {
      var k = devicePixelRatio || 1, pw = c.clientWidth * k, ph = c.clientHeight * k; if (!pw || !ph) return;
      var s = Math.max(1, Math.round(pw > ph ? ph / 270 : pw / 210), Math.ceil(pw / 640), Math.ceil(ph / 480));
      w = Math.floor(pw / s); h = Math.floor(ph / s); c.width = w; c.height = h; g.hh_size(w, h); image = null;
    }
    function take() {
      if (mine) return; mine = true; tip.textContent = 'Arrow keys or drag to move. Enter to choose.'; g.hh_bot(0); g.hh_boot(Date.now() & 0x7fffffff); size();
      var A = window.AudioContext || window.webkitAudioContext; if (!A) return;
      audio = new A(); node = audio.createScriptProcessor(2048, 0, 1);
      node.onaudioprocess = function (e) { var out = e.outputBuffer.getChannelData(0); if (!seen || over) return out.fill(0); var s = new Int16Array(g.memory.buffer, g.web_sound(out.length, audio.sampleRate), out.length); for (var i = 0; i < out.length; i++) out[i] = s[i] / 32768; };
      node.connect(audio.destination);
    }
    function at(e) { var r = c.getBoundingClientRect(); return [Math.floor((e.clientX - r.left) * w / r.width), Math.floor((e.clientY - r.top) * h / r.height)]; }
    var finger = null, end, watch;
    WebAssembly.instantiate(b).then(function (m) {
      if (over) return;
      g = m.instance.exports; g.hh_boot(7); g.hh_bot(1); size(); watch = new ResizeObserver(size); watch.observe(c);
      for (var i = 0; i < 1500; i++) { g.hh_keys(0); g.hh_tick(); }          // skip ahead to where the street is busy
      c.onkeydown = function (e) { var k = KEY[e.code]; if (!k || e.metaKey || e.ctrlKey || e.altKey) return; take(); held |= k; tapped |= k; e.preventDefault(); };
      c.onkeyup = function (e) { held &= ~(KEY[e.code] || 0); }; c.onblur = function () { held = 0; };
      c.onpointerdown = function (e) { take(); if (finger !== null) return; finger = e.pointerId; c.setPointerCapture(finger); var p = at(e); g.hh_touch(p[0], p[1], 1); };
      c.onpointermove = function (e) { if (e.pointerId === finger) { var p = at(e); g.hh_touch(p[0], p[1], 1); } };
      c.onpointerup = c.onpointercancel = function (e) { if (e.pointerId === finger) { finger = null; var p = at(e); g.hh_touch(p[0], p[1], 0); } };
      end = loop(function (t) {
        owed = Math.min(owed + (t - last) * .06, 5); last = t; var ran = false;
        while (owed >= 1) { g.hh_keys(held | tapped); g.hh_tick(); tapped = 0; owed--; ran = true; }
        if (!ran) return;
        var p = g.hh_frame();
        if (!image || image.data.buffer !== g.memory.buffer || image.data.byteOffset !== p) image = new ImageData(new Uint8ClampedArray(g.memory.buffer, p, w * h * 4), w, h);
        x.putImageData(image, 0, 0);
      });
    });
    return function () { over = true; if (end) end(); if (watch) watch.disconnect(); if (audio) audio.close(); };
  };

  // ---- picking a kind
  function row(cls, label, n, most) {
    var r = el('div', cls); r.style.setProperty('--w', Math.max(.5, 100 * n / most).toFixed(1)); r.append(el('b', '', label), el('i'), el('span', '', size(n))); return r;
  }
  function open(d) {
    var mine = ++turn;
    if (stop) stop(); stop = null;
    Array.prototype.forEach.call(tabs.children, function (t) { var on = t.dataset.id === d.id; t.setAttribute('aria-selected', String(on)); t.tabIndex = on ? 0 : -1; });
    stage.setAttribute('aria-labelledby', 'kind-' + d.id);
    var less = 100 * (1 - d.pith / d.raw);
    pct.textContent = (less > 99 || less < 10 ? less.toFixed(1) : Math.round(less)) + '%'; what.textContent = d.what;
    bars.replaceChildren(row('', 'as it was', d.raw, d.raw), row('', 'gzip', d.gzip, d.raw), row('', 'xz', d.xz, d.raw), row('us', 'pith', d.pith, d.raw));
    stage.replaceChildren(el('p', 'sorry', 'Unpacking')); stage.dataset.kind = d.show; how.textContent = 'Fetching ' + size(d.pith) + '.'; save.hidden = true;
    unpack(d).then(function (r) {
      if (mine !== turn) return;
      stage.replaceChildren(); stop = show[d.show](r.bytes, d) || null;
      how.textContent = 'Fetched ' + size(d.pith) + ' and unpacked it here in ' + (r.seconds < .1 ? 'under 0.1' : r.seconds.toFixed(1)) + ' seconds.';
      if (link) URL.revokeObjectURL(link);
      link = URL.createObjectURL(new Blob([r.bytes])); save.href = link; save.download = d.file; save.hidden = false; box.dataset.ready = d.id;
    }).catch(function () { if (mine === turn) { stage.replaceChildren(el('p', 'sorry', 'That one did not load here. The sizes beside it are real.')); how.textContent = ''; } });
  }
  list.forEach(function (d) {
    var b = el('button', '', d.name); b.type = 'button'; b.id = 'kind-' + d.id; b.dataset.id = d.id; b.setAttribute('role', 'tab'); b.setAttribute('aria-controls', 'stage'); b.onclick = function () { open(d); };
    tabs.append(b);
  });
  tabs.addEventListener('keydown', function (e) {
    var step = { ArrowRight: 1, ArrowLeft: -1 }[e.key]; if (!step) return;
    e.preventDefault(); var all = Array.prototype.slice.call(tabs.children), next = all[(all.indexOf(document.activeElement) + step + all.length) % all.length]; next.focus(); next.click();
  });
  if ('IntersectionObserver' in window) new IntersectionObserver(function (es) { seen = es[0].isIntersecting; }).observe(box);
  var want = list.filter(function (d) { return '#' + d.id === location.hash; })[0];
  open(want || list[0]);
})();
