#!/usr/bin/env python3
"""Headless checks for the macOS client.

Each test starts build/openbw-mac with the dummy SDL drivers, feeds it a
--script (one command per frame, see source/main.cpp) and checks what the
script printed. Needs the game data the app normally finds
(nintendo3ds/local-data/3ds/openbw or --data / OPENBW_DATA).

    python3 tests/run_tests.py [-k NAME] [-v]
"""
import os
import re
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MAC = os.path.dirname(HERE)
APP = os.path.join(MAC, "build", "openbw-mac")
MAP = "Original/StarCraft/(4)Lost Temple.scm"
# Lost Temple, Terran start used by the tests: Command Center at 2016,240,
# SCVs at y=296. "camera 2016 240" puts the camera at 1696,80, so world
# (x, y) is on screen at (x - 1696, y - 80).
CAMERA = "camera 2016 240"


def run(script, args=None, env=None, timeout=240, executable=None):
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "script.txt")
        with open(path, "w") as f:
            f.write("\n".join(script + ["quit"]) + "\n")
        cmd = [executable or APP, "--screenshot", os.path.join(tmp, "x.bmp"), "--script", path]
        cmd += args if args is not None else ["--map", MAP, "--race", "t"]
        e = dict(os.environ, OPENBW_TEST_PROFILE=tmp)
        e.update(env or {})
        out = subprocess.run(cmd, cwd=MAC, env=e, capture_output=True, text=True, timeout=timeout)
        return out.stdout + out.stderr


def lines(out, prefix):
    return [l for l in out.splitlines() if l.startswith(prefix)]


def field(line, name):
    m = re.search(r"\b" + name + r"=(-?\d+)", line)
    return int(m.group(1)) if m else None


def scv_positions(out):
    return [tuple(map(int, l.rsplit(" ", 1)[1].split(","))) for l in lines(out, "hp type=7 ")]


TESTS = []


def test(fn):
    TESTS.append(fn)
    return fn


@test
def menus_and_replay_list():
    # Title menu: six episode figurines, Load / Play Custom / Options, the
    # exit and multiplayer buttons and the two chevrons; the chevron slides to episodes IV-VI.
    out = run(["wait 3", "key space", "wait 2", "screen", "titlepage", "menu 11", "wait 30", "titlepage",
               "menu 3", "wait 45", "screen", "key Escape", "wait 20", "menucmd 5", "wait 2", "screen"], args=[])
    s = lines(out, "screen")
    assert len(s) == 3, out
    assert s[0].startswith("screen 1 items=13 first=Terran"), s[0]
    p = lines(out, "titlepage")
    assert p[0].startswith("titlepage 0 pos=0.00"), p
    assert p[1].startswith("titlepage 1 pos=1.00"), p
    assert s[1].startswith("screen 2 "), s[1]          # Episode IV missions
    assert s[2].startswith("screen 5 "), s[2]          # Load Replay list (menu bar)


@test
def widescreen_menu():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        out = run(["key space", "wait 40", "click 540 396", "wait 48", "click 360 59", "click 300 168",
                   "click 724 59", "click 420 170", "text Vėjas", "key Return", "click 430 420",
                   "wait 40", "click 815 186", "wait 40", "titlepage",
                   "click 39 186", "wait 40", "titlepage", "click 180 140", "wait 45",
                   "screen", "click 645 422", "wait 20", "screen", "wait 40", "click 180 140",
                   "wait 45", "click 445 422", "wait 20", "screen"], args=[], env=env)
        assert "titlepage 1 pos=1.00" in out and "titlepage 0 pos=0.00" in out, out
        assert [line.split()[1] for line in lines(out, "screen")] == ["2", "1", "8"], out
        with open(os.path.join(tmp, "settings.txt")) as settings:
            assert "wide 1\nauto_replay 0\nhd_effects 1\nname Vėjas\n" in settings.read()
        # The extra width belongs to the metal arm, outside the Options hitbox.
        out = run(["key space", "wait 40", "click 808 376", "screen",
                   "click 650 396", "wait 20", "screen", "key Escape", "wait 40",
                   "click 785 35", "screen"], args=[], env=env)
        assert [line.split()[1] for line in lines(out, "screen")] == ["1", "6"], out


@test
def menu_mission_arrows():
    with tempfile.TemporaryDirectory() as tmp:
        open(os.path.join(tmp, "unlock-all-missions"), "w").close()
        script = ["key space", "wait 40"]
        for episode in range(6):
            script += [f"menu {episode}", "wait 48", "screen", "click 568 187", "wait 26", "panel",
                       "click 72 187", "wait 26", "panel", "key Escape", "wait 48"]
        out = run(script, args=[], env={"OPENBW_TEST_PROFILE": tmp})
        counts = [field(s, "items") - 1 for s in lines(out, "screen ")]
        assert len(counts) == 6 and min(counts) >= 8, out
        assert [field(s, "first") for s in lines(out, "panel ")] == [1, 0] * 6, out
        assert not os.path.exists(os.path.join(tmp, "campaign.txt"))


@test
def options_sliders():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        run(["key space", "wait 40", "menu 8", "wait 48", "drag 566 138 77 138",
             "click 566 228", "click 77 318", "click 280 59", "drag 77 138 566 138",
             "click 77 228", "click 327 420", "wait 30"], args=[], env=env)
        run(["key space", "wait 40", "menu 8", "wait 48", "key Escape"], args=[], env=env)
        with open(os.path.join(tmp, "settings.txt")) as settings:
            data = settings.read()
        assert "keys 6\nmouse 0\nspeed 0\nmusic 10\nsound 0\n" in data, data


@test
def campaign_music():
    full = os.path.isfile(os.path.join(MAC, "build", "music", "title.pcm"))
    for episode, race in enumerate(("terran","zerg","protoss","protoss","terran","zerg")):
        script = ["key space", "wait 32", "music"]
        if episode >= 3:
            script += ["menu 11", "wait 35"]
        script += [f"menu {episode}", "wait 48"]
        if episode == 0:
            script.append("key Right")  # skip Boot Camp
        script += ["key Return", "wait 22", "key space", "key space", "screen", "music",
                   "key Return", "screen", "music"]
        if full:
            first = ("bw-" if episode >= 3 else "") + race + "1"
            expected = ["title", race[0]+"rdyroom", first, race+"2", race+"3", first]
            script += ["nextmusic", "music"] * 3
            if episode == 5:
                script += ["chat radio free zerg", "music", "nextmusic", "music"]
                expected += ["radiofreezerg", "zerg2"]
        else:
            expected = ["terran1",race+("2" if race=="terran" else "1"),
                        race+("3" if race=="terran" else "2")]
        out = run(script, args=[])
        assert [x.split()[1] for x in lines(out, "screen")] == ["8", "9"], out
        music = lines(out, "music ")
        assert [x.split()[1] for x in music] == expected, out
        assert all(field(x, "samples") > 0 for x in music), out


@test
def result_music():
    if not os.path.isfile(os.path.join(MAC, "build", "music", "title.pcm")):
        return
    # Custom maps have no campaign triggers that can override a forced outcome.
    for race in "tzp":
        for command, winner, cue in (("there is no cow level", 0, "vict"), ("game over man", 1, "defeat")):
            out = run(["wait 6", "chat "+command, "wait 120", "result", "music"],
                      args=["--map", MAP, "--race", race])
            result = lines(out, "result")[-1]
            assert field(result,"screen")==14 and field(result,"winner")==winner, out
            assert lines(out,"music ")[-1].split()[1] == race+cue, out


@test
def load_panel():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        run(["wait 5"] + [f"save {i}" for i in range(8)], env=env)
        out = run(["key space", "wait 32", "menu 6", "wait 6", "panel", "wait 10",
                   "panel", "wait 35", "panel", "click 111 200", "panel", "key End",
                   "panel", "click 321 162", "panel", "drag 321 253 321 163", "panel",
                   "drag 321 182 321 309", "panel", "click 501 405", "wait 20",
                   "screen", "wait 30", "menu 6", "wait 48", "key End", "click 332 405",
                   "wait 22", "screen"], args=[], env=env)
        panels = lines(out, "panel ")
        assert 0 < field(panels[0], "shift") < field(panels[1], "shift"), out
        assert field(panels[2], "shift") == 0 and field(panels[3], "first") == 1, out
        assert field(panels[4], "first") == 7 and field(panels[4], "scroll") == 3, out
        assert field(panels[5], "scroll") == 2, out
        assert [field(panel, "scroll") for panel in panels[6:]] == [0, 3], out
        assert [x.split()[1] for x in lines(out, "screen")] == ["1", "9"], out


@test
def load_buttons_wide():
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, "settings.txt"), "w") as f:
            f.write("wide 1\n")
        env = {"OPENBW_TEST_PROFILE": tmp}
        # Empty list: Load is disabled, replay list returns to the picker.
        out = run(["key space", "wait 35", "menu 6", "wait 48",
                   "click 441 411", "wait 20", "screen", "click 234 411", "wait 42", "screen",
                   "key Escape", "wait 35", "screen", "click 635 411", "wait 20", "screen"],
                  args=[], env=env)
        assert [x.split()[1] for x in lines(out, "screen ")] == ["4", "5", "4", "1"], out
        run(["wait 5", "save 0", "save 1"], env=env)
        out = run(["key space", "wait 35", "menu 6", "wait 48", "click 233 192",
                   "panel", "click 441 411", "wait 30", "screen"], args=[], env=env)
        assert field(lines(out, "panel ")[0], "first") == 1, out
        assert lines(out, "screen ")[0].startswith("screen 9 "), out


@test
def diplomacy_save_and_replay():
    out = run(["wait 12", "allies", "click 101 331", "wait 18", "click 430 140", "allies",
               "key Escape", "wait 18", "save 0", "click 101 331", "wait 18", "click 430 140",
               "allies", "load 0", "wait 30", "allies", "replay 0", "wait 120",
               "replaystate", "allies"])
    assert [row.split()[1] for row in lines(out, "allies")] == [
        "1=0/0", "1=2/2", "1=0/0", "1=2/2", "1=2/2"], out
    assert "replaystate ready=1 finished=1" in out, out


@test
def mac_hotkeys():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        editor = ["key space", "wait 40", "menu 8", "wait 45", "click 448 55"]
        # Remap terrain and group 1. Confirm with OK and launch a fresh game.
        run(editor + ["click 574 254", "click 480 266", "key F6", "click 574 290", "click 480 116",
                      "key F7", "click 330 420", "wait 42"], args=[], env=env)
        verify = ["wait 2", CAMERA, "click 344 216", "hud", "key Tab", "hud", "key F6", "hud",
                  "ckey F7", "click 320 157", "key F7", "orders"]
        out = run(verify, env=env)
        assert [field(l, "terrain") for l in lines(out, "hud")] == [1, 1, 0], out
        assert lines(out, "orders")[-1].startswith("orders 7:"), out
        # Defaults on this tab must be reversible.
        run(editor + ["click 160 420", "click 501 420", "wait 40"], args=[], env=env)
        out = run(verify, env=env)
        assert [field(l, "terrain") for l in lines(out, "hud")] == [1, 1, 0], out


@test
def group_commands_without_pages():
    for race in ("t", "z", "p"):
        out = run(["wait 2", CAMERA, "drag 250 200 360 230", "card",
                   "key m", "click 450 250", "orders"], args=["--map", MAP, "--race", race])
        card, = lines(out, "card")
        assert "More" not in card and all(label in card for label in ("Move", "Attack", "Stop")), out
        assert lines(out, "orders")[-1].count(":6 hp=") >= 2, out


@test
def larva_and_burrow():
    out = run(["wait 2", CAMERA, "click 344 216", "card", "click 320 157", "press Larva", "card"],
              args=["--map", MAP, "--race", "z"])
    drone, larva = lines(out, "card")
    assert "[595,440 x Burrow]" in drone, out
    assert larva.count("[")==9 and "[595,440 x Ultralisk" in larva, out
    assert all(word not in larva for word in ("More","Move","Patrol","Attack","Stop")), out


@test
def zerg_campaign_larva():
    out = run(["wait 6", "key space", "key space", "wait 50", "key Return", "wait 20",
               "camera 384 1721", "click 320 160", "card"], args=["--campaign", "1"])
    card, = lines(out, "card")
    assert card.count("[")==4 and "Drone" in card and "Overlord" in card, out
    assert "x Zergling pair" in card and "x Hydralisk" in card, out


@test
def gameplay_settings():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        menu = ["key space", "wait 40", "menu 8", "wait 48", "click 80 59", "wait 12"]
        for close in ["click 327 420", "click 501 420"]:
            run(menu + ["click 67 119", "click 322 119", close, "wait 30"], args=[], env=env)
            with open(os.path.join(tmp, "settings.txt")) as settings:
                data = settings.read()
            assert "gameplay_extra 319\n" in data, data
            assert "gameplay 16380\n" in data, data


@test
def movement_mode_setting():
    menu = ["key space", "wait 40", "menu 8", "wait 48", "click 80 59", "wait 12"]
    # Profiles from before the three modes only know the on/off switch.
    for old, mode in (("gameplay 16383", 1), ("gameplay 14335", 0), ("gameplay 16383\nmovement 2", 2)):
        with tempfile.TemporaryDirectory() as tmp:
            env = {"OPENBW_TEST_PROFILE": tmp}
            path = os.path.join(tmp, "settings.txt")
            with open(path, "w") as profile:
                profile.write(old+"\n")
            for step in range(1, 4):
                run(menu + ["click 100 282", "click 327 420", "wait 30"], args=[], env=env)
                with open(path) as settings:
                    data = settings.read()
                assert f"\nmovement {(mode+step)%3}\n" in data, (old, step, data)


def movement_match(mode, extra=0):
    # Whole armies: a queued attack route, then save, load and replay.
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, "settings.txt"), "w") as profile:
            profile.write(f"gameplay_extra {319|extra}\nmovement {mode}\n")
        out = run(["wait 10", "key F1", "orders", "key a", "click 320 200", "srclick 420 120", "wait 60",
                   "orders", "wait 140", "save 3", "wait 60", "load 3", "wait 60", "replaystate", "replay 3",
                   "wait 500", "replaystate"], args=["--map", "Movement Test.chk", "--race", "t"],
                  env={"OPENBW_TEST_PROFILE": tmp})
    first, moving = lines(out, "orders")
    # The dump lists the first 64 units; every one must have joined the attack.
    # Later, Modern units may pause in a crowd before they resume the trip.
    assert first.count(":") == 64 and moving.count(":14 hp=") == 64, out
    loaded, replayed = lines(out, "replaystate")
    assert field(loaded, "ready") == 1 and field(loaded, "screen") == 9, loaded
    assert field(replayed, "ready") == 1 and field(replayed, "finished") == 1, replayed


@test
def movement_modes_differ():
    # The setting must reach the engine, and Stop must hold in every mode.
    routes = []
    for mode in range(3):
        with tempfile.TemporaryDirectory() as tmp:
            with open(os.path.join(tmp, "settings.txt"), "w") as profile:
                profile.write(f"movement {mode}\n")
            out = run(["wait 10", "key F1", "hp 0", "rclick 420 240", "wait 60", "hp 0", "press Stop",
                       "wait 10", "hp 0", "wait 120", "hp 0"],
                      args=["--map", "Movement Test.chk", "--race", "t"], env={"OPENBW_TEST_PROFILE": tmp})
        places = [tuple(map(int, line.rsplit(" ", 1)[1].split(","))) for line in lines(out, "hp type=0 ")]
        n = len(places) // 4
        start, moving, stopped, later = (places[i * n:(i + 1) * n] for i in range(4))
        assert n > 150 and sum(a != b for a, b in zip(start, moving)) > n * .8, out
        assert all(abs(a[0] - b[0]) + abs(a[1] - b[1]) <= 12 for a, b in zip(stopped, later)), out
        routes.append(moving)
    assert routes[0] != routes[1] != routes[2] != routes[0], "movement modes behave the same"


@test
def movement_classic_save_replay():
    movement_match(0)


@test
def movement_improved_save_replay():
    movement_match(1)


@test
def movement_modern_save_replay():
    movement_match(2)


@test
def movement_modern_automation_save_replay():
    movement_match(2, 7 << 17)


@test
def gameplay_idle_workers():
    for race, worker in (("t", 7), ("p", 64), ("z", 41)):
        out = run(["wait 2", CAMERA, "drag 250 200 360 230", "press Stop", "wait 10",
                   "click 320 157", "ckey F5", "orders", "click 320 157", "click 30 277", "orders"],
                  args=["--map", MAP, "--race", race])
        group, individual = lines(out, "orders")
        assert group.count(f"{worker}:3 ") >= 2 and group.count(":") == group.count(f"{worker}:3 "), out
        assert individual.count(f"{worker}:3 ") == individual.count(":") == 1, out


@test
def gameplay_subgroups():
    out = run(["wait 8", "key space", "key space", "key Return", "wait 30",
               "camera 620 710", "key F1", "orders", "key Tab", "rclick 425 170",
               "orders", "skey Tab", "rclick 400 175", "orders"], args=["--campaign", "8"])
    before, partial, entire = lines(out, "orders")
    assert before.count("66:3 ") == 2 and before.count("65:3 ") == 4, out
    assert partial.count("66:14 ") == 2 and partial.count("65:3 ") == 4, out
    assert entire.count(":14 ") == 6, out


def gameplay_scenario(units, actions, storm=False, env=None, ambush=False):
    """Replace starting Marines in an isolated copy of the test mission."""
    from pathlib import Path
    root = Path(os.environ.get("OPENBW_DATA", os.path.join(MAC, "../nintendo3ds/local-data/3ds/openbw"))).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        target = Path(tmp)
        for p in root.iterdir():
            if p.name != "campaign":
                (target / p.name).symlink_to(p)
        campaign = target / "campaign"
        campaign.mkdir()
        for p in (root / "campaign").glob("terran05*"):
            if p.suffix != ".chk":
                (campaign / p.name).symlink_to(p)
        data = bytearray((root / "campaign/terran05.chk").read_bytes())
        start = data.index(b"UNIT") + 8
        length, = struct.unpack_from("<I", data, start - 4)
        for j in range(start, start + length, 36):
            if units and data[j+16] == 0 and struct.unpack_from("<H", data, j+8)[0] == 0:
                struct.pack_into("<3H", data, j+4, *units.pop(0))
                if storm:
                    data[j+19] = 100
                    data[j+14] |= 8
        assert not units
        if ambush:
            # Isolate combat from scripted alliances, reinforcements and defeat.
            data[data.index(b"OWNR") + 9] = 5
            data[data.index(b"FORC") + 9] = 1
            loc = data.index(b"TRIG") + 8
            size, = struct.unpack_from("<I", data, loc - 4)
            data[loc:loc+size] = bytes(size)
            for j in range(start, start + length, 36):
                if data[j+16] == 3 and struct.unpack_from("<H", data, j+8)[0] == 8:
                    data[j+16] = 1
                    struct.pack_into("<3H", data, j+4, 410, 180, 39)
                    break
        if storm:
            # Player 0, tech 19, original 24-tech availability and research tables.
            offset = data.index(b"PTEC") + 8 + 19
            data[offset] = data[offset + 24*12] = 1
            data[offset + 24*26] = 0
        (campaign / "terran05.chk").write_bytes(data)
        return run(["wait 8", "key space", "key space", "key Return", "wait 20",
                    "chat show me the money", "chat food for thought", "camera 320 280"] + actions,
                   args=["--data", tmp, "--campaign", "15"], env=env)


def gameplay_profile(path, flags):
    with open(os.path.join(path, "settings.txt"), "w") as profile:
        profile.write(f"gameplay_extra {flags}\n")
    return {"OPENBW_TEST_PROFILE": path}


@test
def gameplay_split_routes():
    out = run(["wait 5", CAMERA, "click 320 157", "rclick 105 205", "srclick 320 300",
               "key g", "click 252 192", "details", "save 1", "load 1", "wait 12",
               "details", "replay 1", "wait 70", "replaystate"], args=["--map", MAP, "--race", "z"])
    assert out.count("rally=2 drones=1") == 2 and "ready=1 finished=1" in out, out


@test
def gameplay_repeat_training():
    base = ["wait 5", CAMERA, "chat show me the money", "chat food for thought",
            "click 320 157", "chat operation cwal", "rclick 515 370", "wait 65", "details", "hp 7"]
    args = ["--map", MAP, "--race", "t"]
    off = run(base, args=args)
    assert "repeat=0" in off and len(lines(off, "hp type=7 ")) == 4, off
    with tempfile.TemporaryDirectory() as tmp:
        out = run(base + ["save 2", "load 2", "wait 15", "details", "rclick 515 370", "details",
                          "save 3", "replay 3", "wait 135", "replaystate"],
                  args=args, env=gameplay_profile(tmp, 4096))
    assert len(lines(out, "hp type=7 ")) > 4 and out.count("repeat=8") == 2, out
    assert "repeat=0" in out and "ready=1 finished=1" in out, out


@test
def gameplay_replace_worker():
    for mask in (0, 2048):
        with tempfile.TemporaryDirectory() as tmp:
            out = gameplay_scenario([(360,180,7), (240,352,106), (560,390,7), (620,390,0)],
                                    ["click 240 230", "hp 7", "details", "wait 85", "hp 7", "details"],
                                    env=gameplay_profile(tmp, mask), ambush=True)
        before, after = lines(out, "details")
        assert len(lines(out, "hp type=7 ")) == 3 and before.endswith("queue="), out
        assert after.endswith("queue=7," if mask else "queue="), out


@test
def gameplay_drag_queue():
    with tempfile.TemporaryDirectory() as tmp:
        out = gameplay_scenario([(128,336,111), (288,336,112), (448,336,111), (240,480,106)],
                                ["click 128 210", "key m", "key m", "key f", "details",
                                 "drag 254 456 294 456", "details"], env=gameplay_profile(tmp, 65536))
    before, after = lines(out, "details")
    assert "queue=0,0,32," in before and "queue=0,32,0," in after, out


@test
def gameplay_unload_moving():
    out = gameplay_scenario([(360,180,11), (420,180,0), (480,180,0)],
                            ["drag 395 35 500 85", "rclick 360 60", "wait 90", "click 426 65",
                             "details", "rclick 230 193", "click 256 425", "wait 60", "details"])
    before, after = lines(out, "details")
    assert "passengers=2" in before and "passengers=1" in after, out


@test
def gameplay_grid_rapid():
    with tempfile.TemporaryDirectory() as tmp:
        out = gameplay_scenario([(360,180,79), (420,180,79), (480,180,79)],
                                ["drag 336 28 520 100", "move 326 207", "key z", "move 357 201",
                                 "key z", "orders"], storm=True, env=gameplay_profile(tmp, 224))
    assert out.count("79:142 ") == 2 and out.count("79:3 ") == 1, out


@test
def gameplay_smart_cast():
    out = gameplay_scenario([(360,180,79), (420,180,79), (480,180,79)],
                            ["drag 336 28 520 100", "orders", "click 503 440", "click 326 207",
                             "orders", "click 503 440", "click 326 209", "orders"], storm=True)
    for count, row in enumerate(lines(out, "orders")):
        assert row.count("79:142 ") == count and row.count("79:3 ") == 3-count, out
    assert len(lines(out, "orders")) == 3, out


@test
def gameplay_production():
    out = gameplay_scenario([(128,336,111), (288,336,111), (448,336,111), (240,480,106)],
                            ["click 128 210", "click 128 210", "orders", "ckey 1", "skey m",
                             "rclick 350 280", "click 128 210", "hud", "click 288 210", "hud",
                             "click 448 210", "hud", "key 1", "orders", "save 2", "load 2",
                             "wait 25", "orders", "replay 2", "wait 100", "replaystate"])
    assert sorted(re.findall(r"hud queue=(\d+)", out)) == ["1","2","2"], out
    assert [row.count("111:") for row in lines(out, "orders")] == [3,3,3], out
    assert "replaystate ready=1 finished=1" in out, out


@test
def gameplay_control_groups():
    out = gameplay_scenario([(128,336,111), (288,336,111), (448,336,111), (240,480,106)],
                            ["click 128 210", "ckey 1", "click 288 210", "skey 1", "key 1",
                             "orders", "click 128 210", "akey 2", "key 1", "orders", "key 2", "orders"])
    assert [row.count("111:") for row in lines(out, "orders")] == [2,1,1], out


@test
def squad_recipient():
    for race in ("t", "z", "p"):
        out = run(["wait 2", CAMERA, "drag 250 200 360 230", "orders",
                   "click 184 450", "rclick 450 250", "orders",
                   "key s", "orders", "key m", "click 450 250", "orders",
                   "click 184 450", "rclick 430 280", "orders",
                   "save 1", "replay 1", "wait 80", "replaystate"],
                  args=["--map", MAP, "--race", race])
        before, one, stopped, moved, squad = lines(out, "orders")
        count = before.count(":")
        assert count >= 2 and all(row.count(":")==count for row in (one, stopped, moved, squad)), out
        for row in (one, moved):
            orders = re.findall(r":(\d+) hp=", row)
            assert orders.count("6")==1 and orders[1]=="6", out
        mobile = count - before.count(" 35:")  # Larvae cannot move.
        assert ":6 hp=" not in stopped and squad.count(":6 hp=")==mobile, out
        assert "replaystate ready=1 finished=1" in out, out


@test
def squad_march():
    out = run(["wait 2", CAMERA, "drag 250 200 360 230", "key m", "click 420 300",
               "orders", "click 184 450", "key m", "click 130 250", "orders",
               "click 320 158", "orders", "save 1", "replay 1", "wait 80", "replaystate"])
    march, solo, replacement = lines(out, "orders")
    assert march.count("7:6 hp=")==4, out
    assert re.findall(r":(\d+) hp=", solo)==["107", "6", "107", "107"], out
    assert replacement.startswith("orders 106:") and replacement.count(":")==1, out
    assert "replaystate ready=1 finished=1" in out, out


@test
def portrait_subgroup():
    for race in ("t", "z", "p"):
        for focus in (["click 184 412"] * 2, ["key F9"]):
            out = run(["wait 2", CAMERA, "drag 250 200 360 230", "ckey 1", "orders"] +
                      focus + ["orders", "key 1", "orders", "save 1", "replay 1",
                               "wait 80", "replaystate"], args=["--map", MAP, "--race", race])
            before, subgroup, after = lines(out, "orders")
            assert before == after and before.count(":") >= 2, out
            first_type = before.split()[1].split(":")[0]
            assert subgroup.count(":") == (1 if len(focus)==2 else before.count(" "+first_type+":")), out
            assert "replaystate ready=1 finished=1" in out, out


@test
def mixed_workers_and_idle_cycle():
    group = ["wait 2", CAMERA, "drag 250 200 360 230"]
    for key, command in (("b", "Hatchery"), ("v", "Spire")):
        out = run(group + ["card", "key " + key, "card", "orders"],
                  args=["--map", MAP, "--race", "z"])
        common, build = lines(out, "card")
        assert "Gather" in common and "Basic Mutation" in common and command in build, out
        orders, = lines(out, "orders")
        assert orders.count("41:") == 2 and "35:" not in orders, out
    for race, worker in (("t", 7), ("p", 64), ("z", 41)):
        out = run(["wait 2", CAMERA, "click 344 216", "press Stop", "wait 10", "click 320 157", "key F5", "orders", "key F6", "key F7", "shot /dev/null"],
                  args=["--map", MAP, "--race", race])
        assert lines(out, "orders")[0].startswith(f"orders {worker}:") and lines(out, "shot"), out


@test
def classic_terrain_animation():
    # The demo's empty shoreline is visible from the start. With HD disabled
    # both inlets must animate, and the lava must not revert to blue water.
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, "settings.txt"), "w") as settings:
            settings.write("hd_effects 0\nweather_effects 0\n")
        script = ["wait 15"]
        paths = [os.path.join(tmp, f"shore{i}.bmp") for i in range(5)]
        for path in paths:
            script += ["wait 9", "shot " + path]
        run(script, args=["--map", "HD Effects.chk", "--race", "t"],
            env={"OPENBW_TEST_PROFILE": tmp})

        def region(path, x, y):
            with open(path, "rb") as f:
                bmp = f.read()
            offset, = struct.unpack_from("<I", bmp, 10)
            w, h = struct.unpack_from("<ii", bmp, 18)
            assert (w, h) == (640, 480)
            return [bmp[i:i+3] for row in range(y, y+28)
                    for i in [offset+4*((h-row-1)*w+col) for col in range(x, x+75)]]

        for x in (20, 550):
            frames = [region(path, x, 280) for path in paths]
            assert any(f != frames[0] for f in frames[1:]), x
            if x == 550:
                assert any(red > blue + 60 for blue, green, red in frames[0])


@test
def space_parallax():
    # Clear area of Space Platform. A 64 px pan must shift different layers
    # by different amounts, without moving them as fast as the terrain.
    root = os.environ.get("OPENBW_DATA", os.path.join(MAC, "../nintendo3ds/local-data/3ds/openbw"))
    path = os.path.abspath(os.path.join(root, "campaign/expterran02.chk"))
    with tempfile.TemporaryDirectory() as tmp:
        a, b = [os.path.join(tmp, name + ".bmp") for name in ("left", "right")]
        run(["wait 16", "chat black sheep wall", "wait 10", "camera 5632 688",
             "wait 3", "shot " + a, "camera 5696 688", "wait 3", "shot " + b],
            args=["--map", path, "--race", "p"])

        def stars(filename):
            with open(filename, "rb") as f:
                bmp = f.read()
            offset, = struct.unpack_from("<I", bmp, 10)
            assert struct.unpack_from("<ii", bmp, 18) == (640, 480)
            return {(x, y) for y in range(35, 230) for x in range(35, 600)
                    for i in [offset + 4*((479-y)*640+x)] if bmp[i:i+3] != bytes(3)}

        left, right = stars(a), stars(b)
        assert 100 < len(left) < 800
        for distance in (6, 32):
            assert sum((x-distance, y) in right for x, y in left) > 25


def terrain_channel(filename, channel, width=602):
    with open(filename, "rb") as f:
        bmp = f.read()
    offset, = struct.unpack_from("<I", bmp, 10)
    assert struct.unpack_from("<ii", bmp, 18) == (640, 480)
    return b"".join(bmp[i:i+width*4:4] for y in range(32, 226)
                    for i in [offset+4*((479-y)*640+12)+channel])


@test
def weather_worlds():
    root = os.environ.get("OPENBW_DATA", os.path.join(MAC, "../nintendo3ds/local-data/3ds/openbw"))
    scenes = [("protoss07", 352, 1664), ("terran04", 2240, 3072),
              ("expprotoss04", 1600, 880), ("expterran04", 3648, 3744),
              ("zerg03", 1664, 1536), ("expprotoss03", 1952, 832),
              ("expterran02", 5632, 688), ("terran01", 1120, 608)]
    for name, x, y in scenes:
        path = os.path.abspath(os.path.join(root, "campaign", name + ".chk"))
        frames = []
        for enabled in (0, 1):
            with tempfile.TemporaryDirectory(dir=os.path.join(MAC, "build")) as tmp:
                with open(os.path.join(tmp, "settings.txt"), "w") as settings:
                    settings.write(f"hd_effects 0\nweather_effects {enabled}\n")
                shot = os.path.join(tmp, "front.bmp")
                run(["wait 15", "chat black sheep wall", "wait 10", f"camera {x} {y}",
                     f"shot {os.path.relpath(shot, MAC)} 55000"],
                    args=["--map", path, "--race", "t"], env={"OPENBW_TEST_PROFILE": tmp})
                with open(shot, "rb") as f:
                    bmp = f.read()
                offset, = struct.unpack_from("<I", bmp, 10)
                frames.append((terrain_channel(shot, 1), bmp[offset:offset+640*4*80]))
        changed = sum(a != b for a, b in zip(frames[0][0], frames[1][0]))
        assert changed > 5, (name, changed)
        assert frames[0][1] == frames[1][1], name


@test
def mineral_glow():
    # Three distinct mineral frames on the showcase map. Avoid adjacent creep.
    times = (0, 2612, 3253, 3402, 5100, 8250)
    for hd in (0, 1):
        with tempfile.TemporaryDirectory(dir=os.path.join(MAC, "build")) as tmp:
            with open(os.path.join(tmp, "settings.txt"), "w") as settings:
                settings.write(f"hd_effects {hd}\nweather_effects 0\n")
            shots = [os.path.join(tmp, f"{ms}.bmp") for ms in times]
            script = ["wait 10", "camera 512 512"]
            for ms, shot in zip(times, shots):
                script.append(f"shot {os.path.relpath(shot, MAC)} {ms}")
            run(script, args=["--map", "HD Effects.chk", "--race", "t"],
                env={"OPENBW_TEST_PROFILE": tmp})
            frames = [terrain_channel(shot, 1) for shot in shots]
            for left, right, peak in [(100, 151, 2612), (164, 214, 3402), (230, 265, 3253)]:
                for ms, frame in zip(times, frames):
                    delta = [frame[i]-frames[0][i] for y in range(150, 189)
                             for i in range((y-32)*602+left-12, (y-32)*602+right-12)]
                    assert 0 <= min(delta) and max(delta) < 48
                    if not hd or ms in (5100, 8250):
                        assert not any(delta)
                    elif ms == peak:
                        assert max(delta) > 25 and sum(v > 0 for v in delta) > 200


@test
def vegetation_and_ash():
    root = os.environ.get("OPENBW_DATA", os.path.join(MAC, "../nintendo3ds/local-data/3ds/openbw"))

    def differences(mission, camera, times):
        path = os.path.abspath(os.path.join(root, "campaign", mission+".chk"))
        with tempfile.TemporaryDirectory(dir=os.path.join(MAC, "build")) as tmp:
            frames = []
            for hd in (0, 1):
                with open(os.path.join(tmp, "settings.txt"), "w") as settings:
                    settings.write(f"hd_effects {hd}\nweather_effects {hd if mission == 'zerg03' else 0}\n")
                shots = [os.path.join(tmp, f"{ms}.bmp") for ms in times]
                script = ["wait 15", "chat black sheep wall", "wait 10", camera]
                for ms, shot in zip(times, shots):
                    script.append(f"shot {os.path.relpath(shot, MAC)} {ms}")
                run(script, args=["--map", path, "--race", "t"], env={"OPENBW_TEST_PROFILE": tmp})
                frames.append([terrain_channel(shot, 1) for shot in shots])
            return [bytes(abs(a-b) for a,b in zip(off,on)) for off,on in zip(*frames)]

    def region(diff, x, y, w, h):
        return b"".join(diff[i:i+w] for row in range(y, y+h)
                        for i in [(row-32)*602+x-12])

    early, peak, late, calm = differences("protoss07", "camera 352 1664", [0, 900, 2400, 5300])
    left, right = (56, 102, 72, 80), (467, 45, 63, 90)
    assert any(region(early, *left)) and not any(region(early, *right))
    assert any(region(late, *right)) and not any(region(late, *left))
    assert max(region(peak, 305, 107, 55, 33)) > 30  # crown
    assert not any(region(peak, 335, 164, 10, 9))  # trunk
    assert not any(calm)

    # Dry ground away from the palette-cycling lava.
    ash = [region(frame, 180, 34, 132, 180) for frame in
           differences("zerg03", "camera 1024 1024", [0, 900, 2400])]
    assert len(set(ash)) == 3
    assert all(0 < sum(v != 0 for v in frame) < 120 for frame in ash)


@test
def ice_reflections():
    check_winter_surface("camera 2432 320", 0.005)


@test
def drifting_snow():
    check_winter_surface("camera 1600 880", 0.40, width=200)  # Snow between creep and cliffs.


def check_winter_surface(camera, max_fraction, width=602):
    # Clear ice and open snow in The Quest for Uraj.
    root = os.environ.get("OPENBW_DATA", os.path.join(MAC, "../nintendo3ds/local-data/3ds/openbw"))
    path = os.path.abspath(os.path.join(root, "campaign/expprotoss04.chk"))
    for hd in (0, 1):
        with tempfile.TemporaryDirectory() as tmp:
            with open(os.path.join(tmp, "settings.txt"), "w") as settings:
                settings.write(f"hd_effects {hd}\nweather_effects 0\n")
            shots = [os.path.join(tmp, f"ice{i}.bmp") for i in range(5)]
            script = ["wait 15", "chat black sheep wall", "wait 10", camera]
            for shot in shots:
                script.extend(["wait 20", "shot "+shot])
            run(script, args=["--map", path, "--race", "t"], env={"OPENBW_TEST_PROFILE": tmp})
            frames = [terrain_channel(shot, 0, width) for shot in shots]
            if not hd:
                static = frames[0]
                assert len(set(frames)) == 1
            else:
                assert len(set(frames)) >= 3
                for frame in frames:
                    assert all(x >= y for x, y in zip(frame, static))
                    assert sum(x != y for x, y in zip(frame, static)) < len(frame)*max_fraction


@test
def desert_sand():
    # Open dunes east of the map, excluding the HUD, pointer and minerals.
    root = os.environ.get("OPENBW_DATA", os.path.join(MAC, "../nintendo3ds/local-data/3ds/openbw"))
    path = os.path.abspath(os.path.join(root, "campaign/expterran04.chk"))

    for hd in (0, 1):
        with tempfile.TemporaryDirectory() as tmp:
            with open(os.path.join(tmp, "settings.txt"), "w") as settings:
                settings.write(f"hd_effects {hd}\nweather_effects 0\n")
            a, b = [os.path.join(tmp, name+".bmp") for name in ("early", "late")]
            run(["wait 15", "chat black sheep wall", "wait 10", "camera 3648 3744",
                 "wait 20", "shot "+a, "wait 40", "shot "+b],
                args=["--map", path, "--race", "t"], env={"OPENBW_TEST_PROFILE": tmp})
            first, last = terrain_channel(a, 1), terrain_channel(b, 1)
            if not hd:
                assert first == last
                static = first
            else:
                changed = sum(x != y for x, y in zip(first, last))
                assert 0.005 < changed/len(first) < 0.25
                for frame in (first, last):
                    assert all(0 <= x-y < 40 for x, y in zip(frame, static))


@test
def hd_creep_motion():
    # A clear patch crossing several tile boundaries in the demo, away from
    # units, animated structures, water, and the burning depot.
    def patch(path):
        with open(path, "rb") as f:
            bmp = f.read()
        offset, = struct.unpack_from("<I", bmp, 10)
        assert struct.unpack_from("<ii", bmp, 18) == (640, 480)
        return [bmp[offset+4*((479-y)*640+x)+1]
                for y in range(149, 207) for x in range(382, 472)]

    for hd in (0, 1):
        with tempfile.TemporaryDirectory() as tmp:
            with open(os.path.join(tmp, "settings.txt"), "w") as settings:
                settings.write(f"hd_effects {hd}\nweather_effects 0\n")
            a, b = [os.path.join(tmp, name+".bmp") for name in ("early", "late")]
            run(["wait 15", "shot "+a, "wait 30", "shot "+b],
                args=["--map", "HD Effects.chk", "--race", "t"],
                env={"OPENBW_TEST_PROFILE": tmp})
            diff = [abs(x-y) for x, y in zip(patch(a), patch(b))]
            if hd:
                # At ~0.5 s the original subpixel motion averaged 0.9 levels,
                # Calm about 2, and the faster Flow version about 5.8.
                assert 1.2 < sum(diff)/len(diff) < 4.5, sum(diff)/len(diff)
                # Check both sides of world tile boundaries, not only centres.
                for column in (1, 2, 33, 34, 65, 66):
                    assert any(diff[column::90])
            else:
                assert not any(diff)


@test
def hd_effects_showcase():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        out = run(["key space", "wait 40", "menu 7", "wait 48", "key h", "key d",
                   "wait 8", "key Return", "wait 45", "hp 109", "hp 131", "hp 156",
                   "key F10", "click 320 210", "wait 32", "click 360 59", "wait 30",
                   "click 320 249", "click 320 294", "click 330 420", "wait 25", "key Escape", "wait 25",
                   "screen"], args=[], env=env)
        for unit in (109, 131, 156):
            assert lines(out, "hp type=%d " % unit), out
        assert "screen 9 " in out, out
        with open(os.path.join(tmp, "settings.txt")) as settings:
            prefs = settings.read()
            assert "hd_effects 0" in prefs and "weather_effects 0" in prefs


@test
def map_search_favorites():
    out = run(["key space", "wait 40", "menu 7", "wait 48"] +
              ["key " + c for c in "temple"] +
              ["key F1", "key F2", "key F3", "key Return", "wait 42", "screen"], args=[])
    assert "first=Start" in out, out


@test
def rules_save_rematch():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        init = ["key space", "wait 40", "menu 7", "wait 48"]
        out = run(init + ["click 310 421", "wait 40", "click 420 55",
                          "click 380 126", "click 380 176", "click 380 180", "click 380 230",
                          "click 380 230", "click 380 282", "click 310 421", "wait 110",
                          "save 1", "load 1", "wait 10", "replay 1", "wait 120", "replaystate"],
                  args=[], env=env)
        assert "replaystate ready=1 finished=1" in out, out
        with open(os.path.join(tmp, "last-custom.txt")) as settings:
            values = settings.read().split()
            assert values[-3:] == ["1", "1", "1"], values
        out = run(init + ["key F4", "wait 45", "screen"], args=[], env=env)
        assert "first=Start" in out, out


@test
def contextual_command_key():
    with tempfile.TemporaryDirectory() as tmp:
        # Train SCV -> X, without changing the Stop command.
        with open(os.path.join(tmp, "mac-hotkeys.txt"), "w") as keys:
            keys.write(f"{-((3 << 16) | 7)} {ord('x')}\n")
        out = run(["wait 10", CAMERA, "click 320 157", "move 520 370", "tooltip"],
                  env={"OPENBW_TEST_PROFILE": tmp})
        assert "SCV" in out and "(X)" in out, out


@test
def hud_tooltips():
    def tips(race, script):
        out = run(["wait 2", CAMERA] + script, args=["--map", MAP, "--race", race])
        return lines(out, "tooltip")

    starport, = tips("t", ["click 344 216", "key v", "move 566 370", "tooltip"])
    assert starport == "tooltip [Starport Requires:] [    Factory]", starport

    lair, drone, before, after = tips("z", ["click 320 157", "move 565 370", "tooltip",
        "press Larva", "move 520 370", "tooltip", "move 520 410", "tooltip",
        "chat show me the money", "wait 5", "tooltip"])
    assert lair == "tooltip [Lair Requires:] [    Spawning Pool]", lair
    assert drone == "tooltip [Drone  (D)] cost0=50 cost2=1", drone
    assert before == after == "tooltip [Hydralisk Requires:] [    Hydralisk Den]", (before,after)
    pair, = tips("z", ["chat show me the money", "chat operation cwal", "click 344 216",
        "key b", "press Spawning Pool", "click 210 200", "wait 250", "click 320 157",
        "press Larva", "move 565 371", "tooltip"])
    assert "Zergling pair" in pair and pair.endswith("cost0=50 cost2=1"), pair

    full, supply = tips("p", ["chat show me the money", "chat operation cwal", "click 320 157"] +
                        ["key p"] * 5 + ["move 520 370", "tooltip", "wait 210", "tooltip"])
    assert "[Production queue full]" in full and "busy" not in full, full
    assert supply == "tooltip [Probe  (P)] cost0=50 cost2=1", supply


@test
def morph_does_not_trigger_attack():
    for commands, result in [
        (["click 320 157", "press Larva", "press Drone"], 41),
        (["click 344 216", "key b", "press Spawning Pool", "click 210 200"], 142)
    ]:
        out = run(["wait 2", CAMERA, "chat show me the money", "chat operation cwal"] +
                  commands + ["wait 250", "hp "+str(result), "alert", "damage "+str(result), "wait 4", "alert"],
                  args=["--map", MAP, "--race", "z"], env={"OPENBW_SOUND_LOG":"1"})
        assert len(lines(out,"hp type=")) == (7 if result==41 else 1), out
        before, hit = lines(out,"alert")
        assert field(before,"frame")==0 and field(hit,"frame")>0, out
        assert [s for s in lines(out,"sound") if s in ("sound 117","sound 120")] == [
            "sound 120" if result==41 else "sound 117"], out


@test
def hud_queue_and_buttons():
    for race in ("t", "p"):
        # Click the first command button six times, remove the last slot,
        # then remove the active unit and toggle terrain via button and Tab.
        script = ["wait 10", CAMERA, "chat show me the money", "click 320 157"]
        script += ["click 523 375", "wait 3"] * 6
        out = run(script + ["hud", "click 375 456", "hud", "click 254 419", "hud",
                            "click 103 332", "hud", "click 30 334", "hud", "key Tab", "hud", "click 445 395",
                            "wait 25", "screen"], args=["--map", MAP, "--race", race])
        states = lines(out, "hud")
        assert [field(l, "queue") for l in states] == [5, 4, 3, 3, 3, 3], out
        assert [field(l, "terrain") for l in states] == [1, 1, 1, 1, 0, 1], out
        assert "first=Return to Game" in out, out


@test
def hud_construction():
    for race, name, site in (("t", "Refinery", "82 144"), ("z", "Extractor", "82 144"),
                             ("p", "Pylon", "450 250")):
        out = run(["wait 2", CAMERA, "chat show me the money", "click 344 216",
                   "key b", "press " + name, "hud", "click " + site, "wait 160",
                   "click " + site, "hud", "wait 80", "hud"],
                  args=["--map", MAP, "--race", race])
        states = lines(out, "hud")
        assert [field(l, "placing") for l in states] == [1, 0, 0], out
        assert 0 < field(states[1], "hp") < field(states[2], "hp"), out
        if race == "p":
            assert 0 < field(states[1], "shields") < field(states[2], "shields"), out


@test
def hatchery_group_morph():
    for funds, expected in [([],1), (["chat show me the money"],3)]:
        out = run(["wait 2", CAMERA] + funds + ["click 320 157", "press Larva", "orders",
                  "key d", "wait 35", "orders", "card", "click 615 455", "wait 10", "hp 36"],
                  args=["--map", MAP, "--race", "z"])
        larvae, eggs = lines(out,"orders")
        assert larvae.count("35:")==3 and eggs.count("36:")==expected, out
        assert "Cancel Morph" in lines(out,"card")[0] and not lines(out,"hp type=36 "), out


@test
def hud_egg():
    out = run(["wait 10", CAMERA, "click 320 157", "press Larva", "press Drone",
               "wait 50", "card", "hp 36", "click 615 455", "wait 15", "card", "hp 36"],
              args=["--map", MAP, "--race", "z"])
    cards = lines(out, "card")
    assert "Cancel Morph" in cards[0] and "Move" not in cards[0], out
    # Cancelling removes the egg and clears selection.
    assert cards[1].strip() == "card" and len(lines(out, "hp type=36 ")) == 1, out


@test
def hud_landing():
    out = run(["wait 10", CAMERA, "click 320 157", "press Lift off", "wait 100",
               "press Land", "hud", "click 343 40", "hud", "click 479 245", "hud"])
    assert [field(l, "placing") for l in lines(out, "hud")] == [1, 1, 0], out


@test
def eight_player_custom_game():
    with tempfile.TemporaryDirectory() as tmp:
        # Filter for eight starts, choose The Hunters and give the last AI red.
        out = run(["key space", "wait 40", "menu 7", "wait 48", "click 190 111",
                   "click 200 285", "key End", "click 310 421", "wait 40",
                   "click 510 59",
                   "click 490 302", "click 490 134", "click 310 421", "wait 150",
                   "sides", "save 0", "load 0", "wait 15", "sides", "replay 0",
                   "wait 300", "replaystate"], args=[], env={"OPENBW_TEST_PROFILE": tmp})
        assert out.count("sides ai=7 bases=8 color7=0") == 2, out
        assert "replaystate ready=1 finished=1" in out, out


@test
def custom_off_slot():
    with tempfile.TemporaryDirectory() as tmp:
        # Close the first computer, leaving later slots active.
        out = run(["key space", "wait 40", "menu 7", "wait 48", "click 190 111",
                   "click 200 285", "key End", "click 310 421", "wait 40",
                   "click 300 122", "click 300 231", "click 310 421", "wait 120",
                   "sides"], args=[], env={"OPENBW_TEST_PROFILE": tmp})
        assert "sides ai=6 bases=7" in out, out


@test
def custom_lobby_and_preview():
    with tempfile.TemporaryDirectory() as tmp:
        # Navigate from Astral Balance to Ice Mountain in the original BW map set.
        script = ["key space", "wait 40", "menu 7", "wait 48"] + ["key Down"] * 13
        script += ["click 320 421", "wait 40", "screen", "click 540 421", "wait 40", "screen",
                   "click 320 421", "wait 40",
                   "click 520 122", "click 520 151", "click 510 59", "click 344 122",
                   "click 344 151", "click 498 192", "click 498 321", "click 310 421",
                   "wait 30", "screen", "save 0", "chat black sheep wall", "wait 15",
                   "save 1", "load 0", "wait 12", "screen"]
        out = run(script, args=[], env={"OPENBW_TEST_PROFILE": tmp})
        screens = lines(out, "screen")
        assert "first=Start" in screens[0] and "first=Next" in screens[1], out
        assert [x.split()[1] for x in screens[2:]] == ["9", "9"], out
        path = os.path.join(tmp, "saves", "slot1.ob3")
        with open(path, "rb") as f:
            fields = struct.unpack("<8x27i", f.read(116))
        assert fields[20] in (0, 1, 2) and fields[21:24] == (0, 0, 1), fields
        assert fields[25:27] == (0, 1), fields
        with open(path + ".mini", "rb") as f:
            fog = f.read()
        with open(os.path.join(tmp, "saves", "slot2.ob3.mini"), "rb") as f:
            revealed = f.read()
        assert struct.unpack_from("<3I", fog, 12) == (5, 1, 2)
        assert len(fog) == len(revealed) == 24 + 128 * 128 * 4
        assert sum(a != b for a, b in zip(fog[24:], revealed[24:])) > 1000


@test
def campaign_intro():
    # The second card opens Wasteland. Advance the story, the location card, then the briefing.
    out = run(["key space", "wait 40", "menu 0", "wait 45", "click 410 150", "wait 30",
               "click 320 422", "wait 20", "screen", "click 320 220", "screen", "key space", "screen",
               "key Return", "wait 3", "screen"], args=[])
    assert [line.split()[1] for line in lines(out, "screen")] == ["15", "16", "8", "9"], out
    out = run(["wait 5", "key space","wait 590", "screen", "wait 25", "screen", "wait 35", "screen"], args=["--campaign", "0"])
    assert [line.split()[1] for line in lines(out, "screen")] == ["16", "16", "8"], out
    for mission in (1, 2, 5, 6):
        out = run(["wait 5", "screen", "click 320 240", "screen", "key space", "screen"], args=["--campaign", str(mission)])
        assert [line.split()[1] for line in lines(out, "screen")] == ["15", "16", "8"], out


@test
def campaign_ambush():
    # Into the Flames. Walk the starting Zealots north into the three
    # buried Zerglings. They must engage without a detector or an attack order.
    out = run(["wait 8", "key space", "key space", "key Return", "wait 30",
               "camera 620 710", "drag 290 120 368 200", "orders",
               "camera 600 170", "rclick 307 180", "wait 260", "hp 65"],
              args=["--campaign", "8"])
    assert lines(out, "orders")[0].count("65:") == 4, out
    hp = [int(line.split()[2].split("/")[0]) for line in lines(out, "hp type=65 ")]
    assert hp and min(hp) < 100, out


@test
def briefing_controls():
    # The transcript advances without launching. Start stays on the centered planet.
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, "settings.txt"), "w") as f:
            f.write("wide 1\n")
        out = run(["wait 8", "key space", "key space", "click 430 235", "screen",
                   "click 649 389", "screen"], args=["--campaign", "0"],
                  env={"OPENBW_TEST_PROFILE": tmp})
        assert [line.split()[1] for line in lines(out, "screen")] == ["8", "9"], out
    for mission in (3, 4, 5):
        out = run(["wait 5", "key space", "key space", "click 540 430", "screen", "click 374 418", "screen"],
                  args=["--campaign", str(mission)])
        assert [line.split()[1] for line in lines(out, "screen")] == ["8", "1"], out
        assert "screen 8 items=2 first=Start" in out, out


@test
def game_dialogs():
    out = run(["wait 8", "key space", "key space", "key Return", "wait 15", "key F10",
               "screen", "click 320 146", "wait 35", "screen", "click 332 404", "wait 25",
               "screen", "click 412 305", "wait 35", "screen", "click 495 404", "wait 25", "screen",
               "click 320 248", "screen", "click 320 381", "screen", "click 320 282",
               "screen", "click 320 327", "screen", "click 320 362", "screen"],
              args=["--campaign", "3"])
    assert [int(line.split()[1]) for line in lines(out, "screen")] == [10, 4, 11, 4, 10, 12, 10, 13, 10, 9], out
    out = run(["wait 6", "chat there is no cow level", "wait 120", "screen",
               "click 509 414", "wait 18", "screen"])
    assert [int(line.split()[1]) for line in lines(out, "screen")] == [14, 1], out


@test
def custom_surrender_immediate():
    out = run(["wait 6", "key F10", "click 320 248", "screen", "click 320 221",
               "screen", "result", "wait 35", "click 509 414", "wait 25", "screen"])
    assert [int(l.split()[1]) for l in lines(out, "screen")] == [13, 14, 1], out
    assert "screen 14 items=2 first=Save replay" in out, out
    assert field(lines(out, "result")[-1], "winner") > 0, out


@test
def compact_loaded_game_menu():
    out = run(["wait 6", "save 0", "load 0", "wait 30", "key F10",
               "click 320 282", "screen", "click 320 248", "screen",
               "click 320 288", "screen", "click 320 328", "screen",
               "key F10", "click 320 248", "click 320 180", "screen"])
    assert [int(l.split()[1]) for l in lines(out, "screen")] == [10, 13, 10, 9, 14], out


@test
def campaign_result_buttons():
    for command in ("there is no cow level", "game over man"):
        with tempfile.TemporaryDirectory() as tmp:
            out = run(["wait 8", "key space", "key space", "key Return", "wait 20",
                       "chat " + command, "wait 115", "screen", "click 509 414", "wait 24", "screen"],
                      args=["--campaign", "0"], env={"OPENBW_TEST_PROFILE": tmp})
            assert "screen 14 items=2 first=Save replay" in out, out
            assert "screen 15 " in out, out
            assert os.path.exists(os.path.join(tmp, "campaign.txt")) == (command == "there is no cow level"), out


@test
def replay_preferences():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        finish = ["wait 6", "chat there is no cow level", "wait 115", "screen"]
        directory = os.path.join(tmp, "replays")
        out = run(finish, env=env)
        assert "screen 14 items=2 first=Save replay" in out, out
        assert not os.path.exists(directory) and not os.path.exists(os.path.join(tmp, "session.ob3"))
        out = run(finish + ["click 301 414", "click 301 414", "click 509 414",
                            "wait 50", "menucmd 5", "wait 32", "key Return", "wait 160",
                            "replaystate"], env=env)
        assert len(os.listdir(directory)) == 1 and "replaystate ready=1 finished=1" in out, out
        options = ["key space", "wait 35", "menu 8", "wait 48", "click 540 59", "click 306 225"]
        run(options + ["click 501 420", "wait 24"], args=[], env=env)
        with open(os.path.join(tmp, "settings.txt")) as f:
            assert "auto_replay 0" in f.read()
        run(options + ["click 327 420", "wait 24"], args=[], env=env)
        out = run(["wait 6", "chat game over man", "wait 115", "screen", "click 301 414"], env=env)
        assert "first=Replay Saved" in out and len(os.listdir(directory)) == 2, out


@test
def widescreen_in_game():
    out = run(["wait 5", CAMERA, "drag 250 200 360 230", "shot /dev/null",
               "key F10", "click 320 210", "wait 32", "click 360 59", "click 320 168", "wait 30", "click 430 420", "wait 20", "click 430 328",
               "screen", "shot /dev/null", "click 427 150", "card"])
    before, after = lines(out, "shot")
    assert field(before, "sel") == field(after, "sel") == 4, out
    assert "screen 9 " in out and "Set rally point" in out, out


@test
def shift_click_adds_units():
    out = run(["wait 5", CAMERA, "click 344 216", "sclick 320 216", "sclick 296 216", "wait 2", "orders"])
    o = lines(out, "orders")[-1]
    assert o.count("7:") == 3, o


@test
def gather_mines_minerals():
    out = run(["wait 5", CAMERA, "drag 250 200 360 230", "gather", "wait 400", "shot /dev/null"])
    shot = lines(out, "shot")[-1]
    assert field(shot, "minerals") > 50, shot


@test
def flag_and_cloak():
    # Mount a private copy of the demo next to a temporary executable so the
    # installed map and any existing profiles remain untouched.
    import shutil
    with tempfile.TemporaryDirectory() as tmp:
        folder = os.path.join(tmp, "bin")
        art = os.path.join(folder, "menu-art")
        os.makedirs(art)
        exe = shutil.copy(APP, folder)
        frameworks = os.path.abspath(os.path.join(os.path.dirname(APP), "../Frameworks"))
        if os.path.isdir(frameworks):
            os.symlink(frameworks, os.path.join(tmp, "Frameworks"))
        for detector in (False, True):
            with open(os.path.join(MAC, "art", "HD-Effects.chk"), "rb") as f:
                data = bytearray(f.read())
            data[data.index(b"OWNR")+9] = 5
            size_at = data.index(b"UNIT")+4
            size, = struct.unpack_from("<I", data, size_at)
            end = size_at+4+size
            units = [(215, 400, 596, 0, 0), (61, 460, 566, 1, 0),
                     (84 if detector else 8, 400, 560, 0, int(not detector)),
                     (61, 680, 510, 0, 0)]
            for j, (kind, x, y, owner, flags) in enumerate(units):
                data[end:end] = struct.pack("<I6H4BI2H2I", size//36+j+1, x, y, kind, 0,
                                            flags, 18, owner, 100, 100, 100, 1500, 0, flags, 0, 0)
            struct.pack_into("<I", data, size_at, size+36*len(units))
            with open(os.path.join(art, "HD-Effects.chk"), "wb") as f:
                f.write(data)
            shot = os.path.join(tmp, f"cloak{detector}.bmp")
            out = run(["wait 6", "hp 215", "hp 61", "hp 8", "shot "+os.path.join(tmp, "start.bmp"),
                       "wait 35", "shot "+shot], args=["--map", "HD Effects.chk", "--race", "t"],
                      executable=exe)
            assert "hp type=215 " in out, out
            with open(shot, "rb") as f:
                bmp = f.read()
            offset, = struct.unpack_from("<I", bmp, 10)
            def region(x, y, w, h):
                return [bmp[i:i+3] for row in range(y, y+h)
                        for i in [offset+4*((479-row)*640+col) for col in range(x, x+w)]]
            assert sum(r > 120 and g < 45 and b < 45 for b, g, r in region(202, 228, 20, 20)) > 40
            blue = sum(b > r+12 for b, g, r in region(283, 169, 30, 31))
            assert (blue > 90) == detector, (detector, blue)


@test
def order_markers_and_rally():
    for hd in (0, 1):
        with tempfile.TemporaryDirectory() as tmp:
            with open(os.path.join(tmp, "settings.txt"), "w") as settings:
                settings.write(f"hd_effects {hd}\nweather_effects 0\n")
            paths = [os.path.join(tmp, f"order{i}.bmp") for i in range(5)]
            run(["wait 5", CAMERA, "click 344 216", "rclick 90 200", "shot "+paths[0],
                 "wait 3", "shot "+paths[1], "rclick 320 150", "shot "+paths[2],
                 "wait 40", "shot "+paths[3], "click 320 150", "press rally",
                 "click 90 200", "shot "+paths[4]], env={"OPENBW_TEST_PROFILE": tmp})

            def pixels(index, x, y, w, h):
                with open(paths[index], "rb") as f:
                    bmp = f.read()
                offset, = struct.unpack_from("<I", bmp, 10)
                assert struct.unpack_from("<ii", bmp, 18) == (640, 480)
                return [bmp[i:i+3] for row in range(y, y+h)
                        for i in [offset+4*((479-row)*640+col) for col in range(x, x+w)]]

            def green(index, *rect):
                return sum(g > 180 and r < 70 and b < 70 for b, g, r in pixels(index, *rect))

            ground = (71, 188, 38, 24)
            assert green(0, *ground) > 8 and green(3, *ground) == 0
            assert pixels(0, *ground) != pixels(1, *ground)
            # Check the two sides of the dashed ring, away from the pointer.
            for x in (232, 396):
                assert green(2, x, 140, 14, 44) > 10
                assert green(3, x, 140, 14, 44) == 0
            assert sum(min(c) > 165 for c in pixels(4, 104, 175, 89, 36)) > 12
            # The brackets pulse and fade; the cross in the middle always stays.
            assert sum(min(c) > 165 for c in pixels(4, *ground)) > 15


@test
def rally_button_sends_new_scv():
    out = run(["wait 5", CAMERA, "click 320 150", "card", "press rally", "click 100 300", "key s", "wait 700", "hp 7"])
    assert "Set rally point" in lines(out, "card")[-1], out
    assert (1796, 380) in scv_positions(out), scv_positions(out)


@test
def rally_clear_on_producer():
    out = run(["wait 5", CAMERA, "click 320 150", "press rally", "click 100 300",
               "press rally", "click 320 150", "key s", "wait 700", "hp 7"])
    positions = scv_positions(out)
    assert len(positions) == 5 and (1796, 380) not in positions, out


@test
def drone_build_has_no_training_queue():
    out = run(["wait 2", CAMERA, "chat show me the money", "click 344 216",
               "key b", "press Extractor", "click 82 144", "wait 8", "hud",
               "wait 160", "click 82 144", "hud"], args=["--map", MAP, "--race", "z"])
    drone, building = lines(out, "hud")
    assert field(drone, "hp") == 40 and field(building, "hp") > 40, out
    assert field(drone, "queue") == field(building, "queue") == 0, out


@test
def scv_repairs_on_right_click():
    out = run(["wait 2", CAMERA, "click 344 216", "damage 106", "wait 2", "hp 106", "rclick 320 160", "wait 20", "orders", "wait 200", "hp 106"],
              env={"OPENBW_SOUND_LOG": "1"})
    hp = [int(l.split()[2].split("/")[0]) for l in lines(out, "hp type=106")]
    assert ":34 " in lines(out, "orders")[-1] + " ", lines(out, "orders")   # Orders::Repair
    assert hp[-1] > hp[0], hp


@test
def save_places_are_remembered():
    with tempfile.TemporaryDirectory() as tmp:
        os.mkdir(os.path.join(tmp, "saves"))
        run(["wait 8", "menucmd 3", "wait 35", "key End", "key Return", "wait 25", "text Last", "key Return",
             "menucmd 3", "wait 35", "key Home", "key Return", "wait 25", "text First", "key Return"],
            env={"OPENBW_TEST_PROFILE": tmp})
        with open(os.path.join(tmp, "saves", "slots.txt")) as f:
            assert f.read() == "1 First\n10 Last\n"


@test
def continue_from_autosave():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        out = run(["wait 40", "autosave", "units"], env=env)
        frame = field(lines(out, "autosave")[0], "frame")
        assert frame and os.path.exists(os.path.join(tmp, "autosave.ob3")), out
        # Quitting saved again, so Continue opens that frame or a later one.
        out = run(["key space", "wait 60", "menu 10", "wait 60", "replaystate"], args=[], env=env)
        assert "ready=1" in out and field(lines(out, "replaystate")[0], "frame") >= frame, out
        # A finished match leaves nothing to continue.
        run(["wait 6", "chat there is no cow level", "wait 120", "result"], env=env)
        assert not os.path.exists(os.path.join(tmp, "autosave.ob3"))


@test
def leaving_the_window_pauses():
    out = run(["wait 10", "screen", "blur", "units", "wait 30", "units"])
    assert lines(out, "blur")[0] == "blur screen=10", out
    a, b = lines(out, "units")
    assert field(a, "frame") == field(b, "frame"), out


@test
def smooth_movement_between_steps():
    out = run(["wait 20", CAMERA, "drag 1 60 635 300", "rclick 560 60", "wait 30",
               "units", "part 0", "part 50", "part 100", "units"])
    sums = [line.rsplit("=", 1)[1] for line in lines(out, "part")]
    assert len(set(sums)) == 3, out
    assert field(lines(out, "units")[0], "sel_mean_x") > 0, out


@test
def exit_to_title_asks_first():
    out = run(["wait 8", "key space", "key space", "key Return", "wait 15", "key F10", "menu 5", "menu 1", "screen",
               "menu 1", "screen", "menu 1", "menu 0", "wait 5", "screen"], args=["--campaign", "0"])
    assert [line.split()[1] for line in lines(out, "screen")] == ["18", "13", "1"], out


@test
def lithuanian_interface_and_speech():
    with tempfile.TemporaryDirectory() as tmp:
        with open(os.path.join(tmp, "settings.txt"), "w") as f:
            f.write("lang 1\n")
        log = os.path.join(tmp, "texts.log")
        out = run(["wait 20", "key space", "wait 3", "key space", "wait 20", "lines", "menu 0", "wait 20",
                   "key F10", "menu 4", "wait 30"], args=["--campaign", "6"],
                  env={"OPENBW_TEST_PROFILE": tmp, "OPENBW_TEXT_LOG": log})
        with open(log, errors="replace") as f:
            texts = f.read()
        assert "UNTRANSLATED" not in texts, [l for l in texts.splitlines() if "UNTRANSLATED" in l][:3]
        assert "Raynor turi" in texts and "TERANAI #" in texts, texts[-800:]
        assert sum(l.endswith(" 1") for l in lines(out, "line")) >= 10, out


@test
def finer_text_and_panels():
    for scale, size in (("2", "1280x960"), ("3", "1920x1440")):
        with tempfile.TemporaryDirectory() as tmp:
            out = run(["wait 20", "key F10", "wait 60", "fine " + os.path.join(tmp, "a.bmp")], env={"OPENBW_SHARP": scale})
            line = lines(out, "fine")[0]
            assert size in line and field(line, "spots") > 20000, out


@test
def game_controller():
    out = run(["wait 30", CAMERA, "move 320 160", "pad a 1", "wait 2", "pad a 0", "wait 2", "pad dpright 1", "wait 2",
               "pad dpright 0", "pad a 1", "wait 2", "pad a 0", "wait 5", "hud", "pointer", "stick 0 0 100 0", "wait 40",
               "stick 0 0 0 0", "pointer", "pad start 1", "wait 2", "pad start 0", "pointer", "pad b 1", "wait 2", "pad b 0", "pointer"])
    assert field(lines(out, "hud")[0], "queue") == 1, out           # an SCV from the command card
    p = lines(out, "pointer")
    assert int(p[1].split("camera ")[1].split(",")[0]) > int(p[0].split("camera ")[1].split(",")[0]), out
    assert [field(x, "screen") for x in p] == [9, 9, 10, 9], out


@test
def under_attack_voice_and_ping():
    out = run(["wait 5", CAMERA, "damage 106", "wait 3", "alert"], env={"OPENBW_SOUND_LOG": "1"})
    assert "sound 118" in out, out                     # Terran "base under attack"
    a = lines(out, "alert")[-1]
    assert "at 2016,240" in a and field(a, "frame") > 0, a


@test
def unit_ready_and_building_done_voices():
    # Operation CWAL keeps the construction short: SCV, then a Supply Depot.
    out = run(["wait 2", CAMERA, "click 344 216", "ckey 1", "chat show me the money", "chat operation cwal", "click 320 150", "key s", "wait 60",
               "key 1", "key b", "key s", "click 100 300", "wait 400", "hp 109"],
              env={"OPENBW_SOUND_LOG": "1"})
    assert "sound 368" in out, "no SCV ready voice"
    assert lines(out, "hp type=109"), "depot not built"
    assert "sound 136" in out, "no construction complete voice"


@test
def right_click_engages_with_armed_units():
    out = run(["wait 5", "key space", "key space", "wait 200", "key Return", "wait 50", "drag 5 5 635 300", "rclick 600 100", "wait 3", "orders"],
              args=["--campaign", "1"])
    o = lines(out, "orders")[-1]
    assert "37:14" in o, o                              # zerglings attack-move
    assert "41:14" not in o, o                          # drones just move


@test
def shift_queue_waypoints():
    out = run(["wait 5", CAMERA, "drag 250 200 360 230", "rclick 60 250", "srclick 600 250", "wait 40", "units", "wait 300", "units"])
    u = lines(out, "units")
    first, later = field(u[0], "sel_mean_x"), field(u[1], "sel_mean_x")
    assert first < 2016 and later > 2100, u


@test
def ten_control_groups():
    out = run(["wait 5", CAMERA, "click 344 216", "ckey 7", "click 320 150", "key 7", "wait 2", "orders"])
    assert lines(out, "orders")[-1].startswith("orders 7:"), out


@test
def save_load_and_replay_match():
    # Loading and replaying both check the saved state digest themselves:
    # a mismatch leaves the engine unloaded with an error.
    out = run(["wait 5", CAMERA, "drag 250 200 360 230", "rclick 100 300", "srclick 500 250", "wait 150", "save 7",
               "load 7", "wait 3", "replaystate", "replay 7", "wait 400", "replaystate"])
    saved = field(lines(out, "save 7")[-1], "frame")
    loaded, replayed = lines(out, "replaystate")
    assert field(loaded, "ready") == 1 and field(loaded, "screen") == 9 and field(loaded, "frame") >= saved, loaded
    assert field(replayed, "ready") == 1 and field(replayed, "finished") == 1 and field(replayed, "frame") == saved, replayed


@test
def three_ds_a_button_engages_and_replays():
    # The 3DS A button (Engine::activate with engage) attack-moves armed
    # units; its own journal op keeps saves and replays exact.
    out = run(["wait 5", "key space", "key space", "wait 200", "key Return", "wait 50", "drag 5 5 635 300", "move 600 100", "activate 0 0 1", "wait 3", "orders",
               "save 6", "load 6", "wait 3", "replaystate", "replay 6", "wait 300", "replaystate"], args=["--campaign", "1"])
    assert "37:14" in lines(out, "orders")[-1], out
    loaded, replayed = lines(out, "replaystate")
    assert field(loaded, "ready") == 1 and field(loaded, "screen") == 9, loaded
    assert field(replayed, "ready") == 1 and field(replayed, "finished") == 1, replayed


@test
def rally_option_through_engine():
    # The 3DS menu path: perform the rally option code (kind 19) directly.
    out = run(["wait 5", CAMERA, "click 320 150", "perform 130000 1796 380", "key s", "wait 700", "hp 7"])
    assert "perform 1: Rally point set" in out, out
    assert (1796, 380) in scv_positions(out), scv_positions(out)


@test
def cheats():
    out = run(["wait 5", "chat show me the money", "shot /dev/null", "chat there is no cow level", "wait 120", "result"])
    assert field(lines(out, "shot")[-1], "minerals") == 10050, out
    assert "winner=0" in lines(out, "result")[-1], out


@test
def pause_from_menu_bar():
    out = run(["wait 5", "menucmd 2", "wait 20", "units", "wait 20", "units", "menucmd 2", "wait 20", "units"])
    u = lines(out, "units")
    assert field(u[0], "frame") == field(u[1], "frame") < field(u[2], "frame"), u


@test
def named_desktop_saves():
    with tempfile.TemporaryDirectory() as tmp:
        # The highlight starts on the latest save; the next place down is empty.
        new_save = ["menucmd 3","wait 35","key Down","key Return","wait 25"]
        out = run(["wait 8","key space","key space","key Return","wait 6",
                   *new_save,"text Alpha","key Return",*new_save,"key Return",
                   *new_save,"text Alpha","key Return","menucmd 4","wait 35","screen",
                   "key Return","wait 40","replaystate"], args=["--campaign","0"],
                  env={"OPENBW_TEST_PROFILE":tmp})
        files = os.listdir(os.path.join(tmp,"saves"))
        assert all(x+".ob3" in files for x in ("Alpha","Wasteland","Alpha (2)")), files
        assert "screen 4 items=4" in out and "replaystate ready=1" in out, out


@test
def overwrite_desktop_save():
    with tempfile.TemporaryDirectory() as tmp:
        picker = ["menucmd 3","wait 35","screen"]
        edit = ["click 115 165","click 329 404","wait 25"]
        out = run(["wait 8","key space","key space","key Return","wait 6",
                   *picker,"key Return","wait 25","text Alpha","key Return",
                   *picker,*edit,"key Return",
                   *picker,*edit,"click 478 225","text Cancelled","key Escape","wait 35",
                   *edit,"click 478 225","text Betax","key Backspace","key Return",
                   "menucmd 4","wait 35","screen","key Return","wait 40","replaystate"],
                  args=["--campaign","0"],env={"OPENBW_TEST_PROFILE":tmp})
        files = os.listdir(os.path.join(tmp,"saves"))
        assert [f for f in files if f.endswith(".ob3")] == ["Beta.ob3"], (files,out)
        assert "Alpha.ob3.bak" in files and "Alpha.ob3.mini" not in files, files
        assert out.count("screen 4 items=11") == 3 and "screen 4 items=2" in out and "replaystate ready=1" in out, out


@test
def worker_cards_and_mining():
    for race, basic, advanced in (("t","Bunker","Factory"),("p","Cybernetics Core","Robotics Facility"),("z","Creep Colony","Spire")):
        out = run(["wait 2", CAMERA, "click 344 216","orders","key b","card","key Escape","key v","card",
                   "wait 360","shot /dev/null"],args=["--map",MAP,"--race",race])
        first, second = lines(out,"card")
        assert "More" not in first+second and basic in first and advanced in second.split("]")[0], out
        assert ":85 hp=" in out and field(lines(out,"shot")[0],"minerals")>50, out


@test
def shift_build_save():
    out = run(["wait 2",CAMERA,"click 344 216","chat show me the money","chat operation cwal",
               "key b","press Supply Depot","sclick 100 300","sclick 250 300","key Escape",
               "wait 20","save 2","load 2","wait 460","hp 109","orders"])
    assert len(lines(out,"hp type=109"))==2, out


def main():
    verbose = "-v" in sys.argv
    only = sys.argv[sys.argv.index("-k") + 1] if "-k" in sys.argv else None
    if not os.path.exists(APP):
        print("build/openbw-mac is missing; run make first")
        return 1
    failed = 0
    for t in TESTS:
        if only and only not in t.__name__:
            continue
        try:
            t()
            print("PASS", t.__name__)
        except AssertionError as e:
            failed += 1
            print("FAIL", t.__name__, (str(e)[:400] if verbose else str(e)[:160]).replace("\n", " | "))
    print("%d failed" % failed if failed else "all passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
