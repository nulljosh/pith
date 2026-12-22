# Pith: middle-out compression that actually runs

*December 2026, format version 4*

## Summary

Most compressors read a file from the front. Pith starts in the middle of each block and works outward: first to the end, then back from the middle to the start.

Pith is lossless. It sorts a block so similar bytes sit together, walks it middle-out, and predicts each byte from the ones it has just written. A small model that learns as it goes turns those predictions into very few bits.

On the Canterbury corpus it packs 2,810,784 bytes into 429,428, a ratio of 6.55. On the same files gzip gets 3.84, bzip2 gets 5.18 and xz gets 5.71.

## 1. Why the middle

Three orders were built and measured on the way here, each with the best model we could give it.

**Lists.** Version 1 wrote, for each byte value, the list of places it occurs, middle place first. It had no probability model and reached 608,721 bytes on the Canterbury corpus.

**Halving gaps.** Versions 2 and 3 wrote the middle byte, then the quarter points, then the eighths, so that most bytes had a known neighbour on each side. That sounds ideal, and the last pass really is cheap. But the early passes write bytes whose nearest known neighbour is far away, and those are close to blind guesses. They cost more than the last pass saves. Version 3 reached 465,197 bytes.

**Outward.** Version 4 starts at the middle and moves out one byte at a time, so the bytes just written are always right next door. Nothing is ever a blind guess after the first few. With the same model this order beats halving gaps by about 5 percent.

The two sides are walked one after the other, not in turns. After the sort, nearby bytes behave alike, and jumping between two distant places makes the model forget what it just learned. Taking turns costs about 2 percent.

## 2. The algorithm

Pith works on blocks of up to 4 MiB by default. Each block goes through four steps.

### 2.1 Sort

The first step is the Burrows-Wheeler transform, the one bzip2 uses. It rearranges the bytes so that bytes followed by similar text end up next to each other. English comes out as stretches like `eeeeaeeeeoeee`. Nothing is lost: the output plus one number is enough to undo it.

After sorting, a byte looks like its neighbours. That is what makes guessing from the last few bytes pay.

Pith builds the transform with SA-IS, a suffix sort that runs in linear time.

### 2.2 Walk the block middle-out

Let `m` be the middle byte. Pith writes `m` to the end, then `m-1` back to the start.

```
walk 1    .  .  .  .  .  .  .  0  1  2  3  4  5  6  7
walk 2    14 13 12 11 10 9  8  o  o  o  o  o  o  o  o
```

Numbers are the order of writing, `o` was written in the first walk. The second walk moves left, so the bytes behind it are the ones to its right. Its first few bytes look back across the middle into the first half.

At every step the 64 bytes behind the current one are known. The model uses nothing else.

### 2.3 Predict from the bytes just written

Each byte is written in one or two steps.

**Same again?** One yes or no: is this byte the same as the last one? In a run the answer is yes almost every time, and it costs around a hundredth of a bit. Six small tables of adaptive estimates say how likely a yes is:

| Table | What it is indexed by |
|---|---|
| shape | which of the last 5 bytes equal each other |
| mask | which of the last 8 bytes equal the last one |
| value | the last byte itself, with the shape of the last 3 |
| pair | the last two bytes |
| count | how many of the last 8, and of the 16 before them, equal the last one |
| same | the last byte itself, with the mask |

**Spell it out.** On a no, pith writes the byte one bit at a time, top bit first. Eight tables predict each bit. Six are indexed by the bits so far plus some of the last four bytes: none, the first, the second, the first two, the first and third, the second and fourth. The other two carry most of the news:

- *window*: of the last 64 bytes that begin with the bits so far, how many go on with a 1 and how many with a 0
- *ruled out*: which way the last byte lies from here, because the first step has just said this byte is not that one. If the final bit could only lead to it, that bit is not written at all

**Two speeds.** Every estimate is kept twice, one that settles as it sees more and one that keeps up with change. Their average is used.

**Blend.** A small mixer combines the estimates. It adds them up in the log-odds domain with one weight each, and after every answer it nudges the weights toward the tables that were right.

**Correct.** The mixer can be too sure or not sure enough. A last table remembers how often answers given with this much confidence turned out right, and pulls the result halfway toward that.

### 2.4 Write

Each yes or no goes to a binary arithmetic coder, which spends about `log2(1/p)` bits on an answer the model gave probability `p`. A sure thing costs almost nothing and a surprise costs a lot.

The decoder runs the same walk with the same model. At each position it knows the same bytes the encoder knew, asks the same questions, and reads the answers back. Then it undoes the sort. All of the model is integer arithmetic, so a file packed on one machine unpacks on any other.

## 3. File format

```
file    "PITH"  version (1 byte, currently 4)
        block*
        0x00    CRC-32 of the original data (4 bytes, little endian)

block   0x01    raw length (4 bytes)  payload length (4 bytes)  payload
        0x02    raw length (4 bytes)  raw bytes

payload sort index (varint)
        arithmetic coded bytes of the sorted block, in middle-out order
```

A block that will not shrink is stored as is (type 2), so the worst case is 5 bytes of overhead per block plus 10 for the file. Blocks share nothing, so each one can be unpacked alone.

The decoder reads every block header before it does any work. It refuses a length that cannot be real, a block that does not end exactly where it should, extra bytes after the end, and data that fails the CRC. The test suite damages a file 400 different ways and confirms each one is refused.

## 4. Results

Canterbury corpus, sizes in bytes. gzip at level 6, bzip2 at level 9, xz at level 6. Pith with default settings. Every pith number here is a real file that was unpacked and compared with the original.

| File | Size | pith | gzip | bzip2 | xz |
|---|---:|---:|---:|---:|---:|
| alice29.txt | 152,089 | 40,215 | 54,428 | 43,202 | 48,500 |
| asyoulik.txt | 125,179 | 37,115 | 48,922 | 39,569 | 44,544 |
| cp.html | 24,603 | 7,172 | 7,981 | 7,624 | 7,652 |
| fields.c | 11,150 | 2,886 | 3,143 | 3,039 | 3,036 |
| grammar.lsp | 3,721 | 1,165 | 1,246 | 1,283 | 1,300 |
| kennedy.xls | 1,029,744 | 49,600 | 204,016 | 130,280 | 49,124 |
| lcet10.txt | 426,754 | 98,981 | 144,927 | 107,706 | 119,508 |
| plrabn12.txt | 481,861 | 134,675 | 195,286 | 145,577 | 165,420 |
| ptt5 | 513,216 | 44,584 | 56,482 | 49,759 | 42,000 |
| sum | 38,240 | 11,400 | 13,006 | 12,909 | 9,460 |
| xargs.1 | 4,227 | 1,635 | 1,756 | 1,762 | 1,820 |
| **Total** | 2,810,784 | 429,428 | 731,193 | 542,710 | 492,364 |
| **Ratio** | | 6.55 | 3.84 | 5.18 | 5.71 |

What the table says:

Pith is smaller than gzip on all 11 files and smaller than bzip2 on all 11.

Against xz it wins every `.txt` file by 17 to 19 percent and wins the total. It loses three binary files: `kennedy.xls` by 1 percent, `ptt5` by 6 and `sum` by 21. xz finds long repeated records at fixed distances, and a sort does not line those up as well.

The model was tuned on these files, so here is a set it was not tuned on. On 14 files of the Calgary corpus, 3,141,622 bytes, pith gets about 762,000 bytes, bzip2 -9 gets 828,347 and xz -6 gets 845,952.

### What the middle costs

Nothing, and it saves nothing either. The same model run strictly left to right gives 429,861 bytes for the corpus, against 429,712 middle-out, a difference of 0.03 percent. (Both leave out file headers and come from the last build before release.) Information theory says the order should not matter to a good model, and here it does not.

So the size comes from the model. What the middle gives is a block that opens at its centre, two halves that each start from known ground, and no penalty for it.

### How it got here

| Version | Order | Bytes | Ratio |
|---|---|---:|---:|
| 1 | position lists, middle first | 608,721 | 4.62 |
| 2 | halving gaps, up to 24 guesses | 476,733 | 5.90 |
| 3 | halving gaps, up to 5 guesses, wrong ones ruled out | 465,197 | 6.04 |
| 4 | outward from the middle, 1 guess, window counts, two speeds, correction | 429,428 | 6.55 |

Version 1 used binary interpolative coding (Moffat and Stuiver, 2000).

### Speed

On a 2017 iMac (Core i5-7500, one thread) pith packs about 2.7 MB a second and unpacks about 3. Files over 4 MiB hold more than one block and use every core: on that machine's four cores a 24 MB file packs at about 4.5 MB a second and unpacks at about 5. gzip and bzip2 are several times quicker, and xz unpacks far faster. Pith does nearly the same work in both directions because the decoder has to run the whole model.

## 5. Limits

Pith is a study of one idea, not a replacement for zstd or xz.

It holds a whole file in memory and uses about 100 MB more for each core at work.

Threads work on whole blocks, so a file under 4 MiB still uses one core.

It is slow, and as slow to unpack as to pack.

It is not state of the art. Context mixing compressors such as PAQ and cmix pack text a good deal smaller, at a tiny fraction of the speed.

## 6. What comes next

1. Models for fixed-width records and machine code, which is where xz still wins.
2. A thread for each half of a block, now that the halves barely depend on each other.
3. More speed on one core.
4. Stream the input, so a file can be bigger than memory.

## References

- M. Burrows and D. Wheeler, "A Block-sorting Lossless Data Compression Algorithm", Digital SRC Research Report 124, 1994.
- A. Moffat and L. Stuiver, "Binary Interpolative Coding for Effective Index Compression", Information Retrieval 3, 2000.
- G. Nong, S. Zhang and W. H. Chan, "Linear Suffix Array Construction by Almost Pure Induced-Sorting", Data Compression Conference, 2009.
- M. Mahoney, "Adaptive Weighing of Context Models for Lossless Data Compression", Florida Tech technical report CS-2005-16, 2005.
- The Canterbury Corpus, corpus.canterbury.ac.nz.
