# Pith brand kit and design system

An orange cut in half. The white middle is the pith, and the segments run out from it.

## The mark
A slice on a blue tile: orange peel, white pith, eight segments, one green leaf.

- `../icon.svg` is the source of truth. The README, the landing nav and the favicon all use it.
- `mark.svg` is the slice alone in `currentColor`, for your own background.
- Clear space equal to the width of the peel. Smallest size 16 px.
- Never recolour the slice, tilt it, or put text on the tile.

## Name
Written "Pith" in sentences and `pith` as a command. Never "PITH", except as the four bytes that open a file.

## Colour
| Role | Light | Dark |
|---|---|---|
| Accent, links, focus | `#a84300` | `#ff9a3d` |
| Text on the accent | `#ffffff` | `#1f1004` |
| Background | `#ffffff` | `#0f1012` |
| Card | `#f3f4f6` | `#191b1f` |
| Wide tiles | `#e6edf8` | `#16233f` |
| Text | `#16181d` | `#f1f2f4` |
| Second text | `#565b66` | `#a3a8b3` |
| Lines | `#e3e5e9` | `#2a2d33` |
| Hero sky, terminals | `#0c1f47` navy | same |
| Peel | `#ff7a00` | same |
| Pulp, orange on navy | `#ffb347` | same |
| Leaf | `#3fbf5f` | same |
| Icon sky | `#1b4fd8` to `#0c1f47` | same |

White and cool greys, navy, and orange as the one colour Pith owns. Green appears once, on the leaf. No beige, no purple.

Five more come from the pictures: citron `#d69f01`, vermilion `#e77758`, amber `#8f2c22`, leaf shade `#395f68`, kingfisher `#4d708e`. They are for drawings and covers that sit beside a picture, never for buttons or links.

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
- Cards and pictures 14 px corners, the hero 28 px, controls are 48 point capsules.
- Focus is a 2 px ring in the accent.
- Motion is 0.2 s ease and honours reduced motion.

## Voice
Plain English, short sentences, real numbers. Say what it costs as well as what it wins. No jargon without a line that explains it.

## Files
- `tokens.css`: the colours and fonts above as CSS variables. It expects the font files at `/fonts`, from `../site/fonts`.
- `../site/landing.css`, `../site/hero.css`: the components (pill nav, hero card, tiles, bars, specs, footer).
- `../site/brand/`: this kit as a page, at pith.jaybulb.com/brand.
