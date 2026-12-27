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
        status, _ = await e.call("emulator_get_status")
        if "Running: True" in status:
            # Someone is playing in this window: never replace or stop their game.
            print("BUSY: another game is running in Emuautotest; nothing was started"); return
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
            elif op == "hold":  # hold x y ms name: picture while the stylus rests
                task = asyncio.create_task(e.call("emulator_touch", x=float(a[0])/320, y=float(a[1])/240, duration_ms=int(a[2])))
                await asyncio.sleep(int(a[2])/1000*.75); await e.shot(a[3]); await task; await asyncio.sleep(.3)
            elif op == "status":
                t, _ = await e.call("emulator_get_status"); print(" | ".join(l for l in t.splitlines() if "FPS" in l or "Speed" in l), flush=True)
            elif op == "combo":  # combo SELECT X: the second button while the first is held
                task = asyncio.create_task(e.call("emulator_press_button", button=a[0], duration_ms=900))
                await asyncio.sleep(.35); await e.press(a[1], 150); await task; await asyncio.sleep(.2)
            elif op == "zoom":  # L + R + SELECT
                held = [asyncio.create_task(e.call("emulator_press_button", button=b, duration_ms=1200)) for b in "LR"]
                await asyncio.sleep(.5); await e.press("SELECT", 150); await asyncio.gather(*held); await asyncio.sleep(.3)
            elif op == "pad": await e.pad(a[0], int(a[1]) if len(a) > 1 else 600)
        await e.call("emulator_stop")
asyncio.run(main())
