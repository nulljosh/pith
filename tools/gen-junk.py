#!/usr/bin/env python3
"""The junk drawer in the demo: a battery, a rubber duck, a bottle cap, a light bulb, a push pin, a die, a plunger, a
house key, false teeth and a roll of toilet paper, as site/demos/<name>.stl.

    python3 tools/gen-junk.py <folder> [name ...]

Binary STLs with real normals. The two spare bytes of each triangle hold its colour, as in gen-orange.py. Where two
colours meet, the corners of the triangles are on the line, so the edge is clean. x is right, y is away, z is up.
Ours, and public domain (CC0)."""
import math, os, random, struct, sys

TAU = 2 * math.pi
STEEL, DARK = (196, 202, 212), (28, 29, 33)


def colour(c):
    return 0x8000 | c[0] >> 3 << 10 | c[1] >> 3 << 5 | c[2] >> 3


def mix(a, b, k):
    return tuple(round(p + (q - p) * k) for p, q in zip(a, b))


def smooth(k):
    k = max(0, min(1, k))
    return k * k * (3 - 2 * k)


# ---- ways to make a shape. Each gives a list of (corner, corner, corner, colour).
def grid(rows, ink, ring=True):
    """Rows of points, each joined to the next. ink(i, j) is the colour between row j and j + 1."""
    tris = []
    for j in range(len(rows) - 1):
        n = len(rows[j])
        for i in range(n if ring else n - 1):
            k = (i + 1) % n
            a, b, c, d = rows[j][i], rows[j][k], rows[j + 1][k], rows[j + 1][i]
            if a != b:
                tris.append((a, b, c, ink(i, j)))
            if c != d:
                tris.append((a, c, d, ink(i, j)))
    return tris


def lathe(shape, around, ink, bump=None):
    """Turn a line of (radius, height) about z, from the bottom up. bump(angle, j) is added to the radius."""
    rows = []
    for j, (r, z) in enumerate(shape):
        rows.append([(0, 0, z) if r == 0 else tuple((r + (bump(TAU * i / around, j) if bump else 0)) * q for q in (math.cos(TAU * i / around), math.sin(TAU * i / around))) + (z,) for i in range(around)])
    return grid(rows, ink)


def line(*stops):
    """A line through some places, each with how many steps to take to get there. "c" bends it like a quarter circle
    that sets off sideways, "s" like one that sets off upwards."""
    at = [stops[0][:2]]
    for r, z, steps, *bend in stops[1:]:
        (r0, z0), how = at[-1], bend[0] if bend else ""
        for i in range(1, steps + 1):
            k = i / steps
            a, b = (math.sin(k * math.pi / 2), 1 - math.cos(k * math.pi / 2)) if how == "c" else (1 - math.cos(k * math.pi / 2), math.sin(k * math.pi / 2)) if how == "s" else (k, k)
            at.append((r0 + (r - r0) * a, z0 + (z - z0) * b) if i < steps else (r, z))
    return at


def ball(mid, size, ink, n=20, bend=None):
    rows = []
    for j in range(n + 1):
        t = math.pi * j / n - math.pi / 2
        ring = []
        for i in range(2 * n):
            a = TAU * i / (2 * n)
            p = (math.cos(t) * math.cos(a), math.cos(t) * math.sin(a), math.sin(t)) if 0 < j < n else (0, 0, math.sin(t))
            if bend:
                p = bend(*p)
            ring.append(tuple(m + s * q for m, s, q in zip(mid, size, p)))
        rows.append(ring)
    return grid(rows, lambda i, j: ink)


def turned(tris, move):
    """Every corner through move(x, y, z), which must not mirror it."""
    return [(move(*a), move(*b), move(*c), ink) for a, b, c, ink in tris]


def skin(field, lo, hi, step, ink):
    """The surface where field(x, y, z) is 0: one corner in each cube that it passes through, then moved onto it."""
    n = [int((h - l) / step) + 2 for l, h in zip(lo, hi)]
    at = lambda i, j, k: (lo[0] + i * step, lo[1] + j * step, lo[2] + k * step)
    v = [[[field(*at(i, j, k)) for k in range(n[2])] for j in range(n[1])] for i in range(n[0])]
    spot = {}
    for i in range(n[0] - 1):
        for j in range(n[1] - 1):
            for k in range(n[2] - 1):
                c = [v[i + a][j + b][k + d] < 0 for a in (0, 1) for b in (0, 1) for d in (0, 1)]
                if any(c) and not all(c):
                    p = [q + step / 2 for q in at(i, j, k)]
                    for _ in range(6):
                        f, e = field(*p), step * .1
                        g = [(field(*(p[m] + (e if m == w else 0) for m in range(3))) - f) / e for w in range(3)]
                        s = f / (sum(q * q for q in g) or 1)
                        p = [q - s * w for q, w in zip(p, g)]
                    spot[i, j, k] = tuple(p)
    tris = []
    for i in range(1, n[0] - 1):
        for j in range(1, n[1] - 1):
            for k in range(1, n[2] - 1):
                here = v[i][j][k] < 0
                for there, ring in ((v[i + 1][j][k], ((i, j - 1, k - 1), (i, j, k - 1), (i, j, k), (i, j - 1, k))),
                                    (v[i][j + 1][k], ((i - 1, j, k - 1), (i - 1, j, k), (i, j, k), (i, j, k - 1))),
                                    (v[i][j][k + 1], ((i - 1, j - 1, k), (i, j - 1, k), (i, j, k), (i - 1, j, k)))):
                    if here != (there < 0):
                        a, b, c, d = (spot[q] for q in (ring if here else ring[::-1]))
                        tris += [(a, b, c, ink), (a, c, d, ink)]
    return tris


# ---- the drawer
def battery():
    """Lying on its side, rolling. PITH down the side, and an orange top."""
    LONG, R = 100, .62
    shape = line((0, -1.5), (.44, -1.5, 5), (.47, -1.46, 2), (.5, -1.46, 1), (.56, -1.5, 2), (R, -1.44, 3, "c"))
    first = len(shape) - 1
    shape += line((R, -1.44), (R, 1.4, LONG))[1:]
    last = len(shape) - 1
    shape += line((R, 1.4), (.55, 1.46, 3, "s"), (.5, 1.46, 1), (.46, 1.42, 2), (.24, 1.42, 4), (.22, 1.58, 4), (.17, 1.63, 3, "s"), (0, 1.63, 3))[1:]
    round_, wide = 132, 2.84 / LONG                             # one step along and one step round are nearly the same
    # each letter is 12 steps long and 20 round, in strokes of 4
    P = lambda x, y: x < 4 or (y >= 9 and (y >= 16 or y < 13 or x >= 9) and not (x == 12 and y in (9, 10, 18, 19)) and not (x == 11 and y in (9, 19)))
    I = lambda x, y: x < 4
    T = lambda x, y: y >= 16 or 4 <= x < 8
    H = lambda x, y: x < 4 or x >= 9 or 8 <= y < 12
    word, at = {}, 7
    for letter, w in ((P, 13), (I, 4), (T, 12), (H, 13)):
        for x in range(w):
            for y in range(20):
                if letter(x, y):
                    word[at + x, y] = 1
        at += w + 4
    copper, tall = (246, 124, 22), 70

    def ink(i, j):
        x = j - first
        if not first - 1 <= j < last:
            return STEEL
        if x >= tall:
            y = i % 66 - 23
            plus = (78 <= x < 82 and 0 <= y < 20) or (70 + 0 <= x and 8 <= y < 12 and 71 <= x < 90)
            return DARK if plus and x < 90 else copper
        if x in (tall - 2, tall - 3):
            return STEEL
        return (250, 250, 250) if word.get((x, 43 - i % 66)) else DARK

    tris = lathe(shape, round_, ink)
    return turned(tris, lambda x, y, z: (z, x, y))


def duck():
    def ellipsoid(x, y, z, mid, r):
        x, y, z = (x - mid[0]) / r[0], (y - mid[1]) / r[1], (z - mid[2]) / r[2]
        k = math.sqrt(x * x + y * y + z * z)
        g = math.sqrt((x / r[0]) ** 2 + (y / r[1]) ** 2 + (z / r[2]) ** 2) or 1
        return k * (k - 1) / g if k else -min(r)

    def join(a, b, k):
        h = max(k - abs(a - b), 0) / k
        return min(a, b) - h * h * k / 4

    def field(x, y, z):
        y = abs(y)
        body = ellipsoid(x, y, z, (-.1, 0, -.42), (1.08, .8, .62))
        body = max(body, -.86 - z)                                                     # flat underneath, so it sits
        tail = ellipsoid(x + (z + .2) * .55, y, z, (-1.0, 0, .02), (.3, .36, .42))
        wing = ellipsoid(x + (z + .3) * .3, y, z, (-.32, .7, -.24), (.56, .17, .32))
        head = ellipsoid(x, y, z, (.56, 0, .56), (.56, .54, .53))
        return join(join(join(body, tail, .35), head, .34), wing, .08)

    tris = skin(field, (-1.6, -1.1, -1.1), (1.4, 1.1, 1.3), .043, (255, 206, 28))
    lip = lambda up: lambda x, y, z: (x - .16 * y * y, y * (1 - .22 * max(x, 0)), z + up * .5 * max(x, 0) ** 2)
    tris += ball((1.1, 0, .47), (.36, .3, .1), (255, 118, 12), 20, lip(1.1))            # the bill, turned up at the end
    tris += ball((1.06, 0, .38), (.28, .24, .07), (226, 88, 8), 16, lip(-.4))
    for side in (-1, 1):
        tris += ball((.93, side * .3, .74), (.1, .09, .13), DARK, 14)
        tris += ball((1.005, side * .335, .79), (.034, .034, .04), (255, 255, 255), 8)
    return tris


def cap():
    """Crimped 21 times, like every one of them. The inside shows when it turns over."""
    teeth, around = 21, 21 * 10
    red, cream = (222, 34, 40), (240, 238, 232)
    out = line((1.2, -.42), (1.14, -.24, 5), (1.04, -.02, 5), (.92, .1, 6, "s"))
    lid = line((.92, .1), (.84, .115, 2), (.78, .122, 2), (0, .14, 5))[1:]
    inside = line((0, .07), (.8, .05, 4), (.93, .0, 3, "c"), (1.0, -.06, 2), (1.09, -.24, 4), (1.16, -.42, 4))
    shape, n = inside + out + lid, len(inside)
    deep = lambda z: smooth((.0 - z) / .36)
    white = len(inside) + len(out) + 1

    def bump(a, j):
        return .062 * deep(shape[j][1]) * math.cos(teeth * a)

    tris = lathe(shape, around, lambda i, j: STEEL if 7 <= j < n else (238, 214, 180) if j < 7 else cream if white - 1 <= j < white + 1 else red, bump)
    # a star, standing a little proud of the lid
    ring = lambda k, z: [(r * math.sin(TAU * i / 10), r * math.cos(TAU * i / 10), z) for i in range(10) for r in [(.6 if i % 2 == 0 else .25) * k]][::-1]
    return tris + grid([ring(1.04, .125), ring(1, .165), [(0, 0, .185)] * 10], lambda i, j: cream)


def bulb():
    glass, warm = (255, 226, 138), (255, 246, 206)
    screw = 60
    shape = line((0, -1.52), (.14, -1.52, 2), (.17, -1.47, 2, "c"), (.17, -1.44, 1), (.34, -1.32, 4))
    dark = len(shape) - 1
    shape += line((.34, -1.32), (.37, -1.28, 2), (.37, -.7, screw), (.4, -.68, 1), (.4, -.6, 2), (.37, -.58, 1))[1:]
    metal = len(shape) - 1
    # the neck runs into the ball without a corner
    z0, up, top = -.58, .42, 1.36
    for i in range(1, 49):
        k = i / 48
        z = z0 + (top - z0) * (1 - math.cos(k * math.pi)) / 2
        r = math.sqrt(max(0, 1 - ((z - up) / .94) ** 2)) * .94 if z > .1 else 0
        neck = .36 + (.885 - .36) * smooth((z - z0) / (.1 - z0)) if z <= .1 else 0
        shape.append((max(r, neck) if i < 48 else 0, z))
    a0 = dark + 2

    def bump(a, j):
        if not a0 <= j <= a0 + screw:
            return 0
        edge = min(1, (j - a0) / 6, (a0 + screw - j) / 6)
        return .042 * edge * math.cos(TAU * (j - a0) / 14 - a)

    def ink(i, j):
        if j < 4:
            return STEEL
        if j < dark:
            return DARK
        if j < metal:
            return (188, 190, 196)
        z = (shape[j][1] + shape[j + 1][1]) / 2
        return mix(glass, warm, smooth(1 - abs(z - up) / .8))

    return lathe(shape, 96, ink, bump)


def pin():
    blue = (28, 112, 232)
    shape = line((0, -1.5), (.05, -1.2, 5), (.05, .02, 12), (.2, .02, 2))
    steel = len(shape) - 1
    shape += line((.2, .02), (.62, .02, 4), (.7, .1, 6, "c"), (.68, .17, 3), (.6, .22, 3, "s"))[1:]
    # the waist you hold it by
    for i in range(1, 29):
        k = i / 28
        shape.append((.6 - .33 * math.sin(min(1, k * 1.9) * math.pi / 2) + .22 * smooth((k - .45) / .55), .22 + .86 * k))
    shape += line(shape[-1], (.57, 1.13, 4, "c"), (.57, 1.22, 2), (.5, 1.3, 6, "s"), (0, 1.32, 6))[1:]
    return lathe(shape, 88, lambda i, j: STEEL if j < steel else blue)


def die():
    """White, with one big red spot for the one."""
    N, IN = 24, .66
    ivory, tris = (247, 245, 238), []
    spots = {1: [(0, 0)], 2: [(-1, -1), (1, 1)], 3: [(-1, -1), (0, 0), (1, 1)], 4: [(-1, -1), (-1, 1), (1, -1), (1, 1)]}
    spots[5] = spots[4] + [(0, 0)]
    spots[6] = spots[4] + [(-1, 0), (1, 0)]
    # opposite sides add up to seven
    sides = {1: lambda u, v, w: (u, v, w), 6: lambda u, v, w: (u, -v, -w), 2: lambda u, v, w: (u, -w, v), 5: lambda u, v, w: (u, w, -v), 3: lambda u, v, w: (w, u, v), 4: lambda u, v, w: (-w, -u, v)}
    # more steps where it bends
    steps = [-1 + (1 - IN) * i / 6 for i in range(6)] + [-IN + 2 * IN * i / (N - 12) for i in range(N - 12)] + [IN + (1 - IN) * i / 6 for i in range(7)]

    def rounded(u, v, w):
        q = [max(-IN, min(IN, c)) for c in (u, v, w)]
        d = [a - b for a, b in zip((u, v, w), q)]
        far = math.sqrt(sum(c * c for c in d)) or 1
        return tuple(b + (1 - IN) * c / far for b, c in zip(q, d))

    for side, put in sides.items():
        rows = [[put(*rounded(u, v, 1)) for u in steps] for v in steps]
        tris += grid(rows, lambda i, j: ivory, False)
        big, shade = (.3, (222, 34, 40)) if side == 1 else (.165, DARK)
        for a, b in spots[side]:
            dome = lathe([(big, .985), (big, 1.004), (big * .8, 1.016), (big * .45, 1.024), (0, 1.027)], 28, lambda i, j: shade)
            tris += turned(dome, lambda x, y, z: put(x + a * .47, y + b * .47, z))
    return tris


def plunger():
    wood, rubber = (222, 168, 96), (196, 40, 34)
    inside = line((0, -.72), (.3, -.74, 3), (.62, -1.0, 6, "c"), (.72, -1.42, 5))
    cup = line((.72, -1.42), (.82, -1.44, 2), (.86, -1.38, 2, "c"), (.8, -1.2, 3), (.78, -1.02, 3), (.7, -.8, 5, "s"), (.42, -.62, 6, "s"), (.24, -.58, 3), (.2, -.5, 2), (.2, -.3, 3), (.17, -.26, 3, "s"), (.11, -.26, 2))[1:]
    n = len(inside) + len(cup) - 1
    stick = line((.11, -.26), (.105, 1.5, 40), (.1, 1.58, 3), (.0, 1.64, 4, "s"))[1:]
    rng = random.Random(9)
    grain = [rng.uniform(-.13, .13) for _ in range(64)]

    def ink(i, j):
        if j < len(inside) - 1:
            return (120, 22, 20)
        if j < n:
            return rubber
        return mix(wood, (150, 96, 44), .3 + grain[i % 64] + .12 * math.sin(j * .35 + i * .5))

    return lathe(inside + cup + stick, 64, ink)


def roll():
    """On its side, with a sheet coming off the front. The paper is dimpled, the tube is card."""
    paper, card, R, r, half = (246, 247, 250), (188, 146, 98), .92, .34, .82
    N, W = 140, 36
    side = [(r - .035, -half + .02), (r, -half + .02), (r, -half)] + [(r + (R - r) * i / 14, -half + (.012 if i % 2 else 0)) for i in range(1, 14)]
    face = [(R, -half + 2 * half * i / W) for i in range(W + 1)]
    back = [(a, -z) for a, z in reversed(side)]
    tube = [(r - .035, half - .02 - (2 * half - .04) * i / 8) for i in range(1, 9)]
    shape = side + face + back + tube
    a0, a1 = len(side), len(side) + W

    def dimple(a, j):
        if not a0 < j < a1:
            return 0
        return .014 * math.sin(a * 22 + (j % 2) * math.pi) * math.sin((j - a0) * math.pi / 2 + .8)

    def ink(i, j):
        if j < 2 or j >= len(shape) - len(tube) - 3:
            return card
        if a0 <= j < a1:
            return paper
        return mix(paper, (206, 210, 220), .5 if j % 2 else .1)

    tris = turned(lathe(shape, N, ink, dimple), lambda x, y, z: (z, x, y))
    # the loose sheet leaves the front of the roll and hangs, with a curl at the end
    path = []
    for i in range(34):
        k = i / 33
        if k < .3:
            a = math.pi * (1 - .0) + (k / .3 - 1) * -.7
            path.append((math.cos(a) * (R + .02), math.sin(a) * (R + .02)))
        else:
            q = (k - .3) / .7
            path.append((-(R + .02) - .1 * math.sin(q * 5) - .16 * q * q * q, -1.5 * q))
    thick = .018
    rows = [[(-half + 2 * half * i / 24, y + .012 * math.sin(i * 1.3 + n * .5) * n / 33, z) for i in range(25)] for n, (y, z) in enumerate(path)]
    behind = [[(x, y + thick, z) for x, y, z in row[::-1]] for row in rows]
    return tris + grid(rows, lambda i, j: paper, False)[::1] + grid(behind, lambda i, j: mix(paper, (206, 210, 220), .4), False)


def key():
    """Brass, standing in the x, z plane: a round head with a hole, a blade with cuts and a groove down it."""
    brass, worn, n = (226, 176, 70), (188, 140, 48), 180
    cuts = [(-.3, 0), (-.5, .2), (-.66, .05), (-.84, .26), (-1.0, .12), (-1.18, .3), (-1.36, .08), (-1.56, .16)]

    def inside(x, z):
        """How far out of the key a place is: below 0 is in it."""
        head = math.hypot(x, (z - .95) * 1.05) - .74
        hole = .17 - math.hypot(x, z - 1.34)
        lower = -.24
        for (za, a), (zb, b) in zip([(.0, 0)] + cuts, cuts + [(-1.9, .2)]):
            if zb <= z <= za:
                lower = -.24 + a + (b - a) * (za - z) / (za - zb)
        blade = max(lower - x, x - .24 - .0, -1.85 - z, z - .6, (-1.85 - z + abs(x - .02)) * .7 + .12)
        collar = max(abs(x) - .36, abs(z - .22) - .09)
        return max(min(head, blade, collar), hole)

    def field(x, y, z):
        d = inside(x, z)
        groove = .045 * smooth((.07 - abs(x - .06)) / .05) if z < .1 else 0
        rim = .05 * smooth((math.hypot(x, (z - .95) * 1.05) - .5) / .08) if z > .35 else 0
        e = .1 + rim - groove
        a, b = d + .04, abs(y) - e + .04                                        # with its edges rounded off
        return min(max(a, b), 0) + math.hypot(max(a, 0), max(b, 0)) - .04

    return skin(field, (-.9, -.26, -2.0), (.9, .26, 1.8), .034, brass)


def teeth():
    """Two halves on a hinge that is not there, a little open."""
    gum, tooth = (240, 112, 122), (252, 250, 240)
    tris = []
    arch = lambda a, k: (math.cos(a) * .92 * k, -math.sin(a) * 1.02 * k + .35)
    for up in (1, -1):
        rows = []
        for i in range(61):
            a = math.pi * (-.06 + 1.12 * i / 60)
            end = math.sqrt(max(0, 1 - abs(i / 30 - 1) ** 14))
            ring = []
            for j in range(28):
                q = TAU * j / 28
                bump = 1 + .1 * math.cos((a - math.pi / 2) * 12 / 1.02 + math.pi) * max(0, math.cos(q))
                w, h = math.cos(q) * .2 * bump * end, math.sin(q) * .24 * end
                x, y = arch(a, 1)
                ring.append((x + math.cos(a) * w, y - math.sin(a) * w, up * (.36 + h * up)))
            rows.append(ring[::-1] if up > 0 else ring)
        part = grid(rows, lambda i, j: gum)
        for m in range(12):
            a = math.pi / 2 + (m - 5.5) * .262
            front = 1 - abs(m - 5.5) / 5.5
            wide, tall, deep = .118 + .012 * front, .2 + .05 * front, .11 + .05 * (1 - front)
            x, y = arch(a, 1.04)
            c, s = math.sin(a), math.cos(a)                                      # turned to face out

            def bend(u, v, w):
                box = lambda t: math.copysign(abs(t) ** .62, t)
                return box(u), box(v), box(w)

            one = ball((0, 0, 0), (wide, deep, tall), tooth, 9, bend)
            part += turned(one, lambda u, v, w: (x + u * c - v * -s, y + u * s * 1.0 + v * c, up * .15 + w))
        tilt = up * .13
        tris += turned(part, lambda x, y, z: (x, y * math.cos(tilt) + z * math.sin(tilt) * 1.0, z * math.cos(tilt) - (y - .5) * math.sin(tilt)))
    return tris


ALL = dict(battery=battery, duck=duck, cap=cap, bulb=bulb, pin=pin, die=die, plunger=plunger, key=key, teeth=teeth, roll=roll)

if __name__ == "__main__":
    for name in sys.argv[2:] or ALL:
        tris = ALL[name]()
        with open(os.path.join(sys.argv[1], name + ".stl"), "wb") as f:
            f.write(f"A {name}, by Pith. CC0.".encode().ljust(80, b" ") + struct.pack("<I", len(tris)))
            for a, b, c, shade in tris:
                a, b, c = (struct.unpack("<3f", struct.pack("<3f", *p)) for p in (a, b, c))
                u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
                n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
                size = math.sqrt(sum(q * q for q in n)) or 1
                f.write(struct.pack("<12fH", *(q / size for q in n), *a, *b, *c, colour(shade)))
        print(f"{name}.stl: {len(tris):,} triangles")
