#!/usr/bin/env python3
"""Draws the cartoon on the landing page: the speaker, the big orange, the fruit and the crowd.
Frames are inked and painted by toon.py, turned into images by raster.swift, and packed as WebP in site/toon/.
Run: python3 tools/gen-toon.py [speaker|orange|bits|crowd ...]   (needs swiftc and cwebp)"""
import math
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from toon import Cel, blur, sheet  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# Ink takes its colour from what it goes round, as painted cels do: brown on the orange, blue-black on cloth.
BROWN, BLACK = '#4a1703', '#15110f'
PEEL, DEEP, GLOW = '#ff8412', '#d94a00', '#ffc65c'
GLOVE, GLOVE_LOW = '#fffdf8', '#cfd4de'
DENIM, WORN, INDIGO, STITCH = '#4a7ebb', '#a9c8ea', '#22426f', '#f0a040'
W, H = 530, 484   # one frame of the speaker, who stands with its middle at x = 185


def lerp(a, b, t):
    return a + (b - a) * t


# ---- the speaker
def glove(c, x, y, turn, pose):
    """A white glove. turn is where the fingers point, in degrees, with 0 up. The cuff is at x, y."""
    c.group('translate(%.1f %.1f) rotate(%.1f)' % (x, y, turn))
    P = {
        'open': [(0, -14, 0, -20, 19), (-12, -30, -21, -50, 8.5), (0, -33, 0, -58, 9), (12, -30, 20, -50, 8.5), (15, -14, 32, -26, 8.5)],
        'point': [(0, -15, 0, -20, 19), (-8, -26, -10, -66, 8.5), (3, -30, 6, -34, 11), (13, -24, 15, -26, 10), (14, -12, 22, -22, 8.5)],
        'fist': [(0, -16, 0, -22, 19), (-13, -30, -10, -34, 9.5), (1, -34, 2, -36, 9.5), (13, -29, 12, -32, 9), (-14, -16, 6, -20, 8.5)],
        'relax': [(0, -14, 0, -20, 18), (-10, -28, -14, -44, 8.5), (1, -30, 0, -50, 8.5), (11, -27, 13, -43, 8), (14, -12, 24, -26, 8)],
    }[pose]
    c.puff(P, GLOVE, BLACK, 5, GLOVE_LOW)
    if pose in ('open', 'relax'):
        for dx in (-7, 0, 7):
            c.line([(dx, -9), (dx * 1.05, -17), (dx * 1.15, -23)], 2.6, '#4b4f5a')
    if pose == 'fist':
        c.line([(-5, -28), (-3, -36)], 2.6, '#4b4f5a')
        c.line([(7, -29), (7, -37)], 2.6, '#4b4f5a')
    c.puff([(-12, 1, 12, 1, 8)], GLOVE, BLACK, 5, GLOVE_LOW)
    c.end()


def shoe(c, x, y, turn, way):
    c.group('translate(%.1f %.1f) rotate(%.1f) scale(%d 1)' % (x, y, turn, way))
    c.blob([(-17, -12), (-6, -22), (12, -20), (36, -16), (50, -2), (46, 10), (16, 12), (-14, 11), (-22, 2)], '#f7f7fa', BLACK, 5.5,
           shade=[([(-26, 4), (20, 0), (54, -2), (54, 20), (-26, 20)], '#9aa3b5', .75, 4)], light=[([(16, -14), (30, -12), (38, -4), (22, -6)], '#fff', 1, 2)])
    c.line([(-20, 6), (12, 7), (47, 5)], 3, BLACK)
    c.line([(6, -17), (12, -11)], 3, BLACK)
    c.line([(14, -17), (19, -11)], 3, BLACK)
    c.end()


def eye(c, x, y, look, lid, wide=1):
    rx, ry = 19 * wide, 29 * wide * max(.08, 1 - lid)
    if lid > .85:
        c.line([(x - 19, y - 2), (x, y + 7), (x + 19, y - 2)], 6, BROWN)
        return
    def pupil():
        px, py = x + look[0] * 7, y + look[1] * 10 + 3
        r = (10.5, min(18, ry * .72))
        # the pie cut: a slice left out of the pupil, toward the light
        a0, a1 = -1.95, -1.0
        pts = [(px + math.cos(a) * r[0], py + math.sin(a) * r[1]) for a in (a1 + (2 * math.pi - (a1 - a0)) * i / 40 for i in range(41))]
        c.out.append('<path d="%s" fill="%s"/>' % (c.path(pts + [(px, py)]), '#120c0a'))
    c.blob(c.oval(x, y, rx, ry), '#fffefb', BROWN, 4.5, shade=[(c.oval(x, y - ry * 1.15, rx * 1.3, ry * .55), '#c98a4a', .5, 4)], extra=pupil)
    if lid > .2:
        c.line([(x - rx - 2, y - ry + 3), (x, y - ry - 4), (x + rx + 2, y - ry + 3)], 6, BROWN)


MOUTHS = {
    'smile': None, 'grin': None,
    'ah': [(-22, -3), (0, -8), (24, -5), (20, 14), (2, 27), (-16, 14)],
    'oh': [(-11, -4), (1, -9), (14, -3), (14, 12), (2, 20), (-10, 12)],
    'ee': [(-28, -7), (0, -3), (30, -9), (24, 9), (2, 15), (-22, 9)],
    'ooh': [(-7, 0), (1, -5), (9, 0), (9, 9), (1, 13), (-7, 9)],
    'ouch': [(-24, 10), (-12, -2), (2, 5), (14, -3), (27, 9), (14, 16), (0, 14), (-12, 18)],
}


def mouth(c, x, y, kind):
    c.group('translate(%.1f %.1f)' % (x, y))
    if kind in ('smile', 'grin'):
        c.line([(-30, -6), (-16, 6), (2, 10), (20, 5), (33, -9)], 6, BROWN)
        c.line([(-36, -4), (-31, -10), (-25, -9)], 4.5, BROWN)
        c.line([(28, -12), (34, -13), (39, -7)], 4.5, BROWN)
    else:
        def inside():
            if kind in ('ah', 'oh', 'ooh'):
                c.out.append('<path d="%s" fill="#e8475a"/>' % c.path(c.smooth(c.oval(3, 24, 17, 12), True)))
                c.out.append('<path d="%s" fill="#ff8d95" opacity=".8" %s/>' % (c.path(c.smooth(c.oval(0, 20, 8, 4), True)), blur(2)))
            if kind in ('ah', 'ee', 'ouch'):
                c.out.append('<path d="M-32 -14H36V%dQ2 %d -32 %dZ" fill="#fffdf6"/>' % ((0, 6, 0) if kind == 'ah' else (2, 7, 2)))
            if kind in ('ee', 'ouch'):
                c.out.append('<path d="M-30 20Q2 6 34 20V30H-30Z" fill="#fffdf6"/>')
        c.blob(MOUTHS[kind], '#5a0d12', BROWN, 5.5, extra=inside)
        if kind in ('ah', 'ee'):
            c.line([(-31, -5), (-28, -11), (-22, -10)], 4.5, BROWN)
            c.line([(26, -12), (32, -12), (36, -6)], 4.5, BROWN)
    c.end()


def head(c, x, y, turn=0, squash=0, say='smile', look=(0, 0), lid=0, brow=0, leaf=0, splat=0):
    c.group('translate(%.1f %.1f) rotate(%.1f) scale(%.3f %.3f)' % (x, y, turn, 1 + squash, 1 - squash))
    # stem and leaves first: they grow from behind
    c.blob([(-6, -86), (-9, -102), (-2, -117), (9, -115), (7, -100), (9, -86)], '#8a5a26', BROWN, 5, shade=[([(3, -84), (3, -120), (14, -120), (14, -84)], '#4d2c0c', .7, 3)])
    for s, k in ((1, 1), (-1, .72)):
        c.group('translate(%d -100) rotate(%.1f) scale(%.2f %.2f)' % (4 * s, leaf * s - (14 if s < 0 else 6), s * k, k))
        c.blob([(0, 2), (18, -20), (46, -27), (80, -10), (58, 8), (28, 13)], '#4fae3a', '#123d12', 5,
               shade=[([(0, 6), (40, 0), (84, -8), (70, 22), (20, 24)], '#1c6b2a', .8, 5)], light=[([(20, -14), (44, -20), (60, -14), (40, -10)], '#b6ec7a', .8, 4)])
        c.line([(6, 0), (34, -8), (66, -10)], 3.2, '#123d12')
        c.end()
    R = 90
    def pores():
        for i in range(34):
            a, q = i * 2.399, R * (.35 + .62 * math.sqrt((i + .5) / 34))
            px, py = math.cos(a) * q, math.sin(a) * q
            if abs(px - 4) < 46 and -46 < py < 58:
                continue
            c.dot(px, py, 2.1, DEEP, 'opacity=".55"')
            c.dot(px - 1, py - 1.2, .9, '#ffe0a0', 'opacity=".7"')
    c.blob([(R * math.cos(a) * 1.05, R * math.sin(a) * .97) for a in (i * math.pi / 8 for i in range(16))], PEEL, BROWN, 7.5,
           shade=[([(-112, 26), (-60, 66), (4, 76), (62, 50), (90, -40), (120, 0), (90, 120), (-90, 120)], DEEP, .8, 11),
                  ([(-60, 84), (0, 96), (60, 78), (40, 92), (0, 100), (-40, 96)], '#ffae52', .75, 4)],
           light=[(c.oval(-40, -48, 40, 26, -.6), GLOW, .95, 13), (c.oval(-52, -56, 13, 7, -.7), '#fffbe8', .95, 2.5)], extra=pores)
    # rouge, put on with a dry brush
    for dx in (-57, 62):
        c.out.append('<ellipse cx="%d" cy="22" rx="19" ry="13" fill="#ff3d2e" opacity=".55" %s/>' % (dx, blur(8)))
    eye(c, -19, -16, look, lid)
    eye(c, 25, -16, look, lid)
    for s, ex in ((-1, -19), (1, 25)):
        c.line([(ex - 17, -56 + brow * (4 if s < 0 else -4) * .5), (ex, -65 - brow * 5), (ex + 17, -56 + brow * (-4 if s < 0 else 4) * .5)], 8, BROWN)
    mouth(c, 4, 42, say)
    c.blob(c.oval(4, 14, 13, 10), '#ff6a1a', BROWN, 4.5, shade=[(c.oval(8, 22, 14, 8), '#b93400', .8, 3)], light=[(c.oval(0, 9, 5, 3), '#fff3d8', .95, 1)])
    if splat:
        # a tomato, on arrival: a wet middle, arms flung out, and drips
        k, arms = splat, [(-160, 44), (-128, 58), (-92, 46), (-58, 60), (-24, 48), (8, 62), (44, 42), (84, 66), (118, 48), (152, 56)]
        c.puff([(0, -34, 1, -34, 30 * k)] + [(0, -34, math.cos(math.radians(a)) * l * k, -34 + math.sin(math.radians(a)) * l * k, (11 - i % 3 * 2) * k) for i, (a, l) in enumerate(arms)],
               '#ff4a35', '#5a0808', 5, '#c01a1a')
        c.blob(c.oval(-14, -50, 13, 6, -.4), '#fff1e4', None)
        for sx, sy in ((-8, -26), (12, -40), (18, -20), (-22, -34)):
            c.blob(c.oval(sx * k, sy * k, 3.4, 5, .5), '#ffd98a', '#8a1a10', 1.8)
    c.end()


def mic(c, x, y, turn):
    """A chrome ribbon microphone, the sort a crooner leans on."""
    c.group('translate(%.1f %.1f) rotate(%.1f)' % (x, y, turn))
    c.blob([(-6, 34), (-6, -4), (6, -4), (6, 34)], '#3b4048', BLACK, 4.5)
    def bands():
        for yy in (-46, -36, -26, -16):
            c.line([(-20, yy), (0, yy + 2), (20, yy)], 3.4, BLACK, False)
        c.line([(0, -62), (0, -6)], 3.4, BLACK, False)
    c.blob([(-17, -8), (-20, -30), (-17, -52), (0, -62), (17, -52), (20, -30), (17, -8), (0, -2)], '#c9d1dc', BLACK, 5.5,
           shade=[([(6, 0), (10, -66), (30, -60), (30, 0)], '#5d6777', .85, 4)], light=[([(-14, -14), (-15, -48), (-8, -54), (-8, -14)], '#fff', .95, 2.5)], extra=bands)
    c.end()


def speaker(seed, bob=0, turn=0, say='smile', look=(.25, 0), lid=0, brow=0, left=(92, 292, -150, 'relax'), right=(272, 246, 14, 'fist'),
            feet=((158, 432, 0), (212, 432, 0)), lean=0, squash=0, leaf=0, splat=0, stick=True, bend=0, stride=False):
    c = Cel(W, H, seed, .9, -80, -26)
    cx, hip = 185 + lean * .4, 348 + bob * .5
    # legs: straight blue jeans, turned up once, bending outward as the body comes down
    legs, navy = [], '#0f1a2e'
    for i, (fx, fy, ft) in enumerate(feet):
        s = -1 if i == 0 else 1
        lift = 432 - fy
        leg = c.smooth([(cx + s * 20, hip - 12), (lerp(cx + s * 20, fx, .5) + s * (5 + bob * .6 + lift * .4), lerp(hip, fy - 20, .55) - lift * .2), (fx, fy - 20)], False)
        legs.append(leg)
        c.tube(leg[::4] + leg[-1:], 17, 15, DENIM, navy, 5.5, WORN)
        c.line([(x + s * 9, y) for x, y in leg[::7]], 2.6, INDIGO)
        c.tube([(fx, fy - 27), (fx, fy - 18)], 16.5, 16.5, WORN, navy, 5)
        c.line([(fx - 13, fy - 22), (fx, fy - 20), (fx + 13, fy - 22)], 1.8, STITCH)
        shoe(c, fx - (14 if stride else 0), fy, ft, 1 if stride else s)
    # the seat, inked like the rest, then the tops of the legs painted over its lower edge so it is all one garment
    top, low = 328 + bob * .5, 384 + bob * .4
    c.blob([(cx - 38, top), (cx - 39, low - 20), (cx - 30, low - 6), (cx - 8, low - 6), (cx, low - 9), (cx + 8, low - 6), (cx + 30, low - 6), (cx + 39, low - 20), (cx + 38, top)], DENIM, navy, 5.5, steady=True)
    for leg in legs:
        part = [q for q in leg[:len(leg) * 45 // 100] if q[1] < low + 3]
        c.tube(part[::4] + part[-1:], 16.4, 15.6, DENIM, 'none', 0)
    c.blob([(cx - 34, top), (cx - 34, low - 22), (cx, low - 14), (cx + 34, low - 22), (cx + 34, top)], DENIM, None, 0,
           shade=[([(cx + 12, top), (cx + 44, top), (cx + 44, low - 18), (cx + 28, low - 18), (cx + 24, low - 34)], INDIGO, .5, 7)], light=[(c.oval(cx - 20, low - 26, 8, 12), WORN, .6, 5)])
    c.line([(cx, top + 12), (cx, low - 3)], 3.4, navy)
    c.line([(cx + 5, top + 14), (cx + 7, low - 28), (cx + 1, low - 18)], 1.8, STITCH)
    for s in (-1, 1):
        c.line([(cx + s * 20, top + 16), (cx + s * 25, top + 30), (cx + s * 36, top + 33)], 2, STITCH)
    sx, sy = cx + lean * .5, 262 + bob
    lx, ly, lt, lp = left
    c.tube([(sx - 34, sy + 4), (lerp(sx - 34, lx, .5) - 18, lerp(sy, ly, .5) + 20 + bend), (lx, ly)], 9, 7.5, '#26272d', BLACK, 5, '#6b6f7c')
    glove(c, lx, ly, lt, lp)
    # the turtleneck
    c.blob([(sx - 26, 236 + bob), (sx - 46, 276 + bob), (cx - 51, 310 + bob * .7), (cx - 42, 338 + bob * .5), (cx, 346 + bob * .5), (cx + 42, 338 + bob * .5), (cx + 51, 310 + bob * .7), (sx + 46, 276 + bob), (sx + 26, 236 + bob), (sx, 230 + bob)],
           '#34363e', BLACK, 6.5, shade=[([(sx + 10, 232 + bob), (cx + 66, 270), (cx + 66, 362), (cx - 40, 362), (cx + 14, 326), (cx + 30, 288)], '#0d0d11', .85, 9)],
           light=[(c.oval(cx - 26, 300 + bob, 11, 32, .12), '#8d93a3', .8, 8)])
    for k in (-26, 0, 26):
        c.line([(cx + k - 3, 332 + bob * .5 - abs(k) * .14), (cx + k, 342 + bob * .5 - abs(k) * .16)], 3, '#0b0b0e')
    head(c, sx + lean, 146 + bob, turn, squash, say, look, lid, brow, leaf, splat)
    # the roll of the collar sits over the chin
    c.blob([(sx - 32, 232 + bob), (sx - 34, 246 + bob), (sx, 256 + bob), (sx + 34, 246 + bob), (sx + 32, 232 + bob), (sx, 241 + bob)], '#3f424b', BLACK, 5.5,
           light=[([(sx - 28, 238 + bob), (sx - 10, 246 + bob), (sx - 12, 250 + bob), (sx - 28, 245 + bob)], '#969cab', .8, 2.5)])
    rx, ry, rt, rp = right
    c.tube([(sx + 34, sy + 4), (lerp(sx + 34, rx, .5) + 20, lerp(sy, ry, .5) + 30 + bend), (rx, ry)], 9, 7.5, '#26272d', BLACK, 5, '#6b6f7c')
    if stick:
        a = math.radians(rt)
        mic(c, rx + math.sin(a) * 40 - 4, ry - math.cos(a) * 40, rt - 14)
    glove(c, rx, ry, rt, rp)
    return c


def speaker_cels():
    out, s = [], math.sin
    for i in range(8):     # 0-7 waiting: a bounce, as if to music, and one blink
        a = i / 8 * 2 * math.pi
        out.append(speaker(i, bob=4 + 5 * s(a), turn=2.5 * s(a / 1), squash=.018 * s(a + .8), lid=(0, 0, 0, 0, 0, .5, 1, .3)[i], leaf=8 * s(a - .9),
                           left=(96, 304 + 5 * s(a), -158 + 6 * s(a), 'relax'), right=(276, 268 + 6 * s(a - .4), 8 + 3 * s(a), 'fist')))
    talk = ['ah', 'ee', 'oh', 'ah', 'ooh', 'ee', 'ah', 'oh', 'ee', 'ah', 'ooh', 'smile']
    for i in range(12):    # 8-19 talking, and the free hand talks too
        a = i / 12 * 2 * math.pi
        up = .5 - .5 * math.cos(a)
        out.append(speaker(20 + i, bob=4 + 6 * s(a * 2), turn=-5 + 9 * s(a), squash=.024 * s(a * 2 + 1), say=talk[i], look=(.5 * math.cos(a), -.2 * up), brow=1.2 * up, leaf=12 * s(a * 2 - 1),
                           lean=5 * s(a), left=(lerp(88, 50, up), lerp(300, 214, up), lerp(-150, -28, up), 'open' if up > .3 else 'relax'), right=(258, 258 + 5 * s(a * 2), -2 + 4 * s(a), 'fist')))
    for i in range(8):     # 20-27 walking: a strut, knees up
        a = i / 8 * 2 * math.pi
        f = []
        for q in (a, a + math.pi):
            f.append((185 + 40 * math.cos(q), 432 - max(0, s(q)) * 34, -26 * max(0, s(q)) + (10 if s(q) < 0 and math.cos(q) > .5 else 0)))
        out.append(speaker(40 + i, bob=2 + 8 * s(a * 2 + .6), turn=4 * s(a), squash=.02 * s(a * 2), look=(.7, 0), say='grin', leaf=16 * s(a * 2), lean=6, stride=True,
                           feet=(f[0], f[1]), left=(110 + 34 * s(a), 312 - 10 * abs(s(a)), 180 - 26 * s(a), 'relax'), right=(274 - 10 * s(a), 268, 10, 'fist')))
    for i, (b, t, k, sq, m, l) in enumerate([(14, 16, 1.0, .1, 'ouch', 1), (-8, 22, 1.18, -.06, 'ouch', 1), (2, 14, 1.12, .03, 'ooh', .55), (6, 9, 1.1, 0, 'ouch', .5)]):   # 28-31 hit by fruit
        out.append(speaker(60 + i, bob=b, turn=t, squash=sq, say=m, lid=l, brow=-1, splat=k, leaf=(-30, 30, -14, 8)[i], left=(58, 226 + b, -40, 'open'), right=(290, 250 + b, 30, 'fist'), lean=10))
    return out


# ---- turning drawings into images
def make(name, svg, w, h, scale, quality):
    os.makedirs(ROOT + '/build/toon', exist_ok=True)
    os.makedirs(ROOT + '/site/toon', exist_ok=True)
    base = '%s/build/toon/%s' % (ROOT, name)
    open(base + '.svg', 'w').write(svg)
    exe = ROOT + '/build/raster'
    if not os.path.exists(exe) or os.path.getmtime(exe) < os.path.getmtime(ROOT + '/tools/raster.swift'):
        subprocess.run(['swiftc', '-O', ROOT + '/tools/raster.swift', '-o', exe], check=True)
    subprocess.run([exe, base + '.svg', base + '.png', str(round(w * scale)), str(round(h * scale))], check=True)
    subprocess.run(['cwebp', '-quiet', '-q', str(quality), '-alpha_q', '90', '-m', '6', base + '.png', '-o', '%s/site/toon/%s.webp' % (ROOT, name)], check=True)
    print('PASS %s: %d bytes' % (name, os.path.getsize('%s/site/toon/%s.webp' % (ROOT, name))))


# ---- the big orange: a slice, cut across
def slice_(c, x, y, R, n=10, seeds=True, fine=True):
    k = R / 300
    rim = [(x + R * math.cos(a), y + R * math.sin(a)) for a in (i * math.pi / 12 for i in range(24))]
    def peel():
        for i in range(int(90 if fine else 0)):
            a = i * 2.399
            c.dot(x + math.cos(a) * R * .955, y + math.sin(a) * R * .955, 3.2 * k, DEEP, 'opacity=".5"')
    c.blob(rim, PEEL, BROWN, 13 * k ** .7, shade=[([(x + R * 1.1 * math.cos(a), y + R * 1.1 * math.sin(a)) for a in (-.5, 0, .5, 1, 1.6, 2.3)] + [(x + R * .6, y + R * .74), (x + R * .84, y + R * .4)], DEEP, .8, 12 * k)],
           light=[([(x + R * .96 * math.cos(a), y + R * .96 * math.sin(a)) for a in (3.3, 3.7, 4.1, 4.5)] + [(x + R * .9 * math.cos(a), y + R * .9 * math.sin(a)) for a in (4.4, 4, 3.5)], '#ffd27a', .9, 5 * k)], extra=peel)
    q = R * .885
    c.blob([(x + q * math.cos(a), y + q * math.sin(a)) for a in (i * math.pi / 12 for i in range(24))], '#fffaf0', None,
           shade=[(c.oval(x + R * .12, y + R * .14, q * .8, q * .8), '#ffe2ae', .6, 18 * k)])
    for i in range(n):
        a0, a1 = 2 * math.pi * (i + .07) / n, 2 * math.pi * (i + .93) / n
        m, o, d = (a0 + a1) / 2, R * .8, R * .13
        def at(a, r):
            return (x + math.cos(a) * r, y + math.sin(a) * r)
        w = a1 - a0
        pts = [at(m, d), at(m - w * .34, R * .34), at(m - w * .46, R * .58), at(m - w * .47, o * .95), at(m - w * .36, o * 1.02), at(m, o * 1.04), at(m + w * .36, o * 1.02), at(m + w * .47, o * .95), at(m + w * .46, R * .58), at(m + w * .34, R * .34)]
        def pulp():
            # sacs of juice, each one a brush mark pointing at the middle
            for j in range(26 if fine else 7):
                t = (j * .618) % 1
                b, r0 = m + (t - .5) * w * .82, R * (.2 + .56 * ((j * .37 + i * .13) % 1))
                l = R * (.1 + .05 * ((j * .7) % 1)) * (1 if fine else 1.5)
                c.ink(c.smooth([at(b, r0), at(b + .006, r0 + l * .5), at(b, min(R * .81, r0 + l))], False, 8), R * .02, ('#ffd978', '#ff9a1c', '#ffe9ae')[j % 3])
        c.blob(pts, '#ffb02e', '#b84a00', 6.5 * k ** .6, shade=[([at(m - w * .6, R * .7), at(m, R * .74), at(m + w * .6, R * .7), at(m + w * .6, R), at(m, R), at(m - w * .6, R)], '#ff7a00', .85, 12 * k)],
               light=[([at(m - w * .1, R * .14), at(m - w * .3, R * .4), at(m, R * .5), at(m + w * .2, R * .3)], '#ffe694', .85, 8 * k)], extra=pulp)
        if fine:   # a wet shine on each one, always from the top left
            sx, sy = at(m, R * .62)
            c.line([(sx - R * .045, sy - R * .02), (sx - R * .02, sy - R * .05), (sx + R * .03, sy - R * .062)], R * .024, '#fffdf2')
        if seeds and i % 4 == 1:
            px, py = at(m + .05, R * .36)
            c.group('translate(%.1f %.1f) rotate(%.1f) scale(%.2f)' % (px, py, math.degrees(m) - 90, k * 1.5))
            c.blob([(0, -14), (7, 0), (5, 11), (0, 14), (-5, 11), (-7, 0)], '#fff3cf', '#8a4a10', 3, shade=[([(2, -12), (9, 0), (6, 14), (0, 14)], '#d9a653', .8, 2)])
            c.end()


def do_orange():
    c = Cel(640, 640, 3, 1.6)
    slice_(c, 320, 320, 304)
    svg, w, h = sheet([c], 1, 640, 640, .3)
    make('orange', svg, w, h, 2, 84)


def leaf(c, x, y, turn, k=1):
    c.group('translate(%d %d) rotate(%d) scale(%.2f)' % (x, y, turn, k))
    c.blob([(-84, 6), (-50, -30), (0, -42), (50, -26), (86, 2), (44, 26), (0, 34), (-46, 24)], '#4fae3a', '#123d12', 6,
           shade=[([(-90, 14), (0, 8), (90, 4), (90, 50), (-90, 50)], '#1c6b2a', .85, 8)], light=[([(-40, -22), (0, -32), (36, -22), (0, -18)], '#c4f088', .85, 5)])
    c.line([(-100, 12), (-40, 4), (20, -1), (72, 1)], 4.5, '#123d12')
    for a in (-34, 0, 32):
        c.line([(a, 3), (a + 12, -9), (a + 26, -16)], 2.6, '#123d12')
        c.line([(a, 5), (a + 14, 13), (a + 28, 16)], 2.6, '#123d12')
    c.end()


def sac(c, turn):
    c.group('translate(120 120) rotate(%d)' % turn)
    c.blob([(-88, 4), (-30, -20), (20, -36), (62, -28), (80, 0), (62, 28), (20, 34), (-30, 20)], '#ffb02e', '#8a3300', 7, shade=[([(-90, 14), (10, 14), (84, 0), (80, 50), (-60, 50)], '#ff7a00', .85, 8)], light=[(c.oval(30, -16, 28, 8, -.12), '#fffbe6', .95, 2)])
    c.end()


def drop(c):
    c.blob([(120, 20), (134, 62), (160, 104), (177, 148), (166, 188), (120, 208), (74, 188), (63, 148), (80, 104), (106, 62)], '#ff9a1c', '#8a3300', 7.5, shade=[([(130, 40), (190, 120), (180, 220), (80, 220), (150, 170)], '#e65c00', .85, 8)], light=[(c.oval(94, 142, 11, 26, .25), '#fffbe6', .95, 2)])


def whole(c):
    """What gets thrown: a tomato, as tradition asks."""
    c.blob([(120, 58), (164, 46), (208, 78), (216, 130), (184, 184), (120, 200), (56, 184), (24, 130), (32, 78), (76, 46)], '#f0342b', '#4d0708', 8, shade=[([(140, 40), (230, 90), (220, 210), (40, 210), (150, 170)], '#a30f14', .8, 12)], light=[(c.oval(72, 92, 24, 14, -.6), '#fff1e4', .95, 3)])
    c.blob([(120, 62), (92, 40), (60, 44), (88, 62), (76, 88), (112, 74), (134, 96), (138, 72), (176, 70), (146, 54), (150, 32), (124, 48)], '#4fae3a', '#123d12', 5.5)


def do_bits():
    out = []
    for i in range(6):
        c = Cel(240, 240, 80 + i)
        if i == 0:
            slice_(c, 120, 120, 108, 8, False, False)
        elif i == 1:
            leaf(c, 124, 120, -24)
        elif i == 2:
            leaf(c, 122, 120, 32, .96)
        elif i == 3:
            sac(c, 20)
        elif i == 4:
            drop(c)
        else:
            whole(c)
        out.append(c)
    svg, w, h = sheet(out, 6, 240, 240)
    make('bits', svg, w, h, 1.5, 84)


# ---- the crowd, from behind, lit by the screen above them
def hat(c, kind, x, y):
    c.group('translate(%d %d)' % (x, y))
    if kind == 'bowler':
        c.blob([(-38, 2), (-36, -26), (-18, -46), (18, -46), (36, -26), (38, 2)], '#4a3a34', BLACK, 6, shade=[([(8, -50), (44, -30), (44, 6), (0, 6)], '#1b1210', .8, 7)], light=[(c.oval(-16, -30, 8, 12, .5), '#b89c8c', .8, 4)])
        c.line([(-36, -8), (0, -3), (36, -8)], 9, '#a3262a', False)
        c.blob([(-58, -4), (0, 4), (58, -4), (52, 8), (0, 14), (-52, 8)], '#4a3a34', BLACK, 6)
    elif kind == 'top':
        c.blob([(-32, 2), (-34, -40), (-40, -78), (0, -84), (40, -78), (34, -40), (32, 2)], '#33353c', BLACK, 6, shade=[([(8, -90), (46, -84), (40, 6), (4, 6)], '#0d0d11', .85, 7)], light=[([(-28, -70), (-20, -72), (-18, -10), (-26, -8)], '#a6acba', .8, 4)])
        c.line([(-32, -12), (0, -7), (32, -12)], 11, '#e0a020', False)
        c.blob([(-56, -4), (0, 4), (56, -4), (50, 8), (0, 14), (-50, 8)], '#33353c', BLACK, 6)
    elif kind == 'bow':
        for s in (-1, 1):
            c.blob([(0, 0), (s * 20, -24), (s * 46, -26), (s * 48, 14), (s * 22, 12)], '#e23a44', '#4d0708', 5.5, shade=[([(0, 4), (s * 50, 0), (s * 50, 24), (0, 24)], '#96121c', .8, 5)])
        c.blob(c.oval(0, -4, 11, 12), '#ff6a6a', '#4d0708', 5)
    c.end()


FRUIT = [   # outline, paint, shadow, light, ink, hat and where it sits
    ([(110, 96), (142, 78), (188, 92), (200, 146), (182, 214), (150, 262), (70, 262), (38, 214), (20, 146), (32, 92), (78, 78)], '#e8392f', '#8e0f16', '#ff9d80', '#4d0708', None, (110, 84)),
    ([(110, 50), (142, 62), (150, 112), (178, 160), (192, 214), (174, 264), (46, 264), (28, 214), (42, 160), (70, 112), (78, 62)], '#a9c93c', '#56741a', '#eef7a0', '#2c3a08', 'bowler', (110, 66)),
    ([(110, 62), (132, 78), (172, 106), (188, 160), (178, 222), (150, 264), (70, 264), (42, 222), (32, 160), (48, 106), (88, 78)], '#ffd23a', '#c8860a', '#fff6b8', '#5a3a00', 'bow', (134, 82)),
    ([(110, 98), (156, 104), (178, 140), (182, 200), (168, 264), (52, 264), (38, 200), (42, 140), (64, 104)], '#e9a22c', '#99530c', '#ffe08a', '#4a2204', None, (110, 100)),
    ([(110, 96), (160, 104), (192, 146), (194, 204), (160, 262), (60, 262), (26, 204), (28, 146), (60, 104)], '#ff8412', '#c24400', '#ffd27a', BROWN, 'top', (110, 108)),
    ([(110, 88), (158, 90), (194, 128), (186, 186), (150, 240), (118, 266), (102, 266), (70, 240), (34, 186), (26, 128), (62, 90)], '#f2404e', '#970f28', '#ffb0a0', '#4d0714', None, (110, 90)),
]


def fan(i, cheer):
    c = Cel(300, 300, 100 + i * 2 + cheer, .9, -40, -20)
    pts, paint, low, hi, line, h, (hx, hy) = FRUIT[i]
    for s in (-1, 1):   # arms go up behind the body
        if cheer:
            x0, x1 = 110 + s * 62, 110 + s * 88
            c.tube([(x0, 190), (x1 + s * 8, 130), (x1, 76)], 8, 7, '#26272d', BLACK, 5, '#6b6f7c')
            glove(c, x1, 76, s * 12, 'open')
    if i == 3:   # the pineapple's crown
        for a in (-52, -28, 30, 54, -10, 12):
            c.group('translate(110 104) rotate(%d)' % a)
            c.blob([(-13, 0), (-15, -44), (0, -86 + abs(a) * .5), (15, -44), (13, 0)], '#4fae3a', '#123d12', 5.5, shade=[([(3, 0), (3, -80), (20, -60), (20, 0)], '#1c6b2a', .8, 4)])
            c.end()
    def skin():
        if i == 3:
            for a in range(-6, 12):
                c.line([(30 + a * 24, 90), (100 + a * 24, 280)], 3.4, '#7a4208', False)
                c.line([(190 - a * 24, 90), (120 - a * 24, 280)], 3.4, '#7a4208', False)
        elif i == 5:
            for j in range(34):
                c.group('translate(%d %d) rotate(%d)' % (36 + (j * 47) % 150, 112 + (j * 29) % 140, (j % 3 - 1) * 12))
                c.blob(c.oval(0, 0, 3, 5), '#ffe08a', '#970f28', 1.6)
                c.end()
        else:
            for j in range(16):
                c.dot(40 + (j * 53) % 140, 110 + (j * 37) % 140, 2, low, 'opacity=".5"')
    c.blob(pts, paint, line, 7.5, shade=[([(150, 70), (230, 140), (220, 290), (0, 290), (0, 236), (110, 250), (160, 190)], low, .85, 18), ([(-10, 216), (110, 236), (230, 216), (230, 300), (-10, 300)], '#1a0a12', .45, 18)],
           light=[(c.oval(74, 122, 28, 18, -.6), hi, .9, 8), (c.oval(62, 114, 9, 5, -.6), '#fffdf2', .95, 2)], extra=skin)
    if i in (0, 1):
        c.blob([(hx - 5, hy + 4), (hx - 3, hy - 26), (hx + 8, hy - 34), (hx + 7, hy + 4)], '#8a5a26', BROWN, 5)
    if i == 0:
        leaf(c, 144, 62, -20, .42)
    if i == 5:
        for a in (-70, -36, 0, 36, 70):
            c.group('translate(110 94) rotate(%d)' % a)
            c.blob([(-12, 6), (-13, -14), (0, -38), (13, -14), (12, 6)], '#4fae3a', '#123d12', 5)
            c.end()
    if h:
        hat(c, h, hx, hy)
    return c


def do_crowd():
    svg, w, h = sheet([fan(i, k) for k in (0, 1) for i in range(6)], 6, 300, 300)
    make('crowd', svg, w, h, 1, 80)


def do_speaker():
    svg, w, h = sheet(speaker_cels(), 8, W, H)
    make('speaker', svg, w, h, .8, 82)   # under 4096 across: bigger than that and some graphics cards give up


if __name__ == '__main__':
    todo = sys.argv[1:] or ['speaker', 'orange', 'bits', 'crowd']
    for t in todo:
        globals()['do_' + t]()
