import asyncio, sys, subprocess, time
from pathlib import Path
sys.path.insert(0, str(Path.home() / "code projects/autoemu/diag/film"))
import film_common as fc
import os
ROM = os.environ.get("ROM", "/Users/karolynaz/Library/Mobile Documents/com~apple~CloudDocs/vibe coding/starcraft3ds/nintendo3ds/out/openbw-3ds.3dsx")
DATA = Path("/Users/karolynaz/Library/Mobile Documents/com~apple~CloudDocs/vibe coding/starcraft3ds/nintendo3ds/local-data/3ds/openbw")
OUT = Path(sys.argv[1]); OUT.mkdir(parents=True, exist_ok=True)
steps = sys.argv[2:]
async def main():
    async with fc.client() if hasattr(fc, "client") else fc.make_client() as c:
        e = fc.Emu(c, OUT)
        text, _ = await e.call("emulator_start", rom_path=ROM); print(text[:200])
        status, _ = await e.call("emulator_get_status"); print(status[:600])
        profile = next((l.split(": ", 1)[1].strip() for l in status.splitlines() if "Session profile:" in l), None)
        sd = Path(profile) / "user/sdmc/3ds/openbw"
        if not (sd / "StarDat.mpq").exists():
            await e.call("emulator_stop")
            sd.mkdir(parents=True, exist_ok=True)
            subprocess.run(["cp", "-cR", str(DATA) + "/.", str(sd)], check=True)
            print("copied data to", sd)
            text, _ = await e.call("emulator_start", rom_path=ROM); print(text[:200])
        for s in steps:
            op, *a = s.split()
            if op == "wait": await asyncio.sleep(float(a[0]))
            elif op == "shot": await e.shot(a[0])
            elif op == "press": await e.press(a[0], int(a[1]) if len(a) > 1 else 120)
            elif op == "touch": await e.touch(float(a[0]) / 320, float(a[1]) / 240)
            elif op == "status":
                t, _ = await e.call("emulator_get_status"); print(" | ".join(l for l in t.splitlines() if "FPS" in l or "Speed" in l), flush=True)
            elif op == "pad": await e.pad(a[0], int(a[1]) if len(a) > 1 else 600)
        await e.call("emulator_stop")
asyncio.run(main())
