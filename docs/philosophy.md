# Philosophy

What Pith believes, and what it gives up for it.

## Every byte comes back
Lossless or nothing. Pith never throws something away to look better in a chart. When the browser demo packs your file it unpacks it again, compares the two, and only then says it worked.

## Know what the file is
A general compressor sees bytes. Pith asks what they are. A 3D model is corners and triangles. A spreadsheet is rows. A program is calls to places. A sorted list is small changes to the line above. Each gets its own kind of block, and that is where the big wins are: 88 percent off four 3D models, where xz gets 72.

## Start in the middle
The pith is the white middle of an orange, and the word also means the part that matters. Pith starts at the middle of a block and works outward both ways, guessing each byte from the ones it has just written. The name is the method.

## Trust nothing you are handed
A packed file may be damaged, or made to do harm. The unpacker refuses it and says why. It never crashes, never writes outside the folder it made, never writes over a file that is already there, and never leaves half a file behind. Every hole we find gets a test that tries the same attack again, forever.

## What opens today opens forever
The format is frozen. The files in `tests/frozen` are never remade. A new idea is a new kind of block beside the old ones, and old files still open.

## The same answer on every machine
Integer arithmetic only, and our own float32 where a mesh needs one. One thread or eight, a Mac, a Linux box or a browser tab: the same bytes come out.

## Say what it costs
Every number is measured, and the command that made it is in the repo. Rivals run at their strongest. Where they win, the page says so: JPEG XL is still ahead on the drawing in the demo, and gzip is far quicker. MP3 and MP4 files barely move, and a JPEG gives up only about a fifth.

## Small enough to read
One language, nothing to install but a compiler, about four thousand lines. Someone curious can read the whole codec in a weekend, and should be able to.

## Show the real thing
The first thing on the site is a real file, sent packed and unpacked in the page by Pith itself. A model turns, a song plays, a game can be played. No drawing of a result stands in for a result.

## Your files stay yours
Nothing is uploaded. The browser demo runs in the tab, and the apps collect nothing.

## What we say no to
- A lossy mode, however good it would look.
- A format change that strands a file someone already packed.
- A number we did not measure.
- A model that has to be downloaded before a file will open.
- A claim that a file shrank when it did not.

## Where it is going
Half the size or better for every kind of raw file, always lossless, at a speed people will wait for. Songs, pictures and film each have their own way now; files that are packed already are next. The steps are in [the roadmap](roadmap.md), and who Pith is while it gets there is in [soul.md](soul.md).
