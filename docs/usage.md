# Using pith

## Download

Files packed by version 10 open in every later version. Version 10 opens files from later ones unless they were made with `-s`, which needs 11, or hold 3D models, which need 12. Files from before 10 open only with the version that made them.

The [latest release](https://github.com/nulljosh/pith/releases/latest) has the Mac app (macOS 13 or later, Apple silicon and Intel) and a Linux program for x86-64 and arm64 that needs nothing installed.

## Mac app

Drop a file or a folder on the window to pack it, or a `.pith` file to unpack it. Double-clicking a `.pith` file does the same. The result lands beside the original, which is always kept. Build it yourself with `mac/build.sh`.

## Homebrew

```sh
brew install nulljosh/tap/pith                # the command
brew install --cask nulljosh/tap/pith-app     # the Mac app
```

## Debian and Ubuntu

Take the `.deb` for your machine from the [latest release](https://github.com/nulljosh/pith/releases/latest), then:

```sh
sudo apt install ./pith_*.deb
man pith
```

## Arch Linux

Save [linux/PKGBUILD](../linux/PKGBUILD) in an empty folder, then run this there:

```sh
makepkg -si
```

## Build

```sh
make          # builds ./pith
make test     # self-checks, prints PASS or FAIL for each
sudo make install   # into /usr/local, or PREFIX=somewhere else
```

It needs a C++17 compiler and zlib (`zlib1g-dev` on Debian and Ubuntu). zlib is there only so `pith bench` has gzip to compare against.

## On screen

Run `./pith` on its own, or `./pith tui <folder>`. Move with the arrow keys and press Enter to pack a file, unpack a `.pith` file or open a folder. `p` packs the whole folder. Esc stops a job and `q` quits. The original is always kept, and nothing already there is written over.

## Command line

```sh
pith c <in> <out>            # compress a file or a folder
pith d <in> <out>            # decompress
pith r <in> <out>            # save what is whole in a damaged file
pith ls <in> [folder]        # list a packed folder, or one folder in it
pith cat <in> <name>         # print one file from a packed folder
pith bench <files>           # size and speed against gzip -6
```

Use `-` for stdin or stdout, so pith works in a pipe.

3D models need nothing switched on. Pith finds the triangles of an STL or a binary PLY file by looking inside, whatever the file is called, and a file with a model in it needs version 12 to open.

### Folders

```sh
pith c photos photos.pith    # the whole folder in one file
pith d photos.pith photos2   # a folder again; it must not be there already
```

Names, modes, times to the second, links and empty folders all come back. Who owned the files is not stored, and neither are extended attributes. Sockets and devices are left out, with a message, and so is the file being written if it is in there. On a Mac, what comes out of a download is marked as a download, as Finder does.

You can also read a packed folder without unpacking it:

```sh
pith ls photos.pith                          # every name in it
pith ls photos.pith photos/deep              # only what is right inside one folder
pith cat photos.pith photos/notes.txt        # one file, to stdout
```

Names are the ones `ls` prints, starting with the folder's own. Pith opens only the blocks it has to and checks each one it opens, so it does not check the whole archive. It needs a real file, not a pipe.

On Linux, a packed folder can also be shown as a folder that other programs read like any other. It is read-only, and `df` shows how big it is unpacked, with no room free. Build it from the source with libfuse3 installed (`libfuse3-dev` or `fuse3`):

```sh
make pithfs
mkdir photos
./pithfs photos.pith photos    # the files are there to open
fusermount3 -u photos          # done
```

What is inside is a plain tar file, so version 10 or later and any `tar` can open it, and a name ending in `.tar` gives you that file itself:

```sh
pith d photos.pith - | tar xf -
pith d photos.pith photos.tar
```

### Damaged files

```sh
pith r broken.pith saved.txt     # every block that is still whole
pith r photos.pith photos.tar    # a folder comes back as a tar file
tar xif photos.tar               # -i reads on past the gaps
```

`pith d` stops at the first damaged block. `pith r` carries on, and gives back each block it can prove is right. A broken block becomes zeros, so the rest stays in its place. If the damage took the size of a block too, that block is left out and what follows moves up. If the damage wiped out the whole start of a block, the block after it cannot be proven, so it is not given back either.

It says how many blocks came back, and exits with 1 if anything was lost. It never writes over a file that is there, and it cannot read from a pipe. Smaller blocks (`-b 1`) lose less to each bit of damage.

Options:

| Option | What it does |
|---|---|
| `-b <MiB>` | Block size, 1 to 64. Default 16. Bigger blocks pack better, take longer and use more memory; 4 is quicker. For `c` and `bench`. |
| `-s` | The smallest file. About 9 percent smaller on text, and about ten times slower to pack and unpack. For `c` and `bench`. |
| `-t <n>` | Threads, 1 to 256. Default one per core. The output is the same whatever you pick. |

The output is written beside the target and moved into place at the end, so a failed run leaves the old file alone. In a pipe, `pith d` writes a block only after checking it. If it exits with 1, what came out is right but the rest is missing.

Files are read and written a few blocks at a time, so they can be bigger than memory.

Pith exits with 0 on success, 1 on a bad or damaged file, 2 on bad arguments.

## As a library

The codec is header only. Compile with `-pthread`. Include `src/codec.hpp` and call two functions. Both take a thread count as an optional last argument. For data that does not fit in memory, `pack_stream` and `unpack_stream` take a function that reads and one that writes.

```cpp
#include "src/codec.hpp"

std::vector<uint8_t> packed = pith::compress(data, size);
std::vector<uint8_t> back   = pith::decompress(packed.data(), packed.size());
```

`decompress` throws `std::runtime_error` if the input is not a pith file, is cut short, or fails its checksum. See [examples/roundtrip.cpp](../examples/roundtrip.cpp).

### From C, Python, Rust and Swift

`make lib` builds `build/libpith.so`, or `build/libpith.dylib` on a Mac. Each language has one small file in [bindings](../bindings) that calls it, with the same two calls: pack and unpack. They work on bytes in memory and make the same files as the command.

| Language | File | Pack | Unpack | If it fails |
|---|---|---|---|---|
| C | `pith.h` | `pith_pack(data, size, 0, &out, &out_size)` | `pith_unpack(data, size, &out, &out_size)` | gives back the reason, or `NULL` if it worked |
| Python | `pith.py` | `pith.pack(data)` | `pith.unpack(packed)` | raises `pith.PithError` |
| Rust | `pith.rs` | `pith::pack(&data, false)` | `pith::unpack(&packed)` | `Err` with the reason |
| Swift | `Pith.swift` | `try Pith.pack(data)` | `try Pith.unpack(packed)` | throws `PithError` |

For the smallest file, pass 1 in C, `true` in Rust, `smallest=True` in Python or `smallest: true` in Swift. In C, hand the result to `pith_free_bytes` when you are done with it.

Link C, Rust and Swift programs with `-L build -lpith`; Rust needs only the `-L`. Swift also needs `-I bindings`. The program has to find the library when it runs, so put it where your system looks or set an rpath. Python looks in `build`, or wherever `PITH_LIB` says. [tests/bindings.py](../tests/bindings.py) has the full command for each.

## Examples

- [examples/roundtrip.cpp](../examples/roundtrip.cpp): compress and restore a buffer in memory.
- [examples/logs.sh](../examples/logs.sh): pack a folder of logs and compare it with gzip.
- [examples/paq.sh](../examples/paq.sh): size and speed on text next to zpaq and paq8px.
- [examples/shapes.sh](../examples/shapes.sh): size of your own glTF, OBJ and point cloud files next to xz.

## How it works

Read [the whitepaper](whitepaper.md). It covers the algorithm, the file format and the measured results.
