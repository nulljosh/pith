# 11. Trust

A compressor that is a little too big is a disappointment. One that gives back the wrong file is a disaster, and you may not find out for years. This chapter is about being sure.

## A checksum

<!-- index: checksum; CRC => checksum; damage -->

Disks fail and downloads stop halfway. A single flipped bit in a packed file is worse than in a plain one, because every guess after it goes wrong.

So pith keeps a **checksum**: a short number worked out from every byte of the original. The one it uses is called CRC-32. After unpacking, it works the number out again. If even one bit is different, the two numbers will not match.

Let's break something. Save this as `flip.py`. It flips one bit in the middle of a packed file.

```python flip.py
data = bytearray(open("LICENSE.pith", "rb").read())
data[1700] ^= 1
open("bad.pith", "wb").write(data)
```

```session
$ pith c LICENSE LICENSE.pith
$ python3 flip.py
$ pith d bad.pith out.txt; echo "exit code $?"
pith: corrupt block
exit code 1
$ test -e out.txt || echo "there is no out.txt"
there is no out.txt
```

Pith refused, said so with an exit code that a script can check, and left nothing behind that looks like a good file.

## Check before you hand it over

<!-- index: blocks; streaming; checksum > for each block -->

Pith works through a big file in **blocks** of 16 MiB, a few at a time, so the file can be bigger than the computer's memory. That raises a question. If the checksum is at the end, you have handed over gigabytes before you find out that something was wrong at the start.

So each block carries its own check, and a block is proved right before any of it is let out. There is a small twist. The check does not start over with each block. It carries on from the one before.

```python
from zlib import crc32

parts = [b"start in ", b"the ", b"middle"]
check = 0
for part in parts:
    check = crc32(part, check)
    print(f"{part!r:<14} {check:08x}")
print(f"{'all at once':<14} {crc32(b''.join(parts)):08x}")
```

```output
b'start in '   4760e030
b'the '        74b55af0
b'middle'      80e5aa98
all at once    80e5aa98
```

Each number covers everything so far. If somebody swaps two blocks, or drops one, the next number will not fit, even though every block is perfect by itself.

![A pith file. Each check covers everything up to the end of its block.](art/file.svg)

## The one we nearly missed

<!-- index: end mark -->

Look at the end of that drawing. After the last block there is an end mark, and the last check once more. Why say it twice?

In the first version of this layout, it was not there. Every test passed. Then a review asked a simple question: what if the *last* block goes missing, and the end mark stays? Every block that is left fits the one before it. The end mark says all is well. Pith would have handed back a file with its end cut off, and called it a success.

The fix was four bytes. It was found the evening the format was to be frozen, which is the last evening it could have been.

There is a lesson in that beyond this one bug. The tests had checked for damage in hundreds of ways, and every one of them was a way somebody had thought of.

## Try to break it

<!-- index: testing -->

What pith's tests do, every time anything changes:

- pack and unpack all sorts of data, from nothing at all to a file with one letter repeated, and compare every byte
- flip bits all over a packed file and make sure that no wrong byte ever comes out
- cut files short, add bytes at the end, swap blocks and drop them
- feed it a tiny file that claims to hold gigabytes

Before a release, all of it runs again in slow builds that watch for any touch of memory that is not ours, any number that overflows, and any two threads in the same place. And every size given for a file packed with pith, here and in the paper at the back, is from a real file that was unpacked and compared with the original.

## A promise

<!-- index: format, frozen; frozen files -->

Until version 10, every release of pith could change how files are laid out, and several did. That is fine for an experiment and no good for something you keep.

Version 10 froze the format. A file packed with it will open in every version that comes after. To hold us to that, the project keeps thirteen small packed files, covering every kind of block there is, and the tests open them all. Nobody is allowed to make them again. If one of them stops opening, it is the program that is wrong.

> **Try it yourself**
> 1. Flip a bit in the first five bytes of a packed file. What does pith say? Why is it a different message?
> 2. A CRC catches accidents. Would it catch someone changing a file on purpose?
> 3. Work out where the four bytes at the end of `LICENSE.pith` are, and check them against `crc32` of `LICENSE`. They are stored low byte first.
