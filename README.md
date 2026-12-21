<img src="icon.svg" width="80" alt="Pith logo">

# pith

[![tests](https://img.shields.io/github/actions/workflow/status/nulljosh/pith/test.yml?label=tests)](https://github.com/nulljosh/pith/actions) ![license](https://img.shields.io/badge/license-Apache%202.0-blue) ![ratio](https://img.shields.io/badge/Canterbury%20corpus-5.90x-orange)

Middle-out compression was a joke on a TV show. Nobody could run it.

In Silicon Valley the whole plot hangs on an algorithm that compresses from the middle outward. It makes a great whiteboard scene. It has no code, no file format and no numbers you can check. That's the gap.

Pith is a real compressor that works that way. It sorts a file so similar bytes sit together, writes the middle byte, then the quarter points, then the eighths. Each byte is guessed from the nearest ones already written on both sides of it, so a good guess costs almost nothing.

> Canterbury corpus: 2,810,784 bytes down to 476,733. gzip leaves 731,193, bzip2 542,710 and xz 492,364.

That's it. That's the whole product.

gzip reads left to right and only knows what came before. Pith fills in a crossword: a letter with neighbours on both sides is easier than one at the end of a row.

Today it beats gzip, bzip2 and xz on the corpus total. It is slow, about 2 MB a second, and the paper says plainly what the middle-out order costs. Next is making the early passes cheaper. There is no business here, only the paper: [docs/whitepaper.md](docs/whitepaper.md).

Docs: [how to use it](docs/usage.md), [the whitepaper](docs/whitepaper.md), [examples](examples).

```sh
make                       # builds ./pith (C++17, zlib is only for bench)
make test                  # self-checks and a command line round trip

./pith c book.txt book.pith
./pith d book.pith book.txt
./pith bench book.txt      # size, speed and Weissman score against gzip -6

./pith c -b 16 big.bin big.pith   # 16 MiB blocks (1 to 64, default 4)
cat a.log | ./pith c - - > a.pith # - is stdin or stdout
```
