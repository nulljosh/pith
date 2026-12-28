"""The drawing kit for Pith's cartoon: ink lines that swell and thin like a brush, and paint that is
airbrushed on and has the grain of paper. gen-icon.py draws with it. Everything here is our own.

A shape is a list of points; the kit runs a smooth line through them. Light comes from the top left,
so ink is heavier at the bottom right. Give a frame its own seed and the line wobbles from frame to
frame, the way a hand-inked one does."""
import math
import random


BLURS = (1, 2, 3, 5, 8, 12, 18, 30)
BROWN, PEEL, DEEP = '#4a1703', '#ff8412', '#d94a00'   # ink takes its colour from what it goes round


def blur(b):
    """Airbrush. An SVG filter, because WebKit ignores the CSS one inside a drawing."""
    return 'filter="url(#b%d)"' % min(BLURS, key=lambda k: abs(k - b))


class Cel:
    def __init__(self, w, h, seed=0, wobble=.9, x=0, y=0):
        self.x, self.y, self.w, self.h, self.r, self.wobble, self.out, self.defs, self.n = x, y, w, h, random.Random(seed), wobble, [], [], 0

    # ---- lines
    def smooth(self, pts, closed, steps=14):
        p, n, out = pts, len(pts), []
        for i in range(n if closed else n - 1):
            a, b, c, d = (p[(i + k) % n] if closed else p[max(0, min(n - 1, i + k))] for k in (-1, 0, 1, 2))
            for s in range(steps):
                t = s / steps
                out.append(tuple(.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t
                                       + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t ** 3) for k in (0, 1)))
        if not closed:
            out.append(tuple(p[-1]))
        return out

    def shake(self, pts):
        k = self.wobble
        return [(x + self.r.uniform(-k, k), y + self.r.uniform(-k, k)) for x, y in pts]

    @staticmethod
    def path(q, closed=True):
        return 'M' + 'L'.join('%.1f %.1f' % a for a in q) + ('Z' if closed else '')

    def normals(self, q, closed):
        n, out = len(q), []
        for i in range(n):
            a, b = (q[i - 1], q[(i + 1) % n]) if closed else (q[max(0, i - 1)], q[min(n - 1, i + 1)])
            dx, dy = b[0] - a[0], b[1] - a[1]
            L = math.hypot(dx, dy) or 1
            out.append((dy / L, -dx / L))
        return out

    def ink(self, q, width, color, closed=False, taper=True):
        """A brushed line along q. Closed lines are heavy on the shadow side, open ones taper at both ends."""
        nor, n, left, right, ph = self.normals(q, closed), len(q), [], [], self.r.uniform(0, 6)
        area = sum(q[i - 1][0] * q[i][1] - q[i][0] * q[i - 1][1] for i in range(n)) if closed else 1
        for i, ((x, y), (nx, ny)) in enumerate(zip(q, nor)):
            t = i / max(1, n - 1)
            if closed:
                if area < 0:
                    nx, ny = -nx, -ny
                w = width * (.72 + .5 * max(-.6, nx * .5 + ny * .8))
            else:
                w = width * ((.22 + .78 * math.sin(math.pi * min(1, max(0, t))) ** .55) if taper else 1)
            w *= 1 + .1 * math.sin(i * .37 + ph) + .05 * math.sin(i * .91 + ph * 2)
            left.append((x + nx * w * .62, y + ny * w * .62))
            right.append((x - nx * w * .38, y - ny * w * .38))
        if closed:
            d = self.path(left) + self.path(right[::-1])
            self.out.append('<path d="%s" fill="%s" fill-rule="evenodd"/>' % (d, color))
        else:
            self.out.append('<path d="%s" fill="%s"/>' % (self.path(left + right[::-1]), color))
            for i in (0, -1):
                r = math.hypot(left[i][0] - right[i][0], left[i][1] - right[i][1]) / 2
                self.dot((left[i][0] + right[i][0]) / 2, (left[i][1] + right[i][1]) / 2, r, color)

    def line(self, pts, width, color, taper=True):
        self.ink(self.smooth(self.shake(pts), False), width, color, False, taper)

    def dot(self, x, y, r, color, more=''):
        self.out.append('<circle cx="%.1f" cy="%.1f" r="%.2f" fill="%s" %s/>' % (x, y, r, color, more))

    def oval(self, x, y, rx, ry, turn=0, n=12):
        c, s = math.cos(turn), math.sin(turn)
        return [(x + math.cos(a) * rx * c - math.sin(a) * ry * s, y + math.cos(a) * rx * s + math.sin(a) * ry * c)
                for a in (i * 2 * math.pi / n for i in range(n))]

    # ---- paint
    def blob(self, pts, fill, line=None, width=5, shade=None, light=None, steps=14, steady=False, extra=None):
        """A painted shape with an ink edge. shade and light are lists of (points, colour, opacity, blur)
        airbrushed on and kept inside the shape. extra draws more inside it, under the ink."""
        q = self.smooth(pts if steady else self.shake(pts), True, steps)
        self.n += 1
        i, d = 'k%d' % self.n, self.path(q)
        self.defs.append('<clipPath id="%s"><path d="%s"/></clipPath>' % (i, d))
        self.out.append('<path d="%s" fill="%s"/><g clip-path="url(#%s)">' % (d, fill, i))
        for p, c, o, b in (shade or []) + (light or []):
            self.out.append('<path d="%s" fill="%s" opacity="%.2f" %s/>' % (self.path(self.smooth(p, True)), c, o, blur(b)))
        if extra:
            extra()
        self.out.append('</g>')
        if line:
            self.ink(q, width, line, True)
        return q

    def tube(self, pts, r0, r1, fill, line, width=5, sheen=None):
        """A noodle: a limb with no elbow. r0 and r1 are how thick it is at each end."""
        q = self.smooth(pts, False)
        nor, n = self.normals(q, False), len(q)
        rr = [r0 + (r1 - r0) * i / (n - 1) for i in range(n)]

        def hull(g):
            a = [(x + nx * (r + g), y + ny * (r + g)) for (x, y), (nx, ny), r in zip(q, nor, rr)]
            b = [(x - nx * (r + g), y - ny * (r + g)) for (x, y), (nx, ny), r in zip(q, nor, rr)]
            return self.path(a + b[::-1])
        self.out.append('<path d="%s" fill="%s" stroke="%s" stroke-linejoin="round" stroke-width="%.1f"/>' % (hull(0), fill, line, width))
        if sheen:
            s = [(x + nx * r * .35 * (1 if nx + ny < 0 else -1), y + ny * r * .35 * (1 if nx + ny < 0 else -1)) for (x, y), (nx, ny), r in zip(q, nor, rr)]
            self.ink(s[int(n * .12):int(n * .8)], r0 * .42, sheen)

    def puff(self, parts, fill, line, width=5, shade=None):
        """Sausages melted together: all the ink first, then all the paint. parts are (x0, y0, x1, y1, r)."""
        def bar(x0, y0, x1, y1, r, c, dx=0, dy=0):
            self.out.append('<path d="M%.1f %.1fL%.1f %.1f" stroke="%s" stroke-width="%.1f" stroke-linecap="round"/>' % (x0 + dx, y0 + dy, x1 + dx + .01, y1 + dy, c, 2 * r))
        for a in parts:
            bar(a[0], a[1], a[2], a[3], a[4] + width * .8, line)
            bar(a[0], a[1], a[2], a[3], a[4] + width * .55, line, width * .4, width * .55)
        for a in parts:
            bar(*a[:5], shade or fill)
        if shade:
            for a in parts:
                bar(a[0], a[1], a[2], a[3], a[4] * .84, fill, -a[4] * .13, -a[4] * .15)

    def group(self, transform):
        self.out.append('<g transform="%s">' % transform)

    def end(self):
        self.out.append('</g>')

    # ---- the finished cel
    def inner(self, name):
        """The drawing alone, for a sheet of them. Ids carry the name so frames do not clash."""
        import re
        body = ''.join(self.out)
        defs = ''.join(self.defs)
        body, defs = (re.sub(r'(id="|url\(#)k', r'\1%s_k' % name, x) for x in (body, defs))
        return '<defs>%s</defs><g%s>%s</g>' % (defs, ' filter="url(#paint)"', body)


# Paper grain and the slow blotches of a wash, laid over the paint and nowhere else.
PAINT = ('<filter id="paint" x="0" y="0" width="1" height="1" color-interpolation-filters="sRGB">'
         '<feTurbulence type="fractalNoise" baseFrequency=".012 .016" numOctaves="3" seed="4" result="wash"/>'
         '<feColorMatrix in="wash" values="0 0 0 0 .5  0 0 0 0 .22  0 0 0 0 .1  WASH" result="dark"/>'
         '<feTurbulence type="fractalNoise" baseFrequency=".55" numOctaves="2" seed="9" result="tooth"/>'
         '<feColorMatrix in="tooth" values="0 0 0 0 1  0 0 0 0 .97  0 0 0 0 .92  0 .9 0 0 -.36" result="pale"/>'
         '<feComposite in="dark" in2="SourceAlpha" operator="in" result="d"/><feComposite in="pale" in2="SourceAlpha" operator="in" result="p"/>'
         '<feBlend in="d" in2="SourceGraphic" mode="multiply" result="a"/><feBlend in="p" in2="a" mode="soft-light" result="b"/>'
         '<feComposite in="b" in2="SourceAlpha" operator="in"/></filter>')


def sheet(cels, cols, w, h, wash=.7):
    rows = -(-len(cels) // cols)
    s = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" fill="none"><defs>%s</defs>' % (cols * w, rows * h, PAINT.replace('WASH', '%.2f 0 0 0 %.2f' % (wash, -.42 * wash)) + ''.join('<filter id="b%d" x="-1" y="-1" width="3" height="3"><feGaussianBlur stdDeviation="%d"/></filter>' % (b, b) for b in BLURS))
    for i, c in enumerate(cels):
        s += '<svg x="%d" y="%d" width="%d" height="%d" viewBox="%d %d %d %d">%s</svg>' % (i % cols * w, i // cols * h, w, h, c.x, c.y, c.w, c.h, c.inner('f%d' % i))
    return s + '</svg>', cols * w, rows * h
