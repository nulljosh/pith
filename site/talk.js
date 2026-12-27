// The talk. A cartoon orange in a turtleneck presents the demos, one after another. Touch anything and it steps back and
// lets you have it; leave it alone for eight seconds and it carries on. You can heckle. It has heard worse.
// demos.js shows the files. This file only decides what to show next and what to say about it.
(function () {
  var show = window.PITH_STAGE, box = document.getElementById('demo'), rise = document.querySelector('.rise'), pit = document.getElementById('pit');
  if (!show || !box || !rise || !pit) return;
  var still = matchMedia('(prefers-reduced-motion: reduce)').matches, list = show.list, crowd = document.getElementById('crowd'), stop = document.getElementById('pause'), heard = document.getElementById('heard');
  // The same two rules as the card (size() and the percent in demos.js), so the bubble and the card print one file the same way.
  function kb(n) { return n < 1e6 ? Math.round(n / 1e3) + ' KB' : (n / 1e6).toFixed(2) + ' MB'; }
  function less(d) { var p = 100 * (1 - d.pith / d.raw); return (p > 99 || p < 10 ? p.toFixed(1) : Math.round(p)) + ' percent'; }
  function pick(a) { a.n = a.n === undefined ? 0 : (a.n + 1) % a.length; return a[a.n]; }

  // ---- what it says. Every number comes from the measured list.
  var LINES = {
    '3d': function (d) {
      return ({
        'orange.stl': ['They did surgery on a grape. We squeezed an orange.', kb(d.raw) + ', down to ' + kb(d.pith) + '. Same orange.', 'No relation. Go on, give it a spin.'],
        'toutatis.stl': ['This is an asteroid. It is not a chicken wing.', 'NASA scanned it. ' + kb(d.raw) + ', now ' + kb(d.pith) + '.'],
        'wing.stl': ['Now this is a chicken wing.', 'Mind the sauce.'],
        'wrench.stl': ['NASA emailed this wrench to the space station.', 'With us, the email is ' + less(d) + ' smaller.'],
        'galileo.stl': ['Galileo. It flew to Jupiter.', less(d) + ' smaller. NASA, call me.'],
        'battery.stl': ['I found this in a drawer. Do not lick it.', less(d) + ' smaller. Still no idea if it works.'],
        'duck.stl': ['This is a professional demonstration.', 'The duck was ' + kb(d.raw) + '. Now it is ' + kb(d.pith) + '. Quack.'],
        'cap.stl': ['A bottle cap. I am keeping it.', less(d) + ' smaller.'],
        'bulb.stl': ['I had an idea.', 'This was it. ' + less(d) + ' smaller.'],
        'pin.stl': ['Nobody walk around barefoot.', kb(d.raw) + ' of pin, down to ' + kb(d.pith) + '.'],
        'die.stl': ['Roll it. I have all night.', less(d) + ' smaller. The odds have not changed.'],
        'plunger.stl': ['I can explain.', 'It also makes things fit. ' + less(d) + ' smaller.'],
        'key.stl': ['This opens something. I forget what.', less(d) + ' smaller. The lock is still lost.'],
        'teeth.stl': ['Whose are these?', kb(d.raw) + ', down to ' + kb(d.pith) + '.'],
        'roll.stl': ['There is a right way round. We are not animals.', less(d) + ' smaller, and not one sheet missing.']
      })[d.file] || ['A 3D model. ' + less(d) + ' smaller.'];
    },
    song: function (d) { return ['A march, from the US Marine Band.', 'Press play. I will not sing.', less(d) + ' smaller, and every note comes back.']; },
    picture: function (d) { return ['On the left, my cousin.', 'On the right, also my cousin.', kb(d.raw) + ' of family photo, down to ' + kb(d.pith) + '.']; },
    game: function (d) { return ['A whole game. ' + kb(d.raw) + '.', 'Now ' + kb(d.pith) + ', and it still plays. Press it.', 'I can wait. I have no meetings.']; },
    film: function (d) { return ['Gertie the Dinosaur, 1914. No sound. No plot.', less(d) + ' smaller. Same number of dinosaurs.']; },
    sheet: function (d) { return ['A spreadsheet. Please, hold your applause.', less(d) + ' smaller. The meeting is still an hour.']; },
    text: function (d) { return ['Some light reading.', less(d) + ' smaller, and not one word missing.', 'That is the talk. It is free. Any questions?']; }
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
    if (r[1] < d.pith) return r[0] + ' gets this to ' + kb(r[1]) + '. I get ' + kb(d.pith) + '. ' + (ONLY[kind] || 'Fine. I am working on it.');
    return 'The best of the rest is ' + r[0] + ', at ' + kb(r[1]) + '. I get ' + kb(d.pith) + '. Sit down.';
  }

  // ---- the speaker, and the crowd
  var host = document.createElement('div'); host.className = 'host';
  host.innerHTML = '<button type="button" class="body" aria-label="Poke the speaker"><canvas class="cel" width="424" height="387"></canvas></button><p class="bubble" aria-hidden="true"></p>';
  var bubble = host.querySelector('.bubble'), body = host.querySelector('.body'), post = '', cel = host.querySelector('.cel'), shown = -1;
  var track = document.createElement('div'); track.className = 'track'; track.append(body, bubble); host.append(track);
  rise.appendChild(host);
  // toon/speaker.webp is 32 drawings, eight to a row, made by tools/gen-toon.py. Twelve a second, as in the old cartoons.
  var ACTS = { wait: [0, 8, 8], talk: [8, 12, 12], walk: [20, 8, 14], hit: [28, 4, 9] }, act = '', began = 0;
  function drawn(now) {
    var c = host.classList, a = c.contains('hit') ? 'hit' : c.contains('walk') ? 'walk' : c.contains('talk') ? 'talk' : 'wait', s = ACTS[a];
    if (a !== act) { act = a; began = now; }
    var n = still ? 0 : Math.floor((now - began) / 1000 * s[2]), k = s[0] + (a === 'hit' && n > 3 ? 2 + n % 2 : n % s[1]);
    var key = k + (c.contains('flip') ? 100 : 0) + (dark.matches ? 200 : 0);
    if (key === shown || !sheet.complete || !sheet.naturalWidth) return;
    // Drawn here, and turned round here: a mirrored sprite with a filter on it came out as a smear in Safari.
    var w = cel.width, h = cel.height, fw = sheet.naturalWidth / 8, fh = sheet.naturalHeight / 4;
    shown = key; pen.setTransform(1, 0, 0, 1, 0, 0); pen.clearRect(0, 0, w, h);
    if (c.contains('flip')) pen.setTransform(-1, 0, 0, 1, w, 0);
    pen.shadowColor = dark.matches ? 'rgba(255, 255, 255, .7)' : 'transparent'; pen.shadowBlur = dark.matches ? 3 : 0;   // black ink needs an edge on a black page
    pen.drawImage(sheet, (k % 8) * fw, (k >> 3) * fh, fw, fh, 0, 0, w, h);
  }
  var pen = cel.getContext('2d'), sheet = new Image(), dark = matchMedia('(prefers-color-scheme: dark)');
  sheet.onload = function () { shown = -1; drawn(performance.now()); }; sheet.src = 'toon/speaker.webp?v=4';
  var heads = [];
  function fill() {
    for (var i = heads.length, many = Math.min(64, Math.ceil(innerWidth / 84) + 2); i < many; i++) {
      var f = document.createElement('i'); f.style.setProperty('--n', (i * 37 % 10) / 10); f.style.setProperty('--h', 116 + (i * 53 % 34) + 'px'); f.style.setProperty('--f', (i * 7 + 3) % 6);
      f.innerHTML = '<b></b>';
      crowd.appendChild(f); heads.push(f);
    }
  }
  fill(); addEventListener('resize', fill);

  // It stands on top of the screen, where the page opens. Once that is out of view it comes down to the floor.
  function stand() {
    var want = box.getBoundingClientRect().top < host.offsetHeight + 24 ? 'low' : 'top';
    if (want === post) return;
    var first = !post; post = want; (want === 'low' ? pit : rise).appendChild(host); host.dataset.post = want;
    if (!first && !still && body.animate) body.animate([{ transform: 'translateY(-70px)', opacity: 0 }, { transform: 'translateY(0) scale(1.08,.9)', opacity: 1, offset: .7 }, { transform: 'none' }], { duration: 420, easing: 'ease-in' });
  }
  function walk(to) {
    var was = +host.dataset.at || 0; host.dataset.at = to; host.style.setProperty('--at', to); host.classList.toggle('left', to > .5); host.classList.toggle('flip', was === to || still ? to > .5 : to < was);
    if (was === to || still) return;
    host.classList.add('walk'); clearTimeout(walk.t); walk.t = setTimeout(function () { host.classList.remove('walk'); host.classList.toggle('flip', to > .5); }, 1100);
  }

  // ---- the running order. One clock drives it all, and it only runs while the stage is in view.
  var mode = still || (navigator.connection && navigator.connection.saveData) ? 'paused' : 'auto', at = -1, part = 0, queue = [], line = null, typed = 0, rest = 0, idle = 0, spent = 0, whole = 1, spots = [.06, .72, .3, .06, .8, .4], strolls = 0, drawer = 0, held = false;
  function cost(l) { return l.say.length * 30 + l.hold; }
  function say(text, hold, go) { return { say: text, hold: hold || 1900, go: go }; }
  function items(k) { return list[k].set || [list[k]]; }
  function slide(k, from, before) {
    var set = items(k), out = (before || []).map(function (t) { return say(t, 1100); }), junk = set.map(function (d, j) { return d.drawer ? j : -1; }).filter(function (j) { return j >= 0; });
    // One thing from the junk drawer each time round. The rest are there to be picked.
    var one = junk.length ? junk[drawer++ % junk.length] : -1;
    for (var j = from; j < set.length; j++) if (junk.indexOf(j) < 0 || j === one) (function (j) {
      LINES[list[k].id](set[j]).forEach(function (t, n, all) { out.push(say(t, n === all.length - 1 ? 2600 : 1700, n === 0 ? function () { at = k; part = j; show.open(k, j); walk(spots[strolls++ % spots.length]); } : null)); });
    })(j);
    queue = out; line = null; spent = 0; whole = out.reduce(function (s, l) { return s + cost(l); }, 0);
  }
  function next(before) { slide((at + 1) % list.length, 0, before || (at + 1 === list.length ? [pick(AGAIN)] : null)); }
  // Carry on from where the talk was: the rest of this set, then the next tab. A visitor who came in paused has
  // heard none of it, so for them it starts at what is on the stage.
  var fresh = mode === 'paused';
  function resume() {
    var before = [pick(BACK)], more = items(Math.max(at, 0)).some(function (d, j) { return j > part && !d.drawer; });
    if (fresh) slide(Math.max(at, 0), part, before); else if (more) slide(at, part + 1, before); else next(before);
    fresh = false; mode = 'auto';
  }
  function pause() { if (line) put(line.say); mode = 'paused'; queue = []; line = null; host.classList.remove('talk'); }
  // Someone working the card from the keyboard holds the talk for as long as they are on it.
  function keyed(e) { try { return !!e && e !== stop && box.contains(e) && e.matches(':focus-visible'); } catch (x) { return false; } }
  var inked = document.createElement('span'), blank = document.createElement('span'), cap = document.createElement('p'), narrow = matchMedia('(max-width: 860px)'), keep = document.getElementById('keep'), words = '';
  blank.style.color = 'transparent'; cap.className = 'caption'; cap.hidden = true; cap.setAttribute('aria-hidden', 'true'); document.body.appendChild(cap);
  // The whole line goes in at once and is inked a letter at a time, so no word hops to the next row as it is typed.
  // The last two words are tied, so one is never left alone.
  function put(line_, n) {
    var t = line_.replace(/ (\S+)$/, '\u00a0$1'); if (n === undefined) n = t.length;
    if (!inked.parentNode) bubble.append(inked, blank);
    if (words !== t) { words = t; cap.textContent = t; }
    inked.textContent = t.slice(0, n); blank.textContent = t.slice(n);
  }
  // On a phone the card fills the screen and the speaker is out of sight, so what it says is kept at the bottom.
  function caption() {
    var on = narrow.matches && post === 'low' && box.inView && !pit.inView && !!words;
    if (on) { var k = keep.getBoundingClientRect(); cap.classList.toggle('up', !!k.height && k.bottom > innerHeight - 110 && k.top < innerHeight); }   // never over the Save button: then it goes to the top
    if (cap.hidden === on) cap.hidden = !on;
  }
  function aloud(text) { heard.textContent = text; }
  function label() {
    var t = mode === 'auto' ? 'Pause' : mode === 'yours' && !queue.length && !line ? 'Back in ' + Math.ceil(idle / 1000) : 'Resume';
    var does = mode === 'auto' ? 'Pause the talk' : t === 'Resume' ? 'Resume the talk' : 'Keep the talk paused';   // written only when they change: this runs 25 times a second
    if (stop.textContent !== t) stop.textContent = t; if (stop.getAttribute('aria-label') !== does) stop.setAttribute('aria-label', does);
    if (box.dataset.mode !== mode) { box.dataset.mode = mode; if (show.hold) show.hold(mode === 'paused'); }
  }
  var waited = 0;
  function start(l) { line = l; typed = 0; rest = l.hold; waited = 0; if (l.go) l.go(); host.classList.add('talk'); put(l.say, 0); if (still) { typed = l.say.length; put(l.say); } }
  function tick(ms) {
    if (line) {
      if (typed < line.say.length) { typed = Math.min(line.say.length, typed + ms / 30); put(line.say, Math.ceil(typed)); if (typed >= line.say.length) host.classList.remove('talk'); }
      else if ((rest -= ms) <= 0) line = null;
      spent += ms;
    } else if (queue.length && mode !== 'paused') {
      if (show.loading && show.loading() && waited < 4000) waited += ms; else start(queue.shift());   // not over "Unpacking"
    } else if (mode === 'auto') next();
    else if (mode === 'yours') {
      if (held || show.busy() || keyed(document.activeElement)) idle = Math.max(idle, 8000); else idle -= ms;
      if (idle <= 0) resume();
    }
    if (mode === 'auto') show.progress(Math.min(1, spent / whole)); label();
  }

  // ---- taking over
  function yours(quip) {
    if (mode !== 'paused') { if (mode === 'auto') { queue = []; start(say(quip || pick(YOURS), 900)); } mode = 'yours'; idle = show.kind() === 'game' ? 10000 : 8000; show.progress(0); }
    label();
  }
  function onTab(k) {
    part = 0;
    if (mode === 'paused') { at = k; fresh = false; put(LINES[list[k].id](items(k)[0])[0]); return; }
    mode = 'yours'; idle = 8000; at = k; slide(k, 0, [pick(SKIP)]); queue.forEach(function (l, n) { if (n === 1) l.go = function () { walk(spots[strolls++ % spots.length]); }; }); show.progress(0); label(); }
  show.onpick = function (k, j) {
    if (j === undefined) return onTab(k);
    var lines = LINES[list[k].id](items(k)[j]); at = k; part = j;
    if (mode === 'paused') { fresh = false; put(lines[0]); return; }
    yours(); queue = lines.map(function (t) { return say(t); }); line = null;
  };
  function own(e) { return !!e.target.closest('.pull') || !e.target.closest('#kinds, .set, .tray, #pause'); }   // a chip speaks for itself through onpick
  box.addEventListener('pointerdown', function (e) { if (own(e) && (e.pointerType !== 'touch' || e.target.closest('.game'))) { held = true; yours(); } });
  box.addEventListener('pointerup', function (e) { if (own(e)) yours(); });
  ['pointerup', 'pointercancel'].forEach(function (n) { addEventListener(n, function () { held = false; }); });
  box.addEventListener('pointermove', function (e) { if (mode === 'yours' && e.pointerType === 'mouse') idle = Math.max(idle, 5000); });
  box.addEventListener('keydown', function (e) { if (own(e) && e.key !== 'Tab') yours(); });
  box.addEventListener('focusin', function (e) { if (mode === 'auto' && keyed(e.target)) yours(); });
  box.addEventListener('scroll', function (e) { if (e.target.closest && e.target.closest('.stage')) yours(); }, true);
  stop.onclick = function () {
    // While it counts down ("Back in 5") a press keeps it paused; a second one starts it again.
    if (mode === 'auto' || mode === 'yours' && !queue.length && !line) pause(); else resume();
    label();
  };

  // ---- heckling
  function reply(text) { var l = say(text, 1700); l.heckle = true; if (mode === 'auto' && line && !line.heckle) { queue.unshift(say(line.say, line.hold)); whole += cost(line); } line = null; whole += cost(l); start(l); aloud(text); if (mode === 'yours') idle = Math.max(idle, 5000); }
  function shout(text) {
    var head = heads[Math.floor(heads.length * (.3 + .4 * Math.random()))], s = document.createElement('span'); s.textContent = text; s.className = 'shout'; head.appendChild(s); setTimeout(function () { s.remove(); }, 1500); return head;
  }
  function hurl(from) {
    var a = from.getBoundingClientRect(), b = body.getBoundingClientRect(), o = document.createElement('div'); if (still || !o.animate) return hit();
    o.className = 'hurled'; document.body.appendChild(o);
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
    reply(what === 'gzip' ? rival(items(Math.max(at, 0))[part] || items(Math.max(at, 0))[0], list[Math.max(at, 0)].id) : pick(HECKLE[what]));
  });
  body.onclick = function () { reply(pick(POKE)); if (window.pithSplash) { var r = body.getBoundingClientRect(); window.pithSplash(r.left + r.width / 2, r.top + 20); } };

  // ---- curtain up
  var seen = false, last = 0;
  drawn(0); addEventListener('scroll', stand, { passive: true }); addEventListener('resize', stand); stand(); walk(.06);
  var beat = 0;
  function run() {
    var on = seen && !document.hidden;
    if (on && !beat) { last = performance.now(); beat = setInterval(function () { var t = performance.now(), ms = Math.min(120, t - last); last = t; if (!sheet.complete) return; drawn(t); tick(ms); caption(); }, 40); }
    else if (!on && beat) { clearInterval(beat); beat = 0; caption(); }
  }
  document.addEventListener('visibilitychange', run);
  if ('IntersectionObserver' in window) { var io = new IntersectionObserver(function (es) { es.forEach(function (e) { e.target.inView = e.isIntersecting; }); seen = box.inView || pit.inView; run(); caption(); }, { threshold: .05 }); io.observe(box); io.observe(pit); } else { seen = true; run(); }
  var want = list.map(function (d) { return '#' + d.id; }).indexOf(location.hash);
  if (mode === 'auto') slide(Math.max(0, want), 0, HELLO.slice()); else { at = Math.max(0, want); put(HELLO[0]); label(); }
  show.open(Math.max(0, want), 0);
})();
