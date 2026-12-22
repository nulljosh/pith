// Packs files with site/pith.wasm and with ./pith, and checks that both write
// the same bytes and that the module gives the file back.
// Usage: node web/test.mjs <files>
import fs from "node:fs";
import { execFileSync } from "node:child_process";

const wasm = new WebAssembly.Module(fs.readFileSync(new URL("../site/pith.wasm", import.meta.url)));
const none = () => 0;
const open = () => new WebAssembly.Instance(wasm, {
  wasi_snapshot_preview1: { fd_close: none, fd_seek: none, fd_write: none },
}).exports;
function run(x, bytes, call) {
  const at = x.room(bytes.length);
  new Uint8Array(x.memory.buffer, at, bytes.length).set(bytes);
  const n = call(x);
  return Buffer.from(new Uint8Array(x.memory.buffer, x.result(), n));
}
let failures = 0;
const check = (ok, what) => { console.log((ok ? "PASS " : "FAIL ") + what); if (!ok) failures++; };

for (const file of process.argv.slice(2)) {
  const bytes = fs.readFileSync(file), name = file.split("/").pop();
  for (const small of [0, 1]) {
    const x = open();
    x._initialize?.();
    const start = performance.now();
    const packed = run(x, bytes, (m) => m.pack(small)), ms = performance.now() - start;
    const same = packed.equals(execFileSync("./pith", ["c", ...(small ? ["-s"] : []), file, "-"], { maxBuffer: 1 << 28 }));
    const back = run(x, packed, (m) => m.unpack());
    check(same && back.equals(bytes), `${name}${small ? " -s" : ""}: ${bytes.length} to ${packed.length} in ${ms.toFixed(0)} ms, ${(x.memory.buffer.byteLength / 1e6).toFixed(0)} MB`);
    packed[packed.length >> 1] ^= 4;
    let refused = false;
    try { run(x, packed, (m) => m.unpack()); } catch { refused = true; }
    if (!refused) check(false, `${name}: a damaged file is refused`);
  }
}
process.exit(failures ? 1 : 0);
