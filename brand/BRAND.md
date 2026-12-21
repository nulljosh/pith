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

## Type
System sans only, nothing to download. Code is SF Mono, then Menlo.

| Use | Size | Weight |
|---|---|---|
| Hero title | 42 to 92 px | 700 |
| Section title | 40 px | 600 |
| Tile title | 22 px | 600 |
| Body | 17 px on 24 | 400 |
| Small, code | 13 to 15 px | 400 |

## Space and shape
- Space on the 8 point grid.
- Cards 14 px corners, the hero 28 px, controls are 48 point capsules.
- Focus is a 2 px ring in the accent.
- Motion is 0.2 s ease and honours reduced motion.

## Voice
Plain English, short sentences, real numbers. Say what it costs as well as what it wins. No jargon without a line that explains it.

## Files
- `tokens.css`: the colours and fonts above as CSS variables.
- `../site/landing.css`, `../site/hero.css`: the components (pill nav, hero card, tiles, bars, specs, footer).
- `../site/brand/`: this kit as a page, at pith.jaybulb.com/brand.
