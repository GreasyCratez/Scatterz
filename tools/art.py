"""art.py - the drawn things on Scatterz's face, from code: the name jumping apart in a collision (a record shattering into arcs and
grooves behind it), the four mode pictograms and the two wave signs. All in flat page pixels, fixed seeds.
MIT, (c) 2026 GreasyCratez."""
import math
import os
import random

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
BLACK = os.path.join(HERE, "fonts", "ArchivoBlack-Regular.ttf")

# the hit: where the needle of light meets the record
HIT = (250, 517)


def _ring(d, K, cx, cy, r, a0, a1, w, fill=255):
    d.arc([(cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K], a0, a1, fill=fill, width=max(1, int(round(w * K))))


def _ray(d, K, a, b, w0, w1, fill=255):
    """A straight streak, w0 wide at a and w1 at b."""
    ux, uy = b[0] - a[0], b[1] - a[1]
    n = math.hypot(ux, uy) or 1
    px, py = -uy / n, ux / n
    d.polygon([((a[0] + px * w0 / 2) * K, (a[1] + py * w0 / 2) * K), ((b[0] + px * w1 / 2) * K, (b[1] + py * w1 / 2) * K),
               ((b[0] - px * w1 / 2) * K, (b[1] - py * w1 / 2) * K), ((a[0] - px * w0 / 2) * K, (a[1] - py * w0 / 2) * K)], fill=fill)


def collision(size, K, box, word_box):
    """The white plate (an "L" mask of the page at K): record arcs, rays, shards, then the letters cut through by them.
    box = the region the art may use; word_box = x, y, w, h of the name."""
    r = random.Random(177)
    art = Image.new("L", size, 0)
    d = ImageDraw.Draw(art)
    hx, hy = HIT
    # the record breaking up: its grooves, in pieces
    for cx, cy, rad, spans in ((206, 500, 30, ((150, 330),)), (206, 500, 38, ((170, 262), (282, 345))), (206, 500, 22, ((120, 300),)),
                               (297, 528, 28, ((-35, 140),)), (297, 528, 37, ((-10, 70), (92, 160))), (297, 528, 19, ((-60, 120),)),
                               (281, 500, 46, ((230, 300),)), (222, 536, 45, ((50, 125),)), (250, 517, 58, ((196, 222), (16, 42)))):
        for a0, a1 in spans:
            _ring(d, K, cx, cy, rad, a0, a1, 1.7)
    # rays: thrown out to the lower right and in from the upper left, steep enough to clear the name
    for a_, side, r0, long in ((24, 1, 66, 120), (31, 1, 50, 112), (39, 1, 42, 92), (48, 1, 38, 76), (18, 1, 84, 118),
                               (24, -1, 66, 112), (31, -1, 50, 108), (39, -1, 42, 86), (48, -1, 40, 72), (-34, 1, 46, 88), (-34, -1, 46, 84)):
        a = math.radians(a_)
        p = lambda s: (hx + side * s * math.cos(a), hy + side * s * math.sin(a))  # noqa: E731
        _ray(d, K, p(r0), p(long), .5, 1.7)
    # a few shards of the disc thrown out
    for x, y, s, ang in ((160, 481, 5, .4), (178, 556, 4, 2.2), (322, 481, 4.5, 4.0), (262, 478, 3.5, .2)):
        d.polygon([((x + s * math.cos(ang + k)) * K, (y + s * .75 * math.sin(ang + k)) * K) for k in (0, 2.3, 3.9)], fill=255)
    for _ in range(10):
        a, q = r.uniform(0, 6.283), r.uniform(48, 96)
        x, y, s = hx + q * math.cos(a), hy + q * .46 * math.sin(a), r.uniform(.7, 1.3)
        d.ellipse([(x - s) * K, (y - s) * K, (x + s) * K, (y + s) * K], fill=255)
    keep = Image.new("L", size, 0)
    ImageDraw.Draw(keep).rectangle([v * K for v in box], fill=255)
    art = ImageChops.multiply(art, keep)
    # ---- the name: each letter knocked somewhere else ----
    x0, y0, w, h = word_box
    word = "SCATTERZ"
    f = ImageFont.truetype(BLACK, 200)
    cap = f.getbbox("H")
    cap_h = cap[3] - cap[1]
    jumps = ((0, 3, -11), (0, -3, 7), (0, 5, -5), (0, -5, 9), (0, 2, -7), (0, -2, 5), (0, 4, -8), (0, -3, 12))
    widths = [f.getlength(c) for c in word]
    sx = (w * K) / (sum(widths) + 7 * 5)
    sy = (h * K) / cap_h
    letters = Image.new("L", size, 0)
    x = x0 * K
    for c, wd, (_, dy, turn) in zip(word, widths, jumps):
        g = Image.new("L", (int(wd) + 80, cap_h + 80), 0)
        ImageDraw.Draw(g).text((40, 40 - cap[1]), c, font=f, fill=255)
        g = g.resize((max(1, int(g.width * sx)), max(1, int(g.height * sy))), Image.LANCZOS)
        g = g.rotate(turn, resample=Image.BICUBIC, expand=True)
        cx, cy = x + wd * sx / 2, (y0 + h / 2 + dy) * K
        letters.paste(255, (int(cx - g.width / 2), int(cy - g.height / 2)), g)
        x += (wd + 5) * sx
    # a clear moat round the letters, so rays and grooves stop short of them ...
    moat = letters.filter(ImageFilter.MaxFilter(2 * int(1.6 * K) + 1))
    art = ImageChops.subtract(art, moat)
    # ... then a few arcs and rays sweep right through the word, dark where they cross a letter and white outside
    cut = Image.new("L", size, 0)
    d = ImageDraw.Draw(cut)
    for cx, cy, rad, a0, a1 in ((206, 500, 30, 10, 80), (297, 528, 28, 190, 265)):
        _ring(d, K, cx, cy, rad, a0, a1, 1.2)
    cut = ImageChops.multiply(cut, keep)
    inside = ImageChops.multiply(cut, letters)
    letters = ImageChops.subtract(letters, inside)
    art = ImageChops.lighter(art, ImageChops.subtract(cut, moat))
    return ImageChops.lighter(art, letters)


def mode_icon(d, x, y, mode, ink, accent=(214, 218, 224)):
    """The four pictograms, 30 x 24 flat px round x, y: dense bars, sparse bars, brick grid, rising bars."""
    k = .72
    box = lambda x0, y0, x1, y1, c: d.rectangle([x + x0 * k, y + y0 * k, x + x1 * k, y + y1 * k], fill=c)  # noqa: E731
    if mode == 0:
        for i in range(6):
            box(-15 + i * 5.3, -11, -15 + i * 5.3 + 3.6, 11, ink)
    elif mode == 1:
        for i in range(6):
            box(-15 + i * 5.6, -11, -15 + i * 5.6 + 1.8, 11, ink)
    elif mode == 2:
        for r in range(4):
            for c in range(3):
                col = accent if (r, c) in ((2, 2), (3, 2)) else ink
                box(-15 + c * 10.4, -11 + r * 6, -15 + c * 10.4 + 8.6, -11 + r * 6 + 3.8, col)
    else:
        for i in range(8):
            box(-15 + i * 4, 11 - 2.5 - i * 2.8, -15 + i * 4 + 2.4, 11, ink)


def wave_icon(d, x, y, kind, ink):
    if kind == 0:
        pts = [(x - 11 + i * 22 / 30, y - 6 * math.sin(i / 30 * 2 * math.pi)) for i in range(31)]
    else:
        ys = [3, 3, -6, 7, -9, 8, -4, 6, -7, 2, 1]
        pts = [(x - 12 + i * 2.4, y + v * .72) for i, v in enumerate(ys)]
    d.line(pts, fill=ink, width=2.0)
