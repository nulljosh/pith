// The demo at the top: one real file of each kind. The site sends the .pith file, try-worker.js unpacks it here with the
// real compressor, and what comes out is shown for what it is: a model turns, a song plays, a game can be played.
// demos/list.js has the files and their sizes, all measured by tools/gen-demos.py. talk.js runs it like a talk.
(function () {
  var box = document.getElementById('demo'), list = window.PITH_DEMOS;
  if (!box || !list) return;
  var stage = document.getElementById('stage'), tabs = document.getElementById('kinds'), bars = document.getElementById('sizes');
  var pct = document.getElementById('pct'), was = document.getElementById('was'), after_ = document.getElementById('now'), what = document.getElementById('what'), how = document.getElementById('how'), save = document.getElementById('keep');
  var still = matchMedia('(prefers-reduced-motion: reduce)').matches, INK = '#ff7a00';
  var worker, waiting = {}, turn = 0, now = 0, stop = null, seen = true, link = '', kept = {}, shownP = '';

  function size(n) { return n < 1e6 ? Math.round(n / 1e3) + ' KB' : (n / 1e6).toFixed(2) + ' MB'; }
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text) e.textContent = text; return e; }

  // ---- getting a file: fetch it packed, unpack it off the main thread, keep it for next time
  function unpack(d) {
    if (kept[d.file]) return kept[d.file];
    kept[d.file] = fetch('demos/' + d.file + '.pith?v=' + d.pith).then(function (r) { if (!r.ok) throw Error(r.status); return r.arrayBuffer(); }).then(function (packed) {
      if (!worker) {
        worker = new Worker('try-worker.js?v=3');
        worker.onmessage = function (e) { var w = waiting[e.data.id]; delete waiting[e.data.id]; if (w) e.data.failed ? w[1](Error('unpack')) : w[0](e.data); };
        worker.onerror = function () { for (var k in waiting) waiting[k][1](Error('worker')); waiting = {}; worker = null; };
      }
      return new Promise(function (ok, no) { waiting[d.file] = [ok, no]; worker.postMessage({ unpack: packed, id: d.file }, [packed]); });
    });
    kept[d.file].catch(function () { delete kept[d.file]; });
    return kept[d.file];
  }

  // Runs f before each picture while the demo is on screen. Returns the way to stop it.
  // Sixty times a second at most: a screen that asks for 120 would only do the same work twice.
  function loop(f) {
    var on = true, last = -99;
    (function step(t) { if (!on) return; requestAnimationFrame(step); t = t || 0; if (seen && t - last > 12) { last = t; f(t); } })();
    return function () { on = false; };
  }
  // How big each canvas is, kept up to date for us: asking every frame made the page lay itself out every frame.
  var sizes = 'ResizeObserver' in window ? new ResizeObserver(function (es) { es.forEach(function (e) { e.target.box = e.contentRect; }); }) : null;
  function canvas(cls, label) {
    var c = el('canvas', cls); c.setAttribute('role', 'img'); c.setAttribute('aria-label', label); stage.append(c); if (sizes) sizes.observe(c); return c;
  }
  function fit(c) {
    var r = c.box || c.getBoundingClientRect(), k = Math.min(devicePixelRatio || 1, 2), w = Math.max(1, Math.round(r.width * k)), h = Math.max(1, Math.round(r.height * k));
    if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
    return k;
  }
  function playButton(label) { var b = el('button', 'play'); b.type = 'button'; b.setAttribute('aria-label', label); b.setAttribute('aria-pressed', 'false'); stage.append(b); return b; }

  // ---- what each kind looks like
  var show = {};
  show.text = function (b) {
    var p = el('pre', 'page', new TextDecoder().decode(b.subarray(0, 6000)).replace(/^\s+/, '').replace(/^ {6,}/gm, '').replace(/([^\n])\n(?=\S)/g, '$1 ')); p.tabIndex = 0; p.setAttribute('aria-label', 'The start of the book'); stage.append(p);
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
    var dark = matchMedia('(prefers-color-scheme: dark)'), rest = '', drawn = '';
    function inks() { rest = getComputedStyle(stage).getPropertyValue('--sub'); drawn = ''; }
    inks(); dark.addEventListener('change', inks);
    var end = loop(function () {
      var k = fit(c), w = c.width, h = c.height, bar = 3 * k, gap = 2 * k, n = Math.floor(w / (bar + gap)), per = Math.floor(s.length / n), done = a.duration ? a.currentTime / a.duration : 0;
      // The wave only changes when the song moves on a bar, or the stage changes size.
      var key = w + ' ' + h + ' ' + Math.floor(done * n); if (key === drawn) return; drawn = key;
      x.clearRect(0, 0, w, h);
      for (var i = 0; i < n; i++) {
        for (var j = 0, sum = 0, m = 0; j < per; j += 8, m++) { var q = s[i * per + j]; sum += q * q; }
        var tall = Math.max(bar, Math.min(1, Math.sqrt(sum / m) / 9000) * h * .8);
        x.fillStyle = i / n < done ? INK : rest; x.fillRect(i * (bar + gap), (h - tall) / 2, bar, tall);
      }
    });
    return function () { end(); dark.removeEventListener('change', inks); a.pause(); a.removeAttribute('src'); URL.revokeObjectURL(u); };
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
  // Something you can throw. It turns about any axis, keeps the speed you let go with, slows down, and
  // rocks upright again like a toy with a weight in its base. It also hangs on a spring, so it can be tugged.
  // The view is x to the right, y away from you, z up. m is the turn so far, one column after another.
  function spinner(c, look, own) {
    var ca = Math.cos(look[0]), sa = Math.sin(look[0]), ce = Math.cos(look[1]), se = Math.sin(look[1]);
    var up = [0, -se, ce], m = new Float32Array([ca, sa * ce, sa * se, -sa, ca * ce, ca * se, 0, -se, ce]);
    var w = null, at = [0, 0], v = [0, 0], held = null, TOP = .022, me = { m: m, at: at, rush: 1 };   // w is in turns of a radian per millisecond
    function idle() { return still ? 0 : window.PITH_TURN || .0004; }   // the README film sets PITH_TURN so one turn is one squeeze
    function speed() { return Math.hypot(w[0], w[1], w[2]); }
    function turn(x, y, z) {
      var q = Math.hypot(x, y, z), k, i; if (q < 1e-7) return; x /= q; y /= q; z /= q; var C = Math.cos(q), S = Math.sin(q);
      for (i = 0; i < 9; i += 3) {
        var a = m[i], b = m[i + 1], d = m[i + 2]; k = (x * a + y * b + z * d) * (1 - C);
        m[i] = a * C + (y * d - z * b) * S + x * k; m[i + 1] = b * C + (z * a - x * d) * S + y * k; m[i + 2] = d * C + (x * b - y * a) * S + z * k;
        var L = Math.hypot(m[i], m[i + 1], m[i + 2]); m[i] /= L; m[i + 1] /= L; m[i + 2] /= L;
      }
    }
    // Pull the near side of a ball at x, z by dx, dz. Pulling near the rim rolls it.
    function pull(x, z, dx, dz) { var y = -Math.max(.4, Math.sqrt(Math.max(0, 1 - x * x - z * z))); return [y * dz, z * dx - x * dz, -y * dx]; }
    function cap() { var q = speed(); if (q > TOP) for (var i = 0; i < 3; i++) w[i] *= TOP / q; }
    c.tabIndex = 0;
    c.addEventListener('pointerdown', function (e) {
      if (held) return; var b = c.getBoundingClientRect();
      held = { id: e.pointerId, x: e.clientX, y: e.clientY, x0: e.clientX, y0: e.clientY, t: e.timeStamp, b: b, r: Math.min(b.width, b.height) * .4 };
      w = [0, 0, 0]; c.setPointerCapture(e.pointerId); if (me.grab) me.grab();
    });
    c.addEventListener('pointermove', function (e) {
      if (!held || e.pointerId !== held.id) return;
      var h = held, ms = Math.max(1, e.timeStamp - h.t), lim = function (n) { return Math.max(-1, Math.min(1, n)); };
      var q = pull(lim((h.x - h.b.left - h.b.width / 2) / h.r), lim((h.b.top + h.b.height / 2 - h.y) / h.r), (e.clientX - h.x) / h.r, (h.y - e.clientY) / h.r), mix = Math.min(1, ms / 40);
      turn(q[0], q[1], q[2]); for (var i = 0; i < 3; i++) w[i] += (q[i] / ms - w[i]) * mix;
      h.x = e.clientX; h.y = e.clientY; h.t = e.timeStamp;
    });
    function drop(e) {
      if (!held || e.pointerId !== held.id) return; var h = held; held = null;
      if (still || e.type !== 'pointerup' || e.timeStamp - h.t > 90) { w = [0, 0, 0]; return; }   // it was held still before letting go
      cap(); if (speed() > .009 && me.fling) me.fling(e.clientX, e.clientY);
    }
    c.addEventListener('pointerup', drop); c.addEventListener('pointercancel', drop);
    c.addEventListener('keydown', function (e) {
      var k = { ArrowLeft: [0, 0, -1], ArrowRight: [0, 0, 1], ArrowUp: [-1, 0, 0], ArrowDown: [1, 0, 0] }[e.key]; if (!k || !w) return; e.preventDefault(); if (me.grab) me.grab();
      if (still) turn(k[0] * .2, 0, k[2] * .2); else { for (var i = 0; i < 3; i++) w[i] += k[i] * .006; cap(); }
    });
    me.busy = function () { return !!held || !!w && speed() > .0025; };
    me.step = function (ms) {
      if (!w) w = [0, 1, 2].map(function (i) { return (own ? m[i] * own[0] + m[3 + i] * own[1] + m[6 + i] * own[2] : up[i]) * idle(); });
      for (; ms > 0; ms -= 8) {
        var dt = Math.min(ms, 8), i;
        var to = held ? [(held.x - held.x0) / held.b.width * .5, (held.y0 - held.y) / held.b.height * .5] : [0, 0];
        for (i = 0; i < 2; i++) { if (still) { at[i] = v[i] = 0; continue; } v[i] += ((to[i] - at[i]) * 1.3e-4 - v[i] * .0055) * dt; at[i] += v[i] * dt; }
        if (held || still) continue;
        var x = m[6], y = m[7], z = m[8], calm = own ? 0 : 6e-6 * Math.max(0, 1 - speed() / .006), slow = 1 - Math.exp(-dt * .00065), T = [y * up[2] - z * up[1], z * up[0] - x * up[2], x * up[1] - y * up[0]];
        for (i = 0; i < 3; i++) w[i] += T[i] * calm * dt + ((own ? m[i] * own[0] + m[3 + i] * own[1] + m[6 + i] * own[2] : up[i]) * idle() - w[i]) * slow;
        turn(w[0] * dt * me.rush, w[1] * dt * me.rush, w[2] * dt * me.rush);
      }
      me.fast = speed();
    };
    return me;
  }
  // What comes off a model when it is squeezed or thrown: sauce, chips of rock, sparks, glints of light, soap bubbles,
  // water or scraps of paper. The pale ones have a second set of inks for a light page, where they would not show.
  var STUFF = {
    sauce: { inks: ['#f97c0c', '#ef6a06', '#ff9518'], fall: 900, drag: .2, life: 9, fast: 300, big: 5.5, shed: 9000 },
    rock: { inks: ['#8f877d', '#6f6961', '#a9a198', '#57524c'], fall: 760, drag: .3, life: 9, fast: 260, big: 5, shed: 4000 },
    spark: { inks: ['#ffd98a', '#ffb347', '#ff8a1f'], day: ['#f59a1b', '#e56a00', '#ffab2e'], fall: 420, drag: 2.2, life: .55, fast: 620, big: 1.2, shed: 5000 },
    star: { inks: ['#ffc75a', '#9fa8ba', '#ffb347'], day: ['#f0a020', '#7d869b', '#ff8a1f'], fall: 0, drag: 2.4, life: 1.5, fast: 330, big: 6, shed: 2600 },
    bubble: { inks: ['#8fd3ff', '#b9e6ff', '#ffd1a1'], day: ['#3f9fe0', '#6cb8ec', '#ef9a4e'], fall: -170, drag: 2.6, life: 2.4, fast: 420, big: 11, shed: 2600 },
    drop: { inks: ['#3d9df2', '#6bb8ff', '#2b7fd0'], fall: 900, drag: .2, life: 9, fast: 320, big: 4, shed: 5000 },
    scrap: { inks: ['#f6f7fa', '#dfe3ea', '#ff9a3d', '#cfd5df'], day: ['#ffffff', '#e4e8ef', '#ff8a1f', '#c9d0dc'], fall: 260, drag: 1.9, life: 4, fast: 520, big: 5, shed: 3000 }
  };
  function shedder(name) {
    var c = el('canvas'), x = c.getContext('2d'), bits = [], owed = 0, hot = false, clear = true, K = STUFF[name], R = Math.random, day = !matchMedia('(prefers-color-scheme: dark)').matches, inks = day && K.day || K.inks;
    c.setAttribute('aria-hidden', 'true'); c.style.cssText = 'position:absolute;inset:0;width:100%;height:100%;pointer-events:none'; stage.append(c); if (sizes) sizes.observe(c);
    function add(a, k, swirl) {
      var v = K.fast * (.35 + R()) * k, w = c.clientWidth, h = c.clientHeight - 48, co = Math.cos(a), si = Math.sin(a);
      bits.push({ x: w / 2 + co * h * (.12 + R() * .5), y: h / 2 + si * h * (.08 + R() * .16), vx: (co - si * swirl) * v, vy: (si + co * swirl) * v - (K.fall ? 90 : 0), r: 1.5 + K.big * (.2 + R() * .8), ink: inks[R() * inks.length | 0], a: R() * 6.3, t: (R() - .5) * 14, lean: R() - .5, fleck: R() < .25, age: 0, life: K.life * (.6 + R() * .6) });
    }
    var draw = {
      // A glob: three round lumps run together, strung out along the way it flies, with a wet shine.
      sauce: function (p) {
        var v = Math.hypot(p.vx, p.vy) || 1, ux = p.vx / v, uy = p.vy / v, gap = p.r * .75 + v * .006;
        x.fillStyle = p.ink; x.beginPath();
        [[0, 0, 1], [1, p.lean, .72], [1.9, -p.lean, .42]].forEach(function (q) {
          var cx = p.x - ux * gap * q[0] - uy * p.r * q[1], cy = p.y - uy * gap * q[0] + ux * p.r * q[1];
          x.moveTo(cx + p.r * q[2], cy); x.arc(cx, cy, p.r * q[2], 0, 6.3);
        });
        x.fill();
        x.strokeStyle = 'rgba(255,230,160,.8)'; x.lineWidth = p.r * .22; x.lineCap = 'round'; x.beginPath(); x.arc(p.x, p.y, p.r * .6, 3.5, 4.6); x.stroke();
        if (p.fleck && p.r > 4) { x.fillStyle = '#a82408'; x.fillRect(p.x + p.lean * p.r, p.y + p.r * .2, 2.5, 1.5); }   // chili
      },
      // A chip with one lit face, or a puff of dust.
      rock: function (p) {
        if (p.fleck) { var wide = p.r * 2 + p.age * 60, soft = x.createRadialGradient(p.x, p.y, 0, p.x, p.y, wide); soft.addColorStop(0, p.ink); soft.addColorStop(1, p.ink + '00'); x.globalAlpha = .5 * Math.max(0, 1 - p.age / .9); x.fillStyle = soft; x.fillRect(p.x - wide, p.y - wide, wide * 2, wide * 2); x.globalAlpha = 1; if (p.age > .9) p.age = 99; return; }
        x.save(); x.translate(p.x, p.y); x.rotate(p.a); x.scale(p.r, p.r * (.7 + p.lean * .4));
        x.fillStyle = p.ink; x.beginPath(); x.moveTo(-1, -.2); x.lineTo(-.3, -1); x.lineTo(.8, -.7); x.lineTo(1, .3); x.lineTo(.1, 1); x.fill();
        x.fillStyle = 'rgba(255,255,255,.22)'; x.beginPath(); x.moveTo(-1, -.2); x.lineTo(-.3, -1); x.lineTo(.8, -.7); x.lineTo(0, 0); x.fill(); x.restore();
      },
      spark: function (p) {
        x.globalAlpha = Math.max(0, 1 - p.age / p.life); x.strokeStyle = p.ink; x.lineWidth = p.r; x.lineCap = 'round';
        x.beginPath(); x.moveTo(p.x, p.y); x.lineTo(p.x - p.vx * .035, p.y - p.vy * .035); x.stroke(); x.globalAlpha = 1;
      },
      star: function (p) {
        var k = p.r * Math.sin(Math.min(1, p.age / p.life) * 3.14) * (.75 + .25 * Math.sin(p.age * 18 + p.a)), i;
        x.fillStyle = p.ink; x.beginPath();
        for (i = 0; i < 8; i++) { var q = i * .7854, r = i % 2 ? k * .22 : k * 1.5; x.lineTo(p.x + Math.cos(q) * r, p.y + Math.sin(q) * r); }
        x.fill();
      },
      // A film of soap: a thin rim, a bright patch, and it pops.
      bubble: function (p) {
        var near = p.life - p.age, r = p.r * (near < .08 ? 1.35 : 1), wob = 1 + .06 * Math.sin(p.age * 9 + p.a);
        x.globalAlpha = near < .08 ? near / .08 : 1; x.strokeStyle = p.ink; x.lineWidth = 1.4; x.fillStyle = p.ink + '26';
        x.beginPath(); x.ellipse(p.x + Math.sin(p.age * 3 + p.t) * 6, p.y, r * wob, r / wob, 0, 0, 6.3); x.fill(); x.stroke();
        if (r > 4) { x.strokeStyle = 'rgba(255,255,255,.85)'; x.lineWidth = r * .16; x.lineCap = 'round'; x.beginPath(); x.arc(p.x + Math.sin(p.age * 3 + p.t) * 6, p.y, r * .64, 3.6, 4.5); x.stroke(); }
        x.globalAlpha = 1;
      },
      drop: function (p) {
        x.save(); x.translate(p.x, p.y); x.rotate(Math.atan2(p.vy, p.vx)); x.fillStyle = p.ink;
        x.beginPath(); x.arc(0, 0, p.r, -1.57, 1.57); x.quadraticCurveTo(-p.r * 1.2, p.r * .8, -p.r * 3, 0); x.quadraticCurveTo(-p.r * 1.2, -p.r * .8, 0, -p.r); x.fill();
        x.fillStyle = 'rgba(255,255,255,.7)'; x.beginPath(); x.arc(p.r * .2, -p.r * .35, p.r * .25, 0, 6.3); x.fill(); x.restore();
      },
      // A bit of paper, turning over as it comes down.
      scrap: function (p) {
        var turn = Math.cos(p.age * 7 + p.lean * 9);
        x.save(); x.translate(p.x + Math.sin(p.age * 4 + p.a) * 8, p.y); x.rotate(p.a * .4 + p.lean); x.scale(1, Math.abs(turn) * .9 + .1);
        x.globalAlpha = Math.min(1, (p.life - p.age) * 3); x.fillStyle = p.ink; x.fillRect(-p.r, -p.r * .7, p.r * 2, p.r * 1.4);
        if (turn < 0) { x.fillStyle = 'rgba(0,0,0,.18)'; x.fillRect(-p.r, -p.r * .7, p.r * 2, p.r * 1.4); }
        if (day) { x.strokeStyle = 'rgba(40,50,70,.35)'; x.lineWidth = .75; x.strokeRect(-p.r, -p.r * .7, p.r * 2, p.r * 1.4); }   // white paper on a white page needs an edge
        x.restore();
      }
    }[name];
    return {
      throw: function () { hot = true; for (var i = 0; i < 46; i++) add(R() * 6.3, 1, .8); },
      // Out of the sides, where the press is not.
      burst: function (n, k) { while (n--) add((R() < .5 ? 0 : 3.14) + (R() + R() - 1) * 1.1, k, 0); },
      step: function (dt, body) {
        if (body.fast < .004) hot = false;
        if (hot) for (owed += body.fast * K.shed * dt; owed >= 1; owed--) add(R() * 6.3, .8, .8);
        // Nothing in the air: wipe it once and leave it alone, or the page repaints a blank sheet sixty times a second.
        if (!bits.length && clear) return; clear = !bits.length;
        var k = fit(c); x.setTransform(k, 0, 0, k, 0, 0); x.clearRect(0, 0, c.width, c.height);
        for (var i = bits.length - 1; i >= 0; i--) {
          var p = bits[i], slow = Math.exp(-K.drag * dt); p.age += dt; p.vx *= slow; p.vy = p.vy * slow + K.fall * dt * (name === 'rock' && p.fleck ? .1 : 1); p.x += p.vx * dt; p.y += p.vy * dt; p.a += p.t * dt;
          if (p.y > c.clientHeight + 20 || p.age > p.life) { bits.splice(i, 1); continue; }
          // Each one swells out of the surface.
          var full = p.r; p.r *= Math.min(1, .15 + p.age / .1); draw(p); p.r = full;
        }
      }
    };
  }
  // The squeeze, in seconds: pressed flat from 2.3, gives way at 2.9, waits, gathers itself, springs back at 6.6.
  // It starts in the middle and runs outwards, as Pith does, so the shader works it out for every corner by how far
  // from the middle it is. held() is the same sum for one place, for the number, the spin and the splash.
  var GIVE = 2.9, BACK = 6.6, ROUND = 8.2;
  var SQUEEZE = 'float held(float s){float c=max(s-2.9,0.),e=max(s-6.6,0.);return exp(-8.*e)*(cos(17.*e)+.47*sin(17.*e))-exp(-12.*c)*(cos(20.*c)+.6*sin(20.*c));}' +
    'vec3 squeeze(vec3 q,float s,float m){' +
    's-=length(q)*.12;float c=max(s-2.9,0.),e=max(s-6.6,0.),p=smoothstep(2.3,2.85,s)*exp(-9.*c),g=smoothstep(6.25,6.6,s)*exp(-14.*e);' +
    'float k=(1.+(m-1.)*held(s))*(1.-.16*g),t=exp(-8.*c)*sin(18.*c)+exp(-6.*e)*sin(15.*e);' +
    'float x=(1.+.24*p*(1.-.7*q.z*q.z)+.1*g-.1*t)*k,z=(1.-.36*p-.12*g+.17*t)*k;' +
    'return vec3(q.x*x+.012*p*sin(s*75.),q.y*x,q.z*z);}';
  function held(s) { var c = Math.max(s - GIVE, 0), e = Math.max(s - BACK, 0); return Math.exp(-8 * e) * (Math.cos(17 * e) + .47 * Math.sin(17 * e)) - Math.exp(-12 * c) * (Math.cos(20 * c) + .6 * Math.sin(20 * c)); }
  // An STL is 80 bytes of header, a count, then 50 bytes a triangle. WebGL draws it, lit from the front.
  show.model = function (b, d) {
    var v = new DataView(b.buffer, b.byteOffset, b.byteLength), n = v.getUint32(80, true), pos = new Float32Array(n * 9), nor = new Float32Array(n * 9), ink = new Float32Array(n * 9), lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9], i, j, k;
    for (i = 0; i < n; i++) for (j = 0; j < 3; j++) for (k = 0; k < 3; k++) {
      var q = v.getFloat32(84 + i * 50 + 12 + j * 12 + k * 4, true); pos[i * 9 + j * 3 + k] = q;
      lo[k] = Math.min(lo[k], q); hi[k] = Math.max(hi[k], q);
    }
    // The spare two bytes can hold a colour, five bits each. A file without one gets ours.
    var plain = d.ink || [1, .52, .1];
    for (i = 0; i < n; i++) { var word = v.getUint16(84 + i * 50 + 48, true), own = word >> 15; var grain = d.rock ? .78 + (i * 2654435761 % 997) / 997 * .36 : 1; for (j = 0; j < 9; j++) ink[i * 9 + j] = own ? (word >> 10 - 5 * (j % 3) & 31) / 31 : plain[j % 3] * grain; }
    // Many files leave the normals blank, so work each one out from its corners.
    for (i = 0; i < n * 9; i += 9) {
      var ax = pos[i + 3] - pos[i], ay = pos[i + 4] - pos[i + 1], az = pos[i + 5] - pos[i + 2], bx = pos[i + 6] - pos[i], by = pos[i + 7] - pos[i + 1], bz = pos[i + 8] - pos[i + 2];
      for (j = 0; j < 9; j += 3) { nor[i + j] = ay * bz - az * by; nor[i + j + 1] = az * bx - ax * bz; nor[i + j + 2] = ax * by - ay * bx; }
    }
    // Round where it is round, sharp where it is sharp: share a corner's normals unless they point too far apart.
    var sum = new Map(), key = function (i) { return pos[i] + ',' + pos[i + 1] + ',' + pos[i + 2]; };
    for (i = 0; i < n * 9; i += 3) { var L = Math.hypot(nor[i], nor[i + 1], nor[i + 2]) || 1; nor[i] /= L; nor[i + 1] /= L; nor[i + 2] /= L; var w = key(i), a3 = sum.get(w); if (!a3) sum.set(w, a3 = [0, 0, 0]); a3[0] += nor[i]; a3[1] += nor[i + 1]; a3[2] += nor[i + 2]; }
    for (i = 0; i < n * 9; i += 3) { var u = sum.get(key(i)), M = Math.hypot(u[0], u[1], u[2]) || 1; if ((u[0] * nor[i] + u[1] * nor[i + 1] + u[2] * nor[i + 2]) / M > (d.rock ? .985 : .72)) { nor[i] = u[0] / M; nor[i + 1] = u[1] / M; nor[i + 2] = u[2] / M; } }
    sum = null;
    if (d.soft) {
      var mix = new Map();
      for (i = 0; i < n * 9; i += 3) { var at3 = key(i), q3 = mix.get(at3); if (!q3) mix.set(at3, q3 = [0, 0, 0, 0]); q3[0] += ink[i]; q3[1] += ink[i + 1]; q3[2] += ink[i + 2]; q3[3]++; }
      for (i = 0; i < n * 9; i += 3) { var q4 = mix.get(key(i)); ink[i] = q4[0] / q4[3]; ink[i + 1] = q4[1] / q4[3]; ink[i + 2] = q4[2] / q4[3]; }
    }
    var c = canvas('model', d.alt + ' Drag to spin it, or use the arrow keys.'), g = c.getContext('webgl', { antialias: true, alpha: true });
    if (!g) { stage.replaceChildren(el('p', 'sorry', 'This browser cannot draw 3D, but the file arrived and matches.')); return; }
    // It turns about the middle of its box, or about a point of its own: a spacecraft spins on its dish, not halfway down a boom.
    var mid = d.mid || [0, 1, 2].map(function (k) { return (lo[k] + hi[k]) / 2; }), far = Math.hypot(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]) / 2;
    if (d.mid) for (far = 0, i = 0; i < n * 9; i += 3) far = Math.max(far, Math.hypot(pos[i] - mid[0], pos[i + 1] - mid[1], pos[i + 2] - mid[2]));
    function shader(kind, src) { var s = g.createShader(kind); g.shaderSource(s, src); g.compileShader(s); g.attachShader(prog, s); }
    var prog = g.createProgram();
    shader(g.VERTEX_SHADER, 'attribute vec3 p,n,k;uniform vec3 mid;uniform mat3 r;uniform vec2 s,o,z;varying vec3 l,c;' + SQUEEZE + 'void main(){vec3 q=squeeze(r*((p-mid)*s.y),z.x,z.y);l=r*n;c=k;gl_Position=vec4(q.x*s.x+o.x,q.z+o.y,q.y*.5,1.);}');
    shader(g.FRAGMENT_SHADER, 'precision mediump float;varying vec3 l,c;uniform vec4 ghost;uniform float gloss;void main(){if(ghost.a>.5){gl_FragColor=ghost;return;}vec3 n=normalize(l);float a=max(dot(n,normalize(vec3(-.5,-.7,.6))),0.),b=max(dot(n,normalize(vec3(.8,-.3,-.2))),0.),h=pow(max(dot(n,normalize(vec3(-.25,-.92,.32))),0.),36.);gl_FragColor=vec4(mix(c*c*vec3(.42,.36,.36)+c*.06,c*1.06,a)+b*c*.16+h*gloss*vec3(1.,.95,.86),1.);}');
    g.linkProgram(prog); g.useProgram(prog); g.enable(g.DEPTH_TEST);
    [['p', pos], ['n', nor], ['k', ink]].forEach(function (a) { var at = g.getAttribLocation(prog, a[0]); g.bindBuffer(g.ARRAY_BUFFER, g.createBuffer()); g.bufferData(g.ARRAY_BUFFER, a[1], g.STATIC_DRAW); g.enableVertexAttribArray(at); g.vertexAttribPointer(at, 3, g.FLOAT, false, 0, 0); });
    g.uniform3f(g.getUniformLocation(prog, 'mid'), mid[0], mid[1], mid[2]);
    var R = g.getUniformLocation(prog, 'r'), S = g.getUniformLocation(prog, 's'), O = g.getUniformLocation(prog, 'o'), last = 0, body = spinner(c, d.look || [.6, .35], d.spin), stuff = d.stuff && !still ? shedder(d.stuff) : null;
    body.grab = function () { var s = clock % 8200; if (s > 2900 && s < 6600) clock += 6600 - s; else if (s <= 2900) clock -= s; };   // a hand on it lets it spring back to full size
    body.fling = function (x, y) { if (stuff) stuff.throw(); else if (window.pithSplash) window.pithSplash(x, y, 36); };
    // Full size, then as small as the packed file, drawn to scale by area, then back.
    var Z = g.getUniformLocation(prog, 'z'), G = g.getUniformLocation(prog, 'ghost'), small = Math.sqrt(d.pith / d.raw), clock = 0, before = 0, tag = el('p', 'size'), under = [], grey = [];
    g.uniform1f(g.getUniformLocation(prog, 'gloss'), d.gloss || 0);
    tag.setAttribute('aria-hidden', 'true'); stage.append(tag);
    function shade() { var css = getComputedStyle(stage), rgb = function (name) { var h = css.getPropertyValue(name).trim(); return [1, 3, 5].map(function (i) { return parseInt(h.slice(i, i + 2), 16) / 255; }); }; under = rgb('--card'); grey = rgb('--border'); }
    shade();
    function splash(n, k) {
      if (stuff) return stuff.burst(n, k); if (!window.pithSplash) return;
      var r = c.getBoundingClientRect(); for (var i = 0; i < n; i += 3) window.pithSplash(r.left + r.width / 2 + (Math.random() - .5) * r.height * .9, r.top + r.height / 2 + (Math.random() - .5) * r.height * .3, 3);
    }
    function ease(a, b, x) { x = Math.max(0, Math.min(1, (x - a) / (b - a))); return x * x * (3 - 2 * x); }
    function squeeze() {
      var s = clock % 8200 / 1000, down = Math.max(0, Math.min(1, held(s - .06))), said = ease(GIVE, 3.2, s) * (1 - ease(BACK, 6.85, s));
      if (before < GIVE && s >= GIVE) splash(90, 1.25); else if (before < BACK && s >= BACK) splash(20, .8);
      before = s; body.rush = window.PITH_TURN ? 1 : 1 + 2.6 * down;
      var words = size(Math.round(d.raw + (d.pith - d.raw) * said)); if (tag.textContent !== words) tag.textContent = words; tag.classList.toggle('done', said > .97);
      return [s, down];
    }
    var end = loop(function (t) {
      var ms = Math.min(t - last, 50); last = t; body.step(ms); if (stuff) stuff.step(ms / 1000, body);
      if (!body.busy() && !still) clock += ms;
      fit(c); g.viewport(0, 0, c.width, c.height); g.clearColor(0, 0, 0, 0); g.clear(g.COLOR_BUFFER_BIT | g.DEPTH_BUFFER_BIT);
      g.uniformMatrix3fv(R, false, body.m); g.uniform2f(O, body.at[0], body.at[1]); g.uniform2f(S, c.height / c.width, Math.min(1, c.width / c.height) * (d.zoom || 1.12) / far);
      var z = squeeze();
      // Its old outline stays behind, so you can see how much is gone.
      if (z[1] > .02) { g.uniform4f(G, under[0] + (grey[0] - under[0]) * z[1], under[1] + (grey[1] - under[1]) * z[1], under[2] + (grey[2] - under[2]) * z[1], 1); g.uniform2f(Z, 0, small); g.drawArrays(g.TRIANGLES, 0, n * 3); g.clear(g.DEPTH_BUFFER_BIT); }
      g.uniform4f(G, 0, 0, 0, 0); g.uniform2f(Z, z[0], small); g.drawArrays(g.TRIANGLES, 0, n * 3);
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
      if (mine) return; mine = true; tip.textContent = matchMedia('(pointer: coarse)').matches ? 'Drag to move. Tap to choose.' : 'Arrow keys to move. Enter to choose.'; g.hh_bot(0); g.hh_boot(Date.now() & 0x7fffffff); size();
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

  // ---- picking a kind, and one of a set. The junk has a drawer of its own: one button pulls it open, above the row,
  // and it stays open while one of its things is out.
  function picker(set, d, k, focus) {
    var row = el('div', 'set'), tray = el('div', 'tray'), pull = el('button', 'pull'), on = null;
    set.forEach(function (one, n) {
      var b = el('button', '', one.name); b.type = 'button'; b.setAttribute('aria-pressed', String(one === d));
      b.onclick = function () { open(k, n); if (api.onpick) api.onpick(k, n); };
      (one.drawer ? tray : row).append(b); if (one === d) on = b;
    });
    function slide(to) { tray.hidden = !to; pull.setAttribute('aria-expanded', String(to)); stage.toggleAttribute('data-drawer', to); }
    if (tray.children.length) {
      tray.id = 'drawer'; tray.setAttribute('role', 'group'); tray.setAttribute('aria-label', 'Junk drawer');
      pull.type = 'button'; pull.append('Junk', el('span', '', ' drawer')); pull.setAttribute('aria-controls', 'drawer'); pull.setAttribute('aria-pressed', String(!!d.drawer));
      pull.onclick = function () { slide(tray.hidden); if (!tray.hidden) (on && on.parentNode === tray ? on : tray.firstChild).focus({ preventScroll: true }); };
      tray.onkeydown = function (e) { if (e.key === 'Escape') { slide(false); pull.focus({ preventScroll: true }); } };
      row.append(pull); stage.append(tray); slide(!!d.drawer);
    }
    stage.append(row);
    if (focus && on) on.focus({ preventScroll: true });
    if (on) requestAnimationFrame(function () { var box = on.parentNode; box.scrollLeft = on.offsetLeft - box.clientWidth / 2 + on.offsetWidth / 2; });
  }
  function row(cls, label, n, most) {
    var r = el('div', cls); r.style.setProperty('--w', Math.max(.5, 100 * n / most).toFixed(1)); r.append(el('b', '', label), el('i'), el('span', '', size(n))); return r;
  }
  function open(k, j) {
    var tab = list[k], set = tab.set, d = set ? set[j || 0] : tab, mine = ++turn; now = k;
    if (stop) stop(); stop = null; shownP = '';
    if (sizes) Array.prototype.forEach.call(stage.querySelectorAll('canvas'), function (c) { sizes.unobserve(c); });
    Array.prototype.forEach.call(tabs.children, function (t) { var on = t.dataset.id === tab.id; t.setAttribute('aria-selected', String(on)); t.tabIndex = on ? 0 : -1; if (on) tabs.scrollTo({ left: t.offsetLeft - tabs.clientWidth / 2 + t.offsetWidth / 2, behavior: still ? 'auto' : 'smooth' }); });
    stage.setAttribute('aria-labelledby', 'kind-' + tab.id);
    var less = 100 * (1 - d.pith / d.raw);
    pct.textContent = (less > 99 || less < 10 ? less.toFixed(1) : Math.round(less)) + '% smaller'; was.textContent = size(d.raw); after_.textContent = size(d.pith); what.textContent = d.what;
    // Everyone at their strongest, the biggest file first, and that one fills the row: against the file itself
    // they were all slivers. Where pith lands is where it lands.
    var field = (d.rivals || [['gzip', d.gzip], ['xz', d.xz]]).concat([['pith', d.pith, 'us']]).sort(function (a, b) { return b[1] - a[1]; });
    bars.replaceChildren.apply(bars, field.map(function (r) { return row(r[2] || '', r[0], r[1], field[0][1]); }));
    var focus = !!document.activeElement && !!document.activeElement.closest('.set, .tray');
    stage.replaceChildren(el('p', 'sorry', 'Unpacking')); stage.dataset.kind = tab.show; how.textContent = 'Fetching ' + size(d.pith) + '.'; save.hidden = true;
    unpack(d).then(function (r) {
      if (mine !== turn) return;
      stage.replaceChildren(); stop = show[tab.show](r.bytes, d) || null;
      if (set) picker(set, d, k, focus);
      var after = set && set[(j || 0) + 1] || (list[(k + 1) % list.length].set || [list[(k + 1) % list.length]])[0]; if (!still) unpack(after).catch(function () {});
      how.textContent = 'Unpacked here in ' + (r.seconds < .1 ? 'under 0.1' : r.seconds.toFixed(1)) + ' seconds.';
      if (link) URL.revokeObjectURL(link);
      link = URL.createObjectURL(new Blob([r.bytes])); save.href = link; save.download = d.file; save.hidden = false; box.dataset.ready = d.file;
    }).catch(function () { if (mine === turn) { stage.replaceChildren(el('p', 'sorry', 'That one did not load here. The sizes beside it are real.')); how.textContent = ''; } });
  }
  list.forEach(function (d, k) {
    var b = el('button', '', d.name); b.type = 'button'; b.id = 'kind-' + d.id; b.dataset.id = d.id; b.setAttribute('role', 'tab'); b.setAttribute('aria-controls', 'stage'); b.onclick = function () { open(k); if (api.onpick) api.onpick(k); };
    tabs.append(b);
  });
  tabs.addEventListener('keydown', function (e) {
    var step = { ArrowRight: 1, ArrowLeft: -1 }[e.key]; if (!step) return;
    e.preventDefault(); var all = Array.prototype.slice.call(tabs.children), next = all[(all.indexOf(document.activeElement) + step + all.length) % all.length]; next.focus(); next.click();
  });
  if ('IntersectionObserver' in window) new IntersectionObserver(function (es) { seen = es[0].isIntersecting; }).observe(box);
  // What talk.js needs: open one, know what is on, and be told when a person picks for themselves.
  var api = window.PITH_STAGE = {
    list: list, open: open, onpick: null, kind: function () { return list[now].show; },
    busy: function () { return list[now].show === 'song' && !!stage.querySelector('.play[aria-pressed="true"]'); },
    progress: function (p) { var w = Math.round(200 * p) / 2 + '%'; if (w !== shownP && tabs.children[now]) { shownP = w; tabs.children[now].style.setProperty('--p', w); } }
  };
  if (!document.getElementById('pit')) open(0);
})();
