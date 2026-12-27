// The orange in the hero. Scrolling flings it round, it coasts to a stop, and juice and pulp fly off the rim.
// Pieces of fruit around the headline drift at their own speeds. Reduced motion gets a still picture.
(function () {
  var hero = document.querySelector('.hero'), rise = document.querySelector('.rise'), half = document.querySelector('.half'), card = document.getElementById('demo');
  if (!hero || !half || matchMedia('(prefers-reduced-motion: reduce)').matches) return;
  var fruit = half.querySelector('img'), mark = document.querySelector('.brand i');
  var bits = Array.prototype.map.call(document.querySelectorAll('.bit'), function (b) { return { el: b, far: +b.dataset.far, turn: +b.dataset.turn }; });
  var sky = document.createElement('canvas'), pen = sky.getContext('2d');
  sky.className = 'juice'; sky.setAttribute('aria-hidden', 'true'); hero.appendChild(sky);

  var IDLE = 9, TOP = 1100, MOST = innerWidth < 700 ? 150 : 280, DROPS = ['#ff7a00', '#ff8c14', '#ffa62b', '#ffc04d'];
  var w = 0, h = 0, cx = 0, cy = 0, radius = 0, edge = 0, left = 0, right = 0;
  var angle = 0, spin = 0, lift = 0, owed = 0, bitsOf = [], y = window.scrollY, px = 0, py = 0, sx = 0, sy = 0, last = 0, seen = true, running = false, blank = true;

  function measure() {
    var at = hero.getBoundingClientRect(), r = rise.getBoundingClientRect(), c = card.getBoundingClientRect();
    w = hero.clientWidth; edge = c.top - at.top; left = c.left - at.left; right = c.right - at.left; h = Math.round(edge + 560);
    radius = half.offsetWidth / 2; cx = r.left - at.left + r.width / 2; cy = r.top - at.top + radius;
    var d = Math.min(devicePixelRatio || 1, 2);
    if (sky.width !== Math.round(w * d) || sky.height !== Math.round(h * d)) { sky.width = Math.round(w * d); sky.height = Math.round(h * d); sky.style.height = h + 'px'; pen.setTransform(d, 0, 0, d, 0, 0); blank = true; sky.style.visibility = 'hidden'; }
  }

  // One drop of juice, or one sac of pulp, thrown from a place on the rim.
  function shoot(a, speed, way) {
    if (bitsOf.length >= MOST) return;
    var out = a + (Math.random() - .5) * .5, along = a + way * Math.PI / 2, pulp = Math.random() < .3, push = speed * (.55 + Math.random() * .6);
    bitsOf.push({ x: cx + Math.cos(a) * radius * .94, y: cy - lift + Math.sin(a) * radius * .94,
      vx: Math.cos(out) * push * .8 + Math.cos(along) * push * .55, vy: Math.sin(out) * push * .8 + Math.sin(along) * push * .55,
      r: pulp ? 4 + Math.random() * 5 : 1.5 + Math.pow(Math.random(), 2) * 7, a: Math.random() * 6.3, t: (Math.random() - .5) * 14, pulp: pulp, ink: DROPS[Math.random() * 4 | 0] });
  }
  function burst(n, speed, way) { for (var i = 0; i < n; i++) shoot(-Math.PI * (.12 + .76 * Math.random()), speed, way); }

  // The pen goes round first and the paint covers half of it, as on a cel.
  function ink(r) { if (r < 2.2) return; pen.lineJoin = 'round'; pen.lineWidth = Math.min(5, 1.6 + r * .4); pen.strokeStyle = '#6b2500'; pen.stroke(); }
  function draw(p) {
    var fade = Math.min(1, (h - p.y) / 120); if (fade <= 0) return;
    var v = Math.hypot(p.vx, p.vy);
    pen.save(); pen.globalAlpha = fade; pen.translate(p.x, p.y); pen.fillStyle = p.ink; pen.beginPath();
    if (p.pulp) { // a sac: fat at one end, pointed at the other, with a shine
      pen.rotate(p.a); pen.moveTo(-p.r * 1.9, 0); pen.quadraticCurveTo(-p.r * .3, -p.r * 1.05, p.r * .8, -p.r * .62);
      pen.arc(p.r * .8, 0, p.r * .62, -Math.PI / 2, Math.PI / 2); pen.quadraticCurveTo(-p.r * .3, p.r * 1.05, -p.r * 1.9, 0); ink(p.r); pen.fill();
      pen.fillStyle = 'rgba(255,255,255,.45)'; pen.beginPath(); pen.ellipse(p.r * .5, -p.r * .22, p.r * .5, p.r * .14, 0, 0, 6.3); pen.fill();
    } else { // a drop: round in front, drawn out behind by its speed
      pen.rotate(Math.atan2(p.vy, p.vx)); pen.moveTo(-Math.min(p.r * 6, p.r + v * .022), 0); pen.lineTo(0, -p.r); pen.arc(0, 0, p.r, -Math.PI / 2, Math.PI / 2); pen.closePath(); ink(p.r); pen.fill();
      if (p.r > 3.5) { pen.fillStyle = 'rgba(255,255,255,.55)'; pen.beginPath(); pen.arc(p.r * .25, -p.r * .35, p.r * .24, 0, 6.3); pen.fill(); }
    }
    pen.restore();
  }

  function step(now) {
    if (!seen || document.hidden) { running = false; return; }
    requestAnimationFrame(step);
    // Nothing thrown and nothing scrolled: the orange only drifts round, and thirty pictures a second is plenty.
    // Never more than sixty, whatever the screen can do.
    var calm = !bitsOf.length && Math.abs(spin - IDLE) < 1 && window.scrollY === y && Math.abs(px - sx) + Math.abs(py - sy) < .004;
    if (now - last < (calm ? 30 : 12)) return;
    var dt = Math.min(.04, (now - last) / 1000 || .016), moved = window.scrollY - y; last = now; y += moved;
    spin = Math.max(-TOP, Math.min(TOP, spin + moved * 2.6));
    spin = IDLE + (spin - IDLE) * Math.exp(-1.9 * dt); angle += spin * dt;
    lift += (Math.min(y * .16, radius * .34) - lift) * Math.min(1, dt * 10);
    var fast = Math.abs(spin) / TOP, way = spin < 0 ? -1 : 1, wide = 1 + fast * .05;
    half.style.transform = 'translate3d(0,' + (-lift).toFixed(1) + 'px,0) scale(' + (wide + y * .00012).toFixed(4) + ',' + (2 - wide + y * .00012).toFixed(4) + ')';
    fruit.style.transform = 'rotate(' + angle.toFixed(2) + 'deg)';
    if (mark) mark.style.transform = 'rotate(' + angle.toFixed(1) + 'deg)';
    sx += (px - sx) * Math.min(1, dt * 5); sy += (py - sy) * Math.min(1, dt * 5);
    bits.forEach(function (b) { b.el.style.transform = 'translate3d(' + (sx * b.far * 60).toFixed(1) + 'px,' + (-y * b.far + sy * b.far * 40).toFixed(1) + 'px,0) rotate(' + (y * b.turn + angle * b.turn * .12).toFixed(1) + 'deg)'; });

    // Four jets sit on the rim and turn with it, so the juice leaves in arcs.
    if (fast > .07) for (owed += fast * 230 * dt; owed >= 1; owed--) {
      var a = ((angle + 90 * (Math.random() * 4 | 0)) % 360) * Math.PI / 180 + (Math.random() - .5) * .22, up = Math.sin(a);
      if (up < -.3) shoot(a, 320 + fast * 620, way); else if (Math.random() < .5) burst(1, 280 + fast * 480, way);
    }
    // No juice in the air: wipe the sky once and leave it, or a blank sheet as big as the hero is repainted every frame.
    if (bitsOf.length || !blank) { pen.clearRect(0, 0, w, h); blank = !bitsOf.length; sky.style.visibility = blank ? 'hidden' : ''; }
    for (var i = bitsOf.length - 1; i >= 0; i--) {
      var p = bitsOf[i], was = p.y;
      p.vy += 1250 * dt; p.vx *= 1 - .35 * dt; p.x += p.vx * dt; p.y += p.vy * dt; p.a += p.t * dt;
      if (was <= edge && p.y > edge && p.x > left && p.x < right) { // lands on the card: a small splash, or gone
        if (p.r > 2.6) { p.y = edge - 1; p.vy *= -.28; p.vx *= .7; p.r *= .5; p.pulp = false; } else { bitsOf.splice(i, 1); continue; }
      }
      if (p.y > h || p.x < -40 || p.x > w + 40) { bitsOf.splice(i, 1); continue; }
      draw(p);
    }
  }
  function go() { if (!running && seen && !document.hidden) { running = true; last = performance.now(); y = window.scrollY; requestAnimationFrame(step); } }

  // For talk.js: a splash anywhere on the hero, in window coordinates.
  window.pithSplash = function (x, y0, n) {
    var at = hero.getBoundingClientRect(); n = n || 34;
    while (n--) { var a = Math.random() * 6.3, v = 160 + Math.random() * 460; bitsOf.push({ x: x - at.left, y: y0 - at.top, vx: Math.cos(a) * v, vy: Math.sin(a) * v - 220, r: 2 + Math.random() * 6, a: a, t: (Math.random() - .5) * 14, pulp: Math.random() < .4, ink: DROPS[Math.random() * 4 | 0] }); }
    go();
  };
  half.addEventListener('pointerdown', function () { spin = Math.max(-TOP, Math.min(TOP, spin + (spin < 0 ? -500 : 500))); burst(36, 760, spin < 0 ? -1 : 1); go(); });
  if (matchMedia('(hover: hover)').matches) hero.addEventListener('pointermove', function (e) { px = e.clientX / innerWidth - .5; py = e.clientY / innerHeight - .5; }, { passive: true });
  window.addEventListener('resize', measure); document.addEventListener('visibilitychange', go);
  if (document.fonts && document.fonts.ready) document.fonts.ready.then(measure);
  if ('IntersectionObserver' in window) new IntersectionObserver(function (es) { seen = es[es.length - 1].isIntersecting; go(); }).observe(hero);
  measure(); hero.classList.add('live'); go();
  if (y < 200) setTimeout(function () { measure(); spin = 620; burst(30, 700, 1); }, 500);
})();
