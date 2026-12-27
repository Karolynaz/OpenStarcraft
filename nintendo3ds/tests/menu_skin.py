"""Check the Blender menu metal at bottom-screen size: whole frames, and red
edges as thick as the ones of the Mac menus (one pixel at 320x240)."""
from pathlib import Path
from struct import unpack
from zlib import decompress


class Picture:
    """An 8-bit RGBA PNG as Blender writes it; needs no imaging library."""
    def __init__(self, path):
        data = path.read_bytes()
        at, packed = 8, b''
        while at < len(data):
            size, kind = unpack('>I4s', data[at:at + 8])
            body = data[at + 8:at + 8 + size]
            if kind == b'IHDR':
                self.width, self.height, depth, colour = unpack('>IIBB', body[:10])
                assert (depth, colour) == (8, 6), path
            elif kind == b'IDAT':
                packed += body
            at += size + 12
        raw, stride, before = decompress(packed), self.width * 4, bytearray(self.width * 4)
        self.rows = []
        for y in range(self.height):
            mode, *line = raw[y * (stride + 1):(y + 1) * (stride + 1)]
            for i in range(stride):
                a, b, c = line[i - 4] if i > 3 else 0, before[i], before[i - 4] if i > 3 else 0
                p = a + b - c
                line[i] = (line[i] + (0, a, b, (a + b) // 2, min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2])[mode]) & 255
            before = line
            self.rows.append(line)

    def getpixel(self, at):
        return tuple(self.rows[at[1]][at[0] * 4:at[0] * 4 + 4])

    def box(self):
        xs = [x for row in self.rows for x in range(self.width) if row[x * 4 + 3]]
        ys = [y for y, row in enumerate(self.rows) if any(row[3::4])]
        return min(xs), min(ys), max(xs) + 1, max(ys) + 1


art = Path(__file__).resolve().parents[1] / 'art' / 'menu'


def red(p):
    return p[3] > 128 and p[0] - max(p[1], p[2]) > 40


def runs(line):
    out, n = [], 0
    for p in list(line) + [(0, 0, 0, 0)]:
        if red(p):
            n += 1
        elif n:
            out.append(n)
            n = 0
    return out


bad = []
# The window of each layer: x0, y0, x1, y1 in screen pixels.
windows = {'board': (14, 24, 306, 186), 'pause': (56, 13, 264, 226), 'end': (56, 46, 264, 196), 'notice': (34, 52, 286, 190),
           'options': (14, 36, 306, 186), 'lobby': (14, 36, 306, 186), 'results': (14, 36, 306, 186), 'objectives': (32, 18, 368, 222),
           'loading': (82, 92, 238, 148)}
for name, (x0, y0, x1, y1) in windows.items():
    m = Picture(art / f'{name}.png')
    cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
    row = [m.getpixel((x, cy)) for x in range(max(0, x0 - 14), min(m.width, x1 + 14))]
    left, right = runs(row[:len(row) // 2]), runs(row[len(row) // 2:])
    if not (left == right == [1]): bad.append((name, 'sides', left, right))
    below = runs(m.getpixel((cx, y)) for y in range(cy, min(m.height, y1 + 14)))
    if not (below == [1]): bad.append((name, 'bottom', below))
    if name not in ('options', 'lobby', 'results'):  # Tabs interrupt the upper edge.
        above = runs(m.getpixel((cx, y)) for y in range(max(0, y0 - 14), cy))
        if not (above == [1]): bad.append((name, 'top', above))
for name, count in (('footer1', 1), ('footer2', 2), ('footer3', 3)):
    m = Picture(art / f'{name}.png')
    edges = runs(m.getpixel((x, 24)) for x in range(m.width))
    if not (edges == [1] * (2 * count)): bad.append((name, edges))
m = Picture(art / 'control.png')
if runs(m.getpixel((x, 12)) for x in range(m.width)) != [1, 1]: bad.append('control')
for name in ('rim-top', 'rim-bottom'):  # The metal reaches every side of the screen.
    m = Picture(art / f'{name}.png')
    x0, y0, x1, y1 = m.box()
    if not (x0 <= 1 and y0 <= 1 and x1 >= m.width - 1 and y1 >= m.height - 1): bad.append((name, x0, y0, x1, y1))
assert not bad, bad
print('Menu frames closed, red edges one pixel thick PASS')
