// Footer band: the mark, an orange slice, drawn live on a small canvas the way an old screen would show it.
// Ordered dither turns its shading into dots, every second row is dimmed like a scanline, and a brighter line rolls
// down the picture. The slice turns slowly and rings run out from its middle. Plain 2D canvas, 30 frames a second,
// only while the band is on screen. Reduced motion gets one still frame.
(function () {
  var band = document.querySelector('.word-band'), canvas = band && band.querySelector('canvas');
  if (!canvas) return;
  var ctx = canvas.getContext('2d'), still = matchMedia('(prefers-reduced-motion: reduce)').matches;
  var BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5], CELL = 3, W = 0, H = 0, img = null, ink = [255, 122, 0], seen = false, last = 0;
  function size() {
    W = Math.max(40, Math.round(band.clientWidth / CELL)); H = Math.max(20, Math.round(band.clientHeight / CELL));
    canvas.width = W; canvas.height = H; img = ctx.createImageData(W, H);
    var c = getComputedStyle(band).color.match(/[\d.]+/g); if (c) ink = [+c[0], +c[1], +c[2]];
  }
  function draw(t) {
    var d = img.data, cx = W / 2, cy = H * .56, R = H * .46, seg = Math.PI / 4, rot = t * .25, bar = (t * 14) % (H + 30) - 15;
    for (var y = 0; y < H; y++) {
      var dy = y - cy, line = y & 1 ? .55 : 1, glow = Math.max(0, 1 - Math.abs(y - bar) / 9) * .22;
      for (var x = 0; x < W; x++) {
        var dx = x - cx, r = Math.sqrt(dx * dx + dy * dy), v;
        if (r < R) {
          var a = Math.atan2(dy, dx) + rot, k = r / R;
          if (k > .9) v = .92;                                  // peel
          else if (k > .8 || k < .15) v = .22;                  // pith and the middle
          else {
            var m = ((a % seg) + seg) % seg, edge = Math.min(m, seg - m) * r;   // distance to the nearest membrane
            v = edge < 1.1 ? .18 : .5 + .34 * Math.cos(a - rot - 2.2) + .1 * (1 - k);
          }
        } else {
          var away = r - R;                                     // rings running out from the middle
          v = (.5 + .5 * Math.sin(away * .34 - t * 2.4)) * .6 * Math.exp(-away / (W * .16));
        }
        var on = v + glow > (BAYER[(y & 3) * 4 + (x & 3)] + .5) / 16, i = (y * W + x) * 4;
        d[i] = ink[0]; d[i + 1] = ink[1]; d[i + 2] = ink[2]; d[i + 3] = on ? 255 * line : 0;
      }
    }
    ctx.putImageData(img, 0, 0);
  }
  function frame(ms) {
    if (!seen) return;
    if (ms - last > 32) { last = ms; draw(ms / 1000); }
    requestAnimationFrame(frame);
  }
  size(); draw(0); band.classList.add('live');
  window.addEventListener('resize', function () { size(); draw(performance.now() / 1000); });
  matchMedia('(prefers-color-scheme: dark)').addEventListener('change', function () { size(); });
  if (still) return;
  new IntersectionObserver(function (es) { var was = seen; seen = es[0].isIntersecting; if (seen && !was) requestAnimationFrame(frame); }).observe(band);
})();
