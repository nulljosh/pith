# 12. Build one

You have sorting, a model, and something that writes less than a bit. All that is left is to join them.

![From a file to a packed file, and the chapter for each part.](art/pipeline.svg)

## The last file

<!-- index: middle.py; building a compressor -->

Save this with the others, as `middle.py`.

```python middle.py
import sys
from coder import Reader, Writer
from model import walk
from sorting import sort, unsort

def pack(s):
    mixed, first = sort(s)
    n, middle = len(mixed), len(mixed) // 2
    right, left = Writer(), Writer()
    walk(right, bytearray(mixed), range(middle, n))
    walk(left, bytearray(mixed), range(middle - 1, -1, -1))
    right, left = right.finish(), left.finish()
    head = n, first, len(right)
    head = b"".join(x.to_bytes(4, "big") for x in head)
    return head + right + left

def unpack(packed):
    n, first, size = (int.from_bytes(packed[i:i + 4], "big")
                      for i in (0, 4, 8))
    mixed, middle = bytearray(n), n // 2
    walk(Reader(packed[12:12 + size]), mixed, range(middle, n))
    walk(Reader(packed[12 + size:]), mixed, range(middle - 1, -1, -1))
    return unsort(mixed, first)

if __name__ == "__main__":
    how, source, target = sys.argv[1:]
    data = open(source, "rb").read()
    open(target, "wb").write(pack(data) if how == "c" else unpack(data))
```

That is a middle-out compressor. Try it.

```session
$ python3 middle.py c LICENSE LICENSE.mid
$ python3 middle.py d LICENSE.mid back.txt
$ cmp LICENSE back.txt && echo "exactly the same"
exactly the same
$ wc -c < LICENSE.mid | tr -d ' '
3617
$ cat bits.py sorting.py mixing.py model.py > first.txt
$ cat first.txt coder.py middle.py | wc -l | tr -d ' '
171
```

Here is the table from Chapter 1 again, with a new row.

| Program | Bytes |
|---|---:|
| gzip | 3,975 |
| xz | 3,884 |
| bzip2 | 3,700 |
| **yours** | 3,617 |
| pith | 3,492 |

You wrote something that beats three programs the whole world uses, on this file at least. It is worth stopping to enjoy that.

It is also hundreds of times slower than they are, and it would choke on a file of a few megabytes. Being small is one kind of good. There are others.

## Look at what the reader does

`unpack` starts with a block of zeros and the same two walks. It never sees a table, a weight or a list of which letters are common. None of those are in the file. It builds them, answer by answer, from the bytes it has already worked out, and at every step it has exactly what the packer had.

That is the prettiest part of this whole way of working, and also why unpacking is as slow as packing. The reader has to do all the thinking again.

## What pith adds

<!-- index: pith > compared with middle.py -->

The difference between your program and the real one is not the idea. It is this:

- **Shapes** from Chapters 9 and 10: tables, lists and programs.
- **More guesses**: four contexts for "the same again?" and seven for spelling, each at two speeds, and a correction at the end.
- **The last 64 bytes**: pith can say how many of them began with the bits so far, and which way they went.
- **Whole numbers** only, so files open anywhere.
- **Checks** on every block, and blocks, so files can be any size.
- **Speed**: it is in C++, and both walks really do run at once.

> **Try it yourself**
> 1. Add `steps` to `middle.py`. Try it with widths from 1 to 32, keep the best, and write down which one it was. You will need one more byte in the head.
> 2. Pack something long that you have written. How does it do against gzip?
> 3. Make the two walks run at once with `multiprocessing`. How much time does it save?
> 4. Add a checksum. Then break a packed file and see that you catch it.
