# The Pith Book

How files get smaller, for anyone from ten to ninety. tools/gen-book.py turns each "## " heading below into one page of pith.jaybulb.com/book. One idea a page, plain words, at most 80 words each. The "art:" line names the picture, from book/plates.json.

## Meet Pith.
art: preface

Pith makes files smaller. A song, a photo, a 3D model, a whole folder.

Later it gives the file back exactly as it was, every byte.

It is free, and anyone may read how it is made.

The pith is the white part of an orange, just under the peel. It holds the fruit together.

## Why files shrink.
art: 02

Most files repeat themselves. A book uses the same words again and again. A photo of the sky is mostly blue.

If you can guess what comes next, you do not need to write it down. You only write the surprises.

That is all a compressor does. It guesses well, and it keeps the surprises.

## Like goes with like.
art: 04

First Pith sorts the file, so that letters followed by the same thing end up side by side. English turns into long stretches like this:

`eeeeaeeeeoeee`

Nothing is lost. The sorted file and one number are enough to put every letter back where it was.

Two people named Burrows and Wheeler worked this out in 1994.

## Start in the middle.
art: 05

Most compressors read a file from the front. Pith cuts it open and starts in the middle.

One walk goes forward to the end. The other goes backward to the start.

The two walks do not need each other, so two parts of your computer can work at the same time.

## Guess, then check.
art: 06

At every step Pith asks one question: is this byte the same as the last one?

Usually it is, and a yes costs almost nothing.

When the answer is no, Pith spells the byte out a bit at a time, guessing each bit from the bytes it has just seen.

It learns as it goes. Every file teaches it something new.

## Less than a bit.
art: 08

A sure guess should cost almost nothing. A surprise should cost a lot.

A trick called arithmetic coding does exactly that. The surest guess in Pith costs about a thousandth of a bit.

So a thousand easy answers fit in the room of one hard one.

## Every kind of file.
art: 09

A spreadsheet is rows. A song is a wave. A photo is a grid of dots. A film is nearly the same photo, again and again. A 3D model is triangles that share their corners.

Pith looks at what a file is made of first, and lines it up so the guessing is easy.

A 3D orange of 1.22 MB comes out at 119 KB.

## What will not shrink.
art: 10

JPEG photos, MP3 songs and MP4 films are packed already. Somebody has squeezed the juice out.

Pith takes a little more, a few parts in a hundred at most. No compressor does much better.

Half the size is for raw files: the ones nobody has squeezed yet.

## Every byte comes back.
art: 11

Pith is lossless. A photo comes back with every dot, and a program with every instruction.

Each packed file carries a check of the original. If it was damaged on the way, Pith says so and stops.

It never hands you a file that is nearly right, and `pith r` saves every part that is still whole.

## How small?
art: 07

Take eleven test files that the people who make compressors have shared for years.

gzip leaves 26 parts in every hundred. xz leaves 18. Pith leaves 13.

Four 3D models come out 88 parts in a hundred smaller.

A PNG is packed already, so Pith opens it, packs the picture inside, and closes it again. Five of ours came out 60 parts in a hundred smaller.

## Slow, and worth it.
art: 03

Pith packs three or four megabytes a second. gzip is many times quicker.

Use gzip when you are in a hurry.

Use Pith when a file will be kept, sent or stored for a long time, and small matters more than quick.

## Get started.
art: a

On a Mac, download the app from pith.jaybulb.com and drop a file on its window.

If you like typing commands:

`brew install nulljosh/tap/pith`

`pith c book.txt book.pith`

`pith d book.pith book.txt`

The c packs and the d unpacks. Add -s for the smallest file Pith can make.

## Things to try.
art: 01

Drop a file on pith.jaybulb.com and watch it shrink in your browser. It never leaves your computer.

Heckle the orange. It answers back.

Pack a whole folder:

`pith c photos photos.pith`

Pack a JPEG and see how little it moves.

## What's next.
art: 12

An app for iPhone and iPad.

JPEG photos, MP3 songs and MP4 films: take what little is left.

Faster packing, so you wait less.

## Come say hi.
art: 13

Everything Pith is made of is at github.com/nulljosh/pith. Tell us when something breaks.

Grown-ups who want more will find the whitepaper there, with every number and how it was measured.
