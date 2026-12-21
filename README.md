<img src="icon.svg" width="80" alt="Pith logo">

# pith

[![tests](https://img.shields.io/github/actions/workflow/status/nulljosh/pith/test.yml?label=tests)](https://github.com/nulljosh/pith/actions) ![license](https://img.shields.io/badge/license-Apache%202.0-blue) ![ratio](https://img.shields.io/badge/Canterbury%20corpus-6.04x-orange)

Middle-out compression. Pith writes the middle byte of a file first, then the quarter points, then the eighths, and guesses each byte from the ones already written on both sides of it.

| Canterbury corpus | Bytes | Ratio |
|---|---:|---:|
| **pith** | 465,197 | 6.04 |
| xz -6 | 492,364 | 5.71 |
| bzip2 -9 | 542,710 | 5.18 |
| gzip -6 | 731,193 | 3.84 |

Lossless, and checked: every file carries a checksum of the original. It packs about 3 MB a second on one core and uses every core on files over 4 MiB. gzip is still far quicker.

**[Download](https://github.com/nulljosh/pith/releases/latest)** the Mac app or a Linux build, or make it yourself:

```sh
make
./pith                        # browse, pack and unpack on screen
./pith c book.txt book.pith
./pith d book.pith book.txt
examples/bench.sh             # rebuild the table above
```

[Usage](docs/usage.md) · [Whitepaper](docs/whitepaper.md) · [Examples](examples)
