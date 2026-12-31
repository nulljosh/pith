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

**Files packed already.** A JPEG keeps its picture as whole numbers, how much of each wave is in every 8 by 8 square, written with a code made to be quick. Pith reads the numbers back, predicts each from the squares around it and the edges they share, codes them far tighter, and writes the JPEG again as it was. Baseline and progressive both work. A big photo is cut into bands that are coded side by side. The 24 Kodak photos as JPEG go from 2,190,039 bytes to 1,740,415, a fifth off, where JPEG XL repacking the same files gets 1,874,675.

A PNG, a ZIP, a Word file or a gzip file has been through deflate, and there is little left to find in it as it stands. So Pith takes the deflate apart, packs the plain data with its own coders (a PNG's picture goes to the picture coder), and keeps a short note of how it was written. Pith carries its own copy of the choices zlib makes, so for most files the note only says where one differs. Unpacking writes the first file again, byte for byte. Pith only packs a file this way if it has already rebuilt it once and found it the same, and only if that comes out smaller. Five PNGs from the landing page go from 374,360 bytes to 150,941, and the 24 Kodak photos as PNG from 15,394,305 to 10,110,330. A zip of our source code goes from 101,187 to 75,905, about what the source packs to on its own. A screenshot from a Mac went from 1,709,627 to 753,765, and a Word file from 13,093 to 10,252.

**Tables and rows.** If a file is rows of the same length, Pith either reads it column by column or writes each byte as the change from the row above. A spreadsheet in the test set went from 49 KB to 17 KB this way.

**Sorted lists.** For each line, Pith writes how many letters to rub off the end of the line above, and then only the new letters. After `apple`, the word `apply` is "rub off 1, add y".

**Programs.** A program is full of jumps that say "go 500 bytes ahead". Two jumps to the same spot hold different numbers, because they start in different places. Pith rewrites each one as the place it lands, so they match. Programs also skip the sort: what an instruction means depends on the bytes just before it, and sorting would throw that away.

**Pictures.** A BMP, PPM or PGM picture is a grid of dots. Pith guesses each dot from the ones above it and beside it, and writes only how far off it was. The guess keeps learning as it moves down the picture.

**Film.** Raw film (YUV4MPEG2, the `.y4m` files video tools pass around) is a picture many times a second, and each one is nearly the one before. Pith cuts each frame into squares 16 dots wide and writes down where each square was in the frame before, to a quarter of a dot. Then it guesses every dot from the ones around it and from the two frames before, and writes only how far off it was. What it learns is kept from one frame to the next.

**Songs.** A WAV file is a long list of heights of a wave, 44,100 of them a second. Pith guesses each one from the ones just before it and writes only how far off it was. The guess keeps learning as the song goes.

**3D models.** A 3D model is a list of triangles. Every corner is shared by about six triangles, and the file writes it out again each time. Pith gives each corner a number the first time it sees it, and after that it only says which corner it means. For a new corner it guesses the spot: two triangles that share an edge make a shape close to a parallelogram, so the fourth corner is nearly known. Each triangle also carries an arrow that points away from its face. Pith works the arrow out from the corners and writes nothing if it is right. This is new in Pith 12 and reads STL files and the triangles in PLY files.

**Folders.** A folder is packed file by file, and files of the same kind share a block. Text next to a photo next to a program would spoil the guessing for all three.

**The small mode.** `pith c -s` packs each block the usual way and then a second way, with no sort and one bigger set of guessers for the whole block. It keeps the smaller of the two. It takes about ten times as long.

## 4. Results

Every number here is a real file that was packed, unpacked and checked against the original. Sizes are in bytes.

### Check it yourself

```sh
make paper
```

That one command runs the tests, fetches the public test files, packs and unpacks everything, and compares what it gets with the tables in this section. Every Pith size has to match to the byte. The other programs change a little between releases, so theirs may be 1 percent out. It also times Pith and measures its memory on your computer, to read beside section 5. If a program is not installed, it says so and skips what needs it. It fetches about 1.7 GB the first time and takes hours. The 30 GB file in section 5 comes last. It needs 42 GB of free disk and is skipped if there is less. Set `PITH_WORK` to a folder on a disk with room.

Some claims it cannot check yet, because the files behind them are not in the repository: the MP4 and MP3 rows, the six small programs, and in section 3 the landing page PNGs, the zip of our source code, the Mac screenshot and the Word file. It checks the Kodak photos as JPEG only if your `cjpeg` makes the same JPEGs as ours did. It does not repeat the trial of one walk against two in section 2.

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
| A film, raw frames | 1,232,357 | 370,359 | 70% | FFV1, 418,447 |
| A picture, BMP | 614,454 | 221,285 | 64% | **JPEG XL, 206,400** |
| A song, WAV | 529,244 | 320,004 | 40% | FLAC, 331,963 |
| An MP4 film | 1,711,330 | 1,655,085 | 3.3% | Brotli, 1,683,455 |
| An MP3 song | 3,836,156 | 3,769,068 | 1.7% | Brotli, 3,787,626 |
| A JPEG photo | 267,081 | 226,555 | 15% | JPEG XL, 234,072 |

Two honest notes.

Pith beats every general compressor on every row, FLAC on the song and FFV1 on the film. The one in bold is a format built for one job, and it still wins on this picture, a hand-coloured engraving. On photos Pith comes out a little ahead of JPEG XL, see below.

MP4, MP3 and JPEG files are packed already, and what they threw away to get small is gone. A JPEG still gives up about a fifth, because the code it was written with is wasteful. Nobody has found much in an MP4 or MP3.

### Pictures

The 24 photos of the Kodak test set as 24-bit BMP, 28,312,848 bytes. `examples/pictures.sh` fetches them and makes the table again.

| | Bytes | Smaller by |
|---|---:|---:|
| **pith** | 10,069,853 | 64% |
| JPEG XL -e 9 | 10,209,936 | 64% |
| WebP -lossless -z 9 | 11,204,040 | 60% |
| PNG | 15,796,007 | 44% |
| gzip -9 | 17,710,936 | 37% |

JPEG XL and WebP unpack many times faster than Pith, and they keep the pixels where Pith keeps the file, byte for byte. A drawing or a screenshot with large flat areas is usually smaller sorted, and Pith keeps whichever way is smaller.

### Film

Four standard test clips as raw frames (akiyo, foreman, coastguard and carphone, 176 by 144, 48,744,380 bytes), the ones video coders are measured on. `examples/film.sh` fetches them and makes the table again. The rivals are FFV1, H.264 and H.265, each set to lose nothing, at a slow setting, and its frames are checked against the original.

| | Bytes | Smaller by |
|---|---:|---:|
| **pith** | 12,564,425 | 74% |
| H.265, lossless | 13,664,472 | 72% |
| H.264, lossless | 13,769,206 | 72% |
| FFV1 | 19,119,000 | 61% |
| gzip -9 | 33,504,138 | 31% |

The video coders unpack many times faster than Pith, and can jump to any point in a film, which Pith cannot. These clips are small, so treat the figures as a guide for larger film, not a promise.

### Songs

The first minute of four public domain recordings as 16-bit WAV: a Bach variation, the finale of a Haydn quartet, Grieg's In the Hall of the Mountain King and a movement of Brahms' second symphony, 45,144,176 bytes. `examples/songs.sh` fetches them and makes the table again.

| | Bytes | Smaller by |
|---|---:|---:|
| **pith** | 11,243,515 | 75% |
| FLAC -8 | 12,031,904 | 73% |
| xz -9 | 31,014,412 | 31% |
| gzip -9 | 37,444,794 | 17% |

FLAC unpacks many times faster than Pith. Pith gives back the file byte for byte, and FLAC gives back the samples. A loud or noisy recording shrinks much less with either: the march in the table above is one.

### On sets other people publish

The goal for version 20 was half or better on a public test set for each kind of raw file. Text is the Canterbury table above, and pictures and film have their own tables above. `sh examples/sets.sh` fetches the rest and makes these numbers again.

| Kind | What is in the set | Bytes | pith | Smaller by | Next to it |
|---|---|---:|---:|---:|---|
| Programs | `mozilla` and `ooffice` from Silesia, `sum` from Canterbury | 57,410,912 | 14,607,085 | 75% | xz, 72% |
| Tables | `kennedy.xls` from Canterbury, `nci`, `osdb` and `sao` from Silesia | 51,920,817 | 8,126,168 | 84% | xz, 83% |
| 3D, printed | The first STL in each of the 95 folders of NASA's 3D print models | 1,013,396,880 | 80,190,349 | 92% | xz, 74% |
| 3D, scanned | The bunny, armadillo, dragon and happy Buddha from Stanford, PLY | 86,403,260 | 19,083,260 | 78% | xz, 82% |
| Songs | The first minute of the first movement of each of 37 works in the Musopen collection | 418,753,628 | 125,953,266 | 70% | FLAC, 68% |

Every total is past half, and so is every one of the 95 models and the 37 songs. Not every file is, and Pith does not win everywhere.

- `sao`, a star catalogue of packed numbers, comes out only 36% smaller, and xz does better on it, 39%. xz is also a little ahead on `sum`, 75% to 74%.
- The mesh model reads binary STL and little-endian PLY, so it reached none of the Stanford scans. Three of them are written as text, and on those xz is ahead. The armadillo is big-endian, and there Pith is ahead with its ordinary coder, 61% to 58%.
- Of the 95 NASA models xz is ahead on five, by one to four points.
- Pith is smaller than FLAC on all 37 songs, but mostly by one or two points, and they are all classical recordings. Loud or noisy music can stay under half, as the march above does.

Six small programs from macOS and Linux, 640 KB to 2.3 MB each, were also tried, and `sets.sh` does not make those figures: Pith comes out 14 to 17 percent smaller than xz, and 9 to 11 percent smaller than xz with its own trick for programs switched on.

## 5. What it cannot do

**It is slow.** Pith packs text at 3 to 4 MB a second on one part of the computer, and programs at about 0.8. gzip is many times faster. Unpacking takes about as long as packing, because it has to make all the same guesses. `-s` packs at about 0.6 MB a second on four cores and unpacks at about 0.4. Songs pack and unpack at about 10 MB a second. A 72 MB picture packs in 25 seconds and unpacks in 9 on the four cores of a 2017 iMac. Release 12.1 sorts faster and writes the same bytes: on four cores of a 2017 iMac a 41 MB dictionary packs in 8 seconds where 12.0 took 16, and unpacks in 5 where it took 9. On one core text packs about a quarter faster.

**It wants memory.** About 280 MB to pack and 240 MB to unpack, on four cores. With eight or more, Pith packs twice as many blocks at once, so expect about twice the memory to pack; that has not been measured yet. Before release 12.1 packing text took 690 MB; most of that was the sort. `-b 4` uses smaller blocks and less, for files about 7 percent bigger. Songs need about 60 MB, and a big picture about 270 MB to pack and 120 to unpack.

**A big file takes hours, but no more memory.** We packed one 30 GB file and unpacked it again, on the four cores of a 2017 iMac with 8 GB of memory.

| | Bytes | Time | Memory at most |
|---|---:|---:|---:|
| The file | 30,009,696,108 | | |
| Packed | 9,990,858,495 | 2 h 0 min | 327 MB |
| Unpacked, the same to the byte | 30,009,696,108 | 2 h 2 min | 320 MB |

It came out 67% smaller. The file is two medical scans from the Silesia corpus, `mr` and `x-ray`, joined and repeated 1,627 times. One copy is bigger than a block, so Pith never sees the repeat, and the size is about what 30 GB of different scans like these would come to. A compressor that looks further back would find the repeats and look much better than it should. The computer was doing other work at the same time, so treat the times as the slow end. `sh examples/scan.sh` does the same with any file.

**It is not the smallest there is.** Programs like PAQ and cmix use hundreds of guessers and make text a good deal smaller. They are also hundreds of times slower.

**It can do very little for what is already packed,** such as MP3 and MP4, and only about a fifth for a JPEG. Film here means raw frames, not the video a phone records. See the table above.

## 6. For programmers: the file format

```
file    "PITH"  version (1 byte)
                11  the usual way
                12  made with -s
                13  holds 3D blocks (Pith 12)
                14  holds sound blocks (Pith 13)
                15  holds picture blocks (Pith 14)
                16  holds film blocks (Pith 15)
                17  may hold opened files (Pith 17)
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

or, in version 14 and up:
30 for 16-bit sound (varint)
number of runs (varint), then for each run:
  bytes before it that are not sound, frames, channels (varints)
the bytes that are not sound, as one stream like those above
for each run, one coded part, or two of half the frames each if it has 131072 or more:
  length (varint), then arithmetic coded: every 4096 frames the eight fixed
  weights of each channel, then each sample as how far it was from the guess

or, in version 15 and up:
38 for pictures (varint)
number of runs (varint), then for each run:
  bytes before it that are not pixels, width, rows, bytes to a pixel, bytes to a row (varints)
the bytes that are not pixels, with the unused ends of the rows, as one stream like those above
for each run, one coded part, or two of half the rows each if it has 2097152 bytes of pixels or more:
  length (varint), then arithmetic coded: each byte of each pixel as how far it was from the guess

or, in version 16 and up:
46 for film (varint)
number of runs (varint), then for each run:
  bytes before it that are not pixels, width, height, colour (0 none, 1 4:2:0,
  2 4:2:2, 3 4:4:4), frames, bytes between two frames (varints)
the bytes that are not pixels, with the lines between frames, as one stream like those above
for each run, one coded part, or two (light, then colour) if it is in colour and has 2097152 bytes or more:
  length (varint), then arithmetic coded, frame by frame and plane by plane: where each
  square came from, then each byte as how far it was from the guess

or, from version 17:
54 for files that were packed already (varint), 62 if JPEGs are among them
length of the recipe (varint), the recipe as a pith file,
  for 62 the length of the next (varint), then the plain data as a pith file,
  for 62 then the JPEGs' codes, one after another, as they are
  neither may hold another block like this one
the recipe: 2, number of parts (varint, at most 32768), then for each part:
  the bytes before it, kind (0 a deflate stream, 1 a PNG), length of its plain data
  a stream: the zlib level and settings it is closest to, its blocks and their code tables,
    then each place where its matches differ from zlib's
  a PNG: its other chunks, the sizes of its data chunks, whether the row filters
    were undone, and its stream as above
  kind 2, a JPEG (no plain data): the bit its bytes are padded with, the file without
    its coded data, and how long its code is. The code is 1 to 8 bands, by the size of
    the picture, each a length (varint) and arithmetic coded. A band's tables hold 32 to 64
    entries for each of its squares, from 1,024 up to 262,144
then the bytes after the last part
```

So that a few crafted bytes cannot ask for hours of work, the squares of a block's JPEGs, plus 1,024 for each JPEG, may come to no more than its bytes plus 4,096, and one JPEG may hold no more than 16 squares for each byte of the block still to be written, plus 64. Its code may name no more than 16 bits of numbers for each of those bytes, plus 1,024, in any one band, counting for each number its length and one more. A reader refuses anything over. The writer leaves such a JPEG as it is.

The seven streams of an STL block are the bytes that are not triangles, one code for each corner (new, one of the likely corners, or far back), how far back, the places of new corners as the difference from the guess, which arrow was guessed, the arrows as the difference from the guess, and the two spare bytes of each triangle. A PLY block has the first three and the numbers of new corners.

A block that will not shrink is stored as it is (type 2). The worst case is 9 bytes of overhead for a block and 10 for the file. Blocks share nothing but the check, so each one can be unpacked alone.

**Sound.** Each sample of a 16-bit WAV is guessed from the eight before it, with weights that are sent for every 4096 frames. What that misses is guessed again by two small sets of weights that move a little after every sample, one 32 long and one 16, and a second channel also learns from the first. Only the last miss is coded. Unpacking makes the same guesses in whole numbers, so it takes about as long as packing, 8 to 10 MB a second for each half of a long recording, and both halves run side by side. A WAV in a folder, or one longer than a block, is found by its header. Sound that repeats byte for byte, a loop for one, is sorted as before if that is smaller.

**Pictures.** The pixels of a 24 or 32 bit BMP, a PPM or a PGM are coded in the order they are stored, green first, then red and blue as how far they are from green. Each byte is guessed from a blend of thirteen simple guesses (the pixel above, the one to the left, the slope between them and so on), trusting whichever has been closest nearby, then corrected by two small sets of weights that keep learning and by the average miss seen in places that looked the same. The miss is written one yes or no at a time, with the odds mixed from nine descriptions of the surroundings. All of it is whole-number math, both ways, so unpacking takes about as long as packing, about 2 MB a second for each half of a tall picture. A few rows decide whether a block is coded this way. Unless three samples of them are far ahead and nothing repeats, the usual way is tried too and the smaller is kept, so a drawing that sorts well is still sorted.

**Film.** The frames of an 8-bit YUV4MPEG2 file are coded in order, the light plane and the two colour planes each with a memory of its own. From the second frame on, each 16 by 16 square first says where it came from: a move in quarters of a dot from the frame before, written as how it differs from the moves around it. The frame two back is read through the same move, doubled. Each byte is then guessed as in a picture, with the two lined-up frames added to the simple guesses, to the weights and to the odds. All of it is whole-number math. Pith looks up to 7 dots away for a move; a file may hold moves of up to 255. A film block ends on a whole frame and is made big enough for 24 of them, up to 64 MiB.

**The format is frozen.** Files made by Pith 10 open in every later version, and so do files made with `-s` by Pith 11, 3D files made by Pith 12, songs packed by Pith 13, pictures packed by Pith 14 and film packed by Pith 15. The repository keeps 23 of them and the tests open them all. A new idea is a new kind of block beside the old ones.

**Damage.** The reader checks each block before it writes a byte of it. It refuses a length that cannot be real, a block that ends in the wrong place, extra bytes after the end and anything that fails the check. The tests damage a file 400 ways and confirm that each one is refused.

**Folders.** A folder is a plain tar file cut into blocks where the kind of file changes, so `pith d x.pith - | tar xf -` opens one. Unpacking trusts nothing inside: it refuses names that point outside the folder, never writes over a file, and builds a new folder beside the target before moving it into place.

## Where the ideas came from

- M. Burrows and D. Wheeler, "A Block-sorting Lossless Data Compression Algorithm", 1994. The sort.
- G. Nong, S. Zhang and W. H. Chan, "Linear Suffix Array Construction by Almost Pure Induced-Sorting", 2009. How to sort quickly.
- M. Mahoney, "Adaptive Weighing of Context Models for Lossless Data Compression", 2005. Blending many guessers.
- A. Moffat and L. Stuiver, "Binary Interpolative Coding for Effective Index Compression", 2000. Used by version 1.
- The Canterbury Corpus, corpus.canterbury.ac.nz.
