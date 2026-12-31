# Roadmap

Pith is at 20. Each number below is one idea finished, not a date. The direction: half the size or better for every kind of raw file, always lossless, at a speed people will wait for.

Every line ends with the Claude model that should do it. Filter with `grep -F '[opus]' docs/roadmap.md`.

- `[fable]` new ground with no map: the model, the order, anything that has to be measured to be believed
- `[opus]` a feature with a clear spec: apps, threads, formats
- `[sonnet]` small fixes, pages, ports, tests
- `[haiku]` one-file changes and runs that only need watching

## Next up: speed and memory

The gaps against the best compressors, biggest first:

1. Unpacking. Pith runs its model again to unpack, so it is about as slow as packing: 5 seconds for 41 MB of text and 25 for 51 MB of programs, on four cores of a 2017 iMac. xz and zstd unpack many times faster. Fixing it takes a new kind of block with a cheaper decoder.
2. Packing: 3 to 4 MB a second on one core, 0.3 to 0.4 with `-s`. Bring item 70, the fast mode, forward.
3. Memory: about 280 MB to pack files past 16 MiB and 240 MB to unpack. It was 690 MB until 12.1, which made the sort work in the room it is given; the same change halved the time to pack text on four cores. What is left is one block per core, each with its own model.
4. Ratio: still behind PAQ-class and neural compressors. Last, since each gain costs speed and memory.

Tried in 12.1 and dropped: fetching the model's tables early (no gain) and a second copy of the walk for AVX2 chips (the compiler kept the slow call inside it, so no gain).

## The road to 20

- [ ] 16. An iPhone and iPad app, and the Mac app in the App Store. Both are built and waiting for Apple `[opus]`
- [x] 17. Files that are packed already: open a PNG, a ZIP or a Word file, pack what is inside, and put the first file back byte for byte. The 24 Kodak photos as PNG come out 34 percent smaller, a Mac screenshot more than half, ZIP and Word files about a quarter `[fable]`
- [ ] 18. JPEG, MP3 and MP4. They have thrown away what is easy to pack, so half is out of reach. Take what is left. JPEG is done in 18.0: a fifth off, byte for byte. MP3 and MP4 are still to do `[fable]`
- [x] 19. A 30 GB scan, packed and unpacked from start to finish, with the time and memory written down `[sonnet]`
- [x] 20. Half or better on a public test set for each kind of raw file: 3D, songs, pictures, film, programs, tables and text `[fable]`

Where 20 stands, from the results in [the whitepaper](whitepaper.md). The percent is how much smaller the whole set got.

| Kind | Measured on | Smaller by |
|---|---|---:|
| 3D | The first model in each of the 95 folders of NASA's 3D print models | 92% |
| Tables | The four in the Canterbury and Silesia corpora | 84% |
| Programs | The three in the same two | 75% |
| Film | Four public test clips | 74% |
| Text | The four books and plays in the Canterbury corpus | 74% |
| Songs | The first minute of 37 classical works | 70% |
| Pictures | The 24 Kodak photos | 64% |

That is every total, not every file. A star catalogue, `sao`, gives up 36%, and a loud march 40%. Still open from this: loud and noisy music, and 3D models written as text, where xz is ahead.

## The road to 100

- [ ] 25. Joshua Tree app: pith as a system archiver on the i386 and Pi builds. The Pi packs several files as one, each with the folders in its name, and can list a folder with folders in it, take out one file at a time, or unpack it whole into folders that are there already. Packing and unpacking by folder names is not tried on a Pi yet. Packing a folder by its own name there, making the folders when unpacking and the i386 build are left `[opus]`
- [ ] 30. Text at 5 MB a second on one core, from 3 to 4. A shortcut for long runs was tried and gained only 5 percent. Skipping bookkeeping for a repeated byte, with fewer branches in the coder, gained nothing on text `[fable]`
- [ ] 40. The small mode at 1 MB a second, on every core. Fetching tables early and AVX2 were tried: 4 and 1.5 percent. Packing now shares each block between cores, and what is inside an opened PNG, ZIP or gzip file up to 16 MiB, same bytes out, not timed yet: `PITH_OPTIONS=-s examples/bench.sh silesia` times both ways against this goal. Unpacking still uses one core a block: it needs fewer lookups, so a new kind of block `[fable]`
- [ ] 50. Fuzzed: a week of libFuzzer and sanitizers with nothing found. `make fuzz` runs it, and now also damages what is inside opened PNG, ZIP, gzip and JPEG files, and reads the names in a packed folder. Left: the week itself `[sonnet]`
- [ ] 70. Levels: a fast mode near bzip2's speed `[fable]`
- [ ] 90. The paper, second edition: every claim reproduced by one command. `make paper` now covers every table of results except the MP4 and MP3 rows, and the 30 GB file if the disk has room. Left: a full run of it, those two rows, the six small programs, the single files in section 3, and one walk against two `[opus]`
- [ ] 100. Ahead of every block-sorting compressor on Canterbury, Silesia and enwik8, at 10 MB a second. `examples/bench.sh` says how far there is to go. With eight threads or more, packing now works on four blocks at once where it was two, same bytes out, not timed yet. Left: a full run against bzip3 and bsc on all three, and the rest of the speed `[fable]`

## The road to 1000

- [ ] 200. The rest of 3D: glTF, OBJ, point clouds and the pictures wrapped round them. PNG and JPEG pictures inside a binary glTF are now opened up, not measured yet. Left: the shapes themselves in glTF, OBJ and point clouds. `sh examples/shapes.sh <files>` measures them next to xz `[fable]`
- [ ] 300. A proof, machine checked, that unpack(pack(x)) = x for every input. Begun: `make test` checks one step of the arithmetic coder for every chance a model can give, that steps and program calls are undone, that columns are undone at every width for blocks of up to three whole records, that sorted lines are undone for every list of up to ten bytes of three kinds and every count of letters dropped, and that every number sound and pictures can write is read back. Left: the bytes the coder writes, the models, the sort, columns and sorted lines of any length, the meshes, the rest of sound and pictures and the file around them `[fable]`
- [ ] 400. SIMD and GPU model, 100 MB a second. The models for programs, for `-s` and for pictures and film blend their guesses and learn from the answers side by side, on Intel and ARM, with the same bytes out; the program one, the picture and film one, and learning for `-s` on ARM, are not timed yet. Learning four at a time for text and JPEGs was tried and gained nothing on Intel. Each guess waits for the last answer, so the rest needs a new kind of block, cut into many short walks `[fable]`
- [ ] 500. Learned contexts: the model picks its own tables per file, and still needs nothing shipped `[fable]`
- [ ] 600. Level with PAQ-class compressors on text, at a hundred times their speed. `sh examples/paq.sh` measures how far there is to go, packing and unpacking `[fable]`
- [ ] 700. An RFC-style format spec and a second, independent implementation that agrees byte for byte. Begun: `docs/format.md` and `tools/unpith.py` cover the file, stored, sorted and unsorted blocks, sound and meshes. Left: `-s` blocks, pictures, film, files packed already and JPEG `[opus]`
- [ ] 800. In the package managers people already have, installed with one word. The files for Arch's shared list, the AUR, are in `linux/`. Left: publishing them there, then Homebrew's own list and Debian `[sonnet]`
- [ ] 900. A filesystem layer: a folder that is always packed and reads like any other. On Linux, `make pithfs` shows a packed folder as a read-only one. `tests/mount.py` mounts one and reads it back where libfuse3 is installed. Left: seeing that test pass on a real mount, writing to it, and Mac `[opus]`
- [ ] 1000. On the Large Text Compression Benchmark's first page, with the order still starting in the middle. `examples/bench.sh enwik9` gives the size, times and memory an entry needs. Left: a full run, a small enough total, and sending it in `[fable]`
