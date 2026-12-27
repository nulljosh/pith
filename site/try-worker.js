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
  wasm = wasm || fetch('pith.wasm?v=12.0.0').then((r) => { if (!r.ok) throw Error('fetch'); return r.arrayBuffer(); }).then((b) => WebAssembly.compile(b));
  const x = (await WebAssembly.instantiate(await wasm, { wasi_snapshot_preview1: { fd_close: none, fd_seek: none, fd_write: none } })).exports;
  if (x._initialize) x._initialize();
  return x;
}
onmessage = async (e) => {
  if (e.data.unpack) {                       // a packed file from demos.js: only unpack it
    try {
      const x = await module(), start = performance.now();
      const bytes = run(x, new Uint8Array(e.data.unpack), (m) => m.unpack());
      postMessage({ id: e.data.id, bytes, seconds: (performance.now() - start) / 1000 }, [bytes.buffer]);
    } catch (err) {
      wasm = undefined;
      postMessage({ id: e.data.id, failed: true });
    }
    return;
  }
  try {
    const bytes = new Uint8Array(await e.data.arrayBuffer());
    const x = await module();
    const start = performance.now();
    const packed = run(x, bytes, (m) => m.pack(0)), seconds = (performance.now() - start) / 1000;
    const back = run(x, packed, (m) => m.unpack());
    let same = back.length === bytes.length;
    for (let i = 0; same && i < bytes.length; i++) same = back[i] === bytes[i];
    postMessage({ same, raw: bytes.length, gzip: await gzip(bytes), seconds, packed }, [packed.buffer]);
  } catch (err) {
    wasm = undefined;
    postMessage({ failed: true });
  }
};
