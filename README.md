<picture><source media="(prefers-color-scheme: dark)" srcset="brand/orange-dark.gif"><img src="brand/orange.gif" width="640" alt="A 3D orange of 1.22 MB squeezed down to 119 KB, then back again"></picture>

# pith

Middle-out compression. Pith starts at the middle of a file and works outward both ways at once, guessing each byte from the ones it has just written. Every byte comes back.

| Kind | Test set | Smaller by | Next to it |
|---|---|---:|---:|
| 3D models | 95 NASA models, one from each folder | **92%** | xz, 74% |
| Tables | `kennedy.xls`, `nci`, `osdb`, `sao` | **84%** | xz, 83% |
| Programs | `mozilla`, `ooffice`, `sum` | **75%** | xz, 72% |
| Raw film | Four standard test clips | **74%** | H.265 lossless, 72% |
| Text | The four books and plays in Canterbury | **74%** | xz, 68% |
| Songs | A minute each of 37 classical works | **70%** | FLAC, 68% |
| Photos | The 24 Kodak photos | **64%** | JPEG XL, 64% |

Those are totals; single files can do worse. It is much slower than gzip. [The whitepaper](docs/whitepaper.md) has every table and says where Pith loses.

```sh
brew install nulljosh/tap/pith      # or: make

pith                                # browse, pack and unpack on screen
pith c book.txt book.pith           # add -s for the smallest file
pith d book.pith book.txt
pith c photos photos.pith           # a whole folder
```

[The Pith Book](book/book.md) · [Usage](docs/usage.md) · [Architecture](docs/ARCHITECTURE.md) · [Whitepaper](docs/whitepaper.md) · [Roadmap](docs/roadmap.md) · [Examples](examples)
