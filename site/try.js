// The "Try it" section: hands a file to try-worker.js and draws the answer.
(function () {
  var box = document.getElementById('try'), drop = document.getElementById('drop'), pick = document.getElementById('pick');
  var say = document.getElementById('trysay'), bars = document.getElementById('trybars'), save = document.getElementById('trysave');
  var MOST = 8 * 1024 * 1024, worker, link, name = '', busy = false;
  if (!box || typeof WebAssembly === 'undefined' || typeof Worker === 'undefined') { if (box) box.hidden = true; return; }
  function n(v) { return v.toLocaleString('en-US'); }
  function row(cls, label, size, most) {
    var d = document.createElement('div'), b = document.createElement('b'), s = document.createElement('span');
    d.className = cls; d.style.setProperty('--w', Math.max(0.5, 100 * size / most).toFixed(1));
    b.textContent = label; s.textContent = n(size); d.append(b, document.createElement('i'), s); return d;
  }
  function ready(text) { busy = false; drop.classList.remove('busy'); say.textContent = text; }
  function done(e) {
    var r = e.data;
    if (r.failed) return ready('That did not work here. It may be too big for this browser.');
    if (!r.same) return ready('That file did not come back the same, so please tell us about it on GitHub.');
    var size = r.packed.length, most = Math.max(r.raw, size, r.gzip);
    bars.replaceChildren(row('us', 'pith', size, most));
    if (r.gzip) bars.append(row('', 'gzip', r.gzip, most));
    bars.append(row('', 'as it was', r.raw, most));
    bars.hidden = false;
    if (link) URL.revokeObjectURL(link);
    link = URL.createObjectURL(new Blob([r.packed])); save.href = link; save.download = name + '.pith'; save.hidden = false;
    var times = r.raw / size;
    ready(times < 1.02 ? name + ' is already as small as it gets. Photos, music and zip files usually are.'
      : name + ' is ' + times.toFixed(2) + ' times smaller, in ' + (r.seconds < 0.1 ? 'under 0.1' : r.seconds.toFixed(1)) + ' seconds. It was unpacked again and matches.');
  }
  function start(blob, as) {
    if (busy) return;
    bars.hidden = save.hidden = true;
    if (!blob.size) return ready('That file is empty.');
    if (blob.size > MOST) return ready('That one is over 8 MB. The app and the command line take any size.');
    busy = true; name = as; drop.classList.add('busy'); say.textContent = 'Packing ' + as;
    if (!worker) { worker = new Worker('try-worker.js?v=2'); worker.onmessage = done; worker.onerror = function () { worker = null; done({ data: { failed: true } }); }; }
    worker.postMessage(blob);
  }
  pick.onchange = function () { if (pick.files[0]) start(pick.files[0], pick.files[0].name); pick.value = ''; };
  document.getElementById('trypage').onclick = function () {
    fetch(location.pathname).then(function (r) { return r.blob(); }).then(function (b) { start(b, 'this-page.html'); }, function () { ready('The page could not be read again. Try a file.'); });
  };
  if (matchMedia('(hover: none)').matches) say.textContent = 'Any file up to 8 MB.';
  var over = 0;
  drop.addEventListener('dragenter', function (e) { e.preventDefault(); over++; drop.classList.add('over'); });
  drop.addEventListener('dragleave', function () { if (--over <= 0) { over = 0; drop.classList.remove('over'); } });
  drop.addEventListener('dragover', function (e) { e.preventDefault(); });
  drop.addEventListener('drop', function (e) {
    e.preventDefault(); over = 0; drop.classList.remove('over');
    var f = e.dataTransfer.files[0]; if (f) start(f, f.name);
  });
})();
