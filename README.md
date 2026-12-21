<img src="icon.svg" width="80" alt="Pith logo">

# pith

[![tests](https://img.shields.io/github/actions/workflow/status/nulljosh/pith/test.yml?label=tests)](https://github.com/nulljosh/pith/actions) ![license](https://img.shields.io/badge/license-Apache%202.0-blue) ![ratio](https://img.shields.io/badge/Canterbury%20corpus-4.62x-orange)

Middle-out compression was a joke on a TV show. Nobody could run it.

In Silicon Valley the whole plot hangs on an algorithm that compresses from the middle outward. It makes a great whiteboard scene. It has no code, no file format and no numbers you can check. That's the gap.

Pith is a real compressor that works that way. It sorts a file so equal bytes sit together, lists where each byte appears, and writes every list middle element first. Each number is boxed in by the ones already written on both sides, so it costs fewer bits, and often none.

> Canterbury corpus: 2,810,784 bytes down to 608,721. gzip leaves 731,193.

That's it. That's the whole product.

gzip reads left to right and only knows what came before. Pith is like guessing where the pages of a book fall once you know the middle page: every answer narrows the next question from both ends.

Today it beats gzip and sits a few percent behind bzip2. Next is an adaptive code for the middle values, which is the likeliest way past bzip2. There is no business here, only the paper: [docs/whitepaper.md](docs/whitepaper.md).

Docs: [how to use it](docs/usage.md), [the whitepaper](docs/whitepaper.md), [examples](examples).

```sh
make                       # builds ./pith (C++17, needs zlib for bench only)
make test                  # self-checks and a command line round trip

./pith c book.txt book.pith
./pith d book.pith book.txt
./pith bench book.txt      # size, speed and Weissman score against gzip -6

./pith c -b 16 big.bin big.pith   # 16 MiB blocks (1 to 64, default 4)
cat a.log | ./pith c - - > a.pith # - is stdin or stdout
```
