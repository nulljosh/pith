# Pith brand kit and design system

An orange cut in half. The white middle is the pith, and the segments run out from it.

## The mark
A slice on a black tile: orange peel, white pith, eight segments, one green leaf.

- `icon.svg` here is the source of truth, and `site/icon.svg` is its copy for the landing nav and the favicon. The README opens with `orange.gif` (`orange-dark.gif` on a dark page): the 3D orange from the landing page being squeezed, filmed from the page itself.
- `mark.svg` is the slice alone in `currentColor`, for your own background.
- Clear space equal to the width of the peel. Smallest size 16 px.
- Never recolour the slice, tilt it, or put text on the tile.

## Name
Written "Pith" in sentences and `pith` as a command. Never "PITH", except as the four bytes that open a file.

## Colour
| Role | Light | Dark |
|---|---|---|
| Background | `#ffffff` | `#000000` |
| Text | `#111214` | `#f5f5f7` |
| Main button | `#000000`, white words | `#ffffff`, black words |
| Card, wide tiles, second button | `#f5f5f7` | `#161719` |
| Second text | `#565b66` | `#a3a8b3` |
| Lines | `#e3e5e9` | `#2a2d33` |
| Terminals | `#000000` | `#0c0d0e` |
| Links, focus | `#bd4b00` | `#ff9a3d` |
| Orange words, 40 px and up | `#e65c00` | `#ff9a3d` |
| Bytes already written | `#ffe9d6` | `#3a2210` |
| Peel, our bar in a chart | `#ff7a00` | same |
| Pulp, orange on black | `#ffb347` | same |
| Leaf | `#3fbf5f` | same |
| Icon tile | `#2a2c30` to `#000000` | same |

White first, then black, then cool greys. Orange is the one colour Pith owns, and it is kept for the fruit, the middle, our own bar in a chart, and links. Buttons are black or white, never orange. Green appears once, on the leaf. No blue, no beige, no purple.

Five more come from the pictures: citron `#d69f01`, vermilion `#e77758`, amber `#8f2c22`, leaf shade `#395f68`, kingfisher `#4d708e`. They stay inside the pictures and the book's drawings, never on a page's own parts.

## Type
**Pith Sans** is our own typeface: a round, open, quiet sans in the spirit of San Francisco. It is cut from Figtree under the Open Font License (`font/OFL.txt`) by `../tools/gen-font.py`. Code is SF Mono, then Menlo. The Mac app keeps the system font.

| File | What it is |
|---|---|
| `PithSans.woff2` | The text cut, weights 400 to 800 |
| `PithSans-Italic.woff2` | Its italic, weights 400 to 700 |
| `PithSans-Display.woff2` | 700 only. Every dot is a halved orange |

| Use | Size | Weight |
|---|---|---|
| Hero title, display cut | 44 to 92 px | 700 |
| Section title | 40 px | 600 |
| Tile title | 22 px | 600 |
| Body | 17 px on 24, 18 in the book | 400 |
| Small, code | 13 to 15 px | 400 |

The display cut is set at -0.01em, with extra room built in between pairs that would touch (r and t, r and y, f and t). Section titles are set at -0.015em.

The display cut is for words at 44 px and up. Never use it for numbers: 7.4 has to read as 7.4.

## Pictures
Real citrus, from museums. `../book/plates.json` lists each one with its maker, date, page and crop, and `../tools/gen-plates.py` fetches and cuts them.

- Marked CC0 by the museum itself. No stock photos, no made-up paintings.
- Twice as wide as tall, 14 px corners, cropped close to the fruit.
- One line under it that ties it to the page, then title, maker, date and museum, with a link.
- Paper that has yellowed goes back to white. No other change: no filters, no tints, no text on top.
- Never the same picture twice in one book.

## Space and shape
- Space on the 8 point grid.
- Cards and pictures 14 px corners, the demo 28 px, controls are 48 point capsules.
- The hero is white. Half a slice rises from behind the demo and turns as the page moves.
- Focus is a 2 px ring in the accent.
- Motion is 0.2 s ease and honours reduced motion.

## The demo
The first thing on the site is a real file, not a drawing of one. Each kind of file is sent packed, unpacked in the page by Pith itself, and shown for what it is: a model turns, a song plays, a game can be played. Its size sits beside it next to gzip and xz. `../tools/gen-demos.py` packs and measures them, and `../site/demos/SOURCES.md` says where each came from. Files that barely shrink (JPEG, MP3, MP4) are in the chart too.

## Voice
Plain English, short sentences, real numbers. Say what it costs as well as what it wins. No jargon without a line that explains it.

## Files
- `tokens.css`: the colours and fonts above as CSS variables. It expects the font files at `/fonts`, from `../site/fonts`.
- `../site/landing.css`, `../site/hero.css`: the components (pill nav, hero, demo, tiles, bars, specs, footer).
- `../site/brand/`: this kit as a page, at pith.jaybulb.com/brand.
