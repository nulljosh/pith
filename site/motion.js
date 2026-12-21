// Scroll motion: the hero art moves in layers, and each section rises in as it arrives.
// Reduced motion gets a still page with everything visible.
(function () {
  if (matchMedia('(prefers-reduced-motion: reduce)').matches) return;
  document.documentElement.classList.add('js');
  var parts = document.querySelectorAll('.sec, .say, .specs, .story');
  parts.forEach(function (p) { p.classList.add('rv'); });
  document.querySelectorAll('.grid').forEach(function (g) { Array.prototype.forEach.call(g.children, function (t, i) { t.style.setProperty('--i', i); }); });
  if ('IntersectionObserver' in window) {
    var io = new IntersectionObserver(function (es) { es.forEach(function (e) { if (e.isIntersecting) { e.target.classList.add('in'); io.unobserve(e.target); } }); }, { threshold: .12 });
    parts.forEach(function (p) { io.observe(p); });
  } else parts.forEach(function (p) { p.classList.add('in'); });

  var mist = document.getElementById('p-mist'), fruit = document.getElementById('p-fruit'), hill = document.getElementById('p-hill'), copy = document.querySelector('.hero h1');
  var card = document.querySelector('.hero .card'), queued = false;
  function place() {
    queued = false;
    var y = Math.min(window.scrollY, card.offsetHeight);
    if (fruit) fruit.setAttribute('transform', 'translate(0 ' + (-y * .1).toFixed(1) + ')');
    if (mist) mist.setAttribute('transform', 'translate(' + (y * .09).toFixed(1) + ' ' + (-y * .04).toFixed(1) + ')');
    if (hill) hill.setAttribute('transform', 'translate(0 ' + (-y * .03).toFixed(1) + ')');
    if (copy) copy.style.transform = 'translateY(' + (y * .12).toFixed(1) + 'px)';
  }
  window.addEventListener('scroll', function () { if (!queued) { queued = true; requestAnimationFrame(place); } }, { passive: true });
  place();
})();
