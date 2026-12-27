# Pith brand kit and design system

An orange cut in half. The white middle is the pith, and the segments run out from it.

## The mark
The slice from the landing page on a black tile: orange peel, white pith, eight segments, one green leaf, inked and painted like the cartoons.

- `../tools/gen-icon.py` draws it and makes every size: `icon.svg` here and in `site/`, `site/icon-64.png` for a browser tab, `site/icon-180.png` for a phone, and `mac/Pith.icns`. At 64 px it has fewer, thicker lines. At 32 and under it is flat. Change the script, never a copy. The README opens with `orange.gif` (`orange-dark.gif` on a dark page): the 3D orange from the landing page being squeezed, filmed from the page itself.
- `mark.svg` is the slice alone in `currentColor`, for your own background.
- Clear space equal to the width of the peel. Smallest size 16 px.
- Never recolour the slice, tilt it, or put text on the tile.

## Name
Written "Pith" in sentences and `pith` as a command. Never "PITH", except as the four bytes that open a file, or lettered on an object in a picture.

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
| Section title | 40 px, 30 on a phone | 600 |
| Tile title | 22 px | 600 |
| Lead under a title | 17 to 22 px | 400 |
| Body | 17 px on 24, 18 on 28 in the book | 400 |
| Small, code | 13 to 15 px | 400 |

The display cut is set at -0.01em, with extra room built in between pairs that would touch (r and t, r and y, f and t). Section titles are set at -0.015em.

The display cut is for words at 44 px and up, so a book title on a phone falls back to the text cut. Never use it for numbers: 7.4 has to read as 7.4.

## Pictures
Real citrus, from museums. `../book/plates.json` lists each one with its maker, date, page and crop, and `../tools/gen-plates.py` fetches and cuts them.

- Marked CC0 by the museum itself. No stock photos, no made-up paintings.
- Cut twice as wide as tall and cropped close to the fruit, with 14 px corners. A page of the book shows the middle of one, four wide to three tall, with 28 px corners like the demo.
- A code string is the text colour, never green: the leaf is the only green.
- One line under it that ties it to the page, then title, maker, date and museum, with a link.
- Paper that has yellowed goes back to white. No other change: no filters, no tints, no text on top.
- Never the same picture twice in one book.

## Cartoons
The speaker, the crowd and the fruit in the air are drawn like a cartoon short from the 1930s, by `../tools/gen-toon.py` with the kit in `../tools/toon.py`.

- A thick ink line that swells and thins, in dark brown or dark green, never pure black on fruit.
- Pie-cut eyes, white gloves, noodle arms and legs, flat colour with a soft airbrushed shadow and paper grain.
- Twelve drawings a second, held on a still frame for reduced motion.
- The speaker is an orange in a black turtleneck, blue jeans and white trainers, with a chrome microphone. The crowd is other fruit in hats. They are our own characters: never copy one from a film or a game.
- Cartoons are for characters and the fruit around them. A result is always the real thing: a real file, a real screenshot, a real painting.
- On a black page the ink gets a thin light edge so the turtleneck does not vanish.

## Space and shape
- Space on the 8 point grid.
- Cards and pictures 14 px corners, the demo and the drop box 28 px, small things inside a card 8 px.
- Controls are 48 point capsules, 44 on a phone. The chips inside the demo are 40.
- The hero is white. Half a slice rises from behind the demo and turns as the page moves.
- Focus is a 2 px ring in the accent.
- A change of state is 0.2 s ease. Things that travel, like the speaker crossing the stage, take as long as the trip. All of it honours reduced motion.

## The demo
The first thing on the site is a real file, not a drawing of one. Each kind of file is sent packed, unpacked in the page by Pith itself, and shown for what it is: a model turns, a song plays, a game can be played. Its size sits beside it next to gzip and xz. `../tools/gen-demos.py` packs and measures them, and `../site/demos/SOURCES.md` says where each came from. Files that barely shrink (JPEG, MP3, MP4) are in the chart too.

## Voice
Plain English, short sentences, real numbers. Say what it costs as well as what it wins. No jargon without a line that explains it.

## Files
- `tokens.css`: the colours and fonts above as CSS variables. It expects the font files at `/fonts`, from `../site/fonts`.
- `../site/toon/`: the cartoon sheets. `speaker.webp` is 32 drawings, eight to a row.
- `../docs/soul.md` and `../docs/philosophy.md`: who Pith is and what it believes.
- `../site/landing.css`, `../site/hero.css`: the components (pill nav, hero, demo, tiles, bars, specs, footer).
- `../site/brand/`: this kit as a page, at pith.jaybulb.com/brand.
