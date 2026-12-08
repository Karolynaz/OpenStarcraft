#!/usr/bin/env python3
"""Episode figurines for the macOS title menu, at full size.

The race figures of the original campaign screens are SMK videos on the
player's own discs. nintendo3ds/build/frontend-export copies them out of the
MPQs; this script decodes them with ffmpeg and packs every frame, zlib
compressed RGBA, into ui/figures.bin in the data folder:

    ../nintendo3ds/build/frontend-export "../data files" /tmp/frontend
    python3 tools/export_figures.py /tmp/frontend ../nintendo3ds/local-data/3ds/openbw/ui/figures.bin

Format: "OBFIG001", u32 count, count * {char name[32]; u32 w, h, frames, fps},
then for each entry and frame: u32 size, zlib(w*h*4 RGBA). Black is clear.
"""
import json
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

FPS = 12


def decode(ffmpeg, path):
    probe = subprocess.run([str(Path(ffmpeg).with_name("ffprobe")), "-v", "error", "-show_entries",
                            "stream=width,height", "-of", "json", str(path)], capture_output=True, text=True, check=True)
    s = json.loads(probe.stdout)["streams"][0]
    w, h = s["width"], s["height"]
    raw = subprocess.run([ffmpeg, "-v", "error", "-i", str(path), "-vf", f"fps={FPS}", "-f", "rawvideo",
                          "-pix_fmt", "rgba", "-"], capture_output=True, check=True).stdout
    frames = []
    for at in range(0, len(raw) - w * h * 4 + 1, w * h * 4):
        px = bytearray(raw[at:at + w * h * 4])
        for i in range(0, len(px), 4):
            px[i + 3] = 255 if (px[i] or px[i + 1] or px[i + 2]) else 0
        frames.append(zlib.compress(bytes(px), 9))
    return w, h, frames


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    ffmpeg = shutil.which("ffmpeg") or "/opt/homebrew/bin/ffmpeg"
    entries = []
    for version, folder, prefix in [(0, "campaign", ""), (1, "Expcampaign", "X")]:
        for race in ["Terr", "Prot", "Zerg"]:
            for state in ["", "On"]:
                w, h, frames = decode(ffmpeg, src / f"glue_{folder}_{prefix}{race}{state}.smk")
                entries.append((f"v{version}_{race}{state}", w, h, frames))
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as f:
        f.write(b"OBFIG001" + struct.pack("<I", len(entries)))
        for name, w, h, frames in entries:
            f.write(name.encode().ljust(32, b"\0") + struct.pack("<4I", w, h, len(frames), FPS))
        for _, _, _, frames in entries:
            for fr in frames:
                f.write(struct.pack("<I", len(fr)) + fr)
    print(f"{out}: {len(entries)} figures, {out.stat().st_size // 1024} KiB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
