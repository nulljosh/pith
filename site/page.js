// The copy button and the middle-out line near the foot of the page.
document.getElementById('copy').onclick = function () {
  var b = this;
  navigator.clipboard.writeText('brew install nulljosh/tap/pith').then(function () { b.textContent = 'Copied'; }, function () { b.textContent = 'Press Cmd C'; })
    .then(function () { setTimeout(function () { b.textContent = 'Copy'; }, 1600); });
};

(function () {
  var LINE = 'start in the middle, then walk out both ways until it is packed', N = LINE.length, mid = N >> 1, cells = document.getElementById('cells'), term = document.getElementById('term'), name = document.getElementById('passname');
  var still = matchMedia('(prefers-reduced-motion: reduce)').matches, timers = [];
  for (var i = 0; i < N; i++) cells.appendChild(document.createElement('i'));
  var el = cells.children;
  var looking = true, owed = false;
  function later(f, ms) { timers.push(setTimeout(f, ms)); }
  function show(i, state) { if (i < 0 || i >= N) return; el[i].textContent = LINE[i] === ' ' ? '\u00b7' : LINE[i]; el[i].className = state; }
  // Off screen or in a hidden tab it does not start over; it does when somebody comes back.
  function again() { if (looking && !document.hidden) run(); else owed = true; }
  function back() { if (owed && looking && !document.hidden) { owed = false; run(); } }
  document.addEventListener('visibilitychange', back);
  function run() {
    timers.forEach(clearTimeout); timers = [];
    for (var i = 0; i < N; i++) { el[i].textContent = ''; el[i].className = ''; }
    name.textContent = 'two walks at once';
    term.textContent = '$ pith c line.txt';
    var gap = still ? 0 : 90, start = still ? 0 : 700;
    later(function () { term.textContent += '\nwalk 1  the middle to the end\nwalk 2  the middle to the start'; }, start);
    for (var k = 0; k < N - mid; k++) (function (k) {
      later(function () {
        show(mid + k - 3, 'done'); show(mid - 1 - k + 3, 'done');
        show(mid + k, 'now'); show(mid - 1 - k, 'now');
        name.textContent = Math.min(N, 2 * (k + 1)) + ' of ' + N + ' bytes';
      }, start + 200 + k * gap);
    })(k);
    var t = start + 200 + (N - mid) * gap + 500;
    later(function () {
      for (var i = 0; i < N; i++) show(i, 'done');
      term.textContent += '\n' + N + ' bytes, each guessed from the ones just written\n\n$ pith c alice29.txt\n152,089 bytes in, 40,165 out\n$ ';
      term.className = 'cursor';
    }, t);
    if (!still) later(again, t + 6000);
  }
  document.getElementById('replay').onclick = function () { term.className = ''; run(); };
  if ('IntersectionObserver' in window && !still) {
    var ran = false;
    new IntersectionObserver(function (es) { looking = es[0].isIntersecting; if (looking && !ran && es[0].intersectionRatio >= .3) { ran = true; run(); } else back(); }, { threshold: [0, .3] }).observe(cells);
  } else run();
})();
