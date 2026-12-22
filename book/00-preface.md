# Preface

This book is about making files smaller without losing anything. It starts with what a single bit is worth and ends with a working compressor that you have typed in yourself.

It is also a book about one program. Pith is a compressor that starts in the middle of a file and works outward, both ways at once. Along the way you will see every idea inside it, why each one is there, and a few that did not work and were thrown out.

## Who this book is for

You need to have written a little code, in any language. The programs here are in Python, because it is short and most computers have it. Pith itself is in C++, and the last chapter opens that up too, but you can stop before then and still have the whole idea.

There is some arithmetic. There is one logarithm, and it is explained when it arrives.

Every new word is explained the first time it appears, in **bold**.

## How to read it

Read the chapters in order the first time. Each one builds on the last, and some leave behind a file that later ones use. Those have a name at the top of the listing. Type them in and keep them in one folder.

When you see a block like this one, it is a program:

```python
print("start in the middle")
```

and the block under it is what it prints:

```output
start in the middle
```

> **Note** Every program in this book is real. The test suite runs each one and checks that it prints exactly what the page says. The same goes for the sessions, where you see commands typed into a terminal. If a page and the program ever disagree, the tests fail.

On the web, the button at the top hides every output until you have had a guess. Use it. The whole book is about guessing what comes next.

## The one file we squeeze

<!-- index: LICENSE, the example file -->

Most chapters work on the same file: `LICENSE`, the Apache licence that comes with pith. It is 11,358 bytes of plain English, a little stiff, with a lot of repeated phrases. It is in the folder you download with pith, and it will not change, so your numbers will match the ones here.
