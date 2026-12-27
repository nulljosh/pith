# Pith: start in the middle

*December 2026. Written so that anyone can follow it. The part for programmers is at the end.*

## The short version

Pith makes files smaller and gives them back exactly as they were. Nothing is thrown away.

Most programs like it read a file from the front. Pith starts in the middle and works outward, to the end and back to the start. The two halves do not need each other, so two parts of your computer can work at once.

On a well-known set of 11 test files, here is how much of every 100 bytes is left:

| Program | Left of every 100 |
|---|---:|
| gzip | 26 |
| bzip2 | 19 |
| xz | 18 |
| **pith** | **13** |
| **pith -s**, the slow and small mode | **12** |

## 1. Why a file can shrink at all

Files repeat themselves. A book uses the same words over and over. A spreadsheet is the same kind of row a thousand times. A photo of the sky is mostly blue.

Think of a friend reading you a story. If you can guess the next word, your friend does not need to say it. They only need to say the words you would have got wrong.

A compressor is that friend. It guesses what comes next, and it writes down only the surprises. The better the guessing, the smaller the file. Everything below is a way to guess better.

## 2. How Pith works

Pith cuts a file into big pieces called blocks, 16 MB each. Every block goes through five steps.

**Step 1. Tidy up.** Some files have a hidden shape. A spreadsheet has rows that are all the same length. A list of words in order has lines that begin like the line above. Pith looks for a shape like that and lines the file up by it. If it finds none, it leaves the file alone. This check is quick.

**Step 2. Sort.** Pith shuffles the letters of the block in a special way, so that letters followed by the same thing end up side by side. English comes out as long stretches like `eeeeaeeeeoeee`. Nothing is lost: the shuffled block and one number are enough to put every letter back. The trick is called the Burrows-Wheeler transform, and bzip2 uses it too.

**Step 3. Walk out from the middle.** Pith starts at the middle of the sorted block. One walk goes right, to the end. The other goes left, to the start.

```
walk 1                         0  1  2  3  4  5  6  7
walk 2    6  5  4  3  2  1  0
```

The numbers are the order of writing. Each walk learns by itself, so each can have a part of the computer to itself.

**Step 4. Guess.** At every byte, Pith first asks one yes or no question: is this byte the same as the last one? After sorting, the answer is nearly always yes. If the answer is no, Pith spells the byte out one bit at a time, and guesses each bit.

It does not use one guesser. It uses several small ones, and each looks at the bytes just written in a different way. A little judge blends their answers and learns which of them to trust. The last 64 bytes are all they ever look at.

**Step 5. Write.** A guess that was sure and right costs almost nothing to write down. A surprise costs a lot. The method is called arithmetic coding. The surest guess in Pith costs about a thousandth of a bit.

**Getting the file back.** Unpacking runs the same five steps backward. It makes the same guesses in the same order, reads whether each was right, and so writes the same bytes. All the arithmetic is in whole numbers, so every computer gets the same answer.

### Why the middle?

We tried three orders, each with the best guessing we could give it.

1. *Lists.* For each letter, write down all the places it appears. Simple, and the biggest files.
2. *Halves.* Write the middle byte, then the quarter points, then the eighths. The early bytes have no neighbours, so they are close to blind guesses. That costs more than it saves.
3. *Outward.* Start in the middle and move out one byte at a time. The byte before is always right next door. This won.

One long walk from the front is smaller than two walks from the middle, but only by 0.08 percent, and it can only keep one part of the computer busy. What the middle buys is time.

## 3. Different files, different tricks

**Tables and rows.** If a file is rows of the same length, Pith either reads it column by column or writes each byte as the change from the row above. A spreadsheet in the test set went from 49 KB to 17 KB this way.

**Sorted lists.** For each line, Pith writes how many letters to rub off the end of the line above, and then only the new letters. After `apple`, the word `apply` is "rub off 1, add y".

**Programs.** A program is full of jumps that say "go 500 bytes ahead". Two jumps to the same spot hold different numbers, because they start in different places. Pith rewrites each one as the place it lands, so they match. Programs also skip the sort: what an instruction means depends on the bytes just before it, and sorting would throw that away.

**3D models.** A 3D model is a list of triangles. Every corner is shared by about six triangles, and the file writes it out again each time. Pith gives each corner a number the first time it sees it, and after that it only says which corner it means. For a new corner it guesses the spot: two triangles that share an edge make a shape close to a parallelogram, so the fourth corner is nearly known. Each triangle also carries an arrow that points away from its face. Pith works the arrow out from the corners and writes nothing if it is right. This is new in Pith 12 and reads STL files and the triangles in PLY files.

**Files that are packed already.** A PNG picture, a ZIP and a Word file were all packed once by an older method called deflate. Pith undoes that and packs what was inside. To give back the same file, it has to pack it the old way again and make every choice the first program made. Most programs use the same free code for this, so Pith works out what that code would do and writes down only where the file differs. This is new since Pith 12.0 and has not been measured yet.

**Folders.** A folder is packed file by file, and files of the same kind share a block. Text next to a photo next to a program would spoil the guessing for all three.

**The small mode.** `pith c -s` packs each block the usual way and then a second way, with no sort and one bigger set of guessers for the whole block. It keeps the smaller of the two. It takes about ten times as long.

## 4. Results

Every number here is a real file that was packed, unpacked and checked against the original. `examples/bench.sh` makes the tables again. Sizes are in bytes.

### Text and mixed files

The Canterbury corpus, 11 files that people who make compressors have shared since 1997. gzip, bzip2 and xz are at their usual strong settings.

| File | Size | pith | pith -s | gzip | bzip2 | xz |
|---|---:|---:|---:|---:|---:|---:|
| alice29.txt | 152,089 | 40,165 | 36,765 | 54,428 | 43,202 | 48,492 |
| asyoulik.txt | 125,179 | 37,102 | 34,077 | 48,922 | 39,569 | 44,536 |
| cp.html | 24,603 | 7,202 | 6,245 | 7,981 | 7,624 | 7,644 |
| fields.c | 11,150 | 2,887 | 2,378 | 3,143 | 3,039 | 3,028 |
| grammar.lsp | 3,721 | 1,177 | 1,000 | 1,246 | 1,283 | 1,292 |
| kennedy.xls | 1,029,744 | 16,773 | 16,773 | 204,016 | 130,280 | 49,116 |
| lcet10.txt | 426,754 | 98,829 | 88,167 | 144,927 | 107,706 | 119,500 |
| plrabn12.txt | 481,861 | 134,509 | 124,481 | 195,286 | 145,577 | 165,412 |
| ptt5 | 513,216 | 28,689 | 27,317 | 56,482 | 49,759 | 41,992 |
| sum | 38,240 | 9,861 | 9,066 | 13,006 | 12,909 | 9,452 |
| xargs.1 | 4,227 | 1,661 | 1,470 | 1,756 | 1,762 | 1,812 |
| **Total** | 2,810,784 | 378,855 | 347,739 | 731,193 | 542,710 | 492,276 |

Pith is smaller than gzip and bzip2 on all 11. It loses one file to xz: `sum`, a small program, by 4 percent.

Pith was tuned on those files, so here are two sets it was not tuned on.

| Set | Size | pith | pith -s | gzip | bzip2 | xz |
|---|---:|---:|---:|---:|---:|---:|
| Calgary, 14 files | 3,141,622 | 729,866 | | | 828,347 | 845,840 |
| Silesia, 12 big files | 211,938,580 | 42,779,499 | 39,073,116 | 68,220,703 | 54,506,769 | 49,233,340 |

On Silesia xz wins two of the 12 files. With `-s` Pith wins all 12.

### Every kind of file

These are the files in the demo on the landing page. "Best of the rest" is the smallest result from gzip, zstd, Brotli and xz, each at its strongest, and from the lossless formats made for one kind of file: FLAC for sound, WebP and JPEG XL for pictures, FFV1 and H.265 for film.

| File | Size | pith | Smaller by | Best of the rest |
|---|---:|---:|---:|---|
| A spreadsheet | 1,029,744 | 16,773 | 98% | xz, 49,124 |
| Four 3D models, STL | 3,465,986 | 431,207 | 88% | xz, 984,304 |
| A game, WebAssembly | 237,629 | 50,775 | 79% | xz, 55,008 |
| A book | 152,089 | 40,165 | 74% | Brotli, 46,487 |
| A film, raw frames | 1,232,357 | 491,966 | 60% | **FFV1, 418,447** |
| A picture, BMP | 614,454 | 271,782 | 56% | **JPEG XL, 206,400** |
| A song, WAV | 529,244 | 354,843 | 33% | **FLAC, 331,963** |
| An MP4 film | 1,711,330 | 1,655,085 | 3.3% | Brotli, 1,683,455 |
| An MP3 song | 3,836,156 | 3,769,068 | 1.7% | Brotli, 3,787,626 |
| A JPEG photo | 267,081 | 265,768 | 0.5% | gzip, 266,784 |

Two honest notes.

Pith beats every general compressor on every row. The three in bold are formats built for one job, and on sound, pictures and film they still beat Pith. They know that a sound is a wave and a picture is a grid, and Pith does not know that yet. It is next on the [roadmap](roadmap.md).

MP4, MP3 and JPEG files are packed already, and what they threw away to get small is gone. Nobody gets much more out of them.

### Programs

Six programs from macOS and Linux, 640 KB to 2.3 MB each. Pith comes out 14 to 17 percent smaller than xz, and 9 to 11 percent smaller than xz with its own trick for programs switched on.

## 5. What it cannot do

**It is slow.** Pith packs text at 3 to 4 MB a second on one part of the computer, and programs at about 0.8. gzip is many times faster. Unpacking takes about as long as packing, because it has to make all the same guesses. `-s` runs at 0.3 to 0.4 MB a second.

**It wants memory.** About 690 MB to pack and 270 MB to unpack. `-b 4` uses smaller blocks and about half that, for files about 7 percent bigger.

**It is not the smallest there is.** Programs like PAQ and cmix use hundreds of guessers and make text a good deal smaller. They are also hundreds of times slower.

**It does not understand sound, pictures or film yet.** See the table above.

## 6. For programmers: the file format

```
file    "PITH"  version (1 byte)
                11  the usual way
                12  made with -s
                13  holds 3D blocks (Pith 12)
                14  may hold opened PNG and ZIP files (after Pith 12.0)
        block*
        0x00    check of the whole file

block   0x01    raw length  payload length  check  payload
        0x02    raw length  check  raw bytes
        lengths and check are 4 bytes each, little endian

check   CRC-32 of all the original data up to the end of this block

payload what was done before the sort (varint):
        the record width times 8, plus
          0 nothing    1 columns    2 steps
          3 x86 calls  4 ARM calls  5 sorted lines  6 nothing
        3, 4 and 6 are not sorted
        length after that step (varint), for sorted lines only
        sort index (varint), if it was sorted
        size of the first walk (varint)
        first walk, arithmetic coded: middle to end
        second walk, arithmetic coded: middle back to start

        or, in version 12 and up:
        7, plus 8 times what it is (varint): 0 text, 3 x86, 4 ARM, 6 anything else
        record width, or 0 (varint)
        one walk, arithmetic coded: middle to end, then start to middle

        or, in version 13 and up:
        14 for STL triangles, 22 for PLY triangles (varint)
        number of runs (varint), then for each run:
          bytes that are not triangles, then the number of triangles (varints)
        seven streams for STL, four for PLY. Each is:
          raw length (varint)  packed length (varint)
          a payload as above, or the raw bytes if the two lengths are equal

        or, in version 14 only:
        30 for opened files (varint)
        four streams, each written like those of a 3D block
```

The four streams of an opened block are the bytes that were not deflated, what was inside the ones that were, how each deflate stream was cut up, and the wrong guesses. `src/opened.hpp` has the details. At most 32 MiB is taken out of one block.

The seven streams of an STL block are the bytes that are not triangles, one code for each corner (new, one of the likely corners, or far back), how far back, the places of new corners as the difference from the guess, which arrow was guessed, the arrows as the difference from the guess, and the two spare bytes of each triangle. A PLY block has the first three and the numbers of new corners.

A block that will not shrink is stored as it is (type 2). The worst case is 9 bytes of overhead for a block and 10 for the file. Blocks share nothing but the check, so each one can be unpacked alone.

**The format is frozen.** Files made by Pith 10 open in every later version, and so do files made with `-s` by Pith 11 and 3D files made by Pith 12. The repository keeps 20 of them and the tests open them all. A new idea is a new kind of block beside the old ones.

**Damage.** The reader checks each block before it writes a byte of it. It refuses a length that cannot be real, a block that ends in the wrong place, extra bytes after the end and anything that fails the check. The tests damage a file 400 ways and confirm that each one is refused.

**Folders.** A folder is a plain tar file cut into blocks where the kind of file changes, so `pith d x.pith - | tar xf -` opens one. Unpacking trusts nothing inside: it refuses names that point outside the folder, never writes over a file, and builds a new folder beside the target before moving it into place.

## Where the ideas came from

- M. Burrows and D. Wheeler, "A Block-sorting Lossless Data Compression Algorithm", 1994. The sort.
- G. Nong, S. Zhang and W. H. Chan, "Linear Suffix Array Construction by Almost Pure Induced-Sorting", 2009. How to sort quickly.
- M. Mahoney, "Adaptive Weighing of Context Models for Lossless Data Compression", 2005. Blending many guessers.
- A. Moffat and L. Stuiver, "Binary Interpolative Coding for Effective Index Compression", 2000. Used by version 1.
- The Canterbury Corpus, corpus.canterbury.ac.nz.
