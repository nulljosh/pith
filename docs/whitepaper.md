# Pith: middle-out compression that actually runs

*December 2026*

## Summary

In the TV show Silicon Valley, a startup wins on a made-up algorithm called middle-out. The algorithm does not exist. The idea behind the name does: you can write a file starting from the middle and working outward, and doing so makes every later piece cheaper to write.

Pith is a lossless compressor built on that idea. It sorts a file so that equal bytes sit together, turns it into one list of positions per byte value, and writes each list middle element first. On the Canterbury corpus it packs 2,810,784 bytes into 608,721, a ratio of 4.62. gzip gets 3.84 on the same files, bzip2 gets 5.18 and xz gets 5.71.

It is about 600 lines of C++ with no dependencies in the codec.

## 1. Why the middle

Most compressors read left to right. When they reach a byte, all they know is what came before it.

Now take a sorted list of numbers, say the places where the letter `e` appears in a file. Suppose you already know the list has 9 entries and they all fall between 0 and 99. Write the middle one first, the 5th. It cannot be below 4, because four entries have to fit under it. It cannot be above 95, because four have to fit over it. So it lies in a range of 92 values and costs about 6.5 bits.

Say it was 40. Now the four entries below it live between 0 and 39, and the four above live between 41 and 99. Write the middle of each half, then the middle of each quarter. Every number you write is boxed in from both sides by numbers already written.

The payoff comes when the boxes get tight. If three entries are known to fit between 41 and 43, they must be 41, 42 and 43. They cost zero bits. A left-to-right coder never gets that for free, because it never knows what is coming on the right.

This method is called binary interpolative coding. Moffat and Stuiver published it in 2000 for search engine indexes. Pith uses it to compress whole files.

## 2. The algorithm

Pith works on blocks of up to 4 MiB. Each block goes through three steps.

### 2.1 Sort the block

The first step is the Burrows-Wheeler transform, the same one bzip2 uses. It rearranges the bytes so that bytes followed by similar text end up next to each other. English text comes out as long stretches like `eeeeaeeeeoeee`. Nothing is lost: the rearrangement can be undone from the output plus one number.

Pith builds the transform with SA-IS, a suffix sorting method that runs in linear time, so a block of all zeros costs the same as a block of noise.

### 2.2 Turn the block into lists

After sorting, the block is described by one list per byte value: the positions where that byte appears. Because of step one, these positions bunch together into runs, which is exactly the case middle-out coding likes.

Pith takes byte values in order from most common to least common. For each one it writes the position list, then deletes those positions from the block and closes the gaps. The next byte value is coded in the smaller block that remains. Two things follow.

Removing the common byte pulls the others closer together, so their runs get longer.

The last byte value costs nothing at all. Once every other byte is placed, the rest are the leftovers.

### 2.3 Write each list middle-out

Each list is written as in section 1. For a list of `m` positions in the range `lo` to `hi`, the middle element at index `m/2` must lie between `lo + m/2` and `hi - (m - 1 - m/2)`. Pith writes its offset in that range, then does the same for the left half and the right half.

The offset is written in a minimal binary code. If the range has 5 values, three of them get 2 bits and two get 3 bits. Pith gives the short codes to the centre of the range, since a middle element is more likely to land near the centre than at the edge.

There is no probability model, no arithmetic coder and no Huffman tree. The only things the decoder needs are the count of each byte value and the bit stream.

### 2.4 Decoding

The decoder runs the same steps backward. It starts with a list of free slots, one per byte of the block. For each byte value it reads the position list middle-out, fills those slots, and drops them from the free list. The leftover slots take the last byte value. Then it undoes the sort.

## 3. File format

```
file    "PITH"  version (1 byte, currently 1)
        block*
        0x00    CRC-32 of the original data (4 bytes, little endian)

block   0x01    raw length (4 bytes)  payload length (4 bytes)  payload
        0x02    raw length (4 bytes)  raw bytes

payload sort index (varint)
        coding order (1 byte)
        number of byte values minus one (1 byte)
        byte value and its count (varint), one pair per value, in coding order
        bit stream of position lists, most significant bit first
```

A block that will not shrink is stored as is (type 2), so the worst case is 5 bytes of overhead per block plus 10 for the file.

The decoder checks every length and range it reads and checks the CRC at the end. The test suite damages a file 3,000 different ways and confirms each one is refused.

## 4. Results

Canterbury corpus, sizes in bytes. gzip at level 6, bzip2 at level 9, xz at level 6. Pith with default settings.

| File | Size | pith | gzip | bzip2 | xz |
|---|---:|---:|---:|---:|---:|
| alice29.txt | 152,089 | 45,656 | 54,428 | 43,202 | 48,500 |
| asyoulik.txt | 125,179 | 41,799 | 48,922 | 39,569 | 44,544 |
| cp.html | 24,603 | 8,924 | 7,981 | 7,624 | 7,652 |
| fields.c | 11,150 | 4,040 | 3,143 | 3,039 | 3,036 |
| grammar.lsp | 3,721 | 1,579 | 1,246 | 1,283 | 1,300 |
| kennedy.xls | 1,029,744 | 181,554 | 204,016 | 130,280 | 49,124 |
| lcet10.txt | 426,754 | 114,509 | 144,927 | 107,706 | 119,508 |
| plrabn12.txt | 481,861 | 146,455 | 195,286 | 145,577 | 165,420 |
| ptt5 | 513,216 | 46,950 | 56,482 | 49,759 | 42,000 |
| sum | 38,240 | 15,174 | 13,006 | 12,909 | 9,460 |
| xargs.1 | 4,227 | 2,081 | 1,756 | 1,762 | 1,820 |
| **Total** | 2,810,784 | 608,721 | 731,193 | 542,710 | 492,364 |
| **Ratio** | | 4.62 | 3.84 | 5.18 | 5.71 |

What the table says:

On English text pith beats gzip by 15 to 25 percent and beats xz. It lands within about 6 percent of bzip2, which uses the same sort but follows it with a tuned run-length and Huffman stage.

On `ptt5`, a fax image made of long runs, pith beats bzip2. Long runs are where zero-bit ranges show up most.

On files under about 40 KB pith loses to all three. The table of byte counts is a fixed cost, and the plain binary code has no chance to adapt in so little data.

On `kennedy.xls` everything loses to xz, which can match the long repeated records that a 4 MiB sort only partly lines up.

### Coding order

Coding rare bytes first gives 627,430 bytes in total against 608,721 for common bytes first, so common first is the default. Rare first wins by a fraction of a percent on plain text and loses badly on binary files. The `-r` flag keeps it available.

### Speed

On a 2017 iMac (Core i5-7500, one thread) pith packs at roughly 5 to 10 MB a second and unpacks a little faster. gzip is several times quicker. Most of the time goes to the suffix sort and to closing gaps after each byte value.

### Weissman score

The show also made up a score, and unlike the algorithm it has a real formula, written for the show by Tsachy Weissman and Vinith Misra at Stanford:

```
W = (r / r_ref) * (log T_ref / log T)
```

where `r` is the compression ratio, `T` is the time taken, and the reference here is gzip level 6. A score over 1 beats the reference. `pith bench` prints it for every file. Pith scores 1.08 to 1.26 on the files over 100 KB and 0.63 to 0.84 on the small ones. The score depends on the unit of time, so treat it as the joke it was meant to be. Pith uses microseconds.

## 5. Limits

Pith is a study of one idea, not a replacement for zstd or xz.

It holds a whole file in memory and uses roughly 15 to 20 times the block size while packing.

It is single threaded. Blocks are independent, so they could be packed in parallel.

The code for each middle element is fixed. It assumes every value in the allowed range is nearly as likely as any other, which is not true.

## 6. What comes next

1. Replace the fixed binary code with an adaptive one that learns where middle elements tend to fall. This is the likeliest way to pass bzip2.
2. Shrink the header for small files by coding the byte counts middle-out too.
3. Pack blocks on several threads.
4. Stream input instead of reading it whole.

## References

- M. Burrows and D. Wheeler, "A Block-sorting Lossless Data Compression Algorithm", Digital SRC Research Report 124, 1994.
- A. Moffat and L. Stuiver, "Binary Interpolative Coding for Effective Index Compression", Information Retrieval 3, 2000.
- G. Nong, S. Zhang and W. H. Chan, "Linear Suffix Array Construction by Almost Pure Induced-Sorting", Data Compression Conference, 2009.
- The Canterbury Corpus, corpus.canterbury.ac.nz.
