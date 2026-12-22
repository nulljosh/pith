# Pith: middle-out compression that actually runs

*December 2026, format version 10*

## Summary

Most compressors read a file from the front. Pith starts in the middle of each block and works outward: to the end, and back to the start. The two walks do not need each other, so they run at the same time.

Pith is lossless. It sorts a block so similar bytes sit together, walks it middle-out, and predicts each byte from the ones it has just written. A small model that learns as it goes turns those predictions into very few bits. Programs are walked the same way but not sorted (2.6).

On the Canterbury corpus it packs 2,810,784 bytes into 379,148, a ratio of 7.41. On the same files gzip gets 3.84, bzip2 gets 5.18 and xz gets 5.71.

## 1. Why the middle

Three orders were built and measured on the way here, each with the best model we could give it.

**Lists.** Version 1 wrote, for each byte value, the list of places it occurs, middle place first. It had no probability model and reached 608,721 bytes on the Canterbury corpus.

**Halving gaps.** Versions 2 and 3 wrote the middle byte, then the quarter points, then the eighths, so that most bytes had a known neighbour on each side. That sounds ideal, and the last pass really is cheap. But the early passes write bytes whose nearest known neighbour is far away, and those are close to blind guesses. They cost more than the last pass saves. Version 3 reached 465,197 bytes.

**Outward.** Versions 4 and up start at the middle and move out one byte at a time, so the bytes just written are always right next door. Nothing is ever a blind guess after the first few. With the same model this order beats halving gaps by about 5 percent.

Going outward gives two walks, and each can have its own model and its own output. That is what the middle is for: two cores can work on one block, packing and unpacking.

## 2. The algorithm

Pith works on blocks of up to 4 MiB by default. Each block goes through five steps.

### 2.1 Get ready to sort

Many files are rows of a fixed width: a spreadsheet, a scan, a sound, an array of numbers. A sort groups bytes by what comes after them, so it cannot see that two bytes share a place in their rows. Pith looks for a width first.

It takes 64 KiB from the middle of the block and, for every width up to 1,024, counts the bytes that are close in value to the byte one width on. In prose no width stands out, and the block is left alone. That check takes about 5 milliseconds. If one does stand out, pith packs a small sample from each half of the block in a few ways and keeps the smallest:

- *columns*: the first byte of every record, then the second of every record, and so on
- *steps*: each byte less the one a record earlier
- as it was, unless one of the others saves at least 2 percent

Compiled programs get a step of their own. A call instruction says how far away its target is, so two calls to one function hold different bytes. If a block has many calls that land inside it, pith tries turning each distance into a place. Calls to one function then look the same. It knows x86 and 64-bit ARM. The idea is an old one, and xz has it as an option. After this step a program skips the sort and goes to the model in 2.6.

Sorted lists get one too. In a list of words, file paths or rising numbers, each line begins like the one above it. So pith writes how many letters to drop from the end of the line above, and then only the letters that are new:

```
apple     0 apple
apply     1 y
apt       3 t
```

It is tried when it would take at least an eighth off a sample. Dropping is counted, not sharing, because in a list that goes up in order the number dropped is nearly always small, whatever the length of the line.

All of these can be undone exactly. The choice is one number at the head of the block.

### 2.2 Sort

Next is the Burrows-Wheeler transform, the one bzip2 uses. It rearranges the bytes so that bytes followed by similar text end up next to each other. English comes out as stretches like `eeeeaeeeeoeee`. Nothing is lost: the output plus one number is enough to undo it.

After sorting, a byte looks like its neighbours. That is what makes guessing from the last few bytes pay.

Pith builds the transform with SA-IS, a suffix sort that runs in linear time.

### 2.3 Walk the block middle-out

Let `m` be the middle byte. One walk goes from `m` to the end, the other from `m-1` back to the start.

```
walk 1                         0  1  2  3  4  5  6  7
walk 2    6  5  4  3  2  1  0
```

Numbers are the order of writing. The second walk moves left, so the bytes behind it are the ones to its right. Each walk keeps its own tables and starts knowing nothing.

At every step the 64 bytes behind the current one are known. The model uses nothing else.

### 2.4 Predict from the bytes just written

Each byte is written in one or two steps.

**Same again?** One yes or no: is this byte the same as the last one? In a run the answer is yes almost every time, and it costs around a hundredth of a bit. Four small tables of adaptive estimates say how likely a yes is:

| Table | What it is indexed by |
|---|---|
| mask | which of the last 8 bytes equal the last one |
| value | the last byte itself, and which of the last 3 equal each other |
| pair | the last two bytes |
| count | how many of the last 8, and of the 16 before them, equal the last one |

**Spell it out.** On a no, pith writes the byte one bit at a time, top bit first. Seven tables predict each bit. Four are indexed by the bits so far plus some of the last three bytes: none, the first, the second, the first and third. The other three carry most of the news:

- *window*: of the last 64 bytes that begin with the bits so far, how many go on with a 1 and how many with a 0
- *recent*: which way the nearest three of those bytes went, and how far back the first is
- *ruled out*: which way the last byte lies from here, because the first step has just said this byte is not that one. If the final bit could only lead to it, that bit is not written at all

The last 64 bytes are kept as eight 64-bit numbers, one for each bit of a byte. Counting the bytes that begin a certain way is then one AND and one count of set bits, not a loop over 64 bytes.

Version 7 had 14 tables. Taking each one out in turn showed that four of them saved less than 130 bytes apiece on the whole corpus, so they went.

**Two speeds.** Every estimate is kept twice, one that settles as it sees more and one that keeps up with change. Their average is used.

**Blend.** A small mixer combines the estimates. It adds them up in the log-odds domain with one weight each, and after every answer it nudges the weights toward the tables that were right.

**Correct.** The mixer can be too sure or not sure enough. A last table remembers how often answers given with this much confidence turned out right, and pulls the result halfway toward that.

### 2.5 Write

Each yes or no goes to a binary arithmetic coder, which spends about `log2(1/p)` bits on an answer the model gave probability `p`. A sure thing costs almost nothing and a surprise costs a lot.

The decoder runs the same walk with the same model. At each position it knows the same bytes the encoder knew, asks the same questions, and reads the answers back. Then it undoes the sort. All of the model is integer arithmetic, so a file packed on one machine unpacks on any other.

### 2.6 Programs are not sorted

The sort throws away where a byte was. For prose that is a fair trade. In a program it is not, because what an instruction means depends on the bytes just before it. So programs, and any other binary file it helps, skip the sort.

The two walks stay as they are: out from the middle of the block, one to the end and one to the start, each with its own model. What changes is what a guess is based on. Eight estimates are blended for each bit:

- six looked up by hash, each from a different choice of the bytes just written: the last two, the last four, the two before the last, the last and the fourth back with the position in a group of four, the fourth and the eighth back with that position, and the high halves of the last five
- one from the last byte alone
- one from a match: if the last five bytes were seen before, the byte that came next that time is the guess, trusted more the longer the match

Two mixers blend them, one picked by the bits so far and one by the last byte, and their answers are averaged.

This takes about five times as long as sorting, so it has to earn its place. If a sample has the control characters of a binary file, and no step from 2.1 has already helped it, pith packs 64 KiB from each half of the block both ways, or the whole block if it is under 128 KiB, and leaves the sort out only if that saves about 5 percent. Text is never slowed down.

## 3. File format

```
file    "PITH"  version (1 byte, currently 10)
        block*
        0x00    CRC-32 of the original data (4 bytes, little endian)

block   0x01    raw length (4 bytes)  payload length (4 bytes)  payload
        0x02    raw length (4 bytes)  raw bytes

payload what was done before the sort (varint): the record width times 8, plus
        0 nothing, 1 columns, 2 steps, 3 x86 calls, 4 ARM calls, 5 sorted lines, 6 no sort. 3 and 4 are not sorted either
        length after that step (varint), for sorted lines only
        sort index (varint), if it was sorted
        size of the first walk (varint)
        first walk, arithmetic coded: middle to end
        second walk, arithmetic coded: middle back to start
```

A block that will not shrink is stored as is (type 2), so the worst case is 5 bytes of overhead per block plus 10 for the file. Blocks share nothing, so each one can be unpacked alone.

The decoder checks each block header before it unpacks the block. It refuses a length that cannot be real, a block that does not end exactly where it should, extra bytes after the end, and data that fails the CRC. The test suite damages a file 400 different ways and confirms each one is refused.

## 4. Results

Canterbury corpus, sizes in bytes. gzip at level 6, bzip2 at level 9, xz at level 6. Pith with default settings. Every pith number here is a real file that was unpacked and compared with the original.

| File | Size | pith | gzip | bzip2 | xz |
|---|---:|---:|---:|---:|---:|
| alice29.txt | 152,089 | 40,157 | 54,428 | 43,202 | 48,500 |
| asyoulik.txt | 125,179 | 37,096 | 48,922 | 39,569 | 44,544 |
| cp.html | 24,603 | 7,196 | 7,981 | 7,624 | 7,652 |
| fields.c | 11,150 | 2,880 | 3,143 | 3,039 | 3,036 |
| grammar.lsp | 3,721 | 1,169 | 1,246 | 1,283 | 1,300 |
| kennedy.xls | 1,029,744 | 16,760 | 204,016 | 130,280 | 49,124 |
| lcet10.txt | 426,754 | 98,834 | 144,927 | 107,706 | 119,508 |
| plrabn12.txt | 481,861 | 134,519 | 195,286 | 145,577 | 165,420 |
| ptt5 | 513,216 | 28,702 | 56,482 | 49,759 | 42,000 |
| sum | 38,240 | 10,182 | 13,006 | 12,909 | 9,460 |
| xargs.1 | 4,227 | 1,653 | 1,756 | 1,762 | 1,820 |
| **Total** | 2,810,784 | 379,148 | 731,193 | 542,710 | 492,364 |
| **Ratio** | | 7.41 | 3.84 | 5.18 | 5.71 |

What the table says:

Pith is smaller than gzip on all 11 files and smaller than bzip2 on all 11.

Against xz it wins every `.txt` file by 16 to 19 percent and wins the total by 23 percent. The record step decides two files: `kennedy.xls`, a spreadsheet with 13-byte records, went from 49,418 bytes in version 5 to 16,820 in version 6, and `ptt5`, a scan 216 bytes wide, from 44,625 to 28,753. It loses one file, `sum`, a small SPARC program, by 8 percent. With version 9 that was 21.

The model was tuned on these files, so here is a set it was not tuned on. On 14 files of the Calgary corpus, 3,141,622 bytes, pith gets 731,482 bytes, bzip2 -9 gets 828,347 and xz -6 gets 845,952. (One of them, `pic`, is the same scan as `ptt5`.)

Compiled programs, one processor each, taken from macOS 13 and from the Linux build of pith itself. The last column is xz with its own x86 step turned on by hand.

| Program | Size | pith | xz | xz, x86 step |
|---|---:|---:|---:|---:|
| bash, x86 | 638,800 | 227,499 | 272,492 | 253,572 |
| zsh, x86 | 656,768 | 248,632 | 293,956 | 276,104 |
| ssh, x86 | 774,688 | 234,142 | 279,740 | 259,140 |
| bash, ARM | 671,392 | 208,165 | 239,000 | |
| ssh, ARM | 774,352 | 213,008 | 248,608 | |
| pith, Linux x86 | 2,313,504 | 645,872 | 741,392 | 699,996 |

Version 9 sorted these files too, and lost most of the table to xz with its x86 step on. Without the sort, pith is 8 to 10 percent ahead of that, and 13 to 16 percent ahead of plain xz.

Sorted lists were the other thing xz did better, until version 9:

| List | Size | pith 8 | pith 9 | xz |
|---|---:|---:|---:|---:|
| the first 1.5 MB of `/usr/share/dict/words` | 1,500,000 | 489,537 | 275,846 | 390,680 |
| 60,000 numbers, counting up by 7 | 404,570 | 21,538 | 585 | 26,508 |
| 38,432 file paths from macOS | 3,486,889 | 180,354 | 133,516 | 205,400 |

### What the middle costs

The same model, three ways, on the whole corpus (coded bytes only, no headers, before the record step was added):

| Order | Bytes | Cores per block |
|---|---:|---:|
| one walk, left to right | 429,389 | 1 |
| two walks, out from the middle | 429,737 | 2 |
| two halves, both left to right | 430,170 | 2 |

One long walk is 0.08 percent smaller, because its model never starts over. But it cannot be shared between cores. Of the two that can, going out from the middle is the smaller by a hair. The savings over bzip2 and xz come from the model, not from the order. What the order buys is time.

### How it got here

| Version | Order | Bytes | Ratio |
|---|---|---:|---:|
| 1 | position lists, middle first | 608,721 | 4.62 |
| 2 | halving gaps, up to 24 guesses | 476,733 | 5.90 |
| 3 | halving gaps, up to 5 guesses, wrong ones ruled out | 465,197 | 6.04 |
| 4 | outward from the middle, 1 guess, window counts, two speeds, correction | 429,428 | 6.55 |
| 5 | the same, with the two walks independent | 429,997 | 6.54 |
| 6 | the same, with records lined up before the sort | 381,536 | 7.37 |
| 7 | the same, with calls in programs turned into places | 381,536 | 7.37 |
| 8 | fewer tables, one new one, a third less time | 380,388 | 7.39 |
| 9 | the same, with sorted lists written as changes | 380,388 | 7.39 |
| 9.5 | the same, with programs predicted unsorted | 379,148 | 7.41 |

Version 1 used binary interpolative coding (Moffat and Stuiver, 2000).

### Speed

On a 2017 iMac (Core i5-7500, one thread) pith packs the corpus at about 4.1 MB a second and unpacks it at about 4.6. With a second core, one 4 MB block packs in 1.1 seconds in place of 1.7, and unpacks in 0.9 in place of 1.5. The sort is not shared, so it does not reach twice as fast. Programs are much slower, about 0.8 MB a second for each core. Files over 4 MiB hold more than one block and use every core: on that machine's four cores 24 MB of text packs at about 7 MB a second and unpacks at about 8. gzip and bzip2 are several times quicker, and xz unpacks far faster. Pith does nearly the same work in both directions because the decoder has to run the whole model.

## 5. Limits

Pith is a study of one idea, not a replacement for zstd or xz.

It reads and writes a few blocks at a time, so a file can be bigger than memory. Four cores at work on 4 MiB blocks take about 350 MB in all.

A file under 4 MiB uses two cores at most, and the sort uses only one of them.

It is slow, and as slow to unpack as to pack.

It is not state of the art. Context mixing compressors such as PAQ and cmix pack text a good deal smaller, at a tiny fraction of the speed.

## 6. What comes next

1. More speed on one core, for programs above all.
2. The same unsorted model for text, which would be smaller still but five times slower, as a choice.

## References

- M. Burrows and D. Wheeler, "A Block-sorting Lossless Data Compression Algorithm", Digital SRC Research Report 124, 1994.
- A. Moffat and L. Stuiver, "Binary Interpolative Coding for Effective Index Compression", Information Retrieval 3, 2000.
- G. Nong, S. Zhang and W. H. Chan, "Linear Suffix Array Construction by Almost Pure Induced-Sorting", Data Compression Conference, 2009.
- M. Mahoney, "Adaptive Weighing of Context Models for Lossless Data Compression", Florida Tech technical report CS-2005-16, 2005.
- The Canterbury Corpus, corpus.canterbury.ac.nz.
