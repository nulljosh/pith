# Pith: middle-out compression that actually runs

*December 2026, format version 11, and 12 for the small mode*

## Summary

Most compressors read a file from the front. Pith starts in the middle of each block and works outward: to the end, and back to the start. The two walks do not need each other, so they run at the same time.

Pith is lossless. It sorts a block so similar bytes sit together, walks it middle-out, and predicts each byte from the ones it has just written. A small model that learns as it goes turns those predictions into very few bits. Programs are walked the same way but not sorted (2.6).

On the Canterbury corpus it packs 2,810,784 bytes into 378,855, a ratio of 7.42. On the same files gzip gets 3.84, bzip2 gets 5.18 and xz gets 5.71. A slower mode, `-s`, gets 347,739 and 8.08 (2.7).

## 1. Why the middle

Three orders were built and measured on the way here, each with the best model we could give it.

**Lists.** Version 1 wrote, for each byte value, the list of places it occurs, middle place first. It had no probability model and reached 608,721 bytes on the Canterbury corpus.

**Halving gaps.** Versions 2 and 3 wrote the middle byte, then the quarter points, then the eighths, so that most bytes had a known neighbour on each side. That sounds ideal, and the last pass really is cheap. But the early passes write bytes whose nearest known neighbour is far away, and those are close to blind guesses. They cost more than the last pass saves. Version 3 reached 465,197 bytes.

**Outward.** Versions 4 and up start at the middle and move out one byte at a time, so the bytes just written are always right next door. Nothing is ever a blind guess after the first few. With the same model this order beats halving gaps by about 5 percent.

Going outward gives two walks, and each can have its own model and its own output. That is what the middle is for: two cores can work on one block, packing and unpacking.

## 2. The algorithm

Pith works on blocks of up to 16 MiB by default. Each block goes through five steps.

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

Two sets of weights blend them, one picked by the bits so far and how good the match is, the other by the byte before the last. The two answers are averaged. The weights move four times faster than the ones in 2.4, because a program changes its habits more often than sorted text does.

This takes about five times as long as sorting, so it has to earn its place. If a sample has the control characters of a binary file, and no step from 2.1 has already helped it, pith packs 64 KiB from each half of the block both ways, or the whole block if it is under 128 KiB, and leaves the sort out only if that saves about 5 percent. Text is never slowed down.

### 2.7 The small mode

`pith c -s` spends about ten times as long and makes the smallest file it can. Each block is packed the usual way and then a second way, and the smaller of the two is kept.

The second way leaves out the sort for everything, not only for programs. The walk starts at the middle byte and goes to the end, then goes from the first byte to the middle. One model learns from all of it. Two models that knew nothing of each other were tried first and came out 7 percent bigger on text: without the sort, a model needs all the past it can get. The price is that a block keeps one core busy, not two.

Each bit is guessed from ten contexts found by hash. In text they are:

- the last two, three, four and six bytes
- the last byte with the kinds of the eight before it (letter, capital, digit, space and so on)
- the last byte with the three that followed it before
- the word so far, and the word so far with the word before it
- the second and third bytes back
- the last two bytes with the one above them on the line before

In other files five of these change to suit instruction sets and tables: the position in a group of four, bytes further back, and only the high half of each byte. If the block has records of a fixed width, the bytes one and two records up and the position in the record are used too. If a file has bytes that text does not, a sample of 128 KiB decides which set to use.

Each context keeps, for each bit, how likely a 1 is, how often it was asked, and the last seven answers. That gives three inputs: the estimate, the estimate again on a scale that favours the sure, and how that run of seven answers has gone on elsewhere. The 15 bits of half a byte fit in one 64-byte cache line. With the last byte alone and a match of five bytes or more, there are 32 inputs.

Four sets of weights blend them, picked by the bits so far, by the kind of place, by the length of the match and by the last byte. A last small mixer blends the four, and two corrections finish. The weights move quickly at first and settle to an eighth of the pace.

## 3. File format

```
file    "PITH"  version (1 byte: 11, or 12 if made with -s)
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

        or, in version 12 only:
        7, plus 8 times what it is (varint): 0 text, 3 x86, 4 ARM, 6 anything else
        record width, or 0 (varint)
        one walk, arithmetic coded: middle to end, then start to middle
```

A block that will not shrink is stored as is (type 2), so the worst case is 9 bytes of overhead per block plus 10 for the file. Blocks share nothing but the check, so each one can be unpacked alone.

The check runs on from block to block. That way each block is proved right before a byte of it is written out, and a block that is missing or out of place does not fit the one after it. The end mark carries the last check again, which gives away a block missing from the end.

**This format is frozen.** Files made by pith 10 will open in every later version. The same goes for files made with `-s` by pith 11. The repository keeps 18 of them, covering every kind of block, and the tests open them all. Later versions may add new kinds of block, never change these.

The decoder checks each block header before it unpacks the block. It refuses a length that cannot be real, a block that does not end exactly where it should, extra bytes after the end, and data that fails the CRC. The test suite damages a file 400 different ways and confirms each one is refused.

### 3.1 Folders

A folder is packed as a plain tar file, so nothing in the format is new, and `pith d x.pith - | tar xf -` opens one with any version from 10 on. The tar opens with a comment, `pith folder`, which tells `pith d` to make a folder again.

A tar file packed whole does badly, because one block has room for one way of getting ready and one model. Text beside a spreadsheet beside a program spoils all three. Pith puts the files in order and starts a new block where the kind changes: small text files share a block, small files of any other kind share one for each file extension, and a file of 256 KiB or more has blocks to itself. The folders come last, from the inside out, so that a read-only one is not locked before its files are in.

| Folder | Files | Bytes | pith | pith -s | as one tar, pith | tar, xz -6 | tar, gzip -6 |
|---|---:|---:|---:|---:|---:|---:|---:|
| Canterbury | 11 | 2,810,784 | 379,831 | 346,601 | 440,563 | 486,832 | 734,687 |
| Calgary | 14 | 3,141,622 | 726,293 | 652,303 | 778,852 | 824,832 | 1,030,323 |
| Python library | 212 | 2,908,597 | 313,903 | 243,242 | 313,920 | 341,760 | 583,226 |

The Canterbury folder comes within 976 bytes of its 11 files packed one by one, names and all, and with `-s` it is smaller than they are. The last row is six packages of Python's own library, 14 KB a file on average.

An archive can be made to do harm, so unpacking trusts nothing in it. It builds a new folder beside the target and moves it into place at the end. A name that is empty, `.`, `..` or outside the folder is refused, so is anything but a file, a folder or a symbolic link, nothing is written over, and everything has to go in a folder made in the same run, so nothing can be written through a link.

## 4. Results

Canterbury corpus, sizes in bytes. gzip at level 6, bzip2 at level 9, xz at level 6 on one thread. Pith with default settings. Every pith number here is a real file that was unpacked and compared with the original.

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
| **Ratio** |  | 7.42 | 8.08 | 3.84 | 5.18 | 5.71 |

What the table says:

Pith is smaller than gzip on all 11 files and smaller than bzip2 on all 11.

Against xz it wins every `.txt` file by 16 to 19 percent and wins the total by 23 percent. The record step decides two files: `kennedy.xls`, a spreadsheet with 13-byte records, went from 49,418 bytes in version 5 to 16,820 in version 6, and `ptt5`, a scan 216 bytes wide, from 44,625 to 28,753. It loses one file, `sum`, a small SPARC program, by 4 percent. With version 9 that was 21.

The model was tuned on these files, so here is a set it was not tuned on. On 14 files of the Calgary corpus, 3,141,622 bytes, pith gets 729,866 bytes, bzip2 -9 gets 828,347 and xz -6 gets 845,840. (One of them, `pic`, is the same scan as `ptt5`.)

The Silesia corpus is 12 bigger files, 212 MB in all. `examples/bench.sh silesia` fetches it and makes this table.

| File | Size | pith | pith -s | gzip | bzip2 | xz |
|---|---|---|---|---|---|---:|
| `dickens`, novels | 10,192,446 | 2,248,734 | 2,142,018 | 3,871,654 | 2,799,520 | 2,831,676 |
| `mozilla`, a program folder | 51,220,480 | 12,731,377 | 12,141,079 | 19,089,144 | 17,914,392 | 13,503,600 |
| `mr`, a medical scan | 9,970,564 | 1,979,750 | 1,979,750 | 3,675,956 | 2,441,280 | 2,750,228 |
| `nci`, a chemistry database | 33,553,445 | 1,264,298 | 1,179,177 | 3,200,204 | 1,812,734 | 1,779,272 |
| `ooffice`, a Windows library | 6,152,192 | 1,865,847 | 1,730,995 | 3,097,314 | 2,862,526 | 2,426,816 |
| `osdb`, a database | 10,085,684 | 2,179,747 | 2,179,747 | 3,695,187 | 2,802,792 | 2,850,104 |
| `reymont`, a Polish book, PDF | 6,627,202 | 975,678 | 918,170 | 1,860,891 | 1,246,230 | 1,317,152 |
| `samba`, source code | 21,606,400 | 3,870,394 | 3,071,942 | 5,451,423 | 4,549,759 | 3,787,400 |
| `sao`, a star catalogue | 7,251,944 | 4,665,350 | 3,754,929 | 5,331,815 | 4,940,524 | 4,415,072 |
| `webster`, a dictionary | 41,458,703 | 6,758,023 | 6,024,956 | 12,213,967 | 8,644,714 | 8,628,848 |
| `x-ray`, an X-ray | 8,474,240 | 3,861,223 | 3,634,672 | 6,045,135 | 4,051,112 | 4,489,912 |
| `xml`, XML files | 5,345,280 | 379,078 | 315,681 | 688,013 | 441,186 | 453,260 |
| **Total** | 211,938,580 | 42,779,499 | 39,073,116 | 68,220,703 | 54,506,769 | 49,233,340 |
| **Ratio** |  | 4.95 | 5.42 | 3.11 | 3.89 | 4.30 |

Pith is 13 percent smaller than xz here and smaller than gzip and bzip2 on every file. xz wins two: `samba`, where the same code turns up again far away, and `sao`, a table of numbers. With `-s` pith is 21 percent smaller than xz and wins all 12.

Compiled programs, one processor each, taken from macOS 13 and from the Linux build of pith itself. The last column is xz with its own x86 step turned on by hand.

| Program | Size | pith | xz | xz, x86 step |
|---|---:|---:|---:|---:|
| bash, x86 | 638,800 | 225,093 | 272,492 | 253,572 |
| zsh, x86 | 656,768 | 245,340 | 293,956 | 276,104 |
| ssh, x86 | 774,688 | 231,400 | 279,740 | 259,140 |
| bash, ARM | 671,392 | 206,069 | 239,000 | |
| ssh, ARM | 774,352 | 209,704 | 248,608 | |
| pith, Linux x86 | 2,313,504 | 637,487 | 741,392 | 699,996 |

Version 9 sorted these files too, and lost most of the table to xz with its x86 step on. Without the sort, pith is 9 to 11 percent ahead of that, and 14 to 17 percent ahead of plain xz.

Sorted lists were the other thing xz did better, until version 9:

| List | Size | pith 8 | pith 9 | xz |
|---|---:|---:|---:|---:|
| the first 1.5 MB of `/usr/share/dict/words` | 1,500,000 | 489,537 | 275,745 | 390,672 |
| 60,000 numbers, counting up by 7 | 404,570 | 21,538 | 588 | 26,500 |
| 38,432 file paths from macOS | 3,486,889 | 180,354 | 133,510 | 205,392 |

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
| 10 | the same, frozen, with quicker learning on programs | 378,855 | 7.42 |
| 11 | with `-s`: no sort, one model for the whole block | 347,739 | 8.08 |

Version 1 used binary interpolative coding (Moffat and Stuiver, 2000).

### Speed

On a 2017 iMac (Core i5-7500) one core packs the corpus at 3 to 4 MB a second and unpacks it at about 4. With a second core, a 4 MB block of text packs in 1.2 seconds in place of 1.6, and unpacks in 0.9 in place of 1.4. The sort is not shared, so it does not reach twice as fast. Files over 16 MiB hold more than one block and use four cores: a 41 MB dictionary packs at about 3.6 MB a second and unpacks at about 6. Until 10.1 blocks were 4 MiB, which was quicker, 5.3 and 7.3, and 7 percent bigger. `-b 4` still does that. Programs are much slower, about 0.8 MB a second for each core. gzip and bzip2 are several times quicker, and xz unpacks far faster. Pith does nearly the same work in both directions because the decoder has to run the whole model.

With `-s` it is 0.3 to 0.4 MB a second on one core, both ways. A second core works only on a second block.

## 5. Limits

Pith is a study of one idea, not a replacement for zstd or xz.

It reads and writes a few blocks at a time, so a file can be bigger than memory. It has 32 MiB in hand at a time, and that takes about 690 MB to pack and 270 MB to unpack. With `-b 4` packing takes about 340 MB. With `-s` each block of 16 MiB takes 400 to 520 MB, and two are in hand at once if there are two cores.

A file under 16 MiB uses two cores at most, and the sort uses only one of them.

It is slow, and as slow to unpack as to pack.

It is not the smallest there is, even with `-s`. PAQ and cmix keep hundreds of guessers and pack text a good deal smaller, at a tiny fraction of the speed.

## 6. What comes next

1. More speed on one core, for programs above all.
2. The small mode on more than one core, and faster on one.

## References

- M. Burrows and D. Wheeler, "A Block-sorting Lossless Data Compression Algorithm", Digital SRC Research Report 124, 1994.
- A. Moffat and L. Stuiver, "Binary Interpolative Coding for Effective Index Compression", Information Retrieval 3, 2000.
- G. Nong, S. Zhang and W. H. Chan, "Linear Suffix Array Construction by Almost Pure Induced-Sorting", Data Compression Conference, 2009.
- M. Mahoney, "Adaptive Weighing of Context Models for Lossless Data Compression", Florida Tech technical report CS-2005-16, 2005.
- The Canterbury Corpus, corpus.canterbury.ac.nz.
