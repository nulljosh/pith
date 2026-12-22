# 13. Inside pith

You now know everything pith does. This chapter says where it is, shows the two places where it is quick for a reason, and tells you how to change it.

## Where things are

<!-- index: source code; files, in src -->

The compressor is about 2,000 lines of C++, in `src/`. Every file has a chapter.

| File | What is in it | Chapter |
|---|---|---:|
| `sais.hpp`, `bwt.hpp` | the sort, and the way back | 4 |
| `model.hpp` | estimates, the mixer, the correction, the walk | 5, 6, 7 |
| `coder.hpp` | the writer and the reader | 8 |
| `records.hpp` | finding the shape of a block | 9 |
| `lines.hpp` | sorted lists | 9 |
| `calls.hpp` | calls in programs | 10 |
| `direct.hpp` | the model for programs | 10 |
| `codec.hpp` | blocks, checks and threads | 11 |
| `folder.hpp` | folders | 9 |

The best one to start with is `coder.hpp`. It is short, and you have already written it once.

## One estimate

<!-- index: estimates > in C++; two speeds -->

Here is a chance held at two speeds, as in Chapter 6. Both fit in four bytes, and the count of answers seen is tucked into the low bits of the fast one.

```cpp src/model.hpp
struct Prob {
    ...
    ...
        a += ((target - a) * kTables.rate[n < 28 ? n : 28]) >> 16;
        b += ((target - b) * kTables.rate[n < 4 ? n : 4]) >> 16;
```

The slow one's rate falls until it has seen 28 answers. The fast one stops falling at 4. That is the only difference between them.

Why flip the top bit? Because then an estimate of even odds, never used, is all zeros. The system hands out memory that is already zero, so a big table costs nothing until it is touched.

## Sixty-four bytes at once

<!-- index: window of 64 bytes; bit planes -->

While it spells out a byte, pith wants to know: of the last 64 bytes that began with these bits, how many went on with a 1? The plain way is a loop over 64 bytes, for each bit of each byte. That is a great many loops.

Instead it stores those 64 bytes on their side, like the columns in Chapter 9. One 64-bit number holds the top bit of all of them, the next holds the second bit, and so on, eight numbers in all. Now the question is one line.

```cpp src/model.hpp
const int ones = ones_in(alike & plane[shift]), zeros = alikes - ones;
```

`alike` has a 1 for each byte that has matched so far. `ones_in` counts the 1s in a number. The loop is gone.

## How to make it better

<!-- index: experiments; tuning -->

The way pith got here is not clever. Change one thing, pack the same files, look at the total, and keep it or do not. Some habits help.

**Measure on files you did not tune on.** Pith was tuned on the Canterbury corpus, so it is checked on another set, Calgary. A change that helps one and hurts the other has only learned the test.

**Try taking things out.** Version 7 had 14 tables in its model. Removing each in turn showed that four of them were worth less than 130 bytes apiece over 2.8 million. Version 8 dropped them, added one good one, and came out both smaller and a third quicker.

**Expect to be wrong.** Some things that sounded good and are not in pith:

| Idea | What happened |
|---|---|
| Halving, so most bytes know both neighbours | The first few cost more than the rest saved |
| A shortcut for long runs | 5 percent faster, not worth the code |
| Choosing a shape again for each part of a program | At most 1.7 percent smaller, usually far less |
| One learning speed and one mixer for programs, in place of two | 10 percent faster, 1 percent bigger |
| Guessing the next byte in the small mode, to fetch its tables from memory early | The guess was right 78 percent of the time, and it was 4 percent faster at best |

**Then try the numbers.** Just before version 10, the model for programs was found to be learning too slowly. Letting its weights move four times faster made every program about 1 percent smaller, for nothing. It had been sitting there since the day it was written.

## What it cannot do

<!-- index: limits; speed; PAQ -->

Pith is slow. On a 2017 iMac one core packs 3 to 4 MB a second, and gzip is several times quicker. It is as slow to unpack as to pack, and there xz leaves it far behind. If you pack once and a million people unpack, use something else.

It is not the smallest either. Programs such as PAQ and cmix keep hundreds of guessers and mix them in layers. They get English a good deal smaller, and can spend a day on what pith does in a minute.

And sorting has a ceiling. Leave the sort out of English too, as Chapter 10 does for programs, let one model read the whole block, and give it words and lines to look at. *Alice in Wonderland* drops from 40,165 bytes to 36,765. It also takes about ten times as long. Since version 11 that is a switch: `pith c -s`.

## Where to go next

<!-- index: reading, further -->

- The whitepaper is Appendix B. It has the format to the byte and every measurement.
- Burrows and Wheeler's report from 1994 is short and very readable.
- Matt Mahoney's *Data Compression Explained* is free online, and is the best book there is on the kind of guessing pith does.
- Pith's own source is at github.com/nulljosh/pith. Change something. Run `make test`. See what the total does.

> **Try it yourself**
> 1. In `src/model.hpp`, change a mixer's starting weight or a rate. Build it, and pack the licence. The test for frozen files will now fail. Why?
> 2. Add a context to your own `model.py` that pith does not have. If it wins, tell us.
