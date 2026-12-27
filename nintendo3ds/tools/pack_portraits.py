#!/usr/bin/env python3
"""Pack every frame of the unit portraits for the 3DS.

    tools/pack_portraits.py ../mac/build/menu-art local-data/3ds/openbw/portraits

The Mac clips hold the four idle and three talking videos of each portrait.
One file per portrait, N-full.bin, read from the SD card one frame at a time:
    8s  OB3PF001
    II  idle frames, talking frames (10 a second)
    256H  RGBA5551 palette
    60x56 palette indices for every frame, idle first
"""
import struct, sys, zlib
from multiprocessing import Pool
from pathlib import Path
from PIL import Image

W, H = 60, 56

def clips(path):
    data = path.read_bytes()
    assert data[:8] == b'OBFIG001', path
    count, = struct.unpack_from('<I', data, 8)
    at = 12 + count * 48
    for i in range(count):
        name, w, h, frames, rate = struct.unpack_from('<32sIIII', data, 12 + i * 48)
        assert rate == 10, (path, name, rate)
        out = []
        for _ in range(frames):
            size, = struct.unpack_from('<I', data, at)
            at += 4
            image = Image.frombytes('RGBA', (w, h), zlib.decompress(data[at:at + size])).convert('RGB')
            at += size
            out.append(image if (w, h) == (W, H) else image.resize((W, H), Image.BOX))
        yield name.split(b'\0')[0].decode().split('_')[1], out

def pack(job):
    source, target = job
    number = source.stem.split('-')[1]
    frames = {'idle': [], 'talk': []}
    for name, images in clips(source):
        frames[name[:4]] += images
    everything = frames['idle'] + frames['talk']
    sheet = Image.new('RGB', (W, H * len(everything)))
    for i, image in enumerate(everything):
        sheet.paste(image, (0, i * H))
    sheet = sheet.quantize(256, Image.MEDIANCUT, dither=Image.NONE)
    palette = (sheet.getpalette() + [0] * 768)[:768]
    colors = [(palette[i] >> 3) << 11 | (palette[i + 1] >> 3) << 6 | (palette[i + 2] >> 3) << 1 | 1 for i in range(0, 768, 3)]
    out = struct.pack('<8sII256H', b'OB3PF001', len(frames['idle']), len(frames['talk']), *colors) + sheet.tobytes()
    (target / (number + '-full.bin')).write_bytes(out)
    return len(everything), len(out)

if __name__ == '__main__':
    source, target = map(Path, sys.argv[1:])
    with Pool(4) as pool:
        done = pool.map(pack, [(path, target) for path in sorted(source.glob('face-*.fig'))])
    print(f'{len(done)} portraits, {sum(n for n, _ in done)} frames, {sum(b for _, b in done)} bytes')
