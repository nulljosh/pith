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
  // nowJ: which of a set is on. frozen: the talk is paused, so nothing moves by itself. onhold and sound: what the thing
  // on stage wants told when that changes, or when the card is hidden or back. wait: a file is still on its way.
  var nowJ = 0, frozen = false, onhold = null, sound = null, parked = [], woke = 0, wait = false, pick = null, lost = 0, solid = {}, heard = document.getElementById('heard');
  var SORRY = 'That one did not load here. The sizes beside it are real.';

  function size(n) { return n < 999500 ? Math.round(n / 1e3) + ' KB' : (n / 1e6).toFixed(2) + ' MB'; }   // never "1000 KB"
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text) e.textContent = text; return e; }

  // ---- getting a file: fetch it packed, unpack it off the main thread, keep it for next time.
  // A 3D model is also made ready to draw there, and that is kept with it: the second visit costs nothing.
  list.forEach(function (t) { if (t.show === 'model') (t.set || [t]).forEach(function (d) { solid[d.file] = 1; }); });
  function unpack(d) {
    if (kept[d.file]) return kept[d.file];
    kept[d.file] = fetch('demos/' + d.file + '.pith?v=' + d.pith).then(function (r) { if (!r.ok) throw Error(r.status); return r.arrayBuffer(); }).then(function (packed) {
      if (!worker) {
        worker = new Worker('try-worker.js?v=10');
        worker.onmessage = function (e) { var w = waiting[e.data.id]; delete waiting[e.data.id]; if (w) e.data.failed || solid[e.data.id] && !e.data.mesh ? w[1](Error('unpack')) : w[0](e.data); };
        worker.onerror = function () { for (var k in waiting) waiting[k][1](Error('worker')); waiting = {}; worker = null; };
      }
      return new Promise(function (ok, no) { waiting[d.file] = [ok, no]; worker.postMessage({ unpack: packed, id: d.file, mesh: solid[d.file] ? d : null }, [packed]); });
    });
    kept[d.file].catch(function () { delete kept[d.file]; });
    return kept[d.file];
  }

  // Runs f before each picture while the demo is on screen. Returns the way to stop it.
  // Sixty times a second at most: a screen that asks for 120 would only do the same work twice.
  // Off screen it asks for nothing: the step waits in parked until wake() sees the card come back.
  function loop(f) {
    var on = true, last = -99;
    function step(t) { if (!on) return; if (!seen) { parked.push(step); return; } requestAnimationFrame(step); t = t || 0; if (t - last > 12) { last = t; f(t); } }
    step();
    return function () { on = false; };
  }
  function wake() {
    woke++; if (sound) sound();
    if (seen) { var go = parked; parked = []; go.forEach(function (s) { requestAnimationFrame(s); }); }
  }
  // What is on the stage for now goes in before the chips of a set, which stay: put() adds to it, wipe() takes it away.
  function put() { for (var i = 0; i < arguments.length; i++) stage.insertBefore(arguments[i], pick ? pick.edge : null); }
  function wipe() { var edge = pick && pick.edge; while (stage.firstChild && stage.firstChild !== edge) stage.firstChild.remove(); }
  // A line in the middle of the stage keeps clear of the chips, and of the drawer when that is open.
  function room() { var p = stage.querySelector('.sorry'); if (p) p.style.height = pick ? 'calc(100% - ' + (stage.hasAttribute('data-drawer') ? 144 : 56) + 'px)' : ''; }
  // How big each canvas is, kept up to date for us: asking every frame made the page lay itself out every frame.
  var sizes = 'ResizeObserver' in window ? new ResizeObserver(function (es) { es.forEach(function (e) { e.target.box = e.contentRect; }); }) : null;
  function canvas(cls, label) {
    var c = el('canvas', cls); c.setAttribute('role', 'img'); c.setAttribute('aria-label', label); put(c); if (sizes) sizes.observe(c); return c;
  }
  function fit(c) {
    var r = c.box || c.getBoundingClientRect(), k = Math.min(devicePixelRatio || 1, 2), w = Math.max(1, Math.round(r.width * k)), h = Math.max(1, Math.round(r.height * k));
    if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
    return k;
  }
  function playButton(label) { var b = el('button', 'play'); b.type = 'button'; b.setAttribute('aria-label', label); b.setAttribute('aria-pressed', 'false'); put(b); return b; }

  // ---- what each kind looks like
  var show = {};
  show.text = function (b) {
    var p = el('pre', 'page', new TextDecoder().decode(b.subarray(0, 6000)).replace(/^\s+/, '').replace(/^ {6,}/gm, '').replace(/([^\n])\n(?=\S)/g, '$1 ')); p.tabIndex = 0; p.setAttribute('role', 'region'); p.setAttribute('aria-label', 'The start of the book'); put(p);
  };
  show.picture = function (b, d) {
    var i = el('img', 'photo'), u = URL.createObjectURL(new Blob([b], { type: /\.png$/.test(d.file) ? 'image/png' : /\.jpg$/.test(d.file) ? 'image/jpeg' : 'image/bmp' })); i.alt = d.alt; i.src = u; put(i);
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
    first = Math.max(0, first - 1);   // the row above the first numbers holds the names of the columns
    cells.forEach(function (x) { var r = x[0] - first; if (r >= 0 && r < R) (rows[r] = rows[r] || [])[x[1]] = x[2]; });
    var wrap = el('div', 'sheet'), table = el('table'), head = el('tr'); wrap.tabIndex = 0; wrap.setAttribute('role', 'region'); wrap.setAttribute('aria-label', 'The top of the spreadsheet');
    head.append(el('th')); for (k = 0; k < C; k++) head.append(el('th', '', String.fromCharCode(65 + k))); table.append(head);
    for (var y = 0; y < R; y++) { var tr = el('tr'); tr.append(el('th', '', String(first + y + 1))); for (k = 0; k < C; k++) tr.append(el('td', '', rows[y] && rows[y][k])); table.append(tr); }
    wrap.append(table); put(wrap);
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
    var paused = still, p = playButton('Play the cartoon'), start = 0, at = 0;
    function mark() { p.setAttribute('aria-pressed', String(!paused)); }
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
    function idle() { return still || frozen ? 0 : window.PITH_TURN || .0004; }   // the README film sets PITH_TURN so one turn is one squeeze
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
        // While the talk is paused it has no spin of its own to go back to: a throw still coasts, then it stops where it is.
        var x = m[6], y = m[7], z = m[8], calm = own || frozen ? 0 : 6e-6 * Math.max(0, 1 - speed() / .006), slow = 1 - Math.exp(-dt * (frozen && speed() < .0025 ? .006 : .00065)), T = [y * up[2] - z * up[1], z * up[0] - x * up[2], x * up[1] - y * up[0]];
        for (i = 0; i < 3; i++) w[i] += T[i] * calm * dt + ((own ? m[i] * own[0] + m[3 + i] * own[1] + m[6 + i] * own[2] : up[i]) * idle() - w[i]) * slow;
        if (frozen && speed() < 2e-5) w[0] = w[1] = w[2] = 0;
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
  function shedder(name, model) {
    var c = el('canvas'), x = c.getContext('2d'), bits = [], owed = 0, hot = false, clear = true, K = STUFF[name], R = Math.random, day, inks, w = 0, h = 0;
    c.setAttribute('aria-hidden', 'true'); c.style.cssText = 'position:absolute;inset:0;width:100%;height:100%;pointer-events:none'; put(c); if (sizes) sizes.observe(c);
    function look() { day = !matchMedia('(prefers-color-scheme: dark)').matches; inks = day && K.day || K.inks; bits.forEach(function (p) { p.ink = inks[p.n]; }); }
    look();
    // They leave from the middle of the model, whose own canvas is shorter than the stage, and shorter still with the
    // drawer open. Asked once for each throw, burst or step, not once a piece.
    function aim() { var r = model.box || model.getBoundingClientRect(); w = r.width; h = r.height; }
    function add(a, k, swirl) {
      var v = K.fast * (.35 + R()) * k, co = Math.cos(a), si = Math.sin(a), n = R() * inks.length | 0;
      bits.push({ x: w / 2 + co * h * (.12 + R() * .5), y: h / 2 + si * h * (.08 + R() * .16), vx: (co - si * swirl) * v, vy: (si + co * swirl) * v - (K.fall ? 90 : 0), r: 1.5 + K.big * (.2 + R() * .8), n: n, ink: inks[n], a: R() * 6.3, t: (R() - .5) * 14, lean: R() - .5, fleck: R() < .25, age: 0, life: K.life * (.6 + R() * .6) });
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
      look: look,
      throw: function () { hot = true; aim(); for (var i = 0; i < 46; i++) add(R() * 6.3, 1, .8); },
      // Out of the sides, where the press is not.
      burst: function (n, k) { aim(); while (n--) add((R() < .5 ? 0 : 3.14) + (R() + R() - 1) * 1.1, k, 0); },
      step: function (dt, body) {
        if (body.fast < .004) hot = false;
        if (hot) for (aim(), owed += body.fast * K.shed * dt; owed >= 1; owed--) add(R() * 6.3, .8, .8);
        // Nothing in the air: wipe it once and leave it alone, or the page repaints a blank sheet sixty times a second.
        if (!bits.length && clear) return; clear = !bits.length;
        var k = fit(c), floor = (c.box || c.getBoundingClientRect()).height + 20; x.setTransform(k, 0, 0, k, 0, 0); x.clearRect(0, 0, c.width, c.height);
        for (var i = bits.length - 1; i >= 0; i--) {
          var p = bits[i], slow = Math.exp(-K.drag * dt); p.age += dt; p.vx *= slow; p.vy = p.vy * slow + K.fall * dt * (name === 'rock' && p.fleck ? .1 : 1); p.x += p.vx * dt; p.y += p.vy * dt; p.a += p.t * dt;
          if (p.y > floor || p.age > p.life) { bits.splice(i, 1); continue; }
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
  // A 3D model, lit from the front. try-worker.js has read the STL already: mesh has its corners, normals and colours,
  // the point it turns about and how far it reaches from there.
  show.model = function (b, d, mesh) {
    var n = mesh.n, pos = mesh.pos, nor = mesh.nor, ink = mesh.ink, mid = mesh.mid, far = mesh.far;
    var c = canvas('model', d.alt + ' Drag to spin it, or use the arrow keys.'), g = c.getContext('webgl', { antialias: true, alpha: true });
    if (!g) { wipe(); put(el('p', 'sorry', 'This browser cannot draw 3D, but the file arrived and matches.')); room(); return; }
    // If the browser takes the drawing away (a phone tab left in the background), put the model up again, once.
    // We let it go ourselves when the model leaves, which sets off the same event: gone tells the two apart.
    var gone = false;
    c.addEventListener('webglcontextlost', function () { if (gone || !c.isConnected) return; var t = Date.now(), first = t - lost > 5000; lost = t; if (first) open(now, nowJ); });
    function shader(kind, src) { var s = g.createShader(kind); g.shaderSource(s, src); g.compileShader(s); g.attachShader(prog, s); }
    var prog = g.createProgram();
    shader(g.VERTEX_SHADER, 'attribute vec3 p,n,k;uniform vec3 mid;uniform mat3 r;uniform vec2 s,o,z;varying vec3 l,c;' + SQUEEZE + 'void main(){vec3 q=squeeze(r*((p-mid)*s.y),z.x,z.y);l=r*n;c=k;gl_Position=vec4(q.x*s.x+o.x,q.z+o.y,q.y*.5,1.);}');
    shader(g.FRAGMENT_SHADER, 'precision mediump float;varying vec3 l,c;uniform vec4 ghost;uniform float gloss;void main(){if(ghost.a>.5){gl_FragColor=ghost;return;}vec3 n=normalize(l);float a=max(dot(n,normalize(vec3(-.5,-.7,.6))),0.),b=max(dot(n,normalize(vec3(.8,-.3,-.2))),0.),h=pow(max(dot(n,normalize(vec3(-.25,-.92,.32))),0.),36.);gl_FragColor=vec4(mix(c*c*vec3(.42,.36,.36)+c*.06,c*1.06,a)+b*c*.16+h*gloss*vec3(1.,.95,.86),1.);}');
    g.linkProgram(prog); g.useProgram(prog); g.enable(g.DEPTH_TEST);
    [['p', pos], ['n', nor], ['k', ink]].forEach(function (a) { var at = g.getAttribLocation(prog, a[0]); g.bindBuffer(g.ARRAY_BUFFER, g.createBuffer()); g.bufferData(g.ARRAY_BUFFER, a[1], g.STATIC_DRAW); g.enableVertexAttribArray(at); g.vertexAttribPointer(at, 3, g.FLOAT, false, 0, 0); });
    g.uniform3f(g.getUniformLocation(prog, 'mid'), mid[0], mid[1], mid[2]);
    var R = g.getUniformLocation(prog, 'r'), S = g.getUniformLocation(prog, 's'), O = g.getUniformLocation(prog, 'o'), last = 0, body = spinner(c, d.look || [.6, .35], d.spin), stuff = d.stuff && !still ? shedder(d.stuff, c) : null;
    body.grab = function () { if (still) return; var s = clock % 8200; if (s > 2900 && s < 6600) clock += 6600 - s; else if (s <= 2900) clock -= s; };   // a hand on it lets it spring back to full size
    body.fling = function (x, y) { if (stuff) stuff.throw(); else if (window.pithSplash) window.pithSplash(x, y, 36); };
    // Full size, then as small as the packed file, drawn to scale by area, then back.
    var Z = g.getUniformLocation(prog, 'z'), G = g.getUniformLocation(prog, 'ghost'), small = Math.sqrt(d.pith / d.raw), tag = el('p', 'size'), under = [], grey = [];
    // With nothing to move it (reduced motion, or the talk paused) it is shown already squeezed: the small model inside
    // its old outline, and the packed size.
    var clock = still || frozen ? 4000 : 0, before = clock / 1000, dark = matchMedia('(prefers-color-scheme: dark)'), shades = 0, drawn = { m: new Float32Array(9) };
    g.uniform1f(g.getUniformLocation(prog, 'gloss'), d.gloss || 0);
    tag.setAttribute('aria-hidden', 'true'); put(tag);
    function relook() { shade(); shades++; if (stuff) stuff.look(); }
    dark.addEventListener('change', relook);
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
    // Paused, a squeeze or a spring back that has begun is let finish, and there the clock stops.
    function part() { var s = clock % 8200 / 1000; return s > 2.3 && s < 3.85 || s > 6.25 && s < 7.85; }
    // Has anything changed since the last picture? Paused or under reduced motion mostly nothing has, and the picture
    // already up is left alone: only a drag, a key, a new size or a new colour scheme draws another.
    function same() {
      var o = drawn, ok = !!c.box && c.box === o.box && devicePixelRatio === o.k && clock === o.clock && shades === o.shades && woke === o.woke && Math.abs(body.at[0] - o.x) < 1e-5 && Math.abs(body.at[1] - o.y) < 1e-5;
      for (var i = 0; ok && i < 9; i++) ok = body.m[i] === o.m[i];
      if (!ok) { o.box = c.box; o.k = devicePixelRatio; o.clock = clock; o.shades = shades; o.woke = woke; o.x = body.at[0]; o.y = body.at[1]; o.m.set(body.m); }
      return ok;
    }
    var end = loop(function (t) {
      var ms = Math.min(t - last, 50); last = t; body.step(ms); if (stuff) stuff.step(ms / 1000, body);
      if (!body.busy() && !still && (!frozen || part())) clock += ms;
      if (same()) return;
      fit(c); g.viewport(0, 0, c.width, c.height); g.clearColor(0, 0, 0, 0); g.clear(g.COLOR_BUFFER_BIT | g.DEPTH_BUFFER_BIT);
      g.uniformMatrix3fv(R, false, body.m); g.uniform2f(O, body.at[0], body.at[1]); g.uniform2f(S, c.height / c.width, Math.min(1, c.width / c.height) * (d.zoom || 1.12) / far);
      var z = squeeze();
      // Its old outline stays behind, so you can see how much is gone.
      if (z[1] > .02) { g.uniform4f(G, under[0] + (grey[0] - under[0]) * z[1], under[1] + (grey[1] - under[1]) * z[1], under[2] + (grey[2] - under[2]) * z[1], 1); g.uniform2f(Z, 0, small); g.drawArrays(g.TRIANGLES, 0, n * 3); g.clear(g.DEPTH_BUFFER_BIT); }
      g.uniform4f(G, 0, 0, 0, 0); g.uniform2f(Z, z[0], small); g.drawArrays(g.TRIANGLES, 0, n * 3);
    });
    return function () { gone = true; end(); dark.removeEventListener('change', relook); var x = g.getExtension('WEBGL_lose_context'); if (x) x.loseContext(); };
  };
  // Ho Ho Horde, our own Christmas game, as one WebAssembly file. It plays itself until someone presses.
  // Under reduced motion, or while the talk is paused, it does not: one frame is drawn and it waits to be pressed.
  show.game = function (b, d) {
    var c = canvas('game', d.alt), x = c.getContext('2d', { alpha: false }), g, w, h, image, last = 0, owed = 0, mine = false, held = 0, tapped = 0, over = false, audio, node, shown = false, tap = null;
    c.tabIndex = 0; c.setAttribute('role', 'application'); c.style.touchAction = 'pan-y';   // a finger on it scrolls the page, until it has tapped
    var tip = el('p', 'tip'); put(tip);
    function waits() { return !mine && (still || frozen); }
    function tell() {
      var t = mine ? matchMedia('(pointer: coarse)').matches ? 'Drag to move. Tap to choose.' : 'Arrow keys to move. Enter to choose.' : waits() ? 'Press to play.' : 'It is playing itself. Press to take over.';
      if (tip.textContent !== t) tip.textContent = t;
    }
    tell(); onhold = tell;
    var KEY = { ArrowUp: 1, KeyW: 1, ArrowDown: 2, KeyS: 2, ArrowLeft: 4, KeyA: 4, ArrowRight: 8, KeyD: 8, Enter: 16, Space: 16, Escape: 32, KeyP: 32, Digit1: 64, Digit2: 128, Digit3: 256, KeyM: 512 };
    function size() {
      var k = devicePixelRatio || 1, pw = c.clientWidth * k, ph = c.clientHeight * k; if (!pw || !ph) return;
      var s = Math.max(1, Math.round(pw > ph ? ph / 270 : pw / 210), Math.ceil(pw / 640), Math.ceil(ph / 480));
      w = Math.floor(pw / s); h = Math.floor(ph / s); c.width = w; c.height = h; g.hh_size(w, h); image = null; shown = false;
    }
    // The music stops with the game: when the browser tab is hidden or the card is out of view. wake() calls this.
    function hush() { if (!audio || over || !audio.suspend) return; var p = seen && !document.hidden ? audio.resume() : audio.suspend(); if (p && p.catch) p.catch(function () {}); }
    function take() {
      if (mine) { hush(); return; } mine = true; c.style.touchAction = 'none'; tell(); g.hh_bot(0); g.hh_boot(Date.now() & 0x7fffffff); size();
      var A = window.AudioContext || window.webkitAudioContext; if (!A) return;
      audio = new A(); node = audio.createScriptProcessor(2048, 0, 1); sound = hush;
      node.onaudioprocess = function (e) { var out = e.outputBuffer.getChannelData(0); if (!seen || over || document.hidden) return out.fill(0); var s = new Int16Array(g.memory.buffer, g.web_sound(out.length, audio.sampleRate), out.length); for (var i = 0; i < out.length; i++) out[i] = s[i] / 32768; };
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
      // A finger that lands may be scrolling the page past. It has the game once it has tapped: down and up again
      // without moving off or the browser taking the touch away to scroll with.
      c.onpointerdown = function (e) {
        if (!mine && e.pointerType === 'touch') { tap = [e.pointerId, e.clientX, e.clientY]; return; }
        take(); if (finger !== null) return; finger = e.pointerId; c.setPointerCapture(finger); var p = at(e); g.hh_touch(p[0], p[1], 1);
      };
      c.onpointermove = function (e) {
        if (tap && e.pointerId === tap[0] && Math.hypot(e.clientX - tap[1], e.clientY - tap[2]) > 10) tap = null;
        if (e.pointerId === finger) { var p = at(e); g.hh_touch(p[0], p[1], 1); }
      };
      c.onpointerup = c.onpointercancel = function (e) {
        if (tap && e.pointerId === tap[0]) { tap = null; if (e.type === 'pointerup') take(); return; }
        if (e.pointerId === finger) { finger = null; var p = at(e); g.hh_touch(p[0], p[1], 0); }
      };
      end = loop(function (t) {
        if (shown && waits()) { last = t; return; }   // not playing itself: the frame already drawn stays up
        owed = Math.min(owed + (t - last) * .06, 5); last = t; var ran = false;
        while (owed >= 1) { g.hh_keys(held | tapped); g.hh_tick(); tapped = 0; owed--; ran = true; }
        if (!ran) return;
        var p = g.hh_frame();
        if (!image || image.data.buffer !== g.memory.buffer || image.data.byteOffset !== p) image = new ImageData(new Uint8ClampedArray(g.memory.buffer, p, w * h * 4), w, h);
        x.putImageData(image, 0, 0); shown = true;
      });
    });
    return function () { over = true; if (end) end(); if (watch) watch.disconnect(); if (audio) audio.close(); };
  };

  // ---- picking a kind, and one of a set. The junk has a drawer of its own: one button pulls it open, above the row,
  // and it stays open while one of its things is out. The chips are made once and stay on the stage while their set is
  // on, so they can be pressed while a file loads and the drawer does not open all over again at each pick.
  function picker(set, k) {
    var row = el('div', 'set'), tray = el('div', 'tray'), pull = el('button', 'pull'), on = null, all = [];
    set.forEach(function (one, n) {
      var b = el('button', '', one.name); b.type = 'button';
      b.onclick = function () { open(k, n, true); if (api.onpick) api.onpick(k, n); };
      (one.drawer ? tray : row).append(b); all.push(b);
    });
    function slide(to) {
      if (!to && tray.contains(document.activeElement)) pull.focus({ preventScroll: true });   // the keyboard is not left inside a shut drawer
      tray.hidden = !to; pull.setAttribute('aria-expanded', String(to)); stage.toggleAttribute('data-drawer', to); room();
    }
    var junk = tray.children.length > 0;
    if (junk) {
      tray.id = 'drawer'; tray.setAttribute('role', 'group'); tray.setAttribute('aria-label', 'Junk drawer');
      pull.type = 'button'; pull.append('Junk', el('span', '', ' drawer')); pull.setAttribute('aria-controls', 'drawer');
      pull.onclick = function () { slide(tray.hidden); if (!tray.hidden) (on && on.parentNode === tray ? on : tray.firstChild).focus({ preventScroll: true }); };
      tray.onkeydown = function (e) { if (e.key === 'Escape') { slide(false); pull.focus({ preventScroll: true }); } };
      row.append(pull); stage.append(tray); slide(false);
    }
    stage.append(row);
    return {
      k: k, row: row, tray: tray, edge: junk ? tray : row,
      // Lights the one that is on and gives it back. data-on on the drawer's button says one of its things is out.
      mark: function (d) {
        set.forEach(function (one, n) { all[n].setAttribute('aria-pressed', String(one === d)); if (one === d) on = all[n]; });
        if (junk) { pull.toggleAttribute('data-on', !!d.drawer); if (tray.hidden === !!d.drawer) slide(!!d.drawer); }
        if (on) requestAnimationFrame(function () { var box = on.parentNode; box.scrollLeft = on.offsetLeft - box.clientWidth / 2 + on.offsetWidth / 2; });
        return on;
      }
    };
  }
  function row(cls, label, n, most) {
    var r = el('div', cls); r.style.setProperty('--w', Math.max(.5, 100 * n / most).toFixed(1)); r.append(el('b', '', label), el('i'), el('span', '', size(n))); return r;
  }
  // person: someone chose this themselves, so a screen reader is told what it is and what it came to.
  function open(k, j, person) {
    var tab = list[k], set = tab.set, d = set ? set[j || 0] : tab, mine = ++turn; now = k; nowJ = j || 0;
    if (stop) stop(); stop = onhold = sound = null; shownP = '';
    if (sizes) Array.prototype.forEach.call(stage.querySelectorAll('canvas'), function (c) { sizes.unobserve(c); });
    Array.prototype.forEach.call(tabs.children, function (t) { var on = t.dataset.id === tab.id; t.setAttribute('aria-selected', String(on)); t.tabIndex = on ? 0 : -1; if (on) tabs.scrollTo({ left: t.offsetLeft - tabs.clientWidth / 2 + t.offsetWidth / 2, behavior: still ? 'auto' : 'smooth' }); });
    stage.setAttribute('aria-labelledby', 'kind-' + tab.id);
    var less = 100 * (1 - d.pith / d.raw), smaller = (less > 99 || less < 10 ? less.toFixed(1) : Math.round(less)) + '% smaller';
    pct.textContent = smaller; was.replaceChildren(el('span', 'unseen', 'was '), size(d.raw)); after_.textContent = size(d.pith); what.textContent = d.what;
    if (person && heard) heard.textContent = d.name + ', ' + size(d.raw) + ', packs to ' + size(d.pith) + ', ' + smaller + '.';
    // Everyone at their strongest, the biggest file first, and that one fills the row: against the file itself
    // they were all slivers. Where pith lands is where it lands.
    var field = (d.rivals || [['gzip', d.gzip], ['xz', d.xz]]).concat([['pith', d.pith, 'us']]).sort(function (a, b) { return b[1] - a[1]; });
    bars.replaceChildren.apply(bars, field.map(function (r) { return row(r[2] || '', r[0], r[1], field[0][1]); }));
    var retry = !!document.activeElement && document.activeElement.className === 'again';
    if (pick && pick.k !== k) { pick.row.remove(); pick.tray.remove(); pick = null; stage.removeAttribute('data-drawer'); }
    wipe(); stage.dataset.kind = tab.show;
    if (set && !pick) pick = picker(set, k);
    var chip = set ? pick.mark(d) : tabs.children[k];
    if (retry && chip) chip.focus({ preventScroll: true });   // the button that was pressed has just gone
    put(el('p', 'sorry', 'Unpacking.')); room(); how.textContent = 'Unpacking ' + size(d.pith) + '.'; save.hidden = true; wait = true;
    unpack(d).then(function (r) {
      if (mine !== turn) return;
      wipe(); stop = show[tab.show](r.bytes, d, r.mesh) || null; wait = false;
      // Fetch ahead what comes next. The talk shows one thing from the junk drawer and then the next tab, so from
      // the drawer that tab is warmed as well.
      var next = (list[(k + 1) % list.length].set || [list[(k + 1) % list.length]])[0], after = set && set[(j || 0) + 1] || next;
      if (!still) { unpack(after).catch(function () {}); if (d.drawer) unpack(next).catch(function () {}); }
      how.textContent = 'Unpacked here in ' + (r.seconds < .1 ? 'under 0.1' : r.seconds.toFixed(1)) + ' seconds.';
      if (link) URL.revokeObjectURL(link);
      link = URL.createObjectURL(new Blob([r.bytes])); save.href = link; save.download = d.file; save.hidden = false; box.dataset.ready = d.file;
    }).catch(function () {
      if (mine !== turn) return;
      // The chips stay, so another can be picked, and this one can be asked for again.
      var p = el('p', 'sorry', SORRY), b = el('button', 'again', 'Try again'); b.type = 'button'; b.onclick = function () { open(k, j, true); };
      p.style.cssText = 'align-content:center;gap:12px;text-align:center';
      b.style.cssText = 'height:44px;padding:0 20px;border:0;border-radius:999px;background:var(--solid);color:var(--on-solid);font:600 15px/20px var(--font);cursor:pointer';
      p.append(b); wipe(); put(p); room(); how.textContent = ''; wait = false; if (heard) heard.textContent = SORRY;
    });
  }
  list.forEach(function (d, k) {
    var b = document.getElementById('kind-' + d.id) || el('button', '', d.name); b.type = 'button'; b.id = 'kind-' + d.id; b.dataset.id = d.id; b.setAttribute('role', 'tab'); b.setAttribute('aria-controls', 'stage'); b.onclick = function () { open(k, 0, true); if (api.onpick) api.onpick(k); };
    tabs.append(b);
  });
  tabs.addEventListener('keydown', function (e) {
    var step = { ArrowRight: 1, ArrowLeft: -1 }[e.key]; if (!step) return;
    e.preventDefault(); var all = Array.prototype.slice.call(tabs.children), next = all[(all.indexOf(document.activeElement) + step + all.length) % all.length]; next.focus(); next.click();
  });
  // Which ends of the tab strip have more beyond them, for the stylesheet to say so.
  function more() { var x = tabs.scrollLeft, over = tabs.scrollWidth - tabs.clientWidth; tabs.toggleAttribute('data-less', x > 4); tabs.toggleAttribute('data-more', over - x > 12); }
  tabs.addEventListener('scroll', more, { passive: true }); addEventListener('resize', more); more(); if (document.fonts) document.fonts.ready.then(more);
  if ('IntersectionObserver' in window) new IntersectionObserver(function (es) { seen = es[0].isIntersecting; wake(); }).observe(box);
  document.addEventListener('visibilitychange', wake);
  how.removeAttribute('role');   // it only says how long the unpacking took; what a person picks is said in #heard
  // What talk.js needs: open one, know what is on, and be told when a person picks for themselves.
  // hold(true) while the talk is paused: nothing on the stage moves by itself, but it still answers a drag, a key or
  // its own play button. loading() is true from open() until that file is on the stage, or has failed.
  var api = window.PITH_STAGE = {
    list: list, open: open, onpick: null, kind: function () { return list[now].show; },
    hold: function (on) { frozen = !!on; if (onhold) onhold(); }, loading: function () { return wait; },
    busy: function () { return list[now].show === 'song' && !!stage.querySelector('.play[aria-pressed="true"]'); },
    progress: function (p) { var w = Math.round(200 * p) / 2 + '%'; if (w !== shownP && tabs.children[now]) { shownP = w; tabs.children[now].style.setProperty('--p', w); } }
  };
  if (!document.getElementById('pit')) open(0);
})();
