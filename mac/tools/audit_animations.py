"""Read-only script and image coverage check. Run from any directory with Python 3."""
import collections
import io
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
DATA = os.environ.get("OPENBW_DATA", ROOT / "nintendo3ds/local-data/3ds/openbw")
engine = (ROOT / "bwgame.h").read_text()
names = re.findall(r'\bopc_(\w+)', (ROOT / "data_types.h").read_text().split(
    "namespace iscript_opcodes {")[1].split("};")[0])
formats = dict(re.findall(r'ins_data\[opc_(\w+)\] = "([^"]*)"', engine))
execute = engine.split("bool iscript_execute(")[1].split("bool iscript_run_anim(")[0]
handled = set(re.findall(r'case opc_(\w+):', execute))
draw = (ROOT / "ui/ui.h").read_text().split("void draw_image(")[1].split("don't know how to draw")[0]
modifiers = set(map(int, re.findall(r'image->modifier == (\d+)', draw)))
images = re.findall(r'\bIMAGEID_(\w+)', (ROOT / "bwenums.h").read_text().split(
    "enum struct ImageTypes")[1].split("};")[0])


def scan(data):
    def word(at):
        return struct.unpack_from("<H", data, at)[0]

    # Base game starts with the directory. Expansion stores its offset first.
    pos, = struct.unpack_from("<I", data)
    if pos >= len(data):
        pos = 0
    scripts = set()
    roots = []
    while word(pos) != 0xffff:
        scripts.add(word(pos))
        header = word(pos+2)
        if data[header:header+4] != b"SCPE":
            raise ValueError(f"Bad script header at {header}")
        count = (word(header+4)+2) & ~1
        for slot, addr in enumerate(struct.unpack_from(f"<{count}H", data, header+8)):
            if addr:
                roots.append((addr, word(pos), slot))
        pos += 4

    # A branch has two successors. Follow calls and their continuations,
    # stopping a path at a return, an unconditional jump or an end.
    pending = list(roots)
    seen, used = set(), collections.Counter()
    gaps = set()
    while pending:
        pc, script, slot = pending.pop()
        while pc not in seen:
            seen.add(pc)
            name = names[data[pc]]
            used[name] += 1
            if name not in handled:
                gaps.add((script, slot, name, pc))
            pc += 1
            for arg in formats[name]:
                if arg in "jb":
                    pending.append((word(pc), script, slot))
                    pc += 2
                elif arg == "v":
                    pc += 1 + 2 * data[pc]
                elif arg in "12":
                    pc += int(arg)
            if name in ("goto", "end", "return"):
                break
    return len(scripts), len(roots), used, gaps


def main():
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / "probe"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++14", "-Wno-deprecated-declarations",
                        "-I.", "-Inintendo3ds/tools", "mac/tools/animation_probe.cpp",
                        "-o", probe], cwd=ROOT, check=True)
        stream = io.BytesIO(subprocess.check_output([probe, DATA]))
    native = stream.readline().decode().split()
    print("Native loader:", native[1], "scripts,", native[2], "GRPs")
    by_script = collections.defaultdict(list)
    sources = []
    unexpected = set()
    counts, special, missing, used = collections.Counter(), collections.defaultdict(list), [], set()
    while True:
        line = stream.readline().decode().split()
        if not line:
            break
        if line[0] == "script":
            _, source, length = line
            scripts, roots, ops, gaps = scan(stream.read(int(length)))
            print(source, scripts, "scripts,", roots, "non-null entries,", sum(ops.values()),
                  "instruction locations,", len(ops), "opcodes. Missing:", sorted(ops.keys()-handled))
            if not sources and scripts != int(native[1]):
                raise ValueError("Script count differs from native loader")
            sources.append(source)
            for script, slot, name, pc in sorted(gaps):
                print(" ", name, "offset", pc, "script", script, "slot", slot, by_script[script])
                # Keep the known exceptions visible. Fail on any new location.
                if (script, slot, name, pc) not in {
                    (288, 2, "__2d", 1899), (316, 0, "imguluselo", 1441),
                    (316, 0, "imguluselo", 1446)
                }:
                    unexpected.add((source, script, slot, name, pc))
            used.update(ops)
        else:
            i, mode, script, init, frames = map(int, line[1:])
            counts[mode] += 1
            by_script[script].append((i, images[i]))
            if not init or not frames:
                missing.append((i, script))
            if mode not in modifiers:
                special[mode].append((i, images[i]))
    print("Images:", sum(counts.values()), "Missing init or frames:", missing)
    print("Static modifiers:", sorted(counts.items()))
    for mode, ids in special.items():
        print("Outside draw_image:", mode, len(ids), ids[0], ids[-1] if len(ids)>1 else "")
    print("Unused opcode names:", sorted(set(names)-used))
    if (sources != ["Patch_rt", "BrooDat", "StarDat"] or sum(counts.values()) != 999
            or not used or missing or unexpected or special or {5, 6, 7} - modifiers):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
