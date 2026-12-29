"""Draws the VibeVolt logo: two V letters whose right arms join into a lightning bolt.
Writes vst3/standalone/vibevolt.ico and docs/images/vibevolt-logo.svg.
Usage: python scripts/make-app-icon.py [preview.png]"""
import math, struct, sys, zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TILE, BOLT, WHITE = ((34, 43, 77), (11, 15, 32)), ((255, 240, 106), (255, 201, 31)), (243, 245, 255)
SLOPE, TOP, MID, NOTCH, TIP, AXIS = .62, 10, 42, 54, 96, 53.0  # one angle for every arm
NORMAL = dict(w=15, shift=5.5, scale=.84, radius=2)
SMALL = dict(w=13.4, shift=2.4, scale=.98, radius=0)  # up to 24 px: thinner arms, wider gap

def shapes(w, shift, scale, radius):
    """(points, is_bolt) back to front; the third number of a point is its corner radius."""
    m, a, b = SLOPE, AXIS - shift, AXIS
    up, low, cut = m * (NOTCH - TOP), m * (TIP - MID), w / (2 * m)
    out = [([(a - up, TOP, radius), (a - up + w, TOP, radius), (a + m * (NOTCH - MID) + 4, MID + 6, 0), (a, NOTCH, 0)], False),
           ([(b - low, MID, radius), (b - low + w, MID, radius), (b + w / 2, TIP - cut, 0), (b, TIP, 0)], False),
           ([(a + up, TOP, radius), (a + up + w, TOP, radius), (a + m * (NOTCH - MID) + w, MID, 0), (b + low, MID, radius * .8),
             (b, TIP, 0), (b - w / 2, TIP - cut, 0), (b + m * (TIP - NOTCH) - w, NOTCH, 0), (a, NOTCH, 0)], True)]
    place = lambda x, y: (50 + scale * (x - AXIS - 1), 50 + scale * (y - 53))
    flat = []
    for pts, bolt in out:
        line = []
        for i, (x, y, r) in enumerate(pts):
            if not r: line.append(place(x, y)); continue
            ends = []
            for px, py, _ in (pts[i - 1], pts[(i + 1) % len(pts)]):
                d = math.hypot(px - x, py - y)
                ends.append((x + (px - x) * r / d, y + (py - y) * r / d))
            for k in range(7):
                t = k / 6
                line.append(place(*((1 - t) ** 2 * u + 2 * t * (1 - t) * c + t * t * v for u, c, v in zip(ends[0], (x, y), ends[1]))))
        flat.append((line, bolt))
    return flat

def spans(poly, y):
    xs = sorted(x0 + (y - y0) * (x1 - x0) / (y1 - y0) for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]) if (y0 > y) != (y1 > y))
    return list(zip(xs[::2], xs[1::2]))

def mix(pair, y):
    return tuple(p + (q - p) * y / 100 for p, q in zip(*pair))

def render(n):
    art, s, out = shapes(**(SMALL if n <= 24 else NORMAL)), 4 if n > 64 else 8, []
    total = [[0.0] * 4 for _ in range(n * n)]
    for j in range(n * s):
        y = (j + .5) * 100 / (n * s)
        rows = [(spans(p, y), mix(BOLT, y) if bolt else WHITE) for p, bolt in art]
        back, ey = mix(TILE, y), max(abs(y - 50) - 29, 0)
        half = 29 + math.sqrt(max(0, 21 ** 2 - ey ** 2))
        for i in range(n * s):
            x = (i + .5) * 100 / (n * s)
            if abs(x - 50) > half: continue
            c = back
            for sp, colour in rows:
                if any(l <= x < r for l, r in sp): c = colour
            t = total[j // s * n + i // s]
            for q in range(3): t[q] += c[q]
            t[3] += 1
    return [(*(int(v / t[3] + .5) for v in t[:3]), int(255 * t[3] / (s * s))) if t[3] else (0, 0, 0, 0) for t in total]

def png(w, h, px):
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    raw = b''.join(b'\0' + b''.join(bytes(p) for p in px[y * w:(y + 1) * w]) for y in range(h))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')

sizes = [16, 20, 24, 32, 48, 64, 128, 256]
art = {n: render(n) for n in sizes}
files = [png(n, n, art[n]) for n in sizes]
head, at = struct.pack('<HHH', 0, 1, len(sizes)), 6 + 16 * len(sizes)
for n, f in zip(sizes, files):
    head += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(f), at)
    at += len(f)
(ROOT / 'vst3/standalone/vibevolt.ico').write_bytes(head + b''.join(files))

hexa = lambda c: '#%02x%02x%02x' % c
grad = lambda name, pair: f'<linearGradient id="{name}" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="0" y2="100"><stop stop-color="{hexa(pair[0])}"/><stop offset="1" stop-color="{hexa(pair[1])}"/></linearGradient>'
body = ''.join(f'<path fill="{"url(#bolt)" if bolt else hexa(WHITE)}" d="M{" L".join(f"{x:.2f} {y:.2f}" for x, y in p)}Z"/>' for p, bolt in shapes(**NORMAL))
(ROOT / 'docs/images/vibevolt-logo.svg').write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100"><defs>{grad("tile", TILE)}{grad("bolt", BOLT)}</defs><rect width="100" height="100" rx="21" fill="url(#tile)"/>{body}</svg>\n', encoding='utf-8')

if len(sys.argv) > 1:  # 256 px, then the small sizes at 1:1 on dark and light, and enlarged
    W, H = 900, 300
    sheet = [(32, 32, 32, 255) if y < 90 or x < 290 else (238, 238, 238, 255) if y < 100 else (60, 60, 60, 255) for y in range(H) for x in range(W)]
    sheet = [(238, 238, 238, 255) if y < 90 and x >= 600 else p for p, (y, x) in zip(sheet, ((y, x) for y in range(H) for x in range(W)))]
    def put(n, ox, oy, z=1):
        for y in range(n * z):
            for x in range(n * z):
                p = art[n][(y // z) * n + x // z]; q = (oy + y) * W + ox + x; a = p[3] / 255
                sheet[q] = tuple(int(p[i] * a + sheet[q][i] * (1 - a)) for i in range(3)) + (255,)
    put(256, 20, 20); x = 300
    for n in (16, 20, 24, 32, 48): put(n, x, 20); put(n, x + 310, 20); x += n + 16
    put(16, 300, 115, 10); put(24, 480, 115, 7); put(32, 668, 115, 5)
    Path(sys.argv[1]).write_bytes(png(W, H, sheet))
