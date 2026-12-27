#!/usr/bin/env python3
"""The chicken wing in the demo: site/demos/wing.stl, a sauced drumette with the bone sticking out.

    python3 tools/gen-wing.py <file.stl>

A binary STL with real normals. The two spare bytes of each triangle hold its colour, as in gen-orange.py.
Ours, and public domain (CC0)."""
import math, random, struct, sys

ROUND, ALONG = 108, 128
SAUCE = [(150, 48, 8), (206, 78, 8), (240, 112, 12), (255, 156, 40)]      # from the creases to where it shines
CHAR, BONE, KNOB = (84, 30, 8), (240, 226, 196), (222, 201, 165)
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
    if t > .88 and r:
        r *= 1 + .3 * math.cos(2 * a) * math.sin((t - .88) / .12 * math.pi)              # the two knuckles
    bend = .34 * math.sin(t * math.pi) - .1 * t
    return t * 3.2 - 1.6, r * math.cos(a) * .92, r * math.sin(a) * .82 + bend


def cloud(t, a, seed):
    """Soft blotches, from 0 to 1, that meet themselves on the way round."""
    x, y, z, v = t * 3.2, math.cos(a) * .6, math.sin(a) * .6, 0
    for k in range(1, 5):
        f = 1.9 ** k
        v += math.sin(x * f * 1.3 + seed + k * 2.1 + 1.7 * math.sin(y * f + k)) * math.sin(y * f * 1.7 + seed * 1.3 + 1.5 * math.sin(z * f)) * math.sin(z * f * 1.5 + k + x * f * .4) / k
    return max(0, min(1, .5 + .62 * v))


def mix(a, b, k):
    return tuple(round(p + (q - p) * k) for p, q in zip(a, b))


def ink(i, j):
    t, a = (j + .5) / ALONG, 2 * math.pi * (i + .5) / ROUND
    if t > MEAT:
        return mix(BONE, KNOB, max(0, min(1, (t - .86) * 9)))
    # Thick sauce on the high places, darker down in the creases, and a little char.
    lift = sum(h * math.exp(-apart(t, a, u, b) / (w * w * 4)) for u, b, h, w in bumps)
    k = max(0, min(.999, .28 + .5 * cloud(t, a, 2) + lift * 4 - (.35 if t > MEAT - .03 else 0))) * 3
    c = mix(SAUCE[int(k)], SAUCE[int(k) + 1], k % 1)
    burnt = max([0] + [1 - apart(t, a, u, b) / (w * w * 1.6) for u, b, w in burns])
    return mix(c, CHAR, min(1, burnt * 1.3) * (.45 + .5 * cloud(t, a, 7)))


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
