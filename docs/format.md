# The Pith File Format

Versions 11 to 13. This is a draft: it describes the container, stored blocks and sorted blocks in full. The other block kinds are listed in section 9 and not yet described. Where this text and `src/` disagree, `src/` and the files in `tests/frozen` are right, and this text has a bug.

`tools/unpith.py` is a second reader, in Python, written to this text. It shares no code with `src/`.

## 1. Conventions

All arithmetic is on exact integers. `>>` rounds toward minus infinity, also for negative numbers. `/` between integers drops the remainder, and is only used here on numbers that are not negative. `^`, `&` and `|` work on bits.

A `u32` is four bytes, lowest first. A `varint` holds a number below 2^32 in one to five bytes, seven bits each, lowest first. The top bit of a byte is set if another byte follows.

`crc` is CRC-32 as used by gzip and zip (polynomial `0xEDB88320`, start and final value inverted).

## 2. File

    file  = "PITH" version block* end
    end   = 0x00 check:u32
    block = 0x01 raw:u32 len:u32 check:u32 payload[len]     packed
          | 0x02 raw:u32 check:u32 data[raw]                stored

`version` is one byte: 11, 12 or 13. A version 12 file may hold deep blocks. A version 13 file may hold deep and mesh blocks.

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

`shape` is `width * 8 + kind`. A sorted block has one of these kinds:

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

## 9. Not yet described

| what | shape | source |
|------|-------|--------|
| x86 and ARM programs | kinds 3 and 4 | `src/calls.hpp`, `src/direct.hpp` |
| other binary files | kind 6, width 0 | `src/direct.hpp` |
| meshes (version 13) | kind 6, width 1 (STL) or 2 (PLY) | `src/mesh.hpp` |
| deep blocks (version 12 and up) | kind 7 | `src/deep.hpp` |

How a writer picks a shape and cuts a file into blocks is its own choice and not part of the format.
