# The Pith File Format

Versions 11 to 14. This is a draft: it describes the container, stored blocks, sorted blocks, the unsorted blocks used for programs and other binary files, sound blocks and mesh blocks. The other block kinds are listed in section 12 and not yet described. Where this text and `src/` disagree, `src/` and the files in `tests/frozen` are right, and this text has a bug.

`tools/unpith.py` is a second reader, in Python, written to this text. It shares no code with `src/`.

## 1. Conventions

All arithmetic is on exact integers. `>>` rounds toward minus infinity, also for negative numbers. `/` between integers drops the remainder, rounding toward zero; it meets a negative number only in section 10. `^`, `&` and `|` work on bits.

A `u32` is four bytes, lowest first. A `varint` holds a number below 2^32 in one to five bytes, seven bits each, lowest first. The top bit of a byte is set if another byte follows.

`crc` is CRC-32 as used by gzip and zip (polynomial `0xEDB88320`, start and final value inverted).

## 2. File

    file  = "PITH" version block* end
    end   = 0x00 check:u32
    block = 0x01 raw:u32 len:u32 check:u32 payload[len]     packed
          | 0x02 raw:u32 check:u32 data[raw]                stored

`version` is one byte: 11, 12, 13 or 14. A version 12 file may hold deep blocks. A version 13 file may hold deep and mesh blocks. A version 14 file may hold deep, mesh and sound blocks.

`raw` is the number of bytes the block unpacks to. `check` is the crc of all unpacked bytes from the start of the file to the end of this block. The `check` after the end mark is the crc of the whole unpacked file (0 for an empty one).

A reader MUST refuse a file if:

- the first four bytes are not `PITH`, or the version is not one it knows
- a block type is not 0, 1 or 2
- `raw` is 0 or more than 67,108,864
- a packed block has `len` more than `raw`, or `raw / 12000` more than `len`
- any check does not match, or the file ends early
- any byte follows the end

A writer stores a block, unpacked, unless the payload is more than 4 bytes shorter than the data.

## 3. Packed payload

    payload = shape:varint rest

`shape` is `width * 8 + kind`. An unsorted block is described in section 9, a sound block in section 10 and a mesh block in section 11. A sorted block has one of these kinds:

| kind | name    | width     | before the sort |
|------|---------|-----------|-----------------|
| 0    | plain   | 0         | nothing |
| 1    | columns | 1 to 1024 | byte 1 of every record, then byte 2 of every record, and so on |
| 2    | steps   | 1 to 1024 | each byte less the one `width` earlier, modulo 256 |
| 5    | lines   | 0         | each line written as a change to the line above |

For a sorted block:

    rest = [n:varint]  primary:varint  first:varint  walk0[first]  walk1[...]

`n`, the length of the data that was sorted, is there only for lines, and MUST be 1 to `raw`. For the other kinds `n` is `raw`. `walk0` and `walk1` are two separate arithmetic-coded streams. `walk1` runs to the end of the payload.

To unpack: decode `n` bytes from the two walks (sections 4 to 6), undo the sort (section 7), then undo the shape (section 8).

## 4. Arithmetic coder

One yes/no answer at a time. `p` is the chance of a 1, out of 65536.

A decoder keeps `range`, starting at `0xFFFFFFFF`, and a 32-bit `value`. To start, do `value = (value * 256 + next byte) mod 2^32` five times from 0. For each answer:

    bound = (range * p) >> 16
    if value < bound:  bit = 1, range = bound
    else:              bit = 0, value -= bound, range -= bound
    while range < 2^24:
        range = range * 256
        value = (value * 256 + next byte) mod 2^32

A walk MUST be used up exactly: needing a byte past its end, or leaving one over, is damage.

An encoder keeps `low` (64 bits, from 0), `range` (from `0xFFFFFFFF`), a byte `cache` (from 0) and a count `pending` (from 1). For each answer, `bound` is as above; a 1 sets `range = bound`, a 0 adds `bound` to `low` and takes it from `range`. Then while `range < 2^24`, multiply `range` by 256 and *shift*. At the end, shift five times. To shift:

    if (low mod 2^32) < 0xFF000000 or low >= 2^32:
        carry = low >> 32
        write (cache + carry) mod 256
        write (0xFF + carry) mod 256, pending - 1 times
        pending = 0
        cache = (low >> 24) mod 256
    pending += 1
    low = (low mod 2^24) * 256

## 5. The two walks

Let `mid = n / 2`. `walk0` holds bytes `mid`, `mid + 1`, ... `n - 1`. `walk1` holds bytes `mid - 1`, `mid - 2`, ... `0`. Each has its own decoder and its own fresh model (section 6), so they can run at once. Both models are sized by `m = n - mid`. A walk with no bytes is still a stream, of five bytes.

## 6. The model

Within one walk, "the bytes before" are those already decoded in this walk, nearest first. There are zeros before the first. `last`, `second` and `third` are the nearest three. The *window* is the nearest 64, as a set of places 0 (nearest) to 63.

### 6.1 Squash and stretch

`K` is 97 numbers:

    0 1 1 1 1 1 2 2 3 4 5 6 8 10 13 17 22 28 36 47 60 77 98 126 162 208 267
    342 439 562 720 922 1179 1506 1921 2446 3108 3938 4971 6249 7812 9702
    11955 14595 17625 21025 24743 28693 32768 36843 40793 44511 47911 50941
    53581 55834 57724 59287 60565 61598 62428 63090 63615 64030 64357 64614
    64816 64974 65097 65194 65269 65328 65374 65410 65438 65459 65476 65489
    65500 65508 65514 65519 65523 65526 65528 65530 65531 65532 65533 65534
    65534 65535 65535 65535 65535 65535 65535

`squash(x)`: hold `x` to -3071..3071, add 3072, let `i = x >> 6` and `w = x & 63`, and take `(K[i] * (64 - w) + K[i+1] * w + 32) >> 6`, held to 32..65503.

`stretch(p)` is `T[p >> 4]`. `T` has 4096 entries. Entry `v` is the smallest `x` from -3071 to 3071 with `squash(x) >> 4 >= v`, or 3071 if there is none.

### 6.2 Estimates

An estimate has `slow` and `fast`, both from 32768, and `seen`, from 0. Its probability is `(slow + fast + 16) >> 1`, where `fast` is always a multiple of 32. Let `rate(i) = 131072 / (2i + 3)`. To learn a bit, with `t` 65535 for a 1 and 0 for a 0:

    a = slow
    b = fast + 16
    a += ((t - a) * rate(min(seen, 28))) >> 16
    b += ((t - b) * rate(min(seen, 4))) >> 16
    slow = a held to 32..65503
    fast = (b held to 32..65503) with its low five bits cleared
    seen = min(seen + 1, 31)

Every estimate in every table below starts fresh.

### 6.3 Mixers

A mixer has `N` inputs and several sets of `N` weights. The inputs are `x[i] = stretch(probability of estimate i)`. Its answer is `pr = squash((sum of w[i] * x[i]) >> 16)`, using the set chosen. To learn a bit: `err = bit * 65536 - pr`, then `w[i] += (x[i] * err) >> R`, and each input estimate learns the bit.

| mixer   | N | sets | R  | every weight starts at |
|---------|---|------|----|------------------------|
| guess   | 4 | 9    | 17 | 20000 |
| literal | 7 | 16   | 16 | 13000 |

### 6.4 Correctors

A corrector has, for each context, 33 numbers. Number `j` starts at `squash((j - 16) * 192)`. To refine `p`:

    s = stretch(p) + 3072,  i = s / 192,  w = s mod 192
    q = (row[i] * (192 - w) + row[i+1] * w) / 192
    answer = (p + q) >> 1, held to 32..65503

To learn a bit, only one number moves: `row[i]`, or `row[i+1]` if `w >= 96`. With `t` as above, it gains `(t - number) >> 6`. The guess corrector has 153 contexts and the literal corrector 256.

### 6.5 One byte: the guess

First ask: is this byte the same as `last`?

Let `same` be the window places whose byte equals `last`, and:

- `mask`: an 8-bit number, bit `i` set if place `i` is in `same`, for places 0 to 7
- `near`: how many of places 0 to 7 are in `same`
- `far`: how many of places 8 to 23 are in `same`
- `count = near * 17 + far`
- `run`: how many places in a row from 0 are in `same`, at most 8
- `form`: if `second == last`, 0 when `third == last` and else 2. Otherwise 3 when `third == last`, 4 when `third == second`, else 5

The four inputs, in order, are estimates from four tables, at `mask`, `last * 6 + form`, `last * 256 + second`, and `count`. The guess mixer uses weight set `run`. Its answer is refined in context `count` and the bit is read. Then the mixer and corrector learn it. A 1 means the byte is `last`, and nothing more is read.

### 6.6 One byte: spelling it out

Otherwise the eight bits follow, top first. `node` starts at 1 and takes each bit: `node = node * 2 + bit`. The byte is `node - 256`. `alike` is the set of window places whose byte begins with the bits read so far (at first all 64).

The bits come in two halves of four. At the start of a half, `which` is 0 for the first and `node - 15` for the second, and `leaf` is 1. After each bit, `leaf = leaf * 2 + bit`. Four tables each hold groups of 16 estimates. The group is chosen once a half:

| table  | group |
|--------|-------|
| plain  | `which` |
| first  | `last * 17 + which` |
| second | `second * 17 + which` |
| skip   | `((h + which * 0x9E3779B1) * 0x85EBCA6B mod 2^32) >> (32 - H)` |

where `h = ((last * 256 + third) * 2246822519 + 12345) mod 2^32`, and `H` is the smallest number from 12 up with `16 * 2^H >= 2m`, at most 18.

For the bit at position `shift` (7 down to 0):

- `ruled`: if the bits so far are the top bits of `last` (that is, `(last + 256) >> (shift + 1) == node`), then 1 plus bit `shift` of `last`. Else 0.
- If `shift` is 0 and `ruled` is not 0, the byte cannot be `last`, so the bit is 1 if `ruled` is 1 and else 0. Nothing is read or learned.
- Otherwise `ones` is how many places in `alike` have bit `shift` set, and `zeros` how many do not.

The seven inputs are:

1. to 4. estimate `leaf` of the group in plain, first, second and skip
5. `ruled` table at `shift * 3 + ruled`
6. `window` table at `shift * 256 + step(ones) * 16 + step(zeros)`
7. `recent` table at `shift * 256 + r`

`step(c)` maps counts to 0..14: 0 to 6 are themselves, 7 gives 6, 8-9 give 7, 10-12 give 8, 13-16 give 9, 17-22 give 10, 23-30 give 11, 31-46 give 12, 47-62 give 13, and 63-64 give 14.

`r` looks at the nearest three places in `alike`, or as many as there are. `found` is how many that is. Bit `j` of `ways` is bit `shift` of the byte at the `j`th of them. `back` is from the place of the nearest: 0, 1 and 2 are themselves, 3-4 give 3, 5-8 give 4, 9-16 give 5, 17-32 give 6, 33 and up give 7. With none, `back` is 0. Then `r = (found * 8 + ways) * 8 + back`.

The literal mixer uses weight set `shift`, plus 8 if `ruled` is not 0. Its answer is refined in context `node` and the bit is read. The mixer and corrector learn it, and `alike` keeps the places that agree with it.

## 7. The sort

The sort is the Burrows-Wheeler transform of the data with an end marker `$` below every byte. The rows are the sorted endings of `data + $`, so row 0 is `$` alone. The decoded bytes are the last column with the `$` left out, and `primary` is the row it was in. `primary` MUST be 1 to `n`.

To undo it, put `$` back at row `primary` to get the column `L`. Let `LF(row)` be 1, plus the number of bytes in `L` smaller than `L[row]`, plus the number of rows above `row` with the same byte. Start at row 0 and, for `i` from `n - 1` down to 0, set `data[i] = L[row]` and `row = LF(row)`. Reaching `$` before all `n` bytes are out is damage.

## 8. Undoing the shape

**Plain.** Nothing to do.

**Columns.** With `rows = n / width`, the first `rows * width` bytes are read column by column: the next byte goes to row `r`, column `c`, at `r * width + c`, for each `c`, then each `r`. A last part record stays where it is.

**Steps.** For `i` from `width` to `n - 1` in order, add byte `i - width` to byte `i`, modulo 256.

**Lines.** The data is a run of entries: a byte `drop`, then the new bytes of a line, up to and including its newline (the last line may have none). A line is the first `len(above) - drop` bytes of the line above, then the new bytes. `len` does not count the newline. A `drop` of 255 shares nothing. The line above the first is empty. A `drop` below 255 that is more than `len(above)` is damage, and so is any result not exactly `raw` bytes long.

## 9. Unsorted blocks

| kind | name  | width | before the model |
|------|-------|-------|------------------|
| 3    | x86   | 0     | call distances turned into places (9.1) |
| 4    | ARM   | 0     | the same, for 64-bit ARM (9.1) |
| 6    | other | 0     | nothing |

There is no sort, so there is no `n` and no `primary`:

    rest = first:varint  walk0[first]  walk1[...]

Decode `raw` bytes from the two walks as in sections 4 and 5, with `n = raw` and the model of 9.2 in place of section 6. The two halves joined in file order are the data. Then, for kinds 3 and 4, undo 9.1.

### 9.1 Calls

**x86.** Set `i = 0`. While `i + 5 <= n`: if byte `i` is not `0xE8` or `0xE9`, add 1 to `i`. Otherwise let `p` be the four bytes after it. If `p[3]` is `0x00` or `0xFF`, let `v = p[0] * 65536 + p[1] * 256 + p[2]`, add `0x1000000` if `p[3]` is `0xFF`, and take away `i + 5`, modulo 2^32. Then `p[0]`, `p[1]`, `p[2]` are the three low bytes of `v`, lowest first, and `p[3]` is `0xFF` if `v & 0x1000000` is not 0, else 0. Either way, add 5 to `i`.

**ARM.** For every `i` that is a multiple of 4 with `i + 4 <= n`, let `v` be the four bytes there, lowest first. If `v >> 26` is `0x25`, replace them with `0x94000000 | ((v - i / 4) & 0x3FFFFFF)`.

### 9.2 The model for unsorted blocks

Each walk has its own, sized by `m` as in section 5. "The bytes before", `last` and `second` are as in section 6, and `past` is the last eight of them as one number, the newest lowest. `at` is the number of bytes already decoded in this walk, and `byte[j]` is the `j`th of them, from 0. All estimates and correctors work as in 6.2 and 6.4.

**The match.** `length` and `match` start at 0. When `length` is not 0, `likely` is `byte[match]`. A table `places` has 2^18 numbers, all 0. After each byte, with `at` now counting it:

1. If `length` is not 0 and `byte[match]` is the new byte, add 1 to both `length` and `match`. Otherwise `length = 0`.
2. If `at < 5`, stop here.
3. Let `h = ((past mod 2^32) + ((past >> 32) & 255) * 0x1000193) * 0x9E3779B1 mod 2^32`, and `place = places[h >> 14]`.
4. If `length` is 0 and `place` is not: `match = place`, then add 1 to `length` while `length < 400`, `length < match` and `byte[match - 1 - length] == byte[at - 1 - length]`.
5. `places[h >> 14] = at`.

**The six contexts.** Let `c = past mod 2^32` and `r = at mod 4`:

    h[0] = c & 0xFFFF
    h[1] = c
    h[2] = (c >> 8) & 0xFFFF
    h[3] = last + r * 256 + (c >> 24) * 65536
    h[4] = (c >> 24) + (past >> 56) * 256 + r * 65536
    h[5] = (c & 0xF0F0F0F0) * 7 + ((past >> 32) & 0xF0)

Then each `h[k]` becomes `(h[k] + k * 0x3C6EF372) * 0x9E3779B1 mod 2^32`.

**Buckets.** Each context has its own table of `2^B` buckets, where `B` is the smallest number from 10 up with `4 * 2^B >= 2m`, at most 17. A bucket is a 16-bit check, at first 0, and estimates numbered 1 to 15. A byte is read top bit first in two halves of four, as in 6.6, with `node` and `leaf` as there. At the start of each half, for each `k`:

    x = (h[k] + j * 0xD6E8FEB9) * 0x85EBCA6B mod 2^32      j is 0 in the first half, node in the second
    x = x ^ (x >> 15)
    i = (x * 0x9E3779B1 mod 2^32) >> (32 - B)
    check = (x | 1) mod 65536

If bucket `i` has this check, use it. Else if bucket `i ^ 1` has it, use that. Else let `a` be bucket `i` and `b` bucket `i ^ 1`. If estimate 1 of `b` has a smaller `seen` than estimate 1 of `a`, take `b`. Otherwise take `a`, and set the `seen` of estimate 1 of `b` to `(seen + 1) >> 1`. Empty the taken bucket (all estimates fresh) and give it the check.

**One bit**, at position `shift` (7 down to 0). The bit is `matching` if there is a `likely` and `(likely + 256) >> (shift + 1) == node`. The eight estimates are:

1. to 6. estimate `leaf` of each context's bucket
7. of a table at `last * 256 + node`
8. if `matching`, of a table at `reach * 2 + b`, where `b` is bit `shift` of `likely`. Else a fresh one, thrown away after this bit

`reach` is `length` below 16, `16 + (length - 16) / 4` below 32, `20 + length / 40` below 400, and else 31. `trust` is 0 if not `matching`. Otherwise it is 1 while `length < 8`, 2 while `length < 24`, and then 3.

There are two sets of eight weights: one picked by `node + 256 * trust`, one by `second * 8 + shift`. Every weight starts at 14000. With `x[i] = stretch` of estimate `i`, each set gives `p = squash((sum of (w[i] >> 4) * x[i]) >> 12)`. Call the two answers `p1` and `p2`. Add their stretches, halve that sum rounding toward zero, and squash it. A corrector with 1024 contexts refines the result in context `node + 256 * trust`, and the bit is read.

To learn it, each set, with its own `p` of `p1` or `p2` and `err = bit * 65536 - p`, does `w[i] += (x[i] * err) >> 14` and holds `w[i]` to -1048576..1048576. Then the eight estimates and the corrector learn the bit.

## 10. Sound blocks

Kind 6, width 3, in version 14 and up. The block holds runs of 16-bit sound, signed, lowest byte first. A *frame* is one sample for each channel, in channel order. `n` is `raw`.

    rest = count:varint  run*count  size:varint len:varint other[len]  sound
    run  = gap:varint frames:varint channels:varint

`gap` is how many bytes lie between the end of the run before (or the start of the block) and this run. A reader MUST refuse the block unless `count` is 1 to `n / 4096`, every `channels` is 1 to 8, every run takes at least 4096 bytes (`frames * 2 * channels`), and the gaps and runs fit in `n`.

`other` is every byte that is in no run, in order. `size`, how many there are, MUST be `n` less the bytes of all runs. `len` MUST NOT be more than `size`, nor less than `size / 12000`. If `len` equals `size` the bytes are as they are. Otherwise `other` is a packed payload (section 3) that unpacks to `size` bytes, and it MUST NOT be a sound, mesh or deep block.

`sound` is, for each run in order, one stream, or two if `frames` is at least 131072:

    stream = length:varint data[length]

Two streams hold the first `frames / 2` frames and then the rest. Each stream is one arithmetic-coded stream (section 4) with everything below starting fresh, and MUST be used up exactly. Nothing may follow the last one.

### 10.1 Numbers

A *reader of numbers* has `mean`, from 4096, and any number of chances, each from 32768. To read a bit with chance `q`, decode it with `p` equal to `q` held to 32..65503. Then `q` gains `(65535 - q) >> 6` for a 1, or loses `q >> 6` for a 0.

To read a number, let `level = (mean >> 4) + 16`, `top` be the place of its highest 1 bit (bit 0 is the lowest), and `c` be `(top - 4) * 4 + ((level >> (top - 2)) & 3)`, at most 79. Every chance below belongs to one `c`.

1. Read the *zero* bit. A 1 means the number is 0.
2. Otherwise read the *sign* bit. A 1 means it is below zero.
3. Read `length` in five bits, top first: `node` starts at 1, each bit has its own chance for each `node`, and `node = node * 2 + bit`. `length = node - 32` MUST NOT be more than 20.
4. `got` starts at 1, or at 0 if `length` is 0. Read `length - 1` more bits, if that is above 0, each making `got = got * 2 + bit`. The first has one chance for each `length`. The second has two for each `length`, picked by `got & 1`. The rest are read with `p = 32768` and nothing learns.
5. The size of the number is `got + 1`.

Then `mean` gains `((min(size, 65535) << 8) - mean) >> 4`, where `size` is 0 for a zero.

### 10.2 The guess

Let `clip(v, l)` be `v` held to `-l..l`, and `R = 65535 * 16`.

A *learner* of `N` places has weights `w` and a history `h`, all 0, the newest first in `h`.

- Its guess is `clip((sum of w[i] * h[i] + 32768) >> 16, R)`.
- To learn a `miss` at rate `A`: `g = (miss * A * 65536) / (4096 + E)`, where `E` is the sum of the squares in `h`, then `w[i] = clip(w[i] + ((g * h[i] + 32768) >> 16), 2^22)`.
- To push `v`: it goes in front of `h` and the oldest drops off.

Each channel has eight fixed weights `coef`, its last eight samples `past` (newest first), a number `missed`, and three learners: *beside* (16 places, rate 130), *far* (32, 1600) and *near* (16, 2500). All start at 0. Each channel has its own reader of numbers, and one more reader is for weights.

Before every frame whose place in the stream divides by 4096, frame 0 included, read eight numbers for each channel in turn, using the weights reader, and add them to `coef`. No `coef` may then be outside `-2^18..2^18`.

Then for each channel of the frame, in order:

1. `p1 = clip((sum of coef[i] * past[i]) >> 8, 32767 * 16)`.
2. After the first channel, *beside* is pushed the `missed` of the channel before, and `p0` is its guess. In the first channel `p0 = 0`.
3. `p2` and `p3` are the guesses of *far* and *near*.
4. Read a number `d` with the channel's reader. The sample is `x = clip((p1 + p0 + p2 + p3 + 8) >> 4, 32767) + d`, and MUST be -32768 to 32767.
5. `missed = x * 16 - p1` and `r2 = clip(missed - p0, R)`. After the first channel, *beside* learns `r2`.
6. *far* learns `clip(r2 - p2, R)`, then is pushed `r2`.
7. With `r3 = clip(r2 - p2, R)`, *near* learns `clip(r3 - p3, R)`, then is pushed `r3`.
8. `x` goes in front of `past`.

## 11. Mesh blocks

Kind 6, width 1 (binary STL) or 2 (binary PLY), in version 13 and up. `n` is `raw`. A triangle takes `T` bytes: 50 in STL, 13 in PLY.

    rest = count:varint  run*count  stream*S
    run    = gap:varint tris:varint
    stream = size:varint len:varint data[len]

`gap` is how many bytes lie between the end of the run before (or the start of the block) and this run of `tris` triangles. `count` MUST be 1 to `n / T`, and the gaps and runs MUST fit in `n`. Let `total` be the sum of all `tris`.

`S` is 7 for STL and 4 for PLY. `size` is how many bytes the stream holds. `len` MUST NOT be more than `size`, nor less than `size / 12000`. If `len` equals `size` the bytes are as they are. Otherwise `data` is a packed payload (section 3) that unpacks to `size` bytes, and it MUST NOT be a sound, mesh or deep block. Nothing may follow the last stream.

| STL stream | size |
|------------|------|
| 1. plain: every byte in no run | `n - 50 * total` |
| 2. codes | `3 * total` |
| 3. far | at most `15 * total` |
| 4. places | `12 * rows`, with `rows` at most `2 * total + 1024` |
| 5. picks | `total` |
| 6. normals | `12 * total` |
| 7. spares | `2 * total` |

| PLY stream | size |
|------------|------|
| 1. plain | `n - 13 * total` |
| 2. codes | `3 * total` |
| 3. far | at most `15 * total` |
| 4. new | `4 * rows`, with `rows` at most `total + 1024` |

The block is rebuilt in order: for each run, `gap` bytes of plain, then its triangles. The rest of plain comes last. Every row of places or new, and every byte of far, MUST be used.

A *column* of `rows` numbers is `4 * rows` bytes: the highest byte of every number, then the next byte of every number, and so on. places and normals are three columns, one after another, and new is one.

All sums of 32-bit numbers in this section are modulo 2^32. `unzig(z)` is `z >> 1`, with every bit flipped if `z` is odd. `ordered(u)` is `u ^ 0x7FFFFFFF` if the top bit of `u` is set, else `u`.

### 11.1 Corners

Corners are numbered from 0 as they first appear, across all runs. Each keeps the last 8 corners that came *after* it in a triangle, and the last 8 that came *before* it, each of those with the third corner of that triangle. Once a triangle with corners `t0`, `t1`, `t2` is done, for `k` from 0 to 2, with `a = t[k]`, `b = t[(k + 1) mod 3]` and `c = t[(k + 2) mod 3]`: `b` comes after `a`, and `a` comes before `b` with third corner `c`. All lists below are read newest first.

Each corner of a triangle takes one byte of codes. A code of 0 is a new corner (11.2, 11.3). Any other is one seen before:

- 255: read a number from far, written as a `varint`. It is how far back from the newest corner: 0 is the newest.
- else: place `code - 1` in the list of likely corners, counting from 0. It MUST be there.

The likely corners depend on which corner of the triangle this is. Those already in this triangle are left out, as are repeats, and only the first 48 are kept.

- first: the three corners of the triangle before, in order. Then for each of those three in turn, those before it and then those after it. Empty for the very first triangle.
- second: those before `t0`, then those after `t0`.
- third: first each corner that is both before `t1` and after `t0`, in the order of the list before `t1`. Then those before `t1`, after `t0`, after `t1` and before `t0`.

### 11.2 PLY

`next` starts at 0. The number of a new corner is `next + unzig(z)`, where `z` is the next number of new. Then `next` becomes the larger of itself and that number plus 1. A triangle is written as the byte 3 and the three numbers of its corners, each a `u32`.

### 11.3 STL

A corner is three float32 patterns. A new one takes the next row `z` of places, and each part is `ordered(guess + unzig(z))`. The guess, for each part:

- for a third corner, if `t1` comes before `t0`: take the newest such entry, with third corner `c`. The guess is `ordered(t0) + ordered(t1) - ordered(c)`.
- else, for a second or third corner: `ordered` of the corner before it in this triangle.
- else: `ordered` of the newest corner, or 0 if there is none.

Each triangle also takes one byte of picks, which MUST be 0, 1 or 2, and names a normal `want`: 0 is worked out from the corners (11.4), 1 is three zeros, 2 is the normal of the triangle before (zeros at first). With `z` the triangle's row of normals, each part of its normal is `ordered(ordered(want) + unzig(z))`.

A triangle is written as its normal and three corners, twelve `u32`, then two bytes: byte `t` and byte `total + t` of spares, for triangle number `t`, counted from 0 across all runs.

### 11.4 The worked-out normal

These are float32 sums on bit patterns, each rounded to nearest, ties to even, with denormals kept. One thing differs from IEEE 754: a pattern with exponent 255 is read as an ordinary number, as if the exponent went that high. A result too large is infinity with the right sign. An exact zero from adding is negative only if both inputs are, and the sign of a product or quotient is always the two signs' `^`.

With corners `p`, `q`, `r`, let `u = q - p` and `w = r - p`. For `i` from 0 to 2, `v[i] = u[i+1] * w[i+2] - u[i+2] * w[i+1]`, indexes modulo 3. Let `length` be the square root of `(v[0]*v[0] + v[1]*v[1]) + v[2]*v[2]`. If `length` is the pattern 0 or has exponent 255, the normal is three zeros. Otherwise it is `v[i] / length`.

## 12. Not yet described

| what | shape | source |
|------|-------|--------|
| deep blocks (version 12 and up) | kind 7 | `src/deep.hpp` |
| pictures, film (versions 15 and 16) | kind 6, widths 4 and 5 | `src/picture.hpp`, `src/film.hpp` |
| files packed already, and JPEG (versions 17 and 18) | kind 6, widths 6 and 7 | `src/packed.hpp`, `src/jpeg.hpp` |

How a writer picks a shape and cuts a file into blocks is its own choice and not part of the format.
