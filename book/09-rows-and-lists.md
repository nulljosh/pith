# 9. Rows and lists

Sorting works because, in writing, what comes next says a lot about what came before. Plenty of files are not writing. This chapter is about giving the sort a hand.

## Tables

<!-- index: records; columns; steps; spreadsheets -->

Picture a file of measurements. Every record is 8 bytes: a number that counts up, a temperature, and a couple of settings that hardly change. Reading along a row, each byte has little to do with the next. Reading *down* a column, everything is nearly the same as the line above.

The sort only looks along. So pith turns the file on its side first. There are two ways to do it:

- **columns**: write the first byte of every record, then the second byte of every record, and so on.
- **steps**: write each byte as the difference from the one a record earlier.

![The same twelve bytes as rows, as columns and as steps.](art/shapes.svg)

```python
import struct
from model import price

def columns(data, width):
    return b"".join(data[i::width] for i in range(width))

def steps(data, width):
    pairs = zip(data, data[width:])
    return data[:width] + bytes((b - a) & 255 for a, b in pairs)

def unsteps(data, width):
    out = bytearray(data)
    for i in range(width, len(out)):
        out[i] = (out[i] + out[i - width]) & 255
    return bytes(out)

table = b"".join(struct.pack("<IHBB", 1000 + i, 200 + i * i % 37, 7, i // 100)
                 for i in range(1000))
print("as it is  ", len(table))
print("sorted    ", price(table))
print("columns   ", price(columns(table, 8)))
print("steps     ", price(steps(table, 8)))
print("undone    ", unsteps(steps(table, 8), 8) == table)
```

```output
as it is   8000
sorted     918
columns    381
steps      132
undone     True
```

Nothing has been squeezed by turning it. Every byte is still there, or can be worked out again. It has only been put in an order that is easier to guess.

This was one of the biggest gains in pith's history. One of the test files is a spreadsheet of about a million bytes, in records of 13. Version 5 packed it to 49,418 bytes. Version 6, with this step added, got 16,820.

## Finding the width

<!-- index: width of a record -->

Nobody tells pith that the records are 13 bytes long. It has to notice.

It takes a piece from the middle of the block and lays it over itself, shifted along by 1 byte, then by 2, and so on up to 1,024. For each shift it counts how many bytes are close to the one they landed on. In prose, no shift stands out. In a table, one does.

Then it does what this whole program does when it is unsure: it tries. It packs a small sample each way and keeps the smallest. If nothing wins by at least 2 percent, the block is left alone.

> **Note** The choice is written at the front of the block, so the reader never has to work it out. Packing can afford to look around. Unpacking just does as it is told.

## Sorted lists

<!-- index: lists, sorted -->

A dictionary, a list of file paths, a column of rising numbers. Every line starts like the one above it.

```python
def lines_out(text):
    out, above = [], ""
    for line in text.split("\n"):
        shared, most = 0, min(len(line), len(above))
        while shared < most and line[shared] == above[shared]:
            shared += 1
        out.append((len(above) - shared, line[shared:]))
        above = line
    return out

def lines_back(changes):
    lines, above = [], ""
    for drop, new in changes:
        above = above[:len(above) - drop] + new
        lines.append(above)
    return "\n".join(lines)

words = "peel\npeeled\npeeler\npeeling\npith\npithy\npitted"
changes = lines_out(words)
for change in changes:
    print(*change)
print(lines_back(changes) == words)
```

```output
0 peel
0 ed
1 r
2 ing
6 ith
0 y
2 ted
True
```

Each line is now "drop this many letters from the end of the line above, then add these". Why count the letters dropped, and not the ones shared? Because that number stays small and steady. In a list of long file paths the shared part might be 40 letters or 60, but moving to the next file nearly always drops just the last name.

Look at what it does to a list of numbers going up by 7.

```python
from model import price

def lines_out(text):
    out, above = bytearray(), b""
    for line in text.split(b"\n"):
        shared, most = 0, min(len(line), len(above))
        while shared < most and line[shared] == above[shared]:
            shared += 1
        out += bytes([len(above) - shared]) + line[shared:] + b"\n"
        above = line
    return bytes(out)

numbers = "\n".join(str(n) for n in range(10000, 24000, 7)).encode()
print("as it is  ", len(numbers))
print("sorted    ", price(numbers))
print("as changes", price(lines_out(numbers)))
```

```output
as it is   11999
sorted     1097
as changes 228
```

The real pith takes 60,000 such numbers, 404,570 bytes of them, down to 588. xz needs 26,500. The numbers were hardly information at all. "Count up by 7" says it.

## A folder

<!-- index: folders; tar -->

A folder is a list of files, and the same question comes up. What belongs beside what?

The old way is to run all the files together with `tar` and pack the result. For two hundred small Python files, that is just right: each one teaches the model something about the next. For eleven files with nothing in common, it is a mistake. The eleven files of the Canterbury corpus, the usual test set, come to 378,855 bytes packed one at a time, and 440,563 as one tar. The spreadsheet wants to be columns, the program wants to be left unsorted, and one block can only be one thing.

So pith does both. Small text files go together. Other small files go with their own kind. Anything past 256 KB gets blocks to itself. The eleven files come to 379,831, and that includes their names, dates and permissions.

```sh
pith c photos photos.pith
pith d photos.pith photos2
```

Inside, it is still a tar file, so `tar` can read what `pith d photos.pith -` writes.

> **Try it yourself**
> 1. Use the wrong width for `steps`, 7 in place of 8. What does the table cost then?
> 2. Write `uncolumns`. Mind the case where the last record is cut short.
> 3. What would `lines_out` do to a list in no order? Shuffle the numbers and see.
