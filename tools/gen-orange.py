#!/usr/bin/env python3
"""The 3D orange in the demo: site/demos/orange.stl, two halves, the top one tipped open like a lid.

    python3 tools/gen-orange.py <file.stl>

A binary STL with real normals. The two spare bytes of each triangle hold its colour, five bits each of red, green and
blue with the top bit set, the way VisCAM and SolidView write them. Ours, and public domain (CC0)."""
import math, random, struct, sys

ROUND, RINGS, FACE, SEGMENTS = 120, 30, 22, 10
RIND, PITH, FLESH, SEED = (255, 122, 0), (255, 250, 240), (255, 160, 36), (255, 206, 92)


def colour(c):
    return 0x8000 | c[0] >> 3 << 10 | c[1] >> 3 << 5 | c[2] >> 3


def half(rng):
    """The lower half of an orange of radius 1, cut face up at z = 0. Gives triangles and their colours."""
    pits = [(rng.uniform(0, 2 * math.pi), math.asin(rng.uniform(-1, 0)), rng.uniform(.010, .018)) for _ in range(520)]
    near = {}
    for lon, lat, deep in pits:
        near.setdefault(int((lat + math.pi / 2) * 10), []).append((math.cos(lat) * math.cos(lon), math.cos(lat) * math.sin(lon), math.sin(lat), deep))

    def skin(i, j):
        lat = -math.pi / 2 * (1 - j / RINGS)
        lon = 2 * math.pi * i / ROUND
        x, y, z = math.cos(lat) * math.cos(lon), math.cos(lat) * math.sin(lon), math.sin(lat)
        r = 1.0
        if j < RINGS:
            band = int((lat + math.pi / 2) * 10)
            for b in (band - 1, band, band + 1):
                for px, py, pz, deep in near.get(b, ()):
                    d = (x - px) ** 2 + (y - py) ** 2 + (z - pz) ** 2
                    r -= deep * math.exp(-d / .0011)
            r -= .05 * math.exp(-(lat + math.pi / 2) ** 2 / .012)        # the dent at the pole
        return x * r, y * r, z * r * .94

    def cut(i, k):
        """The cut face: rind, white pith, then segments that swell between their walls."""
        r = 1 - k / FACE
        a = (i / ROUND * SEGMENTS) % 1
        wall = min(a, 1 - a) * 2 * math.pi / SEGMENTS * r               # how far it is to the nearest wall
        z = 0.0
        if .13 < r < .86:
            z = .07 * min(1, wall / .07) ** .5 * min(1, (.86 - r) / .08) ** .5 * min(1, (r - .13) / .08) ** .5 - .015
        elif r < .93:
            z = -.015
        return r * math.cos(2 * math.pi * i / ROUND), r * math.sin(2 * math.pi * i / ROUND), z

    def ink(i, k):
        r, a = 1 - (k + .5) / FACE, ((i + .5) / ROUND * SEGMENTS) % 1
        if r > .93:
            return RIND
        if r > .86 or r < .13 or min(a, 1 - a) * SEGMENTS * 2 * ROUND / SEGMENTS / ROUND < .1:
            return PITH
        return SEED if r < .3 else FLESH

    skins = [[skin(i, j) for i in range(ROUND)] for j in range(RINGS + 1)]
    cuts = [[cut(i, k) for i in range(ROUND)] for k in range(FACE)] + [[(0.0, 0.0, 0.0)] * ROUND]
    cuts[0] = skins[RINGS]
    out = []
    for i in range(ROUND):
        n = (i + 1) % ROUND
        for j in range(RINGS):
            a, b, c, d = skins[j][i], skins[j][n], skins[j + 1][n], skins[j + 1][i]
            if j:
                out.append((a, b, c, RIND))
            out.append((a, c, d, RIND))
        for k in range(FACE):
            a, b, c, d = cuts[k][i], cuts[k][n], cuts[k + 1][n], cuts[k + 1][i]
            out.append((a, b, c, ink(i, k)))
            if k < FACE - 1:
                out.append((a, c, d, ink(i, k)))
    return out


def lid(p):
    """The other half: upside down, then swung open on a hinge at the back."""
    x, y, z = p[0], -p[1], -p[2]
    a = math.radians(52)
    y, z = y - 1.02, z + .02
    y, z = y * math.cos(a) + z * math.sin(a), -y * math.sin(a) + z * math.cos(a)
    return x, y + 1.02, z


rng = random.Random(8)
tris = half(rng) + [(lid(a), lid(b), lid(c), ink) for a, b, c, ink in half(rng)]
with open(sys.argv[1], "wb") as f:
    f.write(b"An orange, by Pith. CC0.".ljust(80, b" ") + struct.pack("<I", len(tris)))
    for a, b, c, ink in tris:
        a, b, c = (struct.unpack("<3f", struct.pack("<3f", *p)) for p in (a, b, c))
        u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        size = math.sqrt(sum(q * q for q in n)) or 1
        f.write(struct.pack("<12fH", *(q / size for q in n), *a, *b, *c, colour(ink)))
print(f"{sys.argv[1]}: {len(tris):,} triangles")
