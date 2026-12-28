#!/usr/bin/env python3
"""Draws the icon: the slice from the landing page, inked and painted with the same kit (toon.py), on the black tile.

    python3 tools/gen-icon.py [sheet]

Makes brand/icon.svg and its copy site/icon.svg, site/icon-180.png for a phone's home screen, site/icon-64.png for the
browser tab, and mac/Pith.icns. Small sizes are drawn again with fewer, thicker lines, not shrunk. "sheet" only makes
build/icon/sheet.svg, every size side by side, to look at; "ios" makes only the iPhone app's icon. Needs swiftc, and iconutil on a Mac."""
import importlib.util
import math
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('gen_toon', os.path.join(HERE, 'gen-toon.py'))
toon = importlib.util.module_from_spec(spec)
spec.loader.exec_module(toon)
ROOT, OUT = toon.ROOT, toon.ROOT + '/build/icon'
SEGMENTS = 8


def slice_(c, x, y, R, level, tiny=False):
    """The landing page's slice, with eight segments. level 0 is everything, 1 is for 64 px, 2 for 32 and under."""
    k, n = R / 300, SEGMENTS
    ring = lambda r, m=36: [(x + r * math.cos(i * 2 * math.pi / m), y + r * math.sin(i * 2 * math.pi / m)) for i in range(m)]
    at = lambda a, r: (x + math.cos(a) * r, y + math.sin(a) * r)
    arc = lambda r, a, b, m=9: [at(a + (b - a) * i / (m - 1), r) for i in range(m)]

    def pores():
        if level == 0:
            for i in range(64):
                a = i * 2 * math.pi / 64 + .3 * math.sin(i * 7.1) / 9
                c.dot(*at(a, R * (.942 + .018 * math.sin(i * 2.4))), 3.4 * k, toon.DEEP, 'opacity=".55"')
    c.blob(ring(R), toon.PEEL, toon.BROWN, (12, 20, 0)[level] * k, steady=True, steps=6,
           shade=[(arc(R * 1.12, -.55, 2.25) + arc(R * .9, 2.0, -.3), '#d94a00', .85, 12 * k)],
           light=[(arc(R * .985, 3.35, 4.75) + arc(R * .915, 4.6, 3.5), '#ffd27a', .95, 5 * k)] if level < 2 else [], extra=pores)
    q = R * (.885, .87, .76 if tiny else .82)[level]
    c.blob(ring(q), '#fffaf0', None, steady=True, steps=6, shade=[(c.oval(x + R * .14, y + R * .16, q * .8, q * .8), '#ffe2ae', .5, 18 * k)] if level < 2 else [])
    gap = (.075, .08, .045 if tiny else .07)[level]
    for i in range(n):
        a0, a1 = 2 * math.pi * (i + gap) / n - math.pi / 2, 2 * math.pi * (i + 1 - gap) / n - math.pi / 2
        m, w, o, d = (a0 + a1) / 2, a1 - a0, R * (.79, .78, .7 if tiny else .74)[level], R * (.15, .16, .02 if tiny else .12)[level]
        pts = [at(m, d), at(m - w * .36, R * .36), at(m - w * .46, R * .58), at(m - w * .475, o * .95), at(m - w * .37, o * 1.02), at(m, o * 1.045),
               at(m + w * .37, o * 1.02), at(m + w * .475, o * .95), at(m + w * .46, R * .58), at(m + w * .36, R * .36)]

        def pulp():
            # sacs of juice, each one a brush mark pointing at the middle
            for j in range((30, 7, 0)[level]):
                t = (j * .618) % 1
                b, r0 = m + (t - .5) * w * .82, R * (.22 + .54 * ((j * .37 + i * .13) % 1))
                l = R * (.1 + .05 * ((j * .7) % 1)) * (1, 1.5, 1)[level]
                c.ink(c.smooth([at(b, r0), at(b + .006, r0 + l * .5), at(b, min(R * .8, r0 + l))], False, 8), R * (.021, .034, 0)[level], ('#ffd978', '#ff9a1c', '#ffe9ae')[j % 3])
        c.blob(pts, ('#ffb02e', '#ffb02e', '#ff9d1c')[level], None if level == 2 else '#b84a00', (6.5, 11, 0)[level] * k, steady=True,
               shade=[(arc(R * .72, m - w * .6, m + w * .6, 5) + arc(R, m + w * .6, m - w * .6, 5), '#ff7a00', .9, 12 * k)],
               light=[] if level == 2 else [([at(m - w * .1, R * .16), at(m - w * .3, R * .4), at(m, R * .5), at(m + w * .2, R * .3)], '#ffe694', .85, 8 * k)], extra=pulp)
        if level == 0:   # a wet shine on each one, always from the top left
            sx, sy = at(m, R * .63)
            c.line([(sx - R * .05, sy - R * .02), (sx - R * .022, sy - R * .055), (sx + R * .034, sy - R * .068)], R * .027, '#fffdf2')


def leaf(c, x, y, turn, k, level):
    c.group('translate(%.1f %.1f) rotate(%.1f) scale(%.3f)' % (x, y, turn, k))
    ink = '#0f3d1c'
    c.blob([(-92, 6), (-56, -32), (0, -46), (54, -30), (96, 4), (50, 26), (0, 34), (-50, 26)], '#3fbf5f', None if level == 2 else ink, (6, 11, 0)[level], steady=True,
           shade=[([(-96, 14), (0, 6), (100, 4), (100, 60), (-96, 60)], '#1f7f3b', .85, 8)] if level < 2 else [],
           light=[([(-46, -24), (0, -36), (42, -24), (0, -18)], '#b9f0a8', .85, 5)] if level < 2 else [])
    if level < 2:
        c.line([(-118, 16), (-46, 4), (20, -2), (78, 2)], (5, 10)[level], ink)
    if level == 0:
        for a in (-40, -6, 28):
            c.line([(a, 3), (a + 14, -11), (a + 30, -20)], 2.8, ink)
            c.line([(a, 5), (a + 16, 14), (a + 31, 18)], 2.8, ink)
    c.end()


def art(level=0, room=0, tiny=False, square=False):
    """The tile, 1024 across, with `room` of it left clear on each side. square: no round corners, for iOS, which cuts its own."""
    c = toon.Cel(1024, 1024, 5, 0)
    R, x, y = ((392, 512, 566), (400, 512, 568), (420, 512, 566))[level]
    leaf_at = ((672, 122, -24, 1.42), (684, 126, -24, 1.6), (716, 116, -20, 1.9))[level]
    slice_(c, x, y, R, level, tiny)
    leaf(c, *leaf_at, level)
    svg, _, _ = toon.sheet([c], 1, 1024, 1024, .22 if level == 0 else 0)
    head = svg.index('<defs>') + 6
    body = svg.index('<svg x="0"')
    side = 1024 - 2 * room
    tile = ('<g transform="translate(%g %g) scale(%.5f)">' % (room, room, side / 1024)
            + '<rect width="1024" height="1024" rx="%d" fill="url(#tile)"/>' % (0 if square else 229)
            + '<rect x="3" y="3" width="1018" height="1018" rx="226" stroke="url(#edge)" stroke-width="6"/>' * (level < 2 and not square)
            + '<ellipse cx="%d" cy="%d" rx="%d" ry="%d" fill="#000" opacity=".55" filter="url(#b30)" clip-path="url(#in)"/>' % (x + 10, y + 34, R, R))
    defs = ('<clipPath id="in"><rect width="1024" height="1024" rx="%d"/></clipPath>' % (0 if square else 229) + '<linearGradient id="tile" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#2a2c30"/><stop offset="1" stop-color="#000"/></linearGradient>'
            '<linearGradient id="edge" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".22"/><stop offset=".4" stop-color="#fff" stop-opacity=".04"/><stop offset="1" stop-color="#fff" stop-opacity=".07"/></linearGradient>')
    return svg[:head] + defs + svg[head:body] + tile + svg[body:-6] + '</g></svg>'


def level_for(px):
    return 2 if px <= 32 else 1 if px <= 64 else 0


def draw(jobs):
    """jobs are (svg, png, pixels)."""
    exe = ROOT + '/build/raster'
    if not os.path.exists(exe) or os.path.getmtime(exe) < os.path.getmtime(ROOT + '/tools/raster.swift'):
        subprocess.run(['swiftc', '-O', ROOT + '/tools/raster.swift', '-o', exe], check=True)
    args = []
    for i, (svg, png, px) in enumerate(jobs):
        path = '%s/%d.svg' % (OUT, i)
        open(path, 'w').write(svg)
        args += [path, png, str(px), str(px)]
    subprocess.run([exe] + args, check=True)


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    if sys.argv[1:] == ['sheet']:
        draw([(art(0, 100), OUT + '/a.png', 1024), (art(1, 100), OUT + '/b.png', 128), (art(1, 100), OUT + '/c.png', 64), (art(2, 100), OUT + '/d.png', 32), (art(2, 60, True), OUT + '/e.png', 16)])
        sys.exit()
    if sys.argv[1:] == ['ios']:   # the store refuses an icon with an alpha channel
        draw([(art(0, square=True), OUT + '/ios.png', 1024)])
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', OUT + '/ios.png', '-pix_fmt', 'rgb24', ROOT + '/ios/Assets.xcassets/AppIcon.appiconset/icon-1024.png'], check=True)
        sys.exit()
    svg = art(0)
    for to in ('brand', 'site'):
        open('%s/%s/icon.svg' % (ROOT, to), 'w').write(svg)
    shutil.rmtree(OUT + '/Pith.iconset', ignore_errors=True)
    os.makedirs(OUT + '/Pith.iconset')
    jobs = [(svg, ROOT + '/site/icon-180.png', 180), (art(1), ROOT + '/site/icon-64.png', 64)]
    for size in (16, 32, 128, 256, 512):
        for scale in (1, 2):
            px = size * scale
            # Apple's grid: the tile is 824 of 1024, with room around it.
            jobs.append((art(level_for(px), 100 if px > 20 else 60, px <= 20), '%s/Pith.iconset/icon_%dx%d%s.png' % (OUT, size, size, '@2x' if scale == 2 else ''), px))
    draw(jobs)
    subprocess.run(['iconutil', '-c', 'icns', OUT + '/Pith.iconset', '-o', ROOT + '/mac/Pith.icns'], check=True)
    print('PASS icon.svg %d bytes, Pith.icns %d bytes' % (len(svg), os.path.getsize(ROOT + '/mac/Pith.icns')))
