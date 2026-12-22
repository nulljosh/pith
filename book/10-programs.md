# 10. Programs

For nine versions there was one kind of file on which pith could not beat xz: compiled programs, the kind the processor runs. This chapter is how that was turned around.

## A call is a moving target

<!-- index: calls in programs; x86; ARM -->

A program is full of **calls**, instructions that say "go and run that function, then come back". On an Intel processor a call is one byte, `E8`, and then four bytes that say how far away the function is.

How far *from here*. So two calls to the same function hold different numbers, because they are in different places. Any compressor looking for things it has seen before will miss them.

But the packer knows where each call is. It can add the two and write down where the function *is*. Now every call to it looks the same.

```python
import random, struct
from model import price

def calls(code, sign):
    """Distances to places (sign 1), or back again (sign -1)."""
    out, i = bytearray(code), 0
    while i + 5 <= len(out):
        if out[i] == 0xE8:
            number = struct.unpack_from("<I", out, i + 1)[0]
            number = number + sign * (i + 5) & 0xFFFFFFFF
            struct.pack_into("<I", out, i + 1, number)
            i += 5
        else:
            i += 1
    return bytes(out)

random.seed(3)
functions = [random.randrange(0, 60000, 16) for _ in range(20)]
code = bytearray()
for _ in range(1500):
    code += b"\x48\x89" + bytes([random.choice(b"\xc7\xd8\xe5")])
    distance = random.choice(functions) - len(code) - 5
    code += b"\xe8" + struct.pack("<i", distance)

print("as it is  ", len(code))
print("distances ", price(code))
print("places    ", price(calls(code, 1)))
print("undone    ", calls(calls(code, 1), -1) == code)
```

```output
as it is   12000
distances  3186
places     1282
undone     True
```

It is an old trick, and xz has it too, though you have to ask for it. Pith tries it when a block looks like a program, for Intel and for ARM.

> **Note** `calls` steps over all five bytes when it finds a call. If it did not, an `E8` inside one call's number could look like the start of another. Then undoing them in the same order would not bring back the same bytes. Tricks like this are easy to write and easy to get almost right.

## Leave it unsorted

<!-- index: programs > why they are not sorted -->

That made programs smaller, and still only level with xz. The rest took a while to see. The trouble was the sort.

Sorting puts together bytes that come before the same thing, and forgets where they were. In English, that is a fine trade. In a program, position is half the meaning. On ARM every instruction is four bytes, and the third byte of one is best guessed from the third byte of the last, and from whether we are at a third byte at all. After the sort, nobody knows.

So since version 9.5, programs skip the sort. They are still walked from the middle outward, both ways at once. But each byte is guessed from the ones written just before it *in the file*, by a bigger model:

- six contexts, each made of a different choice of the last eight bytes, some of them with the position in a group of four
- the last byte alone
- a **match**

<!-- index: match -->

The match is the copying trick from Chapter 3, brought back as a guesser. If the last five bytes were seen before, it looks at what came next that time and bets on it. The longer the two have agreed, the more it is trusted. It does not have to be all or nothing any more. It is one more voice in the mix.

<!-- index: hash tables -->

Six contexts of up to five bytes each could be in billions of states, far too many for a table. So each one is **hashed**: scrambled into a number that picks a slot in a table of fixed size. Two contexts can land in the same slot, so each slot remembers a little of whose it is. When a stranger turns up, the slot that has been used less is wiped and handed over.

## What it was worth

<!-- index: programs > sizes -->

These are real programs from a Mac, and pith's own Linux build.

| Program | Bytes | pith | xz | xz with its call trick |
|---|---:|---:|---:|---:|
| bash, Intel | 638,800 | 225,093 | 272,492 | 253,572 |
| ssh, Intel | 774,688 | 231,400 | 279,740 | 259,140 |
| bash, ARM | 671,392 | 206,069 | 239,000 | |
| pith, Linux | 2,313,504 | 637,487 | 741,392 | 699,996 |

Pith is now 14 to 17 percent under plain xz.

It is not free. Eight guesses go into every bit, from tables too big for the processor to keep close at hand, and every byte is spelled out in full, with no "same again?" to skip the spelling. Programs pack at about 0.8 MB a second on one core, where text runs at 3 or 4. So pith packs a sample both ways, and leaves out the sort only if that saves about 5 percent. Text never pays for it.

> **Try it yourself**
> 1. Give the program 200 functions in place of 20. Does the trick still help as much?
> 2. Before it tries this, pith counts the calls that land somewhere inside the block. Why is that a good way to tell a program from a song?
> 3. Would skipping the sort help on English? The answer is in the last chapter.
