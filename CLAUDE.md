# pith

Middle-out block compressor in C++17. Public repo `nulljosh/pith`, Apache 2.0.

## Layout
- `src/sais.hpp`: suffix array (SA-IS).
- `src/bwt.hpp`: Burrows-Wheeler transform and its inverse.
- `src/records.hpp`: finds fixed-width records and lines them up before the sort.
- `src/mesh.hpp`: 3D meshes (binary STL, PLY triangles): corners numbered, positions and normals guessed, streams packed as blocks. Integer only, own float32, so every machine agrees.
- `src/sound.hpp`: 16-bit WAV. Each sample guessed from the ones before it (fixed weights per 4096 frames, then ones that keep learning), only the miss coded. Unpacking is integer only. A WAV longer than a block carries into the next. `examples/songs.sh` measures it.
- `src/picture.hpp`: BMP (24 and 32 bit), PPM and PGM pixels. Each guessed from the ones around it (a blend of simple guesses, then weights that keep learning), the miss coded with a mix of nine contexts. Integer only, both ways. A tall picture carries into the next block. `examples/pictures.sh` measures it.
- `src/film.hpp`: raw film (YUV4MPEG2). The picture idea with 16x16 motion vectors and the two frames before. Integer only; only the packer searches for motion. `examples/film.sh` measures it.
- `src/packed.hpp`: files that are packed already (PNG, ZIP, gzip, JPEG), taken apart into a recipe and the plain data, and put back byte for byte. Works on any block, so inside a folder too.
- `src/jpeg.hpp`: a JPEG read back into its numbers, those coded with a model of their own, and the same file written again. Baseline and progressive, as libjpeg writes them; anything else is left alone. Integer only; the model is part of the format. `tests/jpeg/` holds small ones of each kind.
- `src/deflate.hpp`: a deflate stream taken apart and rebuilt, and a copy of zlib's match choices: a recipe keeps only where a stream differs. Those choices are part of the format.
- `src/calls.hpp`: the same for x86 and ARM programs, call distances to places. No two calls may overlap, or it cannot be undone.
- `src/lines.hpp`: the same for sorted lists, each line as a change to the one above.
- `src/model.hpp`: the middle-out walk and the model (same as the last byte? if not, spell it out), blended by a mixer. Integer only.
- `src/direct.hpp`: the model for programs and other binary files, which are walked middle-out but not sorted.
- `src/deep.hpp`: the model for `-s`, the small mode: no sort, one model for the whole block.
- `src/coder.hpp`: binary arithmetic coder.
- `src/codec.hpp`: block codec, container format, CRC-32.
- `examples/bench.sh`: fetches the corpus (Canterbury, Silesia, enwik8 or enwik9), compares gzip, bzip2, xz, bzip3, bsc and pith.
- `examples/scan.sh`: packs and unpacks one big file and prints the time and peak memory of each.
- `examples/paq.sh`: size and speed on text against zpaq and paq8px, for item 600 of the roadmap.
- `tools/check-paper.py`: `make paper` runs the tests, then measures the tables in the whitepaper again and fails if a pith size differs. It reads the numbers out of the paper, so keep the table headings and row names.
- `mac/`: the Mac app, SwiftUI over `src/job.hpp`. `mac/build.sh` builds it, `mac/qa.sh` tests it offscreen and leaves pictures in `build/qa`. `mac/attack.sh` drops harmful files on it (`tools/gen-attacks.py`) and must end ALL PASS. `mac/release.sh` signs the download, `mac/appstore.sh` the App Store package (sandboxed, so it saves in Downloads). `mac/gif.sh <folder>` draws the moving screenshot on the landing page.
- `ios/`: the iPhone and iPad app, on `mac/Model.swift`, `mac/Views.swift` (the parts outside `#if os(macOS)`) and `mac/Bridge.cpp`. `sh ios/build.sh` builds it for the simulator (needs Xcode). The store build is made by GitHub (`.github/workflows/ios.yml`) from `ios/project.yml`, then signed here. `ios/Result.swift` is the Before and After screen; `ios/uitests` taps through it, on GitHub.
- `src/job.hpp`: one file packed or unpacked on its own thread, shared by the terminal screen and the apps.
- `src/folder.hpp`: a folder as a marked tar stream and back, cut into blocks where the kind of file changes. Unpacking trusts nothing in it: keep `tests/folder.py` passing.
- `src/look.hpp`: `ls` and `cat`, reading a packed folder where it is, opening only the blocks needed.
- `src/mounted.hpp`: a packed folder read in any order. `src/mount.cpp`: `pithfs`, which shows it as a read-only folder through FUSE (Linux, `make pithfs`; `tests/mount.py` builds and mounts it where libfuse3 is installed, and skips elsewhere).
- `src/tui.hpp`: the terminal screen, plain ANSI. `src/files.hpp`: reads a piece at a time, and writes that only land when they are complete.
- `src/repair.hpp`: `pith r`, every block of a damaged file that can be proven whole. It must never give out a wrong byte.
- `src/main.cpp`: the `pith` command (`c`, `d`, `r`, `ls`, `cat`, `bench`, `tui`). Only `bench` uses zlib.
- `bindings/`: C (`pith.h`), Python, Rust and Swift, all over the library `make lib` builds from `bindings/pith.cpp`. `tests/bindings.py` runs the same cases through all four, each by a small program in `tests/bindings/`. It skips a language with no compiler, and says so.
- `tests/test.cpp`, `tests/cli.sh`, `tests/folder.py`, `tests/mount.py`, `tests/bindings.py`, `tests/tui.py` (drives the screen through a pty), `tests/spec.py`: run with `make test`, print PASS or FAIL.
- `tests/fuzz.cpp`: the libFuzzer target. `make fuzz` runs it for a week (`FUZZ_TIME` in seconds for less), with crashes left in `build/`.
- `docs/format.md`: the file format, RFC style. `tools/unpith.py` is a second reader written to it, sharing no code with `src/`; `tests/spec.py` checks they agree. Keep the three in step.
- `book/book.md`: The Pith Book, a picture book: one idea a page, 80 words at most. `python3 tools/gen-book.py` makes `site/book/index.html`, and `make test` fails if it is stale. `book/plates.json` has the CC0 picture for each page (`tools/gen-plates.py` cuts them).
- `brand/BRAND.md`: colour, Pith Sans (`tools/gen-font.py`), pictures, the drawn orange (`tools/toon.py`; `tools/gen-icon.py` draws the icon with it; needs `build/raster` from `tools/raster.swift`). `site/tokens.css` is the source; copy it to `brand/` and `site/brand/`.
- `linux/deb.sh`: the `.deb`, made by the release workflow. Homebrew is `Formula/pith.rb` and `Casks/pith-app.rb` in `nulljosh/homebrew-tap`: update both after a release. `linux/PKGBUILD` is the Arch package, and `linux/.SRCINFO` the same facts in the form the AUR (Arch's shared package list) asks for: change both together. The release number is in `src/main.cpp`, `mac/Info.plist`, `ios/Info.plist`, `docs/pith.1`, `linux/PKGBUILD` and `linux/.SRCINFO` (twice).
- `web/`: the codec for the landing page. `web/build.sh` makes `site/pith.wasm`: run it when `src/` changes, then `node web/test.mjs <files>`. `site/try.js` and `site/try-worker.js` use it.
- `site/`: the landing page, live with `npx wrangler deploy` from the root. No mascot and nothing flying about: a headline, the demo, the facts. `demos.js` is the demo card, `footer-band.js` the dotted footer, `page.js` the rest. No inline scripts: `site/_headers` forbids them. Bump the `?v=` in `index.html` when one changes.
- `site/demos/`: real packed files, made by `tools/gen-demos.py` (`tools/gen-orange.py`, `gen-wing.py` and `gen-junk.py` draw our 3D models). Every size on the page comes from `list.js`. Public domain or our own only, listed in `SOURCES.md`.
- `docs/whitepaper.md`: the design and the measured results. `docs/roadmap.md`: what is next. `docs/philosophy.md`: what Pith believes. `docs/soul.md`: its character and voice, for any copy or art.

## Rules
- The format is version 11 (release 10), 12 for files made with `-s` (release 11), 13 for files with a mesh block (release 12), 14 for files with a sound block (release 13), 15 for files packed from input that holds a picture (release 14), 16 for film (release 15), 17 for files that hold a PNG, ZIP or gzip file (release 17), 18 for those or a JPEG (release 18), and frozen. Files in `tests/frozen` must open forever: never remake them. A new idea is a new kind of block beside the old ones, with `kVersion` bumped and older versions still read.
- Numbers in the README and whitepaper are measured on the Canterbury corpus (11 files, 2,810,784 bytes). Re-run `./pith bench` on it and update both when the codec changes.
- Say what does not shrink too: MP3 and MP4 stay where they are, and a JPEG only loses about a fifth. Half off is for raw files.
- `tests` does not run by itself on a side branch: `gh workflow run tests --ref <branch>`.
- The decoder must refuse damaged input, never crash. Keep the damage test passing.
- No TV show references anywhere: not in the repo, the site or the GitHub description.
