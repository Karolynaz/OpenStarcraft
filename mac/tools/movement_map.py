#!/usr/bin/env python3
"""Generate art/Movement-Test.chk: one walled yard for every movement check.

    python3 tools/movement_map.py

The sections other than terrain and units come from art/HD-Effects.chk. Yards
are 40x22 tiles, separated by water. tests/movement.cpp drives the same units
the player finds in game, so keep the positions here and there in step.
"""
import os
import struct

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 128, 96
GROUND = 32, 64, 96  # low dirt, high dirt, water


def sections(data):
    at = 0
    while at + 8 <= len(data):
        n, = struct.unpack_from("<I", data, at + 4)
        yield data[at:at + 4], data[at + 8:at + 8 + n]
        at += 8 + n


def build():
    kind = [[2] * W for _ in range(H)]

    def fill(x, y, w, h, k):
        for j in range(y, y + h):
            for i in range(x, x + w):
                kind[j][i] = k

    units = []

    def put(t, x, y, owner=0, resources=0):
        units.append((t, int(x), int(y), owner, resources))

    def block(t, x, y, n, columns, step, owner=0):
        for i in range(n):
            put(t, x + i % columns * step, y + i // columns * step, owner)

    yard = lambda c, r: (1 + c * 42, 1 + r * 24)
    for r in range(4):
        for c in range(3):
            fill(*yard(c, r), 40, 22, 0)
    P = 32
    # 0,0 Two groups swap sides between two rows of buildings.
    x, y = yard(0, 0)
    block(0, (x + 3) * P, (y + 7) * P, 24, 4, 24)
    block(0, (x + 33) * P, (y + 7) * P, 24, 4, 24)
    for i in range(4):
        for j in (4, 6, 13, 15):
            put(109, (x + 15 + i * 3) * P + 48, (y + j) * P + 32)
    # 1,0 Mixed march round two corners and over a bridge.
    x, y = yard(1, 0)
    fill(x + 12, y, 2, 15, 2)
    fill(x + 24, y + 7, 2, 15, 2)
    fill(x + 31, y, 2, 9, 2)
    fill(x + 31, y + 12, 2, 10, 2)
    block(0, (x + 2) * P, (y + 3) * P, 16, 8, 24)
    block(34, (x + 2) * P, (y + 6) * P, 4, 8, 24)
    block(3, (x + 2) * P, (y + 8) * P, 4, 4, 40)
    block(5, (x + 2) * P, (y + 10) * P, 4, 4, 40)
    # 2,0 Defended plateau with a four tile ramp.
    x, y = yard(2, 0)
    fill(x + 22, y, 18, 22, 1)
    fill(x + 20, y, 2, 9, 2)
    fill(x + 20, y + 13, 2, 9, 2)
    block(0, (x + 7) * P, (y + 8) * P, 16, 4, 24)
    block(32, (x + 11) * P, (y + 9) * P, 8, 2, 28)
    block(0, (x + 1) * P, (y + 8) * P, 12, 3, 24)
    block(0, (x + 28) * P, (y + 9) * P, 6, 1, 28, 1)
    put(5, (x + 31) * P, (y + 11) * P, 1)
    # 0,1 and 1,1 Surround one enemy in the open and against a wall.
    x, y = yard(0, 1)
    block(37, (x + 4) * P, (y + 6) * P, 24, 4, 24)
    put(39, (x + 24) * P, (y + 10) * P, 1)
    x, y = yard(1, 1)
    fill(x + 26, y + 4, 2, 14, 2)
    block(65, (x + 4) * P, (y + 6) * P, 14, 3, 32)
    put(39, (x + 25) * P - 24, (y + 10) * P, 1)
    # 2,1 Firing line against enemies of different strength.
    x, y = yard(2, 1)
    block(38, (x + 3) * P, (y + 5) * P, 28, 4, 32)
    for i, t in enumerate((65, 0, 65, 0, 5, 0, 65, 0, 65)):
        put(t, (x + 25) * P, (y + 6) * P + i * 40, 1)
    # 0,2 Fleet.   1,2 Loaded transports beside obstacles.
    x, y = yard(0, 2)
    block(72, (x + 4) * P, (y + 5) * P, 6, 2, 80)
    block(8, (x + 10) * P, (y + 5) * P, 12, 3, 48)
    x, y = yard(1, 2)
    block(11, (x + 4) * P, (y + 4) * P, 4, 1, 128)
    block(0, (x + 7) * P, (y + 4) * P, 32, 4, 24)
    fill(x + 26, y + 6, 3, 3, 2)
    fill(x + 26, y + 13, 3, 3, 2)
    put(109, (x + 32) * P + 48, (y + 10) * P + 32)
    # 2,2 A builder crosses a standing army.
    x, y = yard(2, 2)
    fill(x + 12, y, 16, 7, 2)
    fill(x + 12, y + 15, 16, 7, 2)
    put(7, (x + 4) * P, (y + 11) * P)
    block(0, (x + 15) * P, (y + 7) * P + 14, 70, 7, 24)
    # Row 3: SCV, Probe and Drone bases. The first crystal soon runs out.
    for c, (depot, worker) in enumerate(((106, 7), (154, 64), (131, 41))):
        x, y = yard(c, 3)
        put(depot, (x + 20) * P, (y + 10) * P + 16)
        for i in range(8):
            put(176 + i % 3, (x + 12 + i % 2) * P, (y + 5 + i) * P + 16 + 32 * (i > 3), 11, 80 if i == 3 else 1500)
        block(worker, (x + 16) * P, (y + 4) * P, 18, 3, 24)
    put(214, 64 * P, 48 * P)
    put(214, 126 * P, 2 * P, 1)

    out = []
    for name, body in sections(open(os.path.join(HERE, "art/HD-Effects.chk"), "rb").read()):
        if name == b"DIM ":
            body = struct.pack("<2H", W, H)
        elif name == b"OWNR":
            body = bytes([6, 5] + [0] * 9 + [7])
        elif name == b"FORC":
            body = bytes([0, 1, 1, 1, 1, 1, 1, 1]) + body[8:]
        elif name == b"STR ":
            text = b"\0Movement Test\0Compare Classic, Improved and Modern movement.\0"
            body = struct.pack("<3H", 2, 7, 7 + 14) + text
        elif name == b"MTXM":
            # Tile pairs: the right half is 16 further on.
            tiles = [GROUND[kind[j][i]] + i % 2 * 16 + (i // 2 * 7 + j * 5 + i * j // 3) % 3
                     for j in range(H) for i in range(W)]
            body = struct.pack("<%dH" % len(tiles), *tiles)
        elif name == b"MASK":
            body = bytes(W * H)
        elif name == b"UNIT":
            body = b"".join(struct.pack("<I6H4BIHHII", i + 1, x, y, t, 0, 0, 0x3f, o, 100, 100, 100, r, 0, 0, 0, 0)
                            for i, (t, x, y, o, r) in enumerate(units))
        out.append(name + struct.pack("<I", len(body)) + body)
    return b"".join(out)


if __name__ == "__main__":
    with open(os.path.join(HERE, "art/Movement-Test.chk"), "wb") as f:
        f.write(build())
