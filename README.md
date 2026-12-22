<img src="icon.svg" width="80" alt="Pith logo">

# pith

[![tests](https://img.shields.io/github/actions/workflow/status/nulljosh/pith/test.yml?label=tests)](https://github.com/nulljosh/pith/actions) ![license](https://img.shields.io/badge/license-Apache%202.0-blue) ![ratio](https://img.shields.io/badge/Canterbury%20corpus-up%20to%208.08x-orange)

Middle-out compression. Pith starts at the middle of a file and works outward both ways at once, guessing each byte from the ones it has just written.

| Canterbury corpus | Bytes | Ratio |
|---|---:|---:|
| **pith -s** | 347,739 | 8.08 |
| **pith** | 378,855 | 7.42 |
| xz -6 | 492,276 | 5.71 |
| bzip2 -9 | 542,710 | 5.18 |
| gzip -6 | 731,193 | 3.84 |

Lossless, and checked: every file carries a checksum of the original. It packs 3 to 4 MB a second on one core, or 0.8 for programs, which get a deeper model. It uses two for a small file and four past 16 MiB. `-s` makes the smallest file and takes about ten times as long. gzip is still far quicker.

**[Download](https://github.com/nulljosh/pith/releases/latest)** the Mac app, a `.deb` or a Linux build, run `brew install nulljosh/tap/pith`, or make it yourself:

```sh
make
./pith                        # browse, pack and unpack on screen
./pith c book.txt book.pith   # add -s for the smallest file
./pith d book.pith book.txt
./pith c photos photos.pith   # a whole folder
examples/bench.sh             # rebuild the table above
```

[The Pith Book](https://pith.jaybulb.com/book/) · [Usage](docs/usage.md) · [Whitepaper](docs/whitepaper.md) · [Examples](examples)
