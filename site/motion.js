// Each section rises in as it arrives. The orange in the hero is juice.js.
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
})();
