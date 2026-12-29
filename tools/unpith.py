#!/usr/bin/env python3
"""A second reader for pith files, written to docs/format.md.

    python3 tools/unpith.py file.pith > file

It reads stored blocks, sorted blocks (plain, columns, steps, lines), unsorted
ones (x86, ARM, other binary), sound and meshes. Other kinds are refused. It is slow: it is here to check the spec.
"""
import math
import sys
import zlib

K = [int(v) for v in """
0 1 1 1 1 1 2 2 3 4 5 6 8 10 13 17 22 28 36 47 60 77 98 126 162 208 267
342 439 562 720 922 1179 1506 1921 2446 3108 3938 4971 6249 7812 9702
11955 14595 17625 21025 24743 28693 32768 36843 40793 44511 47911 50941
53581 55834 57724 59287 60565 61598 62428 63090 63615 64030 64357 64614
64816 64974 65097 65194 65269 65328 65374 65410 65438 65459 65476 65489
65500 65508 65514 65519 65523 65526 65528 65530 65531 65532 65533 65534
65534 65535 65535 65535 65535 65535 65535
""".split()]

ALL = (1 << 64) - 1
STEP = [sum(c >= v for v in (1, 2, 3, 4, 5, 6, 8, 10, 13, 17, 23, 31, 47, 63)) for c in range(65)]
RATE = [131072 // (2 * i + 3) for i in range(29)]


class Damaged(Exception):
    pass


def hold(p):
    return 32 if p < 32 else 65503 if p > 65503 else p


def squash(x):
    x = max(-3071, min(3071, x)) + 3072
    i, w = x >> 6, x & 63
    return hold((K[i] * (64 - w) + K[i + 1] * w + 32) >> 6)


SQUASH = [squash(x) for x in range(-3071, 3072)]


def stretch_table():
    table, x = [], -3071
    for v in range(4096):
        while x < 3071 and SQUASH[x + 3071] >> 4 < v:
            x += 1
        table.append(x)
    return table


STRETCH = stretch_table()


def learn(e, bit):
    """One estimate learns one bit."""
    target = 65535 if bit else 0
    slow, fast, seen = e
    fast += 16
    e[0] = hold(slow + (((target - slow) * RATE[min(seen, 28)]) >> 16))
    e[1] = hold(fast + (((target - fast) * RATE[min(seen, 4)]) >> 16)) & 0xFFE0
    e[2] = min(seen + 1, 31)


class Estimates(dict):
    """A table of estimates, each [slow, fast, seen], made when first used."""

    def __missing__(self, key):
        self[key] = e = [32768, 32768, 0]
        return e


class Decoder:
    def __init__(self, data):
        self.data, self.at = data, 0
        self.range, self.value = 0xFFFFFFFF, 0
        for _ in range(5):
            self.value = (self.value << 8 | self.next()) & 0xFFFFFFFF

    def next(self):
        if self.at >= len(self.data):
            raise Damaged("a walk is too short")
        self.at += 1
        return self.data[self.at - 1]

    def bit(self, p):
        bound = (self.range * p) >> 16
        if self.value < bound:
            self.range, bit = bound, 1
        else:
            self.value -= bound
            self.range -= bound
            bit = 0
        while self.range < 1 << 24:
            self.range <<= 8
            self.value = (self.value << 8 | self.next()) & 0xFFFFFFFF
        return bit


class Mixer:
    def __init__(self, inputs, sets, shift, start):
        self.weights = [[start] * inputs for _ in range(sets)]
        self.shift = shift

    def mix(self, which, inputs):
        self.w, self.inputs = self.weights[which], inputs
        self.x = [STRETCH[(e[0] + e[1] + 16) >> 5] for e in inputs]
        dot = sum(w * x for w, x in zip(self.w, self.x)) >> 16
        self.pr = SQUASH[max(-3071, min(3071, dot)) + 3071]
        return self.pr

    def learn(self, bit):
        err = (bit << 16) - self.pr
        w, shift = self.w, self.shift
        for i, x in enumerate(self.x):
            w[i] += (x * err) >> shift
            learn(self.inputs[i], bit)


class Corrector:
    def __init__(self, contexts):
        first = [squash((j - 16) * 192) for j in range(33)]
        self.rows = [first[:] for _ in range(contexts)]

    def refine(self, p, context):
        i, w = divmod(STRETCH[p >> 4] + 3072, 192)
        row = self.rows[context]
        self.row, self.at = row, i + (w >= 96)
        return hold((p + (row[i] * (192 - w) + row[i + 1] * w) // 192) >> 1)

    def learn(self, bit):
        self.row[self.at] += ((65535 if bit else 0) - self.row[self.at]) >> 6


def recent(alike, went):
    found = ways = back = 0
    while alike and found < 3:
        at = (alike & -alike).bit_length() - 1
        if found == 0:
            back = at if at < 3 else 3 if at < 5 else 4 if at < 9 else 5 if at < 17 else 6 if at < 33 else 7
        ways |= (went >> at & 1) << found
        found += 1
        alike &= alike - 1
    return (found * 8 + ways) * 8 + back


def walk(data, count, m):
    """count bytes from one stream, in the order the walk meets them."""
    dec = Decoder(data)
    hash_bits = 12
    while hash_bits < 18 and (16 << hash_bits) < m * 2:
        hash_bits += 1
    g_mask, g_value, g_pair, g_count = (Estimates() for _ in range(4))
    plain, first, second_, skip = (Estimates() for _ in range(4))
    l_ruled, l_window, l_recent = (Estimates() for _ in range(3))
    guess_mix, literal_mix = Mixer(4, 9, 17, 20000), Mixer(7, 16, 16, 13000)
    guess_fix, literal_fix = Corrector(9 * 17), Corrector(256)
    plane = [0] * 8  # bit i of plane[b] is bit b of the byte i + 1 back
    out = bytearray()
    last = second = third = 0
    for _ in range(count):
        same = ALL
        for b in range(8):
            same &= plane[b] if last >> b & 1 else plane[b] ^ ALL
        mask = same & 0xFF
        counted = bin(mask).count("1") * 17 + bin(same >> 8 & 0xFFFF).count("1")
        stop = (same ^ ALL) | 256
        run = (stop & -stop).bit_length() - 1
        if second == last:
            form = 0 if third == last else 2
        else:
            form = 3 if third == last else 4 if third == second else 5
        p = guess_mix.mix(run, (g_mask[mask], g_value[last * 6 + form], g_pair[last * 256 + second], g_count[counted]))
        hit = dec.bit(guess_fix.refine(p, counted))
        guess_mix.learn(hit)
        guess_fix.learn(hit)
        if hit:
            now = last
        else:
            h = ((last * 256 + third) * 2246822519 + 12345) & 0xFFFFFFFF
            node, alike, alikes = 1, ALL, 64
            for half in range(2):
                which = node - 15 if half else 0
                hashed = ((h + which * 0x9E3779B1) * 0x85EBCA6B & 0xFFFFFFFF) >> (32 - hash_bits)
                a, b, c, d = which * 16, (last * 17 + which) * 16, (second * 17 + which) * 16, hashed * 16
                leaf = 1
                for i in (3, 2, 1, 0):
                    shift = i if half else i + 4
                    ruled = 1 + (last >> shift & 1) if (last | 256) >> (shift + 1) == node else 0
                    if shift == 0 and ruled:
                        bit = int(ruled == 1)
                    else:
                        ones = bin(alike & plane[shift]).count("1")
                        p = literal_mix.mix((8 if ruled else 0) + shift, (
                            plain[a + leaf], first[b + leaf], second_[c + leaf], skip[d + leaf],
                            l_ruled[shift * 3 + ruled],
                            l_window[shift * 256 + STEP[ones] * 16 + STEP[alikes - ones]],
                            l_recent[shift * 256 + recent(alike, plane[shift])]))
                        bit = dec.bit(literal_fix.refine(p, node))
                        literal_mix.learn(bit)
                        literal_fix.learn(bit)
                        alike &= plane[shift] if bit else plane[shift] ^ ALL
                        alikes = ones if bit else alikes - ones
                    leaf = leaf * 2 + bit
                    node = node * 2 + bit
            now = node - 256
        out.append(now)
        third, second, last = second, last, now
        for b in range(8):
            plane[b] = (plane[b] << 1 | now >> b & 1) & ALL
    if dec.at != len(data):
        raise Damaged("a walk has bytes left over")
    return out


def bucket(table, x, bits):
    """The bucket for a context, as [check, estimates]."""
    i = (x * 0x9E3779B1 & 0xFFFFFFFF) >> (32 - bits)
    check = (x | 1) & 0xFFFF
    a = table.setdefault(i, [0, Estimates()])
    if a[0] == check:
        return a[1]
    b = table.setdefault(i ^ 1, [0, Estimates()])
    if b[0] == check:
        return b[1]
    if b[1][1][2] < a[1][1][2]:
        a = b
    else:
        b[1][1][2] = (b[1][1][2] + 1) >> 1
    a[0], a[1] = check, Estimates()
    return a[1]


def direct_walk(data, count, m):
    """The same as walk, for an unsorted block."""
    dec = Decoder(data)
    bits = 10
    while bits < 17 and (4 << bits) < m * 2:
        bits += 1
    tables = [{} for _ in range(6)]
    after_last, after_match = Estimates(), Estimates()
    by_node, by_second, places = {}, {}, {}
    fix = Corrector(1024)
    out = bytearray()
    past = match = length = 0
    for at in range(count):
        likely = out[match] if length else -1
        c, last, second, r = past & 0xFFFFFFFF, past & 255, past >> 8 & 255, at & 3
        h = (c & 0xFFFF, c, c >> 8 & 0xFFFF, last | r << 8 | c >> 24 << 16,
             c >> 24 | past >> 56 << 8 | r << 16, (c & 0xF0F0F0F0) * 7 + (past >> 32 & 0xF0))
        h = [(v + k * 0x3C6EF372) * 0x9E3779B1 & 0xFFFFFFFF for k, v in enumerate(h)]
        if length < 32:
            reach = length if length < 16 else 16 + (length - 16) // 4
        else:
            reach = 20 + length // 40 if length < 400 else 31
        trusted = 1 if length < 8 else 2 if length < 24 else 3
        node = 1
        for half in range(2):
            tree = []
            for k in range(6):
                x = (h[k] + (node if half else 0) * 0xD6E8FEB9) * 0x85EBCA6B & 0xFFFFFFFF
                tree.append(bucket(tables[k], x ^ x >> 15, bits))
            leaf = 1
            for i in (3, 2, 1, 0):
                shift = i if half else i + 4
                matching = likely >= 0 and (likely | 256) >> (shift + 1) == node
                inputs = [t[leaf] for t in tree]
                inputs.append(after_last[last * 256 + node])
                inputs.append(after_match[reach * 2 + (likely >> shift & 1)] if matching else [32768, 32768, 0])
                xs = [STRETCH[(e[0] + e[1] + 16) >> 5] for e in inputs]
                context = node + 256 * (trusted if matching else 0)
                sets = (by_node.setdefault(context, [14000] * 8),
                        by_second.setdefault(second * 8 + shift, [14000] * 8))
                answers = []
                for w in sets:
                    dot = sum((v >> 4) * x for v, x in zip(w, xs)) >> 12
                    answers.append(SQUASH[max(-3071, min(3071, dot)) + 3071])
                both = STRETCH[answers[0] >> 4] + STRETCH[answers[1] >> 4]
                p = SQUASH[(both // 2 if both >= 0 else -(-both // 2)) + 3071]
                bit = dec.bit(fix.refine(p, context))
                for w, answer in zip(sets, answers):
                    err = (bit << 16) - answer
                    for j, x in enumerate(xs):
                        w[j] = max(-(1 << 20), min(1 << 20, w[j] + ((x * err) >> 14)))
                for e in inputs:
                    learn(e, bit)
                fix.learn(bit)
                leaf = leaf * 2 + bit
                node = node * 2 + bit
        now = node - 256
        out.append(now)
        past = (past << 8 | now) & 0xFFFFFFFFFFFFFFFF
        # keep the match going, or look for one
        if length and out[match] == now:
            length += 1
            match += 1
        else:
            length = 0
        n = at + 1
        if n < 5:
            continue
        key = (((past & 0xFFFFFFFF) + (past >> 32 & 255) * 0x1000193) * 0x9E3779B1 & 0xFFFFFFFF) >> 14
        place = places.get(key, 0)
        if not length and place:
            match = place
            while length < 400 and length < match and out[match - 1 - length] == out[n - 1 - length]:
                length += 1
        places[key] = n
    if dec.at != len(data):
        raise Damaged("a walk has bytes left over")
    return out


def calls_back(data, kind):
    """Turn the places in a program back into distances, in place."""
    n = len(data)
    if kind == 4:
        for i in range(0, n - 3, 4):
            v = int.from_bytes(data[i:i + 4], "little")
            if v >> 26 == 0x25:
                data[i:i + 4] = (0x94000000 | (v - i // 4) & 0x3FFFFFF).to_bytes(4, "little")
        return
    i = 0
    while i + 5 <= n:
        if data[i] & 0xFE != 0xE8:
            i += 1
            continue
        top = data[i + 4]
        if top in (0, 0xFF):
            v = int.from_bytes(data[i + 1:i + 4], "big") | (0x1000000 if top else 0)
            v = (v - (i + 5)) & 0xFFFFFFFF
            data[i + 1:i + 4] = (v & 0xFFFFFF).to_bytes(3, "little")
            data[i + 4] = 0xFF if v & 0x1000000 else 0
        i += 5


def unsort(column, primary):
    n = len(column)
    if not 1 <= primary <= n:
        raise Damaged("bad primary index")
    full = list(column[:primary]) + [-1] + list(column[primary:])  # -1 is the end marker
    start, total = [0] * 256, 1
    for c in range(256):
        start[c] = total
        total += column.count(c)
    lf = [0] * (n + 1)
    for row, c in enumerate(full):
        if c >= 0:
            lf[row] = start[c]
            start[c] += 1
    out, row = bytearray(n), 0
    for i in range(n - 1, -1, -1):
        if full[row] < 0:
            raise Damaged("the sort is not one chain")
        out[i] = full[row]
        row = lf[row]
    return out


def lines_back(data, raw):
    out, above, i = bytearray(), b"", 0
    while i < len(data):
        drop = data[i]
        i += 1
        if drop != 255 and drop > len(above):
            raise Damaged("drops more than the line has")
        end = data.find(b"\n", i)
        end = len(data) if end < 0 else end + 1
        line = (b"" if drop == 255 else above[:len(above) - drop]) + data[i:end]
        out += line
        if len(out) > raw:
            raise Damaged("too many bytes")
        above = line[:-1] if line.endswith(b"\n") else line
        i = end
    return out


class Reader:
    def __init__(self, data):
        self.data, self.at = data, 0

    def take(self, n):
        if n > len(self.data) - self.at:
            raise Damaged("truncated")
        self.at += n
        return self.data[self.at - n:self.at]

    def u32(self):
        return int.from_bytes(self.take(4), "little")

    def varint(self):
        v = 0
        for shift in range(0, 35, 7):
            b = self.take(1)[0]
            v |= (b & 0x7F) << shift
            if b < 0x80:
                return v & 0xFFFFFFFF
        raise Damaged("number too long")


REACH = 65535 << 4  # the most a miss can be, with its four binary places


def clip(v, limit):
    return -limit if v < -limit else limit if v > limit else v


class Number:
    """Reads the numbers of a sound block, each near zero."""

    def __init__(self):
        self.odds, self.mean = {}, 16 << 8

    def bit(self, dec, key):
        p = self.odds.get(key, 32768)
        b = dec.bit(hold(p))
        self.odds[key] = p + ((65535 - p) >> 6) if b else p - (p >> 6)
        return b

    def read(self, dec):
        level = (self.mean >> 4) + 16
        top = level.bit_length() - 1
        c = min(79, (top - 4) * 4 + (level >> (top - 2) & 3))
        v = 0
        if not self.bit(dec, ("zero", c)):
            below = self.bit(dec, ("sign", c))
            node = 1
            for _ in range(5):
                node = node * 2 + self.bit(dec, ("size", c, node))
            length = node - 32
            if length > 20:
                raise Damaged("number too long")
            got = 1 if length else 0
            for k in range(length - 1):
                if k < 2:
                    got = got * 2 + self.bit(dec, ("low", c, length, 1 + (got & 1) if k else 0))
                else:
                    got = got * 2 + dec.bit(32768)
            v = -(got + 1) if below else got + 1
        self.mean += ((min(abs(v), 65535) << 8) - self.mean) >> 4
        return v


class Learner:
    def __init__(self, size, rate):
        self.w, self.h = [0] * size, [0] * size  # h has the newest first
        self.rate, self.energy = rate, 0

    def guess(self):
        return clip((sum(w * h for w, h in zip(self.w, self.h)) + 32768) >> 16, REACH)

    def learn(self, miss):
        top = miss * self.rate * 65536
        g = abs(top) // (4096 + self.energy)
        if top < 0:
            g = -g
        self.w = [clip(w + ((g * h + 32768) >> 16), 1 << 22) for w, h in zip(self.w, self.h)]

    def push(self, v):
        self.energy += v * v - self.h[-1] * self.h[-1]
        self.h = [v] + self.h[:-1]


class Channel:
    def __init__(self):
        self.coef, self.past = [0] * 8, [0] * 8
        self.beside, self.far, self.near = Learner(16, 130), Learner(32, 1600), Learner(16, 2500)
        self.missed = 0

    def guess(self, other):
        self.p1 = clip(sum(c * x for c, x in zip(self.coef, self.past)) >> 8, 32767 << 4)
        self.p0 = 0
        if other:
            self.beside.push(other.missed)
            self.p0 = self.beside.guess()
        self.p2, self.p3 = self.far.guess(), self.near.guess()
        return clip((self.p1 + self.p0 + self.p2 + self.p3 + 8) >> 4, 32767)

    def learn(self, x, paired):
        self.missed = x * 16 - self.p1
        r2 = clip(self.missed - self.p0, REACH)
        if paired:
            self.beside.learn(r2)
        self.far.learn(clip(r2 - self.p2, REACH))
        self.far.push(r2)
        r3 = clip(r2 - self.p2, REACH)
        self.near.learn(clip(r3 - self.p3, REACH))
        self.near.push(r3)
        self.past = [x] + self.past[:-1]


def sound_walk(data, frames, channels):
    dec = Decoder(data)
    state = [Channel() for _ in range(channels)]
    numbers = [Number() for _ in range(channels)]
    weights = Number()
    out = bytearray()
    for f in range(frames):
        if f % 4096 == 0:
            for channel in state:
                for i in range(8):
                    channel.coef[i] += weights.read(dec)
                    if abs(channel.coef[i]) > 1 << 18:
                        raise Damaged("bad weight")
        for c in range(channels):
            g = state[c].guess(state[c - 1] if c else None)
            x = g + numbers[c].read(dec)
            if not -32768 <= x <= 32767:
                raise Damaged("bad sample")
            out += x.to_bytes(2, "little", signed=True)
            state[c].learn(x, c > 0)
    if dec.at != len(data):
        raise Damaged("a walk has bytes left over")
    return out


def sound_back(r, n):
    """A sound block, after its shape."""
    count = r.varint()
    if not 1 <= count <= n // 4096:
        raise Damaged("bad count of runs")
    runs, used, sounds = [], 0, 0
    for _ in range(count):
        gap, frames, channels = r.varint(), r.varint(), r.varint()
        if not 1 <= channels <= 8 or gap > n - used:
            raise Damaged("bad run")
        used += gap
        size = frames * 2 * channels
        if not 4096 <= size <= n - used:
            raise Damaged("bad run")
        used += size
        sounds += size
        runs.append((gap, frames, channels))
    raw, size = r.varint(), r.varint()
    if raw != n - sounds or size > raw or raw // 12000 > size:
        raise Damaged("bad block sizes")
    body = r.take(size)
    rest = body if size == raw else unpack_block(body, raw)
    out, at = bytearray(), 0
    for gap, frames, channels in runs:
        out += rest[at:at + gap]
        at += gap
        for part in ((frames // 2, frames - frames // 2) if frames >= 1 << 17 else (frames,)):
            out += sound_walk(r.take(r.varint()), part, channels)
    out += rest[at:]
    if r.at != len(r.data):
        raise Damaged("extra bytes in a block")
    return out


def rounded(sign, e, m):
    """The float32 pattern nearest to m times 2 to the e, ties to even."""
    if not m:
        return sign << 31
    shift = max(m.bit_length() - 24, -149 - e)
    if shift <= 0:
        q = m << -shift
    else:
        q, rest, half = m >> shift, m & ((1 << shift) - 1), 1 << (shift - 1)
        if rest > half or (rest == half and q & 1):
            q += 1
    e += shift
    if q >> 24:
        q, e = q >> 1, e + 1
    if not q >> 23:
        return sign << 31 | q
    if e + 150 >= 255:
        return sign << 31 | 0x7F800000
    return sign << 31 | (e + 150) << 23 | q & 0x7FFFFF


def parts(a):
    """A float32 pattern as (sign, m, e). An exponent of 255 is not special."""
    field, m = a >> 23 & 255, a & 0x7FFFFF
    return (a >> 31, m | 1 << 23, field - 150) if field else (a >> 31, m, -149)


def add(a, b):
    (s, m, e), (t, n, f) = parts(a), parts(b)
    low = min(e, f)
    total = (-m if s else m) * (1 << (e - low)) + (-n if t else n) * (1 << (f - low))
    sign = int(total < 0) if total else s & t
    return rounded(sign, low, abs(total))


def sub(a, b):
    return add(a, b ^ 0x80000000)


def mul(a, b):
    (s, m, e), (t, n, f) = parts(a), parts(b)
    return rounded(s ^ t, e + f, m * n)


def div(a, b):
    """b is not zero."""
    (s, m, e), (t, n, f) = parts(a), parts(b)
    if not m:
        return (s ^ t) << 31
    up, down = 24 - m.bit_length(), 24 - n.bit_length()
    m, e, n, f = m << up, e - up, n << down, f - down
    q, rest = divmod(m << 39, n)
    return rounded(s ^ t, e - f - 40, q << 1 | (rest != 0))


def root(a):
    """a is not negative."""
    _, m, e = parts(a)
    if not m:
        return a
    up = 24 - m.bit_length()
    m, e = m << up, e - up
    if e & 1:
        m, e = m << 1, e - 1
    q = math.isqrt(m << 38)
    return rounded(0, (e - 38) // 2 - 1, q << 1 | (q * q != m << 38))


def face_normal(c):
    """The normal of a triangle, from its nine floats."""
    u = [sub(c[3 + i], c[i]) for i in range(3)]
    w = [sub(c[6 + i], c[i]) for i in range(3)]
    n = [sub(mul(u[(i + 1) % 3], w[(i + 2) % 3]), mul(u[(i + 2) % 3], w[(i + 1) % 3])) for i in range(3)]
    length = root(add(add(mul(n[0], n[0]), mul(n[1], n[1])), mul(n[2], n[2])))
    if length == 0 or length & 0x7F800000 == 0x7F800000:
        return [0, 0, 0]
    return [div(v, length) for v in n]


def ordered(u):
    """Float bits as a number that goes up with the float. Its own inverse."""
    return u ^ 0x7FFFFFFF if u >> 31 else u


def unzig(z):
    return z >> 1 ^ (0xFFFFFFFF if z & 1 else 0)


class Corners:
    """The corners numbered so far, and which followed which."""

    def __init__(self):
        self.at, self.to, self.fro = [], [], []  # fro holds (corner before, third corner)
        self.last = None

    def add(self, at):
        self.at.append(at)
        self.to.append([])
        self.fro.append([])
        return len(self.at) - 1

    def close(self, t):
        for k in range(3):
            a, b, across = t[k], t[(k + 1) % 3], t[(k + 2) % 3]
            self.to[a] = self.to[a][-7:] + [b]
            self.fro[b] = self.fro[b][-7:] + [(a, across)]
        self.last = t

    def after(self, i):
        return self.to[i][::-1]

    def before(self, i):
        return [a for a, _ in self.fro[i][::-1]]

    def likely(self, got):
        """What the next corner of a triangle may be, given those it has."""
        offered = []
        if not got:
            if self.last:
                offered += self.last
                for c in self.last:
                    offered += self.before(c) + self.after(c)
        elif len(got) == 1:
            offered = self.before(got[0]) + self.after(got[0])
        else:
            a, b = got
            closes = self.after(a)
            offered = [i for i in self.before(b) if i in closes]
            offered += self.before(b) + self.after(a) + self.after(b) + self.before(a)
        return [i for i in dict.fromkeys(offered) if i not in got][:48]

    def guess(self, got):
        """Where a new corner is likely to be, as ordered numbers."""
        if len(got) == 2:
            for a, across in self.fro[got[0]][::-1]:
                if a == got[1]:
                    three = zip(self.at[got[0]], self.at[got[1]], self.at[across])
                    return [(ordered(x) + ordered(y) - ordered(z)) & 0xFFFFFFFF for x, y, z in three]
        if not self.at:
            return [0, 0, 0]
        return [ordered(v) for v in self.at[got[-1] if got else -1]]


def seen_corner(corners, got, code, far):
    """The number of a corner that has been seen before."""
    if code == 255:
        back = 0
        for shift in range(0, 35, 7):
            b = far.take(1)[0]
            back |= (b & 0x7F) << shift
            if b < 0x80:
                break
        else:
            raise Damaged("number too long")
        back &= 0xFFFFFFFF
        if back >= len(corners.at):
            raise Damaged("no such corner")
        return len(corners.at) - 1 - back
    offered = corners.likely(got)
    if code > len(offered):
        raise Damaged("no such corner")
    return offered[code - 1]


def planed(data, rows, column, i):
    return int.from_bytes(data[column * 4 * rows + i::rows][:4], "big")


def triangles_back(runs, streams, total):
    """The bytes of an STL block from its seven streams."""
    plain, codes, far, places, picks, normals, spares = streams
    rows = len(places) // 12
    if (len(codes) != 3 * total or len(picks) != total or len(normals) != 12 * total or len(spares) != 2 * total
            or len(places) % 12 or rows > 2 * total + 1024):
        raise Damaged("bad mesh streams")
    corners, far, plain = Corners(), Reader(far), Reader(plain)
    out, last_normal, t, fresh = bytearray(), [0, 0, 0], 0, 0
    for gap, tris in runs:
        out += plain.take(gap)
        for _ in range(tris):
            got, words = [], []
            for k in range(3):
                code = codes[3 * t + k]
                if code == 0:
                    if fresh >= rows:
                        raise Damaged("too many corners")
                    guess = corners.guess(got)
                    corner = [ordered((guess[c] + unzig(planed(places, rows, c, fresh))) & 0xFFFFFFFF)
                              for c in range(3)]
                    got.append(corners.add(corner))
                    fresh += 1
                else:
                    got.append(seen_corner(corners, got, code, far))
                words += corners.at[got[k]]
            corners.close(got)
            if picks[t] > 2:
                raise Damaged("bad normal")
            want = face_normal(words) if picks[t] == 0 else [0, 0, 0] if picks[t] == 1 else last_normal
            last_normal = [ordered((ordered(want[c]) + unzig(planed(normals, total, c, t))) & 0xFFFFFFFF)
                           for c in range(3)]
            for word in last_normal + words:
                out += word.to_bytes(4, "little")
            out.append(spares[t])
            out.append(spares[total + t])
            t += 1
    out += plain.data[plain.at:]
    if fresh != rows or far.at != len(far.data):
        raise Damaged("mesh streams left over")
    return out


def faces_back(runs, streams, total):
    """The bytes of a PLY block from its four streams."""
    plain, codes, far, new = streams
    rows = len(new) // 4
    if len(codes) != 3 * total or len(new) % 4 or rows > total + 1024:
        raise Damaged("bad mesh streams")
    corners, far, plain = Corners(), Reader(far), Reader(plain)
    out, t, fresh, after = bytearray(), 0, 0, 0
    for gap, tris in runs:
        out += plain.take(gap)
        for _ in range(tris):
            got = []
            out.append(3)
            for k in range(3):
                code = codes[3 * t + k]
                if code == 0:
                    if fresh >= rows:
                        raise Damaged("too many corners")
                    number = (after + unzig(planed(new, rows, 0, fresh))) & 0xFFFFFFFF
                    after = max(after, (number + 1) & 0xFFFFFFFF)
                    got.append(corners.add([number, 0, 0]))
                    fresh += 1
                else:
                    got.append(seen_corner(corners, got, code, far))
                out += corners.at[got[k]][0].to_bytes(4, "little")
            corners.close(got)
            t += 1
    out += plain.data[plain.at:]
    if fresh != rows or far.at != len(far.data):
        raise Damaged("mesh streams left over")
    return out


def mesh_back(r, n, width):
    """A mesh block, after its shape. Width 1 is STL, 2 is PLY."""
    each = 50 if width == 1 else 13
    count = r.varint()
    if not 1 <= count <= n // each:
        raise Damaged("bad count of runs")
    runs, total, used = [], 0, 0
    for _ in range(count):
        gap, tris = r.varint(), r.varint()
        used += gap + tris * each
        if used > n:
            raise Damaged("bad run")
        total += tris
        runs.append((gap, tris))
    plain = n - each * total
    if width == 1:
        most = (plain, 3 * total, 15 * total, 36 * total, total, 12 * total, 2 * total)
    else:
        most = (plain, 3 * total, 15 * total, 12 * total)
    streams = []
    for limit in most:
        raw, size = r.varint(), r.varint()
        if raw > limit or size > raw or raw // 12000 > size:
            raise Damaged("bad stream sizes")
        body = r.take(size)
        streams.append(body if size == raw else unpack_block(body, raw))
    if r.at != len(r.data) or len(streams[0]) != plain:
        raise Damaged("bad block sizes")
    return (triangles_back if width == 1 else faces_back)(runs, streams, total)


def unpack_block(payload, raw, version=0):
    """version is the file's, or 0 for a block inside another, which is neither mesh nor sound."""
    r = Reader(payload)
    width, kind = divmod(r.varint(), 8)
    if version >= 13 and kind == 6 and width in (1, 2):
        return mesh_back(r, raw, width)
    if version >= 14 and (width, kind) == (3, 6):
        return sound_back(r, raw)
    if kind in (1, 2):
        if not 1 <= width <= 1024:
            raise Damaged("bad width")
    elif kind not in (0, 3, 4, 5, 6) or width:
        raise Damaged("a kind of block this reader does not cover, or a damaged one")
    n = r.varint() if kind == 5 else raw
    if not 1 <= n <= raw:
        raise Damaged("bad length")
    sorts = kind not in (3, 4, 6)
    primary = r.varint() if sorts else 0
    walk0 = r.take(r.varint())
    walk1 = payload[r.at:]
    mid = n // 2
    read = walk if sorts else direct_walk
    upper = read(walk0, n - mid, n - mid)
    lower = read(walk1, mid, n - mid)
    data = lower[::-1] + upper
    if sorts:
        data = unsort(data, primary)
    if kind in (3, 4):
        calls_back(data, kind)
    elif kind == 1:
        rows = n // width
        out = bytearray(data)
        for c in range(width):
            out[c:rows * width:width] = data[c * rows:(c + 1) * rows]
        data = out
    elif kind == 2:
        for i in range(width, n):
            data[i] = (data[i] + data[i - width]) & 255
    elif kind == 5:
        data = lines_back(data, raw)
    if len(data) != raw:
        raise Damaged("wrong length")
    return data


def unpack(packed):
    r = Reader(packed)
    magic, version = r.take(4), r.take(1)[0]
    if magic != b"PITH" or version not in (11, 12, 13, 14):
        raise Damaged("not a pith file this reader knows")
    crc = 0
    while True:
        kind = r.take(1)[0]
        if kind == 0:
            break
        if kind > 2:
            raise Damaged("bad block type")
        raw = r.u32()
        size = r.u32() if kind == 1 else raw
        check = r.u32()
        if not 0 < raw <= 64 << 20 or size > raw or raw // 12000 > size:
            raise Damaged("bad block sizes")
        body = r.take(size)
        data = unpack_block(body, raw, version) if kind == 1 else body
        crc = zlib.crc32(data, crc)
        if crc != check:
            raise Damaged("checksum mismatch")
        yield data
    if r.u32() != crc:
        raise Damaged("blocks missing at the end")
    if r.at != len(packed):
        raise Damaged("extra bytes after the end")


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: unpith.py file.pith > file")
    with open(sys.argv[1], "rb") as f:
        packed = f.read()
    try:
        for data in unpack(packed):
            sys.stdout.buffer.write(data)
    except Damaged as e:
        sys.exit("unpith: %s" % e)


if __name__ == "__main__":
    main()
