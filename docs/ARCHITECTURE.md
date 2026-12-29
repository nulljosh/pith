# Architecture

Pith is a lossless file compressor written in C++17. It packs from the middle of a block outward in both directions, guessing each byte with its own models and coding how good the guess was. One codec, held in headers under `src/`, is shared by the command line, the Mac, iPhone and iPad apps, the web page demo, a C library and a Joshua Tree port.

## How it runs

Command line: `pith c` packs, `d` unpacks, `r` recovers the good blocks of a damaged file, `ls` and `cat` look inside a packed folder, `bench` compares, and `tui` opens a terminal screen.

Mac and iPhone apps: SwiftUI screens that call the same C++ through a small bridge. Each file runs as a job on its own thread.

Web: the codec is compiled to WebAssembly and runs in a worker, so files tried on the page stay in the browser.

## The format

A file is a header with a version number, then blocks, then an end mark. Every block carries a running checksum, so it can be checked before its output is released. Older versions stay readable, and new ideas are added as new block kinds. A block is handled by one of several models:

- text and general data is sorted (Burrows-Wheeler), then modelled
- programs and other binaries are modelled without sorting
- the `-s` small mode uses one slower, larger model
- 3D meshes, 16-bit sound, pictures and raw film each have their own
- PNG, ZIP, gzip and JPEG files are opened up, recompressed and rebuilt byte for byte

## Files

| File | What it does |
|---|---|
| `src/codec.hpp` | Container format, block codec, threads and checksums |
| `src/sais.hpp`, `src/bwt.hpp` | Suffix sort and the Burrows-Wheeler transform |
| `src/model.hpp`, `direct.hpp`, `deep.hpp` | The prediction models |
| `src/coder.hpp` | Binary arithmetic coder |
| `src/records.hpp`, `lines.hpp`, `calls.hpp` | Rearrangements for tables, sorted lists and program code |
| `src/mesh.hpp`, `sound.hpp`, `picture.hpp`, `film.hpp` | Coders for each kind of media |
| `src/packed.hpp`, `deflate.hpp`, `jpeg.hpp` | Reopening files that are already compressed |
| `src/folder.hpp`, `look.hpp` | Folders as a tar stream, and reading them in place |
| `src/repair.hpp` | Recovery of every block that can be proven right |
| `src/main.cpp`, `tui.hpp`, `job.hpp`, `files.hpp` | Command line, terminal screen, background jobs, safe file writes |
| `src/mount.cpp`, `mounted.hpp` | `pithfs`, a packed folder shown as a read-only folder on Linux |
| `bindings/` | C, Python, Rust and Swift interfaces |
| `mac/`, `ios/` | The apps and their build, test and release scripts |
| `web/pith.cpp`, `site/` | WebAssembly build of the codec and the landing page |
| `joshuatree/` | Port to the Joshua Tree operating system |
| `docs/format.md`, `tools/unpith.py` | Format description and a second, independent reader written from it |

## Where data lives

Nothing is stored on a server. Output is written where you ask. The sandboxed Mac App Store build saves to Downloads, and the iPhone app saves in its Documents folder. The apps remember one setting, the small mode switch.

## Build and test

`make` builds the `pith` command, `make lib` the shared library. `make test` runs the self checks, command line, folder, terminal screen, binding and format tests. Old packed files in `tests/frozen` must keep opening. `make sanitize` and `make fuzz` look for memory errors.

## Deploy

GitHub Actions runs the tests on Linux (x86 and ARM) and macOS. Publishing a release attaches static Linux builds and a `.deb`. The Mac app is built by `mac/build.sh` and signed by `mac/release.sh`, and the iPhone app is built by `ios.yml`. `web/build.sh` rebuilds `site/pith.wasm`, and `wrangler.toml` deploys the `site/` folder to pith.jaybulb.com.
