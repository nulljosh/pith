<img src="icon.svg" width="80" alt="Pith logo">

# pith

[![tests](https://img.shields.io/github/actions/workflow/status/nulljosh/pith/test.yml?label=tests)](https://github.com/nulljosh/pith/actions) ![license](https://img.shields.io/badge/license-Apache%202.0-blue) ![ratio](https://img.shields.io/badge/Canterbury%20corpus-5.90x-orange)

Middle-out compression. Pith writes the middle byte of a file first, then the quarter points, then the eighths, and guesses each byte from the ones already written on both sides of it.

| Canterbury corpus | Bytes | Ratio |
|---|---:|---:|
| **pith** | 476,733 | 5.90 |
| xz -6 | 492,364 | 5.71 |
| bzip2 -9 | 542,710 | 5.18 |
| gzip -6 | 731,193 | 3.84 |

It is slow, about 2 MB a second.

```sh
make
./pith c book.txt book.pith
./pith d book.pith book.txt
```

[Usage](docs/usage.md) · [Whitepaper](docs/whitepaper.md) · [Examples](examples)
