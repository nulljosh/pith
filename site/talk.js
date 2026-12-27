// The talk. A small orange in a turtleneck presents the demos, one after another. Touch anything and it steps back and
// lets you have it; leave it alone for eight seconds and it carries on. You can heckle. It has heard worse.
// demos.js shows the files. This file only decides what to show next and what to say about it.
(function () {
  var show = window.PITH_STAGE, box = document.getElementById('demo'), rise = document.querySelector('.rise'), pit = document.getElementById('pit');
  if (!show || !box || !rise || !pit) return;
  var still = matchMedia('(prefers-reduced-motion: reduce)').matches, list = show.list, crowd = document.getElementById('crowd'), stop = document.getElementById('pause'), heard = document.getElementById('heard');
  function kb(n) { return n < 1e6 ? Math.round(n / 1e3) + ' KB' : (n / 1e6).toFixed(1) + ' MB'; }
  function less(d) { return Math.round(100 * (1 - d.pith / d.raw)) + ' percent'; }
  function pick(a) { a.n = a.n === undefined ? 0 : (a.n + 1) % a.length; return a[a.n]; }

  // ---- what it says. Every number comes from the measured list.
  var LINES = {
    '3d': function (d) {
      return ({
        'orange.stl': ['They did surgery on a grape. We squeezed an orange.', kb(d.raw) + ', down to ' + kb(d.pith) + '. Same orange.', 'No relation. Go on, give it a spin.'],
        'toutatis.stl': ['This is an asteroid. It is not a chicken wing.', 'NASA scanned it. ' + kb(d.raw) + ', now ' + kb(d.pith) + '.'],
        'wrench.stl': ['NASA emailed this wrench to the space station.', 'With us, the email is ' + less(d) + ' smaller.'],
        'galileo.stl': ['Galileo. It flew to Jupiter.', less(d) + ' smaller. Same Jupiter.']
      })[d.file] || ['A 3D model. ' + less(d) + ' smaller.'];
    },
    song: function (d) { return ['A march, from the US Marine Band.', 'Press play. I will not sing.', less(d) + ' smaller, and every note comes back.']; },
    picture: function (d) { return ['On the left, my cousin.', 'On the right, also my cousin.', kb(d.raw) + ' of family photo, down to ' + kb(d.pith) + '.']; },
    game: function (d) { return ['A whole game. ' + kb(d.raw) + '.', 'Now ' + kb(d.pith) + ', and it still plays. Press it.', 'I can wait. I have no meetings.']; },
    film: function (d) { return ['Gertie the Dinosaur, 1914. No sound. No plot.', less(d) + ' smaller. Same number of dinosaurs.']; },
    sheet: function (d) { return ['A spreadsheet. Please, hold your applause.', less(d) + ' smaller. The meeting is still an hour.']; },
    text: function (d) { return ['Alice in Wonderland. The whole book.', less(d) + ' smaller, and not one word missing.', 'When I go, bury me with the whole book. It is only ' + kb(d.pith) + '.', 'That is the talk. It is free. Any questions?']; }
  };
  var HELLO = ['Good evening. I am an orange.'], AGAIN = ['For those who came in late.', 'From the top.'];
  var YOURS = ['Go ahead. It is yours.', 'Oh. We are doing this now. Fine.', 'Please. Be my guest.'], SKIP = ['Skipping ahead. Bold.', 'You want this one? You get this one.', 'I had an order, but sure.'];
  var BACK = ['Right. Where was I?', 'Thank you. I will take it from here.', 'Lovely. Back to me.'];
  var HECKLE = {
    boo: ['That was a relative.', 'Also a relative.', 'I am running out of family.', 'Good arm.'],
    clap: ['Thank you. Tell your files.', 'Stop it. No, go on.', 'I practised that in the fridge.'],
    fast: ['No. Next question.', 'gzip is fast. I am small.', 'I was told there would be no hard questions.'],
    prove: ['Save the original and compare. I will wait.', 'Every byte. There is a checksum and everything.']
  };
  var POKE = ['Hey. I am working.', 'That tickles.', 'You will get juice on the slides.'];
  var ONLY = { song: 'It only does songs.', picture: 'It only does pictures.', film: 'It only does film.' };
  function rival(d, kind) {
    var r = (d.rivals || [['gzip', d.gzip]]).slice().sort(function (a, b) { return a[1] - b[1]; })[0];
    if (r[1] < d.pith) return r[0] + ' gets this to ' + kb(r[1]) + '. I get ' + kb(d.pith) + '. ' + (ONLY[kind] || 'Fine.') + ' I am working on it.';
    return 'The best of the rest is ' + r[0] + ', at ' + kb(r[1]) + '. I get ' + kb(d.pith) + '. Sit down.';
  }

  // ---- the speaker, and the crowd
  var host = document.createElement('div'); host.className = 'host';
  host.innerHTML = '<button type="button" class="body" aria-label="Poke the speaker"><svg viewBox="0 0 120 176" aria-hidden="true">' +
    '<ellipse class="shade" cx="60" cy="171" rx="34" ry="4"/>' +
    '<g class="leg l"><path d="M51 124V160" class="jeans"/><path d="M42 168q0-9 9-9h5v9z" class="shoe"/></g><g class="leg r"><path d="M69 124V160" class="jeans"/><path d="M60 168q0-9 9-9h5v9z" class="shoe"/></g>' +
    '<g class="arm l"><path d="M42 100Q30 112 32 128" class="sleeve"/><circle cx="32" cy="130" r="6" class="peel"/></g>' +
    '<path d="M38 132V104Q38 86 60 86T82 104V132Q60 140 38 132Z" class="knit"/><rect x="46" y="78" width="28" height="14" rx="6" class="knit"/>' +
    '<g class="head"><circle cx="60" cy="45" r="38" class="peel"/><path d="M27 58A38 38 0 0 0 93 58 38 38 0 0 1 27 58Z" class="low"/><g class="pores"><circle cx="34" cy="34" r="1.6"/><circle cx="42" cy="22" r="1.6"/><circle cx="80" cy="24" r="1.6"/><circle cx="88" cy="38" r="1.6"/><circle cx="30" cy="48" r="1.6"/><circle cx="66" cy="16" r="1.6"/><circle cx="84" cy="62" r="1.6"/></g>' +
    '<path d="M60 9Q59 3 62 0" class="stem"/><path d="M61 6Q72-6 88 2 78 14 61 6Z" class="leaf"/>' +
    '<g class="eyes"><ellipse cx="50" cy="42" rx="7" ry="8.5" fill="#fff"/><ellipse cx="74" cy="42" rx="7" ry="8.5" fill="#fff"/><circle cx="52" cy="43" r="3.6"/><circle cx="76" cy="43" r="3.6"/></g><path d="M43 29Q50 25 56 29M68 29Q75 25 81 29" class="brow"/>' +
    '<path class="smile" d="M54 59Q63 67 72 58"/><ellipse class="mouth" cx="63" cy="61" rx="8" ry="5"/><path d="M22 44Q22 68 48 66" class="wire"/><rect x="17" y="35" width="9" height="16" rx="4.5" class="pad"/><circle cx="49" cy="66" r="3.6" class="pad"/>' +
    '<path class="splat" d="M60 22c8-6 10 4 18 2s6 8 2 12 8 8 2 14-12 0-16 6-12 2-14-4-14 2-16-6 6-8 4-14 4-10 10-6 6-1 10-4Z"/></g>' +
    '<g class="arm r"><path d="M78 100Q92 108 96 94" class="sleeve"/><circle cx="96" cy="91" r="6" class="peel"/><rect x="93" y="78" width="5" height="13" rx="2" class="pad"/></g></svg></button><p class="bubble" aria-hidden="true"></p>';
  var bubble = host.querySelector('.bubble'), body = host.querySelector('.body'), post = '';
  rise.appendChild(host);
  var FRUIT = [
    'M50 26C38 14 8 20 8 56 8 84 30 100 50 94 70 100 92 84 92 56 92 20 62 14 50 26ZM50 26Q48 10 58 4',                    // apple
    'M50 10C36 10 36 30 30 44 22 58 10 66 10 84L10 120H90V84C90 66 78 58 70 44 64 30 64 10 50 10ZM50 10V0',               // pear
    'M50 8C70 8 88 34 88 62V120H12V62C12 34 30 8 50 8ZM44 10Q50-4 56 10',                                                // lemon
    'M22 60Q22 40 50 40T78 60V120H22ZM50 42L30 14 42 24 40 2 50 20 60 2 58 24 70 14Z',                                   // pineapple
    'M50 14A40 40 0 1 1 49.900 14ZM50 14L46 4M50 14L56 5'                                                                // another orange
  ];
  var many = Math.min(64, Math.ceil(innerWidth / 56) + 2), heads = [];
  for (var i = 0; i < many; i++) {
    var f = document.createElement('i'), kind = (i * 7 + 3) % 5; f.style.setProperty('--n', (i * 37 % 10) / 10); f.style.setProperty('--h', 72 + (i * 53 % 34) + 'px');
    f.innerHTML = '<svg viewBox="0 0 100 100"><path d="' + FRUIT[kind] + '"/>' + (i % 6 === 2 ? '<rect class="phone" x="66" y="4" width="26" height="42" rx="4"/>' : '') + '</svg>';
    crowd.appendChild(f); heads.push(f);
  }

  // It stands on top of the screen, where the page opens. Once that is out of view it comes down to the floor.
  function stand() {
    var want = box.getBoundingClientRect().top < host.offsetHeight + 24 ? 'low' : 'top';
    if (want === post) return;
    var first = !post; post = want; (want === 'low' ? pit : rise).appendChild(host); host.dataset.post = want;
    if (!first && !still && body.animate) body.animate([{ transform: 'translateY(-70px)', opacity: 0 }, { transform: 'translateY(0) scale(1.08,.9)', opacity: 1, offset: .7 }, { transform: 'none' }], { duration: 420, easing: 'ease-in' });
  }
  function walk(to) {
    var was = +host.dataset.at || 0; host.dataset.at = to; host.style.setProperty('--at', to); host.classList.toggle('left', to > .5);
    if (was === to || still) return;
    host.classList.add('walk'); clearTimeout(walk.t); walk.t = setTimeout(function () { host.classList.remove('walk'); }, 1100);
  }

  // ---- the running order. One clock drives it all, and it only runs while the stage is in view.
  var mode = still || (navigator.connection && navigator.connection.saveData) ? 'paused' : 'auto', at = -1, part = 0, queue = [], line = null, typed = 0, rest = 0, idle = 0, spent = 0, whole = 1, spots = [.06, .72, .3, .06, .8, .4], strolls = 0, held = false;
  function cost(l) { return l.say.length * 30 + l.hold; }
  function say(text, hold, go) { return { say: text, hold: hold || 1900, go: go }; }
  function items(k) { return list[k].set || [list[k]]; }
  function slide(k, from, before) {
    var set = items(k), out = (before || []).map(function (t) { return say(t, 1100); });
    for (var j = from; j < set.length; j++) (function (j) {
      LINES[list[k].id](set[j]).forEach(function (t, n, all) { out.push(say(t, n === all.length - 1 ? 2600 : 1700, n === 0 ? function () { at = k; part = j; show.open(k, j); walk(spots[strolls++ % spots.length]); } : null)); });
    })(j);
    queue = out; line = null; spent = 0; whole = out.reduce(function (s, l) { return s + cost(l); }, 0);
  }
  function next(before) { slide((at + 1) % list.length, 0, before || (at + 1 === list.length ? [pick(AGAIN)] : null)); }
  function put(text) { bubble.textContent = text; }
  function aloud(text) { heard.textContent = text; }
  function label() {
    var t = mode === 'auto' ? 'Pause' : mode === 'yours' && !queue.length && !line ? 'Back in ' + Math.ceil(idle / 1000) : 'Resume';
    if (stop.textContent !== t) stop.textContent = t; stop.setAttribute('aria-label', mode === 'auto' ? 'Pause the talk' : 'Resume the talk'); box.dataset.mode = mode;
  }
  function start(l) { line = l; typed = 0; rest = l.hold; if (l.go) l.go(); host.classList.add('talk'); if (still) { typed = l.say.length; put(l.say); } }
  function tick(ms) {
    if (line) {
      if (typed < line.say.length) { typed = Math.min(line.say.length, typed + ms / 30); put(line.say.slice(0, Math.ceil(typed))); if (typed >= line.say.length) host.classList.remove('talk'); }
      else if ((rest -= ms) <= 0) line = null;
      spent += ms;
    } else if (queue.length && mode !== 'paused') start(queue.shift());
    else if (mode === 'auto') next();
    else if (mode === 'yours') {
      if (held || show.busy()) idle = Math.max(idle, 8000); else idle -= ms;
      if (idle <= 0) { mode = 'auto'; next([pick(BACK)]); }
    }
    if (mode === 'auto') show.progress(Math.min(1, spent / whole)); label();
  }

  // ---- taking over
  function yours(quip) {
    if (mode !== 'paused') { if (mode === 'auto') { queue = []; start(say(quip || pick(YOURS), 900)); } mode = 'yours'; idle = show.kind() === 'game' ? 10000 : 8000; show.progress(0); }
    label();
  }
  function onTab(k) { if (still) { at = k; return; } mode = 'yours'; idle = 8000; at = k; slide(k, 0, [pick(SKIP)]); queue.forEach(function (l, n) { if (n === 1) l.go = function () { walk(spots[strolls++ % spots.length]); }; }); show.progress(0); label(); }
  show.onpick = function (k, j) { if (j === undefined) onTab(k); else { at = k; part = j; yours(); queue = LINES[list[k].id](items(k)[j]).map(function (t) { return say(t); }); line = null; } };
  function own(e) { return !e.target.closest('#kinds, .set, #pause'); }
  box.addEventListener('pointerdown', function (e) { if (own(e) && (e.pointerType !== 'touch' || e.target.closest('.game'))) { held = true; yours(); } });
  box.addEventListener('pointerup', function (e) { if (own(e)) yours(); });
  ['pointerup', 'pointercancel'].forEach(function (n) { addEventListener(n, function () { held = false; }); });
  box.addEventListener('pointermove', function (e) { if (mode === 'yours' && e.pointerType === 'mouse') idle = Math.max(idle, 5000); });
  box.addEventListener('keydown', function (e) { if (own(e) && e.key !== 'Tab') yours(); });
  box.addEventListener('scroll', function (e) { if (e.target.closest && e.target.closest('.stage')) yours(); }, true);
  stop.onclick = function () {
    if (mode === 'auto') { mode = 'paused'; queue = []; line = null; host.classList.remove('talk'); }
    else { mode = 'auto'; next([pick(BACK)]); }
    label();
  };

  // ---- heckling
  function reply(text) { var l = say(text, 1700); if (mode === 'auto' && line) queue.unshift(say(line.say, line.hold)); line = null; whole += cost(l); start(l); aloud(text); if (mode === 'yours') idle = Math.max(idle, 5000); }
  function shout(text) {
    var head = heads[Math.floor(heads.length * (.3 + .4 * Math.random()))], s = document.createElement('span'); s.textContent = text; s.className = 'shout'; head.appendChild(s); setTimeout(function () { s.remove(); }, 1500); return head;
  }
  function hurl(from) {
    var a = from.getBoundingClientRect(), b = body.getBoundingClientRect(), o = document.createElement('div'); if (still || !o.animate) return hit();
    o.className = 'hurled'; o.innerHTML = '<svg viewBox="288 118 624 624"><use href="#p-fruit"/></svg>'; document.body.appendChild(o);
    var x0 = a.left + a.width / 2, y0 = a.top, x1 = b.left + b.width / 2, y1 = b.top + b.height * .26, top = Math.min(y0, y1) - 90;
    o.animate([{ transform: 'translate(' + x0 + 'px,' + y0 + 'px) rotate(0)', easing: 'cubic-bezier(.2,.7,.5,1)' }, { transform: 'translate(' + (x0 + x1) / 2 + 'px,' + top + 'px) rotate(260deg)', easing: 'cubic-bezier(.5,0,.8,.4)' }, { transform: 'translate(' + x1 + 'px,' + y1 + 'px) rotate(520deg)' }], { duration: 620 }).onfinish = function () { o.remove(); hit(); if (window.pithSplash) window.pithSplash(x1, y1); };
  }
  function hit() { host.classList.remove('hit'); void host.offsetWidth; host.classList.add('hit'); clearTimeout(hit.t); hit.t = setTimeout(function () { host.classList.remove('hit'); }, 1900); reply(pick(HECKLE.boo)); }
  var SAID = { boo: 'Boo!', clap: 'Woo!', fast: 'Is it fast?', gzip: 'Who beats you?', prove: 'Prove it!' };
  document.querySelector('.heckles').addEventListener('click', function (e) {
    var b = e.target.closest('[data-heckle]'); if (!b) return;
    var what = b.dataset.heckle, head = shout(SAID[what]);
    if (what === 'boo') return hurl(head);
    if (what === 'clap') { crowd.classList.add('up'); setTimeout(function () { crowd.classList.remove('up'); }, 1600); }
    if (what === 'prove') { var k = document.getElementById('keep'); k.classList.remove('look'); void k.offsetWidth; k.classList.add('look'); }
    reply(what === 'gzip' ? rival(items(Math.max(at, 0))[part] || list[0]) : pick(HECKLE[what]));
  });
  body.onclick = function () { reply(pick(POKE)); if (window.pithSplash) { var r = body.getBoundingClientRect(); window.pithSplash(r.left + r.width / 2, r.top + 20); } };

  // ---- curtain up
  var seen = false, last = 0;
  addEventListener('scroll', stand, { passive: true }); addEventListener('resize', stand); stand(); walk(.06);
  if ('IntersectionObserver' in window) { var io = new IntersectionObserver(function (es) { es.forEach(function (e) { e.target.inView = e.isIntersecting; }); seen = box.inView || pit.inView; }, { threshold: .05 }); io.observe(box); io.observe(pit); } else seen = true;
  setInterval(function () { var t = performance.now(), ms = Math.min(120, t - last); last = t; if (seen && !document.hidden) tick(ms); }, 40);
  var want = list.map(function (d) { return '#' + d.id; }).indexOf(location.hash);
  if (mode === 'auto') slide(Math.max(0, want), 0, HELLO.slice()); else { at = Math.max(0, want); put(HELLO[0]); label(); }
  show.open(Math.max(0, want), 0);
})();
