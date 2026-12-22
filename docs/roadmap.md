# Roadmap

Pith is at 10. Each number below is one idea finished, not a date. The direction: the smallest files a block-sorting compressor can make, at a speed people will wait for, on every machine Joshua uses. Always lossless: what goes in comes back byte for byte.

## Who does what

Every line ends with the Claude model that should do it. Filter with `grep -F '[opus]' docs/roadmap.md`.

- `[fable]` new ground with no map: the model, the order, anything that has to be measured to be believed
- `[opus]` a feature with a clear spec: apps, threads, formats
- `[sonnet]` small fixes, pages, ports, tests
- `[haiku]` one-file changes and runs that only need watching

## Now

- [ ] Speed on one core: 3 to 4 MB a second each way for text, 0.8 for programs. Target 5. A shortcut for long runs was tried and gained only 5 percent `[fable]`
- [x] `/code-review` on `src/`: 7 found, 7 fixed `[opus]`
- [x] Benchmarks: `examples/bench.sh`, a script that fetches the corpus, runs pith, gzip, bzip2 and xz, and writes the table the paper uses `[sonnet]`
- [x] Landing: per-file chart, og.png, version in the footer `[sonnet]`

## Needs Joshua

- [ ] Higgsfield credits, for a painted hero like Plank's `[haiku]`
- [ ] A name for the Mac app in the store, if it goes there `[haiku]`

## The road to 10

- [x] 1. Middle-out lists: sort, one position list per byte, each written middle first. 4.62 on Canterbury
- [x] 2. Two-sided model: every byte guessed from written neighbours on both sides. 5.90, ahead of xz
- [x] 3. Rule out wrong guesses: smaller on every file and 40 percent faster. 6.04, ahead of bzip2 on all 11 files
- [x] 3.1. First tagged release: Mac app, Linux x86-64 and arm64 `[fable]`
- [x] 4.0. Outward walk and a stronger model. 6.55 on Canterbury, 8 percent smaller than 3.1 `[fable]`
- [x] 5.0. Both walks at once: two cores on one block, for 0.13 percent in size `[fable]`
- [x] 6.0. Fixed-width records lined up before the sort: spreadsheets, scans, sound, number tables. 7.37 on Canterbury, ahead of xz on 10 of 11 `[fable]`
- [x] 7.0. Compiled programs, x86 and ARM: 3 to 8 percent smaller `[fable]`
- [x] 8.0. Fewer tables and a quicker window: 4.1 MB a second on one core, from 2.7, and a little smaller. 7.39 `[fable]`
- [x] 9.0. Sorted lists written as changes: words 44 percent smaller, 29 percent under xz `[fable]`
- [x] 9.5. Programs predicted without a sort: 13 to 16 percent under xz, from level with it. 7.41 `[fable]`
- [x] 4. Terminal UI: pick files, watch the passes fill in, see the ratio live `[opus]`
- [x] 5. Threads: one block per core, same bytes out whatever the core count `[opus]`
- [x] 6. Streaming: pipes and files bigger than memory. Done in 9.6 `[opus]`
- [x] 7. Outward from the middle in place of halving gaps: middle-out now costs nothing against left to right `[fable]`
- [x] 8. Mac app: drop a file, watch it shrink. Universal, from GitHub releases `[opus]`
- [x] 9. Two-speed estimates, window counts and a final correction stage. 429,428 on Canterbury, 6.55 `[fable]`
- [x] 10. Format frozen. Files made by 10 open in every later version, tested forever `[opus]`

## The road to 100

- [ ] 12. Silesia and the large Canterbury files in the paper, every number scripted `[sonnet]`
- [x] 15. Large programs and sorted lists, the files xz used to win. Done in 9.0 and 9.5 `[fable]`
- [ ] 20. Linux app and packages: Homebrew tap, deb, a static binary `[opus]`
- [ ] 25. Joshua Tree app: pith as a system archiver on the i386 and Pi builds `[opus]`
- [ ] 30. Archives: many files and folders in one `.pith`, with names, dates and modes `[opus]`
- [ ] 35. Real compression in the browser: the codec in WebAssembly on the landing page `[opus]`
- [ ] 40. Text model: words and case as context. Target alice29.txt under 40,000 `[fable]`
- [ ] 50. Fuzzed: a week of libFuzzer and sanitizers with nothing found `[sonnet]`
- [ ] 60. Bindings: C, Python, Rust and Swift, one test suite across all four `[opus]`
- [ ] 70. Levels: a fast mode near bzip2's speed and a max mode that takes its time `[fable]`
- [ ] 80. Repair: a damaged file gives back every block that is still whole `[opus]`
- [ ] 90. The paper, second edition: every claim reproduced by one command `[opus]`
- [ ] 100. Ahead of every block-sorting compressor on Canterbury, Silesia and enwik8, at 10 MB a second `[fable]`

## The road to 1000

- [ ] 200. Images and audio, still lossless: prediction from neighbouring pixels and samples `[fable]`
- [ ] 300. A proof, machine checked, that unpack(pack(x)) = x for every input `[fable]`
- [ ] 400. SIMD and GPU model, 100 MB a second `[fable]`
- [ ] 500. Learned contexts: the model picks its own tables per file, and still needs nothing shipped `[fable]`
- [ ] 600. Level with PAQ-class compressors on text, at a hundred times their speed `[fable]`
- [ ] 700. An RFC-style format spec and a second, independent implementation that agrees byte for byte `[opus]`
- [ ] 800. In the package managers people already have, installed with one word `[sonnet]`
- [ ] 900. A filesystem layer: a folder that is always packed and reads like any other `[opus]`
- [ ] 1000. On the Large Text Compression Benchmark's first page, with the order still starting in the middle `[fable]`

## Landing

Compared with plank.jaybulb.com and keyrate, and with the zstd and Ghostty pages.

| Gap | Who has it | Size | Status |
|---|---|---|---|
| A demo of it running, in the hero | plank, Ghostty | M | done: the 63 byte walk |
| Motion: floating art, parallax, animated footer mark | plank, Joshua Tree | M | open |
| Painted hero art | plank, Joshua Tree | M | drawn in SVG, no painting yet |
| Real compression in the browser | none of them | L | step 35 |
| Per-file chart, not only the total | zstd | S | open |
| Share image (og.png) | plank | S | open |
| Version in the footer | plank | S | open, needs a first release |
