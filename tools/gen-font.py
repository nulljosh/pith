#!/usr/bin/env python3
"""Pith Sans, from Figtree (SIL Open Font License, brand/font/OFL.txt).

    uv run --with fonttools --with brotli python tools/gen-font.py <folder with figtree.ttf and figtree-italic.ttf>

Three files go to site/fonts: the text cut (weights 400 to 800), its italic, and the display cut, whose dots are halved
oranges. The sources are ofl/figtree in github.com/google/fonts."""
import math, os, sys
from fontTools.otlLib.builder import PairPosBuilder, buildValue
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.subset import Options, Subsetter
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

OUT = "site/fonts"
LATIN = [*range(0x20, 0x7F), *range(0xA0, 0x180), 0x2013, 0x2014, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E, 0x2022, 0x2026, 0x2032,
         0x2033, 0x20AC, 0x2122, 0x2190, 0x2191, 0x2192, 0x2193, 0x2212, 0x2248, 0x2260, 0x2264, 0x2265, 0x00BD, 0x2153, 0x215B]
DOTTED = "i j period colon semicolon exclam question ellipsis iacute igrave".split()


def bend(cx, cy, r, a, b, n):
    """The control points of n quadratic curves along a circle from angle a to b. TrueType fills in the points between."""
    half = (b - a) / n / 2
    far = r / math.cos(half)
    return [(round(cx + far * math.cos(a + half * (2 * k + 1))), round(cy + far * math.sin(a + half * (2 * k + 1)))) for k in range(n)]


def at(cx, cy, r, a):
    return round(cx + r * math.cos(a)), round(cy + r * math.sin(a))


def orange(pen, cx, cy, r, segments=6):
    """A halved orange: the rind, a white ring of pith, and segments that run out from the middle."""
    turn = 2 * math.pi
    for radius, a, b in ((r, turn, 0), (r * .80, 0, turn)):   # the second runs the other way, so it is a hole
        pen.qCurveTo(*bend(cx, cy, radius, a, b, 8), None)
        pen.closePath()
    outer, inner, gap = r * .67, r * .16, r * .07             # gap: half the pith between two segments, the same all the way out
    half = turn / segments / 2
    ao, ai = half - math.asin(gap / outer), half - math.asin(gap / inner)
    for k in range(segments):
        a = turn * k / segments + turn / 4
        pen.moveTo(at(cx, cy, outer, a + ao))
        pen.qCurveTo(*bend(cx, cy, outer, a + ao, a - ao, 2), at(cx, cy, outer, a - ao))
        pen.lineTo(at(cx, cy, inner, a - ai))
        pen.lineTo(at(cx, cy, inner, a + ai))
        pen.closePath()


def contours(font, name):
    pen = DecomposingRecordingPen(font.getGlyphSet())
    font.getGlyphSet()[name].draw(pen)
    out = [[]]
    for op in pen.value:      # a contour ends at closePath; a circle has no moveTo to start it
        out[-1].append(op)
        if op[0] == "closePath":
            out.append([])
    return out[:-1]


def cut_dots(font, grow):
    changed = 0
    for name in DOTTED:
        if name not in font["glyf"].glyphs:
            continue
        pen = TTGlyphPen(None)
        for c in contours(font, name):
            b = BoundsPen(None)
            for op, args in c:
                getattr(b, op)(*args)
            x0, y0, x1, y1 = b.bounds
            w, h = x1 - x0, y1 - y0
            if max(w, h) < font["head"].unitsPerEm * .3 and abs(w - h) < .12 * w:
                r = max(w, h) / 2 * grow
                cy = (y0 + y1) / 2
                if y0 < 30:                # a dot on the line grows upwards, one over a letter from its middle
                    cy = y0 + r
                orange(pen, (x0 + x1) / 2, cy, r)
                changed += 1
            else:
                for op, args in c:
                    getattr(pen, op)(*args)
        glyph = pen.glyph()
        font["glyf"][name] = glyph
        glyph.recalcBounds(font["glyf"])
        font["hmtx"][name] = (font["hmtx"][name][0], glyph.xMin)
    return changed


def space(font, pairs):
    """Extra room for pairs that touch at headline size. A lookup of its own, so it adds to the kerning Figtree already has."""
    b = PairPosBuilder(font, None)
    for (left, right), units in pairs.items():
        b.addGlyphPair(None, left, buildValue({"XAdvance": units}), right, None)
    gpos = font["GPOS"].table
    gpos.LookupList.Lookup.append(b.build())
    gpos.LookupList.LookupCount = at_end = len(gpos.LookupList.Lookup)
    for r in gpos.FeatureList.FeatureRecord:
        if r.FeatureTag == "kern":
            r.Feature.LookupListIndex.append(at_end - 1)
            r.Feature.LookupCount = len(r.Feature.LookupListIndex)


def rename(font, family, style):
    n = font["name"]
    ps = family.replace(" ", "") + "-" + style.replace(" ", "")
    for i, text in {1: family, 2: style, 3: "Pith;" + ps, 4: f"{family} {style}", 6: ps, 16: family, 17: style, 25: family.replace(" ", ""),
                    7: "", 0: n.getDebugName(0).rstrip(".") + ". Changes copyright 2026 Joshua Trommel."}.items():
        n.removeNames(nameID=i)
        if text:
            n.setName(text, i, 3, 1, 0x409)


def make(source, out, family, style, limits, dots=False):
    font = TTFont(source)
    keep = ["kern", "mark", "mkmk", "ccmp", "locl", "lnum", "tnum", "pnum", "calt", "frac"] + ([] if dots else ["liga"])   # an f would sit on the orange
    opt = Options(layout_features=keep, hinting=False, name_IDs=["*"], notdef_outline=True)
    s = Subsetter(opt)
    s.populate(unicodes=LATIN)
    s.subset(font)
    font = instantiateVariableFont(font, limits)
    if dots:
        print("  dots cut:", cut_dots(font, 1.16))
        space(font, {("r", "t"): 22, ("r", "f"): 22, ("r", "v"): 14, ("r", "w"): 14, ("r", "y"): 14, ("t", "t"): 14, ("f", "t"): 18,
                     ("s", "t"): 8, ("e", "period"): 8, ("s", "period"): 8})
    rename(font, family, style)
    font.flavor = "woff2"
    path = os.path.join(OUT, out)
    font.save(path)
    print(path, os.path.getsize(path) // 1024, "KB", len(font.getGlyphOrder()), "glyphs")


if __name__ == "__main__":
    os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    src = sys.argv[1]
    os.makedirs(OUT, exist_ok=True)
    roman, italic = os.path.join(src, "figtree.ttf"), os.path.join(src, "figtree-italic.ttf")
    make(roman, "PithSans.woff2", "Pith Sans", "Regular", {"wght": (400, 800)})
    make(italic, "PithSans-Italic.woff2", "Pith Sans", "Italic", {"wght": (400, 700)})
    make(roman, "PithSans-Display.woff2", "Pith Sans Display", "Bold", {"wght": 700}, dots=True)
