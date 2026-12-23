#!/usr/bin/env python3
"""Generate crisp StarCraft sci-fi UI button SVGs -> PNGs -> 3DS RGBA4 atlas."""

import os
import re
import struct
import subprocess
import tempfile
import xml.etree.ElementTree as ET
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_DIR = "/Users/karolynaz/Library/Mobile Documents/com~apple~CloudDocs/vibe coding/scifi-buttons"
SVG_DIR = os.path.join(ROOT, "ui-assets", "svg")
PNG_DIR = os.path.join(ROOT, "ui-assets", "png")
OUT_HDR = os.path.join(ROOT, "include", "ui_sprites_data.h")
PREVIEW_OUT = (
    "/Users/karolynaz/.gemini/antigravity/brain/"
    "ee8a2693-7805-4a58-a701-487a68d69322/scratch/svg_preview/title_3ds_preview.png"
)
CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"


def read_file(path):
    with open(path, "r", encoding="utf-8") as f:
        return f.read()


def write_file(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


def extract_defs(svg_text):
    m = re.search(r"<defs>(.*?)</defs>", svg_text, re.DOTALL)
    assert m, "Missing <defs>"
    return m.group(1)


def extract_group_by_id(svg_text, gid):
    start_m = re.search(rf'<g\s+id="{re.escape(gid)}"[^>]*>', svg_text)
    assert start_m, f"Missing <g id=\"{gid}\">"
    pos = start_m.start()
    depth = 0
    for tag_m in re.finditer(r"<g\b|</g>", svg_text[pos:]):
        if tag_m.group(0) == "<g":
            depth += 1
        else:
            depth -= 1
            if depth == 0:
                return svg_text[pos : pos + tag_m.end()]
    raise ValueError(f"Unclosed <g id=\"{gid}\">")


def tweak_styles(svg_text):
    svg_text = svg_text.replace(' filter="url(#claw-shadow)"', "")
    svg_text = svg_text.replace(' filter="url(#metal-grit)"', "")
    return svg_text


def build_svgs():
    os.makedirs(SVG_DIR, exist_ok=True)
    ls_raw = tweak_styles(read_file(os.path.join(SRC_DIR, "load-saved-button.svg")))
    pc_raw = tweak_styles(read_file(os.path.join(SRC_DIR, "play-custom-button.svg")))
    defs = extract_defs(ls_raw)

    # Extract clean articulated claw groups via balanced-tag parser.
    ls_arm = extract_group_by_id(ls_raw, "ls-claw-arm")
    ls_jaws = extract_group_by_id(ls_raw, "ls-claw-jaws")
    ls_knuckle = extract_group_by_id(ls_raw, "ls-knuckle")

    pc_arm = extract_group_by_id(pc_raw, "pc-claw-arm")
    pc_jaws = extract_group_by_id(pc_raw, "pc-claw-jaws")
    pc_knuckle = extract_group_by_id(pc_raw, "pc-knuckle")

    # Universal 2px crimson stroke at 36px/162-SVG scale (scale=0.228..0.238 -> ~8.5 units = 2.0px).
    # Enlarge inner face height slightly (y=55..142.5 on ls -> 14px crisp black interior at 38px PNG).
    ls_body_expanded = """<g id="ls-button-body">
      <path d="M 255.0,55.0 L 280.0,41.0 L 330.0,41.0 L 347.5,55.0 L 812.5,55.0 Q 825.0,55.0 825.0,67.5 L 825.0,130.0 Q 825.0,142.5 812.5,142.5 L 347.5,142.5 L 335.0,149.0 L 260.0,149.0 L 250.0,138.0 Z" fill="#222123" stroke="#0b0b0d" stroke-width="2.0"/>
      <path d="M 345.0,55.0 L 812.5,55.0 Q 825.0,55.0 825.0,67.5 L 817.0,67.5 Q 817.0,63.0 811.25,63.0 L 342.5,63.0 Z" fill="url(#ls-top-rail)"/>
      <path d="M 342.5,134.5 L 811.25,134.5 Q 817.0,134.5 817.0,128.5 L 825.0,128.5 Q 825.0,142.5 812.5,142.5 L 345.0,142.5 Z" fill="url(#ls-bot-rail)"/>
      <path d="M 817.0,66.0 L 825.0,66.0 L 825.0,131.0 L 817.0,131.0 Z" fill="#3b383a"/>
      <path d="M 262.5,62.0 L 283.75,48.0 L 327.5,48.0 L 343.75,63.0 L 811.25,63.0 Q 818.0,63.0 818.0,70.0 L 818.0,127.5 Q 818.0,134.5 811.25,134.5 L 345.0,134.5 L 335.0,141.5 L 265.0,141.5 Z" fill="#030304"/>
      <path d="M 265.5,64.5 L 285.0,51.0 L 326.25,51.0 L 342.5,66.0 L 810.0,66.0 Q 814.5,66.0 814.5,71.0 L 814.5,126.5 Q 814.5,131.5 810.0,131.5 L 343.75,131.5 L 333.75,138.0 L 267.5,138.0 Z" fill="none" stroke="#5c090e" stroke-width="8.4" stroke-linejoin="miter"/>
      <path d="M 265.5,64.5 L 285.0,51.0 L 326.25,51.0 L 342.5,66.0 L 810.0,66.0 Q 814.5,66.0 814.5,71.0 L 814.5,126.5 Q 814.5,131.5 810.0,131.5 L 343.75,131.5 L 333.75,138.0 L 267.5,138.0 Z" fill="none" stroke="#c81c22" stroke-width="5.6" stroke-linejoin="miter"/>
    </g>"""

    pc_body_expanded = """<g id="pc-button-body">
      <path d="M 230.0,155.0 L 690.0,155.0 L 702.5,149.0 L 805.0,149.0 L 825.0,166.0 L 825.0,231.0 L 807.5,245.0 L 747.5,245.0 L 737.5,242.5 L 230.0,242.5 Q 217.5,242.5 217.5,230.0 L 217.5,167.5 Q 217.5,155.0 230.0,155.0 Z" fill="#222123" stroke="#0b0b0d" stroke-width="2.0"/>
      <path d="M 230.0,155.0 L 690.0,155.0 L 690.0,163.0 L 231.25,163.0 Q 225.5,163.0 225.5,169.0 L 217.5,169.0 Q 217.5,155.0 230.0,155.0 Z" fill="url(#pc-top-rail)"/>
      <path d="M 217.5,228.5 L 225.5,228.5 Q 225.5,234.5 231.25,234.5 L 737.5,234.5 L 737.5,242.5 L 230.0,242.5 Q 217.5,242.5 217.5,228.5 Z" fill="url(#pc-bot-rail)"/>
      <path d="M 217.5,167.0 L 225.5,167.0 L 225.5,230.0 L 217.5,230.0 Z" fill="#3c3a3d"/>
      <path d="M 231.25,163.0 L 690.0,163.0 L 702.5,155.5 L 801.25,155.5 L 817.5,170.0 L 817.5,227.5 L 805.0,238.5 L 747.5,238.5 L 737.5,234.5 L 231.25,234.5 Q 225.0,234.5 225.0,227.5 L 225.0,170.0 Q 225.0,163.0 231.25,163.0 Z" fill="#030304"/>
      <path d="M 232.5,166.0 L 690.0,166.0 L 702.5,158.5 L 798.75,158.5 L 813.75,172.0 L 813.75,225.5 L 803.75,235.5 L 747.5,235.5 L 737.5,231.5 L 232.5,231.5 Q 228.0,231.5 228.0,226.5 L 228.0,171.0 Q 228.0,166.0 232.5,166.0 Z" fill="none" stroke="#5c090e" stroke-width="8.4" stroke-linejoin="miter"/>
      <path d="M 232.5,166.0 L 690.0,166.0 L 702.5,158.5 L 798.75,158.5 L 813.75,172.0 L 813.75,225.5 L 803.75,235.5 L 747.5,235.5 L 737.5,231.5 L 232.5,231.5 Q 228.0,231.5 228.0,226.5 L 228.0,171.0 Q 228.0,166.0 232.5,166.0 Z" fill="none" stroke="#c81c22" stroke-width="5.6" stroke-linejoin="miter"/>
    </g>"""

    # 1. btn_left.svg (154x38, body vertical center at 98.75 -> 17.3px from top)
    btn_left_svg = f"""<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="36 24 792 164" width="154" height="38" preserveAspectRatio="none">
  <defs>{defs}</defs>
  <g id="btn-left">
    {ls_arm}
    {ls_body_expanded}
    {ls_jaws}
    {ls_knuckle}
  </g>
</svg>
"""
    write_file(os.path.join(SVG_DIR, "btn_left.svg"), btn_left_svg)

    # 2. btn_right.svg (154x38, body vertical center at 198.75 -> 17.3px from top, matching btn_left!)
    btn_right_svg = f"""<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="214 124 738 164" width="154" height="38" preserveAspectRatio="none">
  <defs>{defs}</defs>
  <g id="btn-right">
    {pc_arm}
    {pc_body_expanded}
    {pc_jaws}
    {pc_knuckle}
  </g>
</svg>
"""
    write_file(os.path.join(SVG_DIR, "btn_right.svg"), btn_right_svg)

    # 3. btn_center.svg (204x38, double-clawed symmetric Options button reusing left+mirrored right claws)
    right_arm = ls_arm.replace('id="ls-claw-arm"', 'id="ls-claw-arm-r"')
    right_jaws = ls_jaws.replace('id="ls-claw-jaws"', 'id="ls-claw-jaws-r"')
    right_knuckle = (
        ls_knuckle.replace('id="ls-knuckle"', 'id="ls-knuckle-r"')
        .replace('id="ls-knuckle-clip"', 'id="ls-knuckle-clip-r"')
        .replace('url(#ls-knuckle-clip)', 'url(#ls-knuckle-clip-r)')
    )
    btn_center_svg = f"""<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="36 24 1052 164" width="204" height="38" preserveAspectRatio="none">
  <defs>{defs}</defs>
  <g id="btn-center">
    {ls_arm}
    <g transform="translate(1124, 0) scale(-1, 1)">
      {right_arm}
    </g>
    <g id="center-body">
      <path d="M 255.0,55.0 L 280.0,41.0 L 330.0,41.0 L 347.5,55.0 L 776.5,55.0 L 794.0,41.0 L 844.0,41.0 L 869.0,55.0 L 864.0,149.0 L 789.0,149.0 L 776.5,142.5 L 347.5,142.5 L 335.0,149.0 L 260.0,149.0 Z" fill="#222123" stroke="#0b0b0d" stroke-width="2.0"/>
      <rect x="335" y="55" width="454" height="8" fill="url(#ls-top-rail)"/>
      <rect x="335" y="134.5" width="454" height="8" fill="url(#ls-bot-rail)"/>
      <path d="M 262.5,62.0 L 283.75,48.0 L 327.5,48.0 L 343.75,63.0 L 780.25,63.0 L 796.5,48.0 L 840.25,48.0 L 861.5,62.0 L 859.0,141.5 L 789.0,141.5 L 779.0,134.5 L 345.0,134.5 L 335.0,141.5 L 265.0,141.5 Z" fill="#030304"/>
      <path d="M 265.5,64.5 L 285.0,51.0 L 326.25,51.0 L 342.5,66.0 L 781.5,66.0 L 797.75,51.0 L 839.0,51.0 L 858.5,64.5 L 856.5,138.0 L 790.25,138.0 L 780.25,131.5 L 343.75,131.5 L 333.75,138.0 L 267.5,138.0 Z" fill="none" stroke="#5c090e" stroke-width="8.4" stroke-linejoin="miter"/>
      <path d="M 265.5,64.5 L 285.0,51.0 L 326.25,51.0 L 342.5,66.0 L 781.5,66.0 L 797.75,51.0 L 839.0,51.0 L 858.5,64.5 L 856.5,138.0 L 790.25,138.0 L 780.25,131.5 L 343.75,131.5 L 333.75,138.0 L 267.5,138.0 Z" fill="none" stroke="#c81c22" stroke-width="5.6" stroke-linejoin="miter"/>
    </g>
    {ls_jaws}
    {ls_knuckle}
    <g transform="translate(1124, 0) scale(-1, 1)">
      {right_jaws}
      {right_knuckle}
    </g>
  </g>
</svg>
"""
    write_file(os.path.join(SVG_DIR, "btn_center.svg"), btn_center_svg)

    # 4. btn_plain.svg (140x24 universal 9-sliceable StarCraft dialog/pause button, matching 2px rim)
    plain_svg = f"""<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 140 24" width="140" height="24">
  <defs>{defs}
    <linearGradient id="plain-rail-h" x1="0%" y1="0%" x2="100%" y2="0%">
      <stop offset="0%" stop-color="#2c2a2d"/>
      <stop offset="22%" stop-color="#3a383c"/>
      <stop offset="48%" stop-color="#7c7575"/>
      <stop offset="56%" stop-color="#aba29f"/>
      <stop offset="66%" stop-color="#4e4a4c"/>
      <stop offset="100%" stop-color="#282629"/>
    </linearGradient>
    <linearGradient id="plain-rail-v" x1="0%" y1="0%" x2="0%" y2="100%">
      <stop offset="0%" stop-color="#4c4a4e"/>
      <stop offset="50%" stop-color="#2e2c2f"/>
      <stop offset="100%" stop-color="#403e42"/>
    </linearGradient>
  </defs>
  <rect x="0.5" y="0.5" width="139" height="23" rx="2" fill="#18181b" stroke="#08090b" stroke-width="1"/>
  <rect x="1" y="1" width="138" height="2" rx="0.8" fill="url(#plain-rail-h)"/>
  <rect x="1" y="21" width="138" height="2" rx="0.8" fill="url(#plain-rail-h)"/>
  <rect x="1" y="2" width="2" height="20" fill="url(#plain-rail-v)"/>
  <rect x="137" y="2" width="2" height="20" fill="url(#plain-rail-v)"/>
  <rect x="3" y="3" width="134" height="18" rx="0.8" fill="#030304"/>
  <rect x="3.5" y="3.5" width="133" height="17" rx="0.8" fill="none" stroke="#5c090e" stroke-width="2.0"/>
  <rect x="4.0" y="4.0" width="132" height="16" rx="0.6" fill="none" stroke="#c81c22" stroke-width="1.2"/>
</svg>
"""
    write_file(os.path.join(SVG_DIR, "btn_plain.svg"), plain_svg)

    for p in ("btn_left.svg", "btn_right.svg", "btn_center.svg", "btn_plain.svg"):
        ET.parse(os.path.join(SVG_DIR, p))


def decode_png(path):
    with open(path, "rb") as f:
        data = f.read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos = 8
    idat = bytearray()
    w = h = ctype = 0
    while pos < len(data):
        length = struct.unpack(">I", data[pos : pos + 4])[0]
        tag = data[pos + 4 : pos + 8]
        chunk = data[pos + 8 : pos + 8 + length]
        pos += 12 + length
        if tag == b"IHDR":
            w, h, bdepth, ctype, comp, flt, inter = struct.unpack(">IIBBBBB", chunk)
            assert bdepth == 8 and ctype in (2, 6) and inter == 0
        elif tag == b"IDAT":
            idat.extend(chunk)
        elif tag == b"IEND":
            break
    raw = zlib.decompress(bytes(idat))
    bpp = 4 if ctype == 6 else 3
    stride = w * bpp
    out = bytearray(w * h * 4)
    prev = bytearray(stride)

    def paeth(a, b, c):
        p = a + b - c
        pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
        return a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)

    idx = 0
    for y in range(h):
        ftype = raw[idx]
        idx += 1
        row = bytearray(raw[idx : idx + stride])
        idx += stride
        for i in range(stride):
            a = row[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if ftype == 1:
                row[i] = (row[i] + a) & 0xFF
            elif ftype == 2:
                row[i] = (row[i] + b) & 0xFF
            elif ftype == 3:
                row[i] = (row[i] + ((a + b) >> 1)) & 0xFF
            elif ftype == 4:
                row[i] = (row[i] + paeth(a, b, c)) & 0xFF
        prev = row
        for x in range(w):
            so = x * bpp
            do = (y * w + x) * 4
            out[do] = row[so]
            out[do + 1] = row[so + 1]
            out[do + 2] = row[so + 2]
            out[do + 3] = row[so + 3] if bpp == 4 else 255
    return w, h, out


def write_png(path, w, h, buf):
    def chunk(tag, data):
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    rows = [bytes(buf[y * w * 4 : (y + 1) * w * 4]) for y in range(h)]
    raw = b"".join(b"\0" + r for r in rows)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(
            b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b"")
        )


def rasterize_svgs():
    os.makedirs(PNG_DIR, exist_ok=True)
    specs = [
        ("btn_left", 154, 38),
        ("btn_right", 154, 38),
        ("btn_center", 204, 38),
        ("btn_plain", 140, 24),
    ]
    results = {}
    with tempfile.TemporaryDirectory() as tmp:
        for name, w, h in specs:
            html_path = os.path.join(tmp, f"{name}.html")
            shot_path = os.path.join(tmp, f"{name}_full.png")
            svg_abs = os.path.join(SVG_DIR, f"{name}.svg")
            write_file(
                html_path,
                f"""<!DOCTYPE html><html><body style="margin:0;padding:0;background:transparent;overflow:hidden;">
<img src="file://{svg_abs}" width="{w}" height="{h}" style="display:block;width:{w}px;height:{h}px;"/>
</body></html>""",
            )
            subprocess.run(
                [
                    CHROME,
                    "--headless=new",
                    "--disable-gpu",
                    "--force-device-scale-factor=1",
                    f"--window-size={max(400, w + 40)},{max(300, h + 40)}",
                    "--default-background-color=00000000",
                    f"--screenshot={shot_path}",
                    f"file://{html_path}",
                ],
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            sw, sh, buf = decode_png(shot_path)
            assert sw >= w and sh >= h
            cropped = bytearray(w * h * 4)
            for y in range(h):
                cropped[y * w * 4 : (y + 1) * w * 4] = buf[y * sw * 4 : y * sw * 4 + w * 4]
            png_path = os.path.join(PNG_DIR, f"{name}.png")
            write_png(png_path, w, h, cropped)
            results[name] = (w, h, cropped)
            print(f"Rasterized {name}.png ({w}x{h})")
    return results


def measure_interior_box(name, w, h, buf):
    rxs, rys = [], []
    for y in range(2, h - 2):
        for x in range(2, w - 2):
            o = (y * w + x) * 4
            r, g, b, a = buf[o], buf[o + 1], buf[o + 2], buf[o + 3]
            if a > 200 and r > 120 and g < 60 and b < 60:
                rxs.append(x)
                rys.append(y)
    assert rxs and rys, f"No crimson border detected in {name}"
    ym = (min(rys) + max(rys)) // 2
    inside_xs = [
        x
        for x in range(min(rxs), max(rxs) + 1)
        if buf[(ym * w + x) * 4 + 3] > 200
        and buf[(ym * w + x) * 4] < 24
        and buf[(ym * w + x) * 4 + 1] < 24
    ]
    xc = (min(inside_xs) + max(inside_xs)) // 2
    top_y = max([y for y in range(ym) if buf[(y * w + xc) * 4] > 120 and buf[(y * w + xc) * 4 + 1] < 60] or [min(rys)])
    bot_y = min([y for y in range(ym + 1, h) if buf[(y * w + xc) * 4] > 120 and buf[(y * w + xc) * 4 + 1] < 60] or [max(rys)])
    box = (min(inside_xs), top_y + 1, max(inside_xs) - min(inside_xs) + 1, bot_y - top_y - 1)
    print(f"  {name:10s} crimson_outer=({min(rxs)}..{max(rxs)},{min(rys)}..{max(rys)}) text_box={box}")
    return box


def pack_atlas_and_header(pngs):
    W, H = 512, 128
    placements = [
        ("btn_left", 0, 0),
        ("btn_right", 158, 0),
        ("btn_plain", 316, 0),
        ("btn_center", 0, 42),
    ]
    rgba = bytearray(W * H * 4)
    boxes = {}
    for name, px, py in placements:
        w, h, buf = pngs[name]
        boxes[name] = measure_interior_box(name, w, h, buf)
        for y in range(h):
            for x in range(w):
                so = (y * w + x) * 4
                do = ((py + y) * W + (px + x)) * 4
                rgba[do : do + 4] = buf[so : so + 4]

    u16_atlas = [0] * (W * H)
    tiles_x = W // 8
    for ty in range(H // 8):
        for tx in range(tiles_x):
            base = (ty * tiles_x + tx) * 64
            for ly in range(8):
                sy = ty * 8 + ly
                for lx in range(8):
                    sx = tx * 8 + lx
                    o = (sy * W + sx) * 4
                    r, g, b, a = rgba[o], rgba[o + 1], rgba[o + 2], rgba[o + 3]
                    r4 = min(15, (r + 8) >> 4)
                    g4 = min(15, (g + 8) >> 4)
                    b4 = min(15, (b + 8) >> 4)
                    a4 = min(15, (a + 8) >> 4)
                    m = (lx & 1) | ((ly & 1) << 1) | ((lx & 2) << 1) | ((ly & 2) << 2) | ((lx & 4) << 2) | ((ly & 4) << 3)
                    u16_atlas[base + m] = (r4 << 12) | (g4 << 8) | (b4 << 4) | a4

    rle = []
    i = 0
    n = len(u16_atlas)
    while i < n:
        v = u16_atlas[i]
        cnt = 1
        while i + cnt < n and u16_atlas[i + cnt] == v and cnt < 65535:
            cnt += 1
        rle.append(cnt)
        rle.append(v)
        i += cnt

    lines = [
        "#pragma once",
        "#include <cstdint>",
        "namespace port3ds {",
        "struct UiSpriteDef { unsigned x, y, w, h; int tx, ty, tw, th; };",
        f"constexpr unsigned ui_sprite_atlas_w = {W}, ui_sprite_atlas_h = {H};",
        "enum UiSpriteId : unsigned { ui_btn_left = 0, ui_btn_right = 1, ui_btn_plain = 2, ui_btn_center = 3, ui_sprite_count = 4 };",
        "constexpr UiSpriteDef ui_sprite_defs[ui_sprite_count] = {",
    ]
    for name, px, py in placements:
        w, h, _ = pngs[name]
        bx, by, bw, bh = boxes[name]
        lines.append(f"    {{{px}u, {py}u, {w}u, {h}u, {bx}, {by}, {bw}, {bh}}},")
    lines.append("};")
    lines.append(f"constexpr unsigned ui_sprite_rle_words = {len(rle)}u;")
    lines.append("static const std::uint16_t ui_sprite_rle[] = {")
    for k in range(0, len(rle), 16):
        chunk_str = ", ".join(f"0x{x:04x}" for x in rle[k : k + 16])
        lines.append(f"    {chunk_str},")
    lines.append("};")
    lines.append("}")
    write_file(OUT_HDR, "\n".join(lines) + "\n")
    print(f"Wrote {OUT_HDR}: {len(rle)} u16 RLE words ({len(rle)*2} bytes) for {W}x{H} RGBA4 atlas")


def write_preview(pngs):
    with open(os.path.join(ROOT, "local-data/3ds/openbw/ui/menu.bin"), "rb") as f:
        magic, w, h, pages, n = struct.unpack("<8s4I", f.read(24))
        entries = {}
        for _ in range(n):
            name, pg, x, y, ew, eh = struct.unpack("<40s5I", f.read(60))
            entries[name.split(b"\0", 1)[0].decode()] = (pg, x, y, ew, eh)
        page_bufs = []
        for pg in range(pages):
            vals = struct.unpack("<" + str(w * h) + "H", f.read(w * h * 2))
            buf = bytearray(w * h * 4)
            tiles_x = w // 8
            for ty in range(h // 8):
                for tx in range(tiles_x):
                    base = (ty * tiles_x + tx) * 64
                    for ly in range(8):
                        row_off = (ty * 8 + ly) * w * 4
                        for lx in range(8):
                            m = (lx & 1) | ((ly & 1) << 1) | ((lx & 2) << 1) | ((ly & 2) << 2) | ((lx & 4) << 2) | ((ly & 4) << 3)
                            v = vals[base + m]
                            o = row_off + (tx * 8 + lx) * 4
                            buf[o] = ((v >> 11) & 31) * 255 // 31
                            buf[o + 1] = ((v >> 6) & 31) * 255 // 31
                            buf[o + 2] = ((v >> 1) & 31) * 255 // 31
                            buf[o + 3] = 255 if (v & 1) else 0
            page_bufs.append(buf)

    W, H = 320, 240
    canvas = bytearray(W * H * 4)
    for i in range(0, len(canvas), 4):
        canvas[i + 3] = 255

    def alpha_blit(src_buf, sw, sx, sy, w_copy, h_copy, dx, dy):
        for r in range(h_copy):
            ty = dy + r
            if ty < 0 or ty >= H:
                continue
            for c in range(w_copy):
                tx = dx + c
                if tx < 0 or tx >= W:
                    continue
                so = ((sy + r) * sw + (sx + c)) * 4
                sa = src_buf[so + 3]
                if sa == 0:
                    continue
                do = (ty * W + tx) * 4
                inv = 255 - sa
                canvas[do] = (src_buf[so] * sa + canvas[do] * inv) // 255
                canvas[do + 1] = (src_buf[so + 1] * sa + canvas[do + 1] * inv) // 255
                canvas[do + 2] = (src_buf[so + 2] * sa + canvas[do + 2] * inv) // 255
                canvas[do + 3] = 255

    pgL, xL, yL, wL, hL = entries["campaign_left"]
    pgR, xR, yR, wR, hR = entries["campaign_right"]
    alpha_blit(page_bufs[pgL], w, xL, yL, wL, hL, 0, 0)
    alpha_blit(page_bufs[pgR], w, xR, yR, wR, hR, 160, 0)

    for key, dx, dy in [("btn_left", 2, 162), ("btn_right", 164, 162), ("btn_center", 58, 198)]:
        bw, bh, bbuf = pngs[key]
        alpha_blit(bbuf, bw, 0, 0, bw, bh, dx, dy)

    pw, ph, pbuf = pngs["btn_plain"]
    alpha_blit(pbuf, pw, 0, 0, pw, ph, 90, 40)

    c2 = bytearray(W * 2 * H * 2 * 4)
    for y in range(H):
        for x in range(W):
            px = canvas[(y * W + x) * 4 : (y * W + x) * 4 + 4]
            for dy in (0, 1):
                for dx in (0, 1):
                    do = ((y * 2 + dy) * W * 2 + (x * 2 + dx)) * 4
                    c2[do : do + 4] = px
    write_png(PREVIEW_OUT, W * 2, H * 2, c2)
    print("Preview written:", PREVIEW_OUT)


if __name__ == "__main__":
    build_svgs()
    pngs = rasterize_svgs()
    pack_atlas_and_header(pngs)
    write_preview(pngs)
