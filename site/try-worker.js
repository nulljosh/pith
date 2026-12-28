// Packs one file with the real compressor, unpacks it again, and compares.
// Nothing here touches the network but the compressor itself.
let wasm;
const none = () => 0;
function run(x, bytes, call) {
  const at = x.room(bytes.length);
  new Uint8Array(x.memory.buffer, at, bytes.length).set(bytes);
  const n = call(x);
  return new Uint8Array(x.memory.buffer, x.result(), n).slice();
}
async function gzip(bytes) {
  if (typeof CompressionStream === 'undefined') return 0;
  const stream = new Blob([bytes]).stream().pipeThrough(new CompressionStream('gzip'));
  return (await new Response(stream).arrayBuffer()).byteLength;
}
async function module() {
  wasm = wasm || fetch('pith.wasm?v=18.0.0').then((r) => { if (!r.ok) throw Error('fetch'); return r.arrayBuffer(); }).then((b) => WebAssembly.compile(b));
  const x = (await WebAssembly.instantiate(await wasm, { wasi_snapshot_preview1: { fd_close: none, fd_seek: none, fd_write: none } })).exports;
  if (x._initialize) x._initialize();
  return x;
}
// A 3D model for demos.js, made ready to draw here so the page does not stop while it is worked out.
// An STL is 80 bytes of header, a count, then 50 bytes a triangle. d is what demos/list.js says about the file.
function mesh(b, d) {
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength), n = v.getUint32(80, true);
  const pos = new Float32Array(n * 9), nor = new Float32Array(n * 9), ink = new Float32Array(n * 9), lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  let i, j, k;
  for (i = 0; i < n; i++) for (j = 0; j < 3; j++) for (k = 0; k < 3; k++) {
    const q = v.getFloat32(84 + i * 50 + 12 + j * 12 + k * 4, true); pos[i * 9 + j * 3 + k] = q;
    lo[k] = Math.min(lo[k], q); hi[k] = Math.max(hi[k], q);
  }
  // The spare two bytes can hold a colour, five bits each. A file without one gets ours.
  const plain = d.ink || [1, .52, .1];
  for (i = 0; i < n; i++) {
    const word = v.getUint16(84 + i * 50 + 48, true), own = word >> 15, grain = d.rock ? .78 + (i * 2654435761 % 997) / 997 * .36 : 1;
    for (j = 0; j < 9; j++) ink[i * 9 + j] = own ? (word >> 10 - 5 * (j % 3) & 31) / 31 : plain[j % 3] * grain;
  }
  // Many files leave the normals blank, so work each one out from its corners.
  for (i = 0; i < n * 9; i += 9) {
    const ax = pos[i + 3] - pos[i], ay = pos[i + 4] - pos[i + 1], az = pos[i + 5] - pos[i + 2], bx = pos[i + 6] - pos[i], by = pos[i + 7] - pos[i + 1], bz = pos[i + 8] - pos[i + 2];
    for (j = 0; j < 9; j += 3) { nor[i + j] = ay * bz - az * by; nor[i + j + 1] = az * bx - ax * bz; nor[i + j + 2] = ax * by - ay * bx; }
  }
  // Corners at the same place share one number. They are matched on the raw bits of their three floats, in a table
  // of our own: writing each place out as text to look it up took a quarter of a second. Minus nought is nought.
  const at = new Uint32Array(pos.buffer.slice(0)), same = new Int32Array(n * 3);
  for (i = 0; i < at.length; i++) if (at[i] === 0x80000000) at[i] = 0; else if ((at[i] & 0x7fffffff) > 0x7f800000) at[i] = 0x7fc00000;
  let room = 16, places = 0; while (room < n * 6) room *= 2;
  const slot = new Int32Array(room).fill(-1);
  for (i = 0; i < n * 3; i++) {
    const x = at[i * 3], y = at[i * 3 + 1], z = at[i * 3 + 2];
    let h = Math.imul(x, 73856093) ^ Math.imul(y, 19349663) ^ Math.imul(z, 83492791); h ^= h >>> 15; h = Math.imul(h, 0x2c1b3c6d); h ^= h >>> 13; h &= room - 1;
    for (;;) {
      const c = slot[h];
      if (c < 0) { slot[h] = i; same[i] = places++; break; }
      if (at[c * 3] === x && at[c * 3 + 1] === y && at[c * 3 + 2] === z) { same[i] = same[c]; break; }
      h = h + 1 & room - 1;
    }
  }
  // Round where it is round, sharp where it is sharp: share a corner's normals unless they point too far apart.
  const sum = new Float64Array(places * 3), sharp = d.rock ? .985 : .72;
  for (i = 0; i < n * 9; i += 3) {
    const L = Math.hypot(nor[i], nor[i + 1], nor[i + 2]) || 1, a = same[i / 3] * 3; nor[i] /= L; nor[i + 1] /= L; nor[i + 2] /= L;
    sum[a] += nor[i]; sum[a + 1] += nor[i + 1]; sum[a + 2] += nor[i + 2];
  }
  for (i = 0; i < n * 9; i += 3) {
    const a = same[i / 3] * 3, M = Math.hypot(sum[a], sum[a + 1], sum[a + 2]) || 1;
    if ((sum[a] * nor[i] + sum[a + 1] * nor[i + 1] + sum[a + 2] * nor[i + 2]) / M > sharp) { nor[i] = sum[a] / M; nor[i + 1] = sum[a + 1] / M; nor[i + 2] = sum[a + 2] / M; }
  }
  if (d.soft) {
    const mix = new Float64Array(places * 4);
    for (i = 0; i < n * 9; i += 3) { const a = same[i / 3] * 4; mix[a] += ink[i]; mix[a + 1] += ink[i + 1]; mix[a + 2] += ink[i + 2]; mix[a + 3]++; }
    for (i = 0; i < n * 9; i += 3) { const a = same[i / 3] * 4; ink[i] = mix[a] / mix[a + 3]; ink[i + 1] = mix[a + 1] / mix[a + 3]; ink[i + 2] = mix[a + 2] / mix[a + 3]; }
  }
  // It turns about the middle of its box, or about a point of its own: a spacecraft spins on its dish, not halfway down a boom.
  const mid = d.mid || [0, 1, 2].map((k) => (lo[k] + hi[k]) / 2);
  let far = Math.hypot(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]) / 2;
  if (d.mid) for (far = 0, i = 0; i < n * 9; i += 3) far = Math.max(far, Math.hypot(pos[i] - mid[0], pos[i + 1] - mid[1], pos[i + 2] - mid[2]));
  return { n, pos, nor, ink, mid, far };
}
onmessage = async (e) => {
  if (e.data.unpack) {                       // a packed file from demos.js: only unpack it, and if it is a model, make it ready
    try {
      const x = await module(), start = performance.now();
      const bytes = run(x, new Uint8Array(e.data.unpack), (m) => m.unpack()), seconds = (performance.now() - start) / 1000;
      const m = e.data.mesh ? mesh(bytes, e.data.mesh) : null;
      postMessage({ id: e.data.id, bytes, seconds, mesh: m }, m ? [bytes.buffer, m.pos.buffer, m.nor.buffer, m.ink.buffer] : [bytes.buffer]);
    } catch (err) {
      wasm = undefined;
      postMessage({ id: e.data.id, failed: true });
    }
    return;
  }
  try {
    const bytes = new Uint8Array(await e.data.arrayBuffer());
    let x = await module(), packed;
    const start = performance.now();
    try {
      packed = run(x, bytes, (m) => m.pack(0));
    } catch (err) {                          // a file it cannot open up stops the module: pack it as it is
      x = await module();
      packed = run(x, bytes, (m) => m.pack_as_is(0));
    }
    const seconds = (performance.now() - start) / 1000;
    const back = run(x, packed, (m) => m.unpack());
    let same = back.length === bytes.length;
    for (let i = 0; same && i < bytes.length; i++) same = back[i] === bytes[i];
    postMessage({ same, raw: bytes.length, gzip: await gzip(bytes), seconds, packed }, [packed.buffer]);
  } catch (err) {
    wasm = undefined;
    postMessage({ failed: true });
  }
};
