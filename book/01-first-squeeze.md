# 1. Your first squeeze

Before we build anything, let's use the real thing.

## Getting pith

<!-- index: installing pith; building pith -->

You need a C++ compiler. On a Mac, typing `xcode-select --install` gets you one. On Linux it is usually called `g++` or `clang`. Then:

```shell
git clone https://github.com/nulljosh/pith
cd pith
make
```

That leaves a program called `pith` in the folder. If you would rather not build it, the Mac app and a Linux program are on the project's releases page.

The sessions in this book type `pith` on its own. If you have not put it on your path, type `./pith`.

## There and back

<!-- index: lossless; unpacking; packing -->

To **pack** a file is to make a smaller one that holds the same thing. To **unpack** it is to get the first one back. Here are both:

```session
$ pith c LICENSE LICENSE.pith
$ pith d LICENSE.pith back.txt
$ cmp LICENSE back.txt && echo "exactly the same"
exactly the same
```

The `c` is for compress and the `d` is for decompress. Pith says nothing when all is well.

`cmp` compares two files byte by byte. That last line matters more than any number in this book. Pith is **lossless**: what comes out is what went in, every bit of it. A photo saved as a JPEG is not like that. It throws away detail it thinks you will not miss. You cannot do that to a contract or a program.

How much smaller did it get?

```session
$ pith c LICENSE LICENSE.pith
$ wc -c < LICENSE | tr -d ' '
11358
$ wc -c < LICENSE.pith | tr -d ' '
3492
```

## Compared with what?

<!-- index: ratio; gzip; bzip2; xz -->

One number means little on its own, so here is the same file through the three compressors most computers already have.

| Program | Bytes | What it does |
|---|---:|---|
| nothing | 11,358 | |
| gzip | 3,975 | finds repeats, gives common letters short codes |
| xz | 3,884 | finds repeats further back, guesses each bit |
| bzip2 | 3,700 | sorts the file, gives common letters short codes |
| pith | 3,492 | sorts the file, guesses each bit from the middle out |

People often give the **ratio**, the old size over the new one. Pith's is 3.25 here. A bigger file gives a model more to learn from, so most files do better than this one.

By the end of Chapter 12 you will have written a compressor in Python that beats every row of this table but the last. It is about 160 lines long.

> **Try it yourself**
> 1. Pack a photo or a song you have. How much smaller does it get? Chapter 2 says why.
> 2. Pack `LICENSE.pith` itself, giving you `LICENSE.pith.pith`. What happens to the size?
> 3. Type `pith` with nothing after it. Pack a file from the screen it opens.
