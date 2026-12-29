<picture><source media="(prefers-color-scheme: dark)" srcset="brand/orange-dark.gif"><img src="brand/orange.gif" width="640" alt="A 3D orange of 1.22 MB squeezed down to 119 KB, then back again"></picture>

# pith

[![tests](https://img.shields.io/github/actions/workflow/status/nulljosh/pith/test.yml?label=tests)](https://github.com/nulljosh/pith/actions) ![license](https://img.shields.io/badge/license-Apache%202.0-blue) ![ratio](https://img.shields.io/badge/Canterbury%20corpus-up%20to%208.08x-orange)

Middle-out compression. Pith starts at the middle of a file and works outward both ways at once, guessing each byte from the ones it has just written. Every byte comes back.

| Canterbury corpus | Bytes | Ratio |
|---|---:|---:|
| **pith -s** | 347,739 | 8.08 |
| **pith** | 378,855 | 7.42 |
| xz -6 | 492,276 | 5.71 |
| bzip2 -9 | 542,710 | 5.18 |
| gzip -6 | 731,193 | 3.84 |

Half or better on a public test set for each kind of raw file:

| Kind | Test set | Smaller by | Next to it |
|---|---|---:|---:|
| 3D models | 95 NASA models, one from each folder | **92%** | xz, 74% |
| Tables | `kennedy.xls`, `nci`, `osdb`, `sao` | **84%** | xz, 83% |
| Programs | `mozilla`, `ooffice`, `sum` | **75%** | xz, 72% |
| Raw film | Four standard test clips | **74%** | H.265 lossless, 72% |
| Text | The four books and plays in Canterbury | **74%** | xz, 68% |
| Songs | A minute each of 37 classical works | **70%** | FLAC, 68% |
| Photos | The 24 Kodak photos | **64%** | JPEG XL, 64% |

Those are totals. Single files can do worse: a star catalogue gives up 36%, and loud or noisy music can stay under half. `sh examples/sets.sh` measures the 3D, tables, programs and songs again, and [the whitepaper](docs/whitepaper.md) says where Pith loses.

| Photos (BMP) | Bytes | Smaller by |
|---|---:|---:|
| **pith** | 10,069,853 | 64% |
| JPEG XL, hardest setting | 10,209,936 | 64% |
| WebP, lossless | 11,204,040 | 60% |
| PNG | 15,796,007 | 44% |
| gzip | 17,710,936 | 37% |

The 24 photos of the Kodak test set, 28,312,848 bytes. `examples/pictures.sh` makes the table again. JPEG XL and WebP unpack many times faster than pith.

| Songs (WAV) | Bytes | Smaller by |
|---|---:|---:|
| **pith** | 11,243,515 | 75% |
| FLAC | 12,031,904 | 73% |
| xz | 31,014,412 | 31% |
| gzip | 37,444,794 | 17% |

That is the first minute of four public domain recordings, 45,144,176 bytes: Bach, Haydn, Grieg and Brahms. `examples/songs.sh` makes the table again. A loud or noisy recording shrinks much less, sometimes only by a third. MP3 and MP4 files are packed already and barely shrink. A JPEG loses about a fifth, below.

| Raw film | Bytes | Smaller by |
|---|---:|---:|
| **pith** | 12,564,425 | 74% |
| H.265, lossless | 13,664,472 | 72% |
| H.264, lossless | 13,769,206 | 72% |
| FFV1 | 19,119,000 | 61% |
| gzip | 33,504,138 | 31% |

Four standard test clips, 48,744,380 bytes of frames, against video coders set to lose nothing. `examples/film.sh` makes the table again. This is raw film, not the video a phone records, and the video coders unpack many times faster.

| Packed already | Bytes | With pith |
|---|---:|---:|
| 24 photos of the Kodak set, JPEG | 2,190,039 | 1,740,415 |
| 24 photos of the Kodak set, PNG | 15,394,305 | 10,110,330 |
| a screenshot from a Mac, PNG | 1,709,627 | 753,765 |
| five PNGs from our own page | 374,360 | 150,941 |
| a Word file | 13,093 | 10,252 |
| source code, zipped with `zip -9` | 101,187 | 75,905 |

JPEG, PNG, ZIP, Word and gzip files are opened up, what is inside packed again, and the first file written back byte for byte. Folders of them work the same way. How much comes off depends on the file: PNGs a third to a half, text in a ZIP about a quarter, a JPEG about a fifth. JPEG XL can repack a JPEG exactly too, and got 1,874,675 for the same 24 files; `examples/jpegs.sh` runs both.

It packs 3 to 4 MB a second on one core, 0.8 for programs, about 10 for songs, 3 for pictures (which unpack at 8) and about 1 for film. `-s` makes the smallest file and takes about ten times as long. gzip is still far quicker. On four cores a big file takes about 280 MB of memory to pack and 240 MB to unpack. With eight or more it packs twice as many blocks at once, which is quicker but takes about twice the memory.

Run `brew install nulljosh/tap/pith`, or make it yourself:

```sh
make
./pith                        # browse, pack and unpack on screen
./pith c book.txt book.pith   # add -s for the smallest file
./pith d book.pith book.txt
./pith c photos photos.pith   # a whole folder
examples/bench.sh             # rebuild the table above
sh examples/scan.sh big.file  # time and memory for one big file, there and back
make paper                    # check the results in the whitepaper
```

[The Pith Book](book/book.md) · [Usage](docs/usage.md) · [Whitepaper](docs/whitepaper.md) · [Roadmap](docs/roadmap.md) · [Philosophy](docs/philosophy.md) · [Soul](docs/soul.md) · [Examples](examples)
