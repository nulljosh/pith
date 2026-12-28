# Where the demo files came from

| File | What | Source | Licence |
|---|---|---|---|
| `toutatis.stl` | Asteroid 4179 Toutatis | [NASA 3D Resources](https://github.com/nasa/NASA-3D-Resources), 3D Printing | US government work, public domain |
| `wrench.stl` | The ratchet wrench NASA emailed to the space station in 2014 | [NASA 3D Resources](https://github.com/nasa/NASA-3D-Resources), 3D Printing | "Free and without copyright" |
| `galileo.stl` | The Galileo spacecraft | The same | The same |
| `orange.stl` | An orange, with colours | [tools/gen-orange.py](../../tools/gen-orange.py) | Ours, CC0 |
| `wing.stl` | A sauced chicken wing, left out of the chart | [tools/gen-wing.py](../../tools/gen-wing.py) | Ours, CC0 |
| `battery.stl`, `duck.stl`, `cap.stl`, `bulb.stl`, `pin.stl`, `die.stl`, `plunger.stl`, `key.stl`, `teeth.stl`, `roll.stl` | The junk drawer, left out of the chart | [tools/gen-junk.py](../../tools/gen-junk.py) | Ours, CC0 |
| `march.wav` | "Jack Tar", John Philip Sousa, 1903. Seconds 4 to 16, one channel, 22,050 samples a second | [The US Marine Band, 2011](https://archive.org/details/JackTar) | Public domain mark |
| `orange.bmp` | A picture from the book, 640 by 320, three bytes a dot | [The book's plates](../../book/plates.json) | CC0 from the museum |
| `orange.jpg` | The same picture as a progressive JPEG | made from `orange.bmp` | As its source |
| `orange.png`, `paper.docx` | The same picture as PNG, and our whitepaper as a Word file | made from `orange.bmp` with sips and from `docs/whitepaper.md` with textutil | As their sources |
| `hohohorde.wasm` | Ho Ho Horde 0.1.0 | [nulljosh/hohohorde](https://github.com/nulljosh/hohohorde) | Apache 2.0 |
| `gertie.y4m` | "Gertie the Dinosaur", Winsor McCay, 1914. Five seconds, 176 by 140, ten frames a second, grey | [Internet Archive](https://archive.org/details/gertiethe-dinosaur-512kb) | Public domain mark |
| `kennedy.xls`, `alice.txt` | Two files of the Canterbury corpus | [corpus.canterbury.ac.nz](https://corpus.canterbury.ac.nz) | Free test set |

The song, picture and film were cut from files that had been packed with loss once already (MP3, JPEG, MP4). The sizes compare the same WAV, BMP and Y4M file in every program.

Beside pith the page shows gzip -9, zstd --ultra -22, brotli -q 11 -w 24 and xz -9, and the lossless formats made for one kind of file: FLAC -8 for the song, WebP and JPEG XL for the picture, FFV1 and H.265 for the film. Those keep every sample or pixel, not the file's own bytes. `tools/gen-demos.py` has the exact commands.
