#!/usr/bin/env python3
"""The chicken wing in the demo: site/demos/wing.stl, a sauced drumette with the bone sticking out.

    python3 tools/gen-wing.py <file.stl>

A binary STL with real normals. The two spare bytes of each triangle hold its colour, as in gen-orange.py.
Ours, and public domain (CC0)."""
import math, random, struct, sys

ROUND, ALONG = 96, 110
SAUCE = [(232, 96, 8), (246, 118, 10), (214, 78, 4), (255, 146, 24)]
CHAR, BONE, KNOB = (140, 52, 6), (240, 226, 196), (222, 201, 165)
# how thick it is from the fat end (0) to the tip of the bone (1): a place, a radius
SHAPE = [(0, 0), (.02, .26), (.08, .47), (.18, .58), (.30, .55), (.45, .40), (.60, .27), (.72, .21), (.76, .17),
         (.775, .085), (.88, .075), (.91, .13), (.95, .15), (.985, .10), (1, 0)]
MEAT = .765                                                       # where the meat stops and the bone shows


def colour(c):
    return 0x8000 | c[0] >> 3 << 10 | c[1] >> 3 << 5 | c[2] >> 3


def thick(t):
    for (a, ra), (b, rb) in zip(SHAPE, SHAPE[1:]):
        if a <= t <= b:
            k = (t - a) / (b - a)
            if ra and rb:
                return ra + (rb - ra) * (3 * k * k - 2 * k * k * k)
            return rb * math.sin(k * math.pi / 2) if rb else ra * math.cos(k * math.pi / 2)       # round at the two ends
    return 0


rng = random.Random(3)
bumps = [(rng.uniform(.04, MEAT - .04), rng.uniform(0, 2 * math.pi), rng.uniform(-.035, .06), rng.uniform(.03, .08)) for _ in range(90)]
burns = [(rng.uniform(.05, MEAT - .03), rng.uniform(0, 2 * math.pi), rng.uniform(.02, .055)) for _ in range(26)]


def apart(t, a, u, b):
    """How far two places on the skin are from each other, near enough."""
    turn = (a - b + math.pi) % (2 * math.pi) - math.pi
    return ((t - u) * 3.2) ** 2 + (turn * .42) ** 2


def point(i, j):
    t, a = j / ALONG, 2 * math.pi * i / ROUND
    r = thick(t)
    if t < MEAT and r:
        r += sum(h * math.exp(-apart(t, a, u, b) / (w * w * 4)) for u, b, h, w in bumps) * min(1, r * 4)
    bend = .34 * math.sin(t * math.pi) - .1 * t
    return t * 3.2 - 1.6, r * math.cos(a) * .92, r * math.sin(a) * .82 + bend


def ink(i, j):
    t, a = (j + .5) / ALONG, 2 * math.pi * (i + .5) / ROUND
    if t > MEAT:
        return KNOB if t > .9 else BONE
    if any(apart(t, a, u, b) < w * w for u, b, w in burns):
        return CHAR
    return SAUCE[int(2 + 1.99 * math.sin(t * 19 + a * 3) * math.sin(t * 7 - a * 5 + 1)) % 4]


skin = [[point(i, j) for i in range(ROUND)] for j in range(ALONG + 1)]
tris = []
for i in range(ROUND):
    n = (i + 1) % ROUND
    for j in range(ALONG):
        a, b, c, d = skin[j][i], skin[j][n], skin[j + 1][n], skin[j + 1][i]
        if j:
            tris.append((a, b, c, ink(i, j)))
        if j < ALONG - 1:                 # the two ends come to a point
            tris.append((a, c, d, ink(i, j)))
with open(sys.argv[1], "wb") as f:
    f.write(b"A chicken wing, by Pith. CC0.".ljust(80, b" ") + struct.pack("<I", len(tris)))
    for a, b, c, shade in tris:
        a, b, c = (struct.unpack("<3f", struct.pack("<3f", *p)) for p in (a, b, c))
        u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        size = math.sqrt(sum(q * q for q in n)) or 1
        f.write(struct.pack("<12fH", *(q / size for q in n), *a, *b, *c, colour(shade)))
print(f"{sys.argv[1]}: {len(tris):,} triangles")
