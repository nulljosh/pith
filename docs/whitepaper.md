# Pith: middle-out compression that actually runs

*December 2026, format version 3*

## Summary

Compressors read a file left to right, so each byte is predicted only from what came before it. Middle-out compression writes a file starting from its middle and works outward, so that every byte is boxed in by bytes already written on both sides of it.

Pith is a lossless compressor built on that idea. It sorts a block so similar bytes sit together, writes the middle byte, then the quarter points, then the eighths, and predicts each byte from its nearest written neighbours to the left and to the right.

On the Canterbury corpus it packs 2,810,784 bytes into 465,197, a ratio of 6.04. On the same files gzip gets 3.84, bzip2 gets 5.18 and xz gets 5.71.

## 1. Why the middle

Most compressors read left to right. When they reach a byte, all they know is what came before it.

Think of filling in a crossword instead. A letter with neighbours on both sides is far easier to guess than a letter at the end of a row. If the byte before a gap is `e` and the byte after it is `e`, the gap is almost certainly `e`. A left-to-right coder sees only the first `e` and has to hedge.

To give every byte two neighbours you have to stop writing in order. Pith writes the middle byte of a block first. Then it writes the bytes a quarter and three quarters of the way along, each halfway between two things already written. Then the eighths. Each pass halves the gap. The last pass writes every second byte, and by then both of its immediate neighbours are known.

## 2. The algorithm

Pith works on blocks of up to 4 MiB by default. Each block goes through four steps.

### 2.1 Sort

The first step is the Burrows-Wheeler transform, the one bzip2 uses. It rearranges the bytes so that bytes followed by similar text end up next to each other. English comes out as stretches like `eeeeaeeeeoeee`. Nothing is lost: the output plus one number is enough to undo it.

After sorting, a byte looks like its neighbours. That is what makes guessing from both sides pay.

Pith builds the transform with SA-IS, a suffix sort that runs in linear time.

### 2.2 Walk the block middle-out

Lay the block on a grid whose centre is the middle byte. Let the stride `s` start at half the grid and halve on every pass.

```
pass 1   s = n/2    .  .  .  .  .  .  .  X  .  .  .  .  .  .  .
pass 2   s = n/4    .  .  .  X  .  .  .  o  .  .  .  X  .  .  .
pass 3   s = n/8    .  X  .  o  .  X  .  o  .  X  .  o  .  X  .
pass 4   s = 1      X  o  X  o  X  o  X  o  X  o  X  o  X  o  X
```

`X` is written in that pass, `o` was written earlier. Within a pass pith goes left to right.

When a byte at stride `s` is written, these bytes are already known:

- on the left, every byte at distance `s`, `2s`, `3s` and so on
- on the right, every byte at distance `s`, `3s`, `5s` and so on

Pith looks at the 24 nearest of them, 16 on the left and 8 on the right.

### 2.3 Predict from both sides

Each byte is written in up to two steps.

**Guess.** Pith takes up to five distinct values from the neighbours, nearest first, and asks of each one in turn: is the byte this? It starts with the 8 nearest, and moves on to the other 16 when those 8 hold fewer than five values. Each question is a single yes or no. In a run of equal bytes the first answer is yes and that is the whole cost, often a hundredth of a bit.

How likely is a yes? Pith keeps six small tables of adaptive estimates and looks one up in each:

| Table | What it is indexed by |
|---|---|
| shape | which of the 5 nearest neighbours equal each other, the pass, and which guess this is |
| mask | which of the 8 nearest neighbours equal this guess, and the pass |
| value | the guessed byte itself, with the shape of the 3 nearest |
| pair | the actual values of the left and right neighbour |
| count | how many of the 8 nearest and how many of the 16 further neighbours equal this guess, and the pass |
| side | the guessed byte with the actual value of one neighbour |

The shape table is where two-sidedness lives. "Left and right agree" and "left and right differ" are different shapes, and pith learns how much each one can be trusted at each stride.

**Spell it out.** If all five guesses miss, pith writes the byte one bit at a time, top bit first. Each bit is predicted from six tables indexed by the bits so far plus: nothing, the left neighbour, the right neighbour, both, the two on the left, and the two on the right.

By now up to five values are known to be wrong, and pith uses that. A seventh table records which way the ruled-out values lie from the current bit. If the last bit could only lead to a ruled-out value, it is not written at all. This one step takes about 1.6 percent off the corpus.

**Blend.** In both steps the estimates are combined by a small mixer. It adds them up in the log-odds domain with one weight each, and after every answer it nudges the weights toward the tables that were right. Tables that help on this file end up trusted and the rest fade.

### 2.4 Write

Each yes or no goes to a binary arithmetic coder, which spends about `log2(1/p)` bits on an answer the model gave probability `p`. A sure thing costs almost nothing and a surprise costs a lot.

The decoder runs the same walk with the same model. At each position it knows the same neighbours the encoder knew, asks the same questions, and reads the answers back. Then it undoes the sort. All of the model is integer arithmetic, so a file packed on one machine unpacks on any other.

## 3. File format

```
file    "PITH"  version (1 byte, currently 3)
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
| alice29.txt | 152,089 | 42,476 | 54,428 | 43,202 | 48,500 |
| asyoulik.txt | 125,179 | 39,361 | 48,922 | 39,569 | 44,544 |
| cp.html | 24,603 | 7,491 | 7,981 | 7,624 | 7,652 |
| fields.c | 11,150 | 2,998 | 3,143 | 3,039 | 3,036 |
| grammar.lsp | 3,721 | 1,225 | 1,246 | 1,283 | 1,300 |
| kennedy.xls | 1,029,744 | 63,078 | 204,016 | 130,280 | 49,124 |
| lcet10.txt | 426,754 | 105,103 | 144,927 | 107,706 | 119,508 |
| plrabn12.txt | 481,861 | 142,903 | 195,286 | 145,577 | 165,420 |
| ptt5 | 513,216 | 46,786 | 56,482 | 49,759 | 42,000 |
| sum | 38,240 | 12,061 | 13,006 | 12,909 | 9,460 |
| xargs.1 | 4,227 | 1,715 | 1,756 | 1,762 | 1,820 |
| **Total** | 2,810,784 | 465,197 | 731,193 | 542,710 | 492,364 |
| **Ratio** | | 6.04 | 3.84 | 5.18 | 5.71 |

What the table says:

Pith is smaller than gzip on all 11 files and smaller than bzip2 on all 11.

Against xz it wins every `.txt` file by 12 to 14 percent and wins the total. It loses three binary files: `kennedy.xls`, `ptt5` and `sum`. xz finds long repeated records at fixed distances, and a sort does not line those up as well.

The model was tuned on these files, so here is a set it was not tuned on. On 14 files of the Calgary corpus, 3,141,622 bytes, pith gets about 804,000 bytes, bzip2 -9 gets 828,347 and xz -6 gets 845,952.

### What the middle costs

This is the part to be honest about. The figures in this part were measured with the version 2 model.

The last pass is where the idea works. On `alice29.txt` the bytes written in the last pass, with a known neighbour on each side, cost about 2.0 bits each. The same model reading left to right spends about 2.2 bits on those same bytes. That is a 9 percent saving on half the file.

The early passes pay it back. A byte written when its nearest neighbours are 64 positions away is nearly a blind guess, and costs 3 to 5 bits. There are few such bytes, but they add up.

Run strictly left to right, the same model would need about 459,000 bytes for the corpus, roughly 4 percent less than middle-out. Information theory says the order should not matter with a perfect model. With a real one, guessing far from any neighbour is harder to learn than guessing next to one.

So the win over bzip2 and xz comes from the two-sided model, and the middle-out order costs a few percent of it back. Closing that gap is the open problem in section 6.

### The first version

Version 1 turned the sorted block into one list of positions per byte value and wrote each list middle element first with binary interpolative coding (Moffat and Stuiver, 2000). It had no probability model at all and reached 608,721 bytes, a ratio of 4.62. Version 2 kept the middle-out order and added the model, for 476,733 bytes at about 2.4 MB a second. Version 3 makes at most five guesses instead of up to 24, stops spending bits on values it has ruled out, and lays its tables out to suit the processor's cache. It is smaller on all 11 files and about 40 percent faster.

### Speed

On a 2017 iMac (Core i5-7500, one thread) pith packs about 3.2 MB a second and unpacks about 3.7. Files over 4 MiB hold more than one block and use every core: on that machine's four cores a 24 MB file packs at about 6 MB a second and unpacks at about 8. gzip and bzip2 are several times quicker, and xz unpacks far faster. Pith does nearly the same work in both directions because the decoder has to run the whole model.

## 5. Limits

Pith is a study of one idea, not a replacement for zstd or xz.

It holds a whole file in memory and uses a little over 100 MB while packing a full block.

Threads work on whole blocks, so a file under 4 MiB still uses one core.

It is slow, and as slow to unpack as to pack.

It is not state of the art. Context mixing compressors such as PAQ and cmix pack text a good deal smaller, at a tiny fraction of the speed.

## 6. What comes next

1. Make the early passes cheaper, so middle-out stops costing 4 percent against left to right.
2. A second mixer layer and a final correction stage, the usual next steps for this kind of model.
3. Models for fixed-width records, which is where xz wins.
4. Stream the input, so a file can be bigger than memory.

## References

- M. Burrows and D. Wheeler, "A Block-sorting Lossless Data Compression Algorithm", Digital SRC Research Report 124, 1994.
- A. Moffat and L. Stuiver, "Binary Interpolative Coding for Effective Index Compression", Information Retrieval 3, 2000.
- G. Nong, S. Zhang and W. H. Chan, "Linear Suffix Array Construction by Almost Pure Induced-Sorting", Data Compression Conference, 2009.
- M. Mahoney, "Adaptive Weighing of Context Models for Lossless Data Compression", Florida Tech technical report CS-2005-16, 2005.
- The Canterbury Corpus, corpus.canterbury.ac.nz.
