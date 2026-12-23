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


def run(script, args=None, env=None, timeout=240):
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "script.txt")
        with open(path, "w") as f:
            f.write("\n".join(script + ["quit"]) + "\n")
        cmd = [APP, "--screenshot", os.path.join(tmp, "x.bmp"), "--script", path]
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
        out = run(["key space", "wait 40", "click 540 410", "wait 48", "click 80 202", "click 300 168",
                   "click 195 249", "click 420 170", "text Vėjas", "key Return", "click 430 420",
                   "wait 40", "click 815 186", "wait 40", "titlepage",
                   "click 39 186", "wait 40", "titlepage", "click 180 140", "wait 45",
                   "screen", "click 645 422", "wait 20", "screen", "wait 40", "click 180 140",
                   "wait 45", "click 445 422", "wait 20", "screen"], args=[], env=env)
        assert "titlepage 1 pos=1.00" in out and "titlepage 0 pos=0.00" in out, out
        assert [line.split()[1] for line in lines(out, "screen")] == ["2", "1", "8"], out
        with open(os.path.join(tmp, "settings.txt")) as settings:
            assert "wide 1\nname Vėjas\n" in settings.read()
        # The extra width belongs to the metal arm, outside the Options hitbox.
        out = run(["key space", "wait 40", "click 808 376", "screen",
                   "click 650 411", "wait 20", "screen", "key Escape", "wait 40",
                   "click 785 35", "screen"], args=[], env=env)
        assert [line.split()[1] for line in lines(out, "screen")] == ["1", "6"], out


@test
def options_sliders():
    with tempfile.TemporaryDirectory() as tmp:
        env = {"OPENBW_TEST_PROFILE": tmp}
        run(["key space", "wait 40", "menu 8", "wait 24", "drag 566 138 208 138",
             "click 566 228", "click 208 318", "click 78 161", "drag 208 138 566 138",
             "click 208 228", "key Escape"], args=[], env=env)
        run(["key space", "wait 40", "menu 8", "wait 24", "key Escape"], args=[], env=env)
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
                   "panel", "wait 35", "panel", "click 100 165", "panel", "key End",
                   "panel", "click 410 106", "panel", "drag 410 288 410 120", "panel",
                   "drag 410 122 410 370", "panel", "click 540 422", "wait 20",
                   "screen", "wait 30", "menu 6", "wait 48", "key End", "click 310 422",
                   "wait 22", "screen"], args=[], env=env)
        panels = lines(out, "panel ")
        assert 0 < field(panels[0], "shift") < field(panels[1], "shift"), out
        assert field(panels[2], "shift") == 0 and field(panels[3], "first") == 1, out
        assert field(panels[4], "first") == 7 and field(panels[4], "scroll") == 3, out
        assert field(panels[5], "scroll") == 2, out
        assert [field(panel, "scroll") for panel in panels[6:]] == [0, 3], out
        assert [x.split()[1] for x in lines(out, "screen")] == ["1", "9"], out


@test
def eight_player_custom_game():
    with tempfile.TemporaryDirectory() as tmp:
        # Filter for eight starts, choose The Hunters and give the last AI red.
        out = run(["key space", "wait 40", "menu 7", "wait 48", "click 190 55",
                   "click 200 222", "key End", "click 310 421", "wait 40",
                   "click 440 121", "click 440 266", "click 90 163",
                   "click 490 369", "click 490 205", "click 310 421", "wait 150",
                   "sides", "save 0", "load 0", "wait 15", "sides", "replay 0",
                   "wait 300", "replaystate"], args=[], env={"OPENBW_TEST_PROFILE": tmp})
        assert out.count("sides ai=7 bases=8 color7=0") == 2, out
        assert "replaystate ready=1 finished=1" in out, out


@test
def custom_lobby_and_preview():
    with tempfile.TemporaryDirectory() as tmp:
        # Navigate from Astral Balance to Ice Mountain in the original BW map set.
        script = ["key space", "wait 40", "menu 7", "wait 48"] + ["key Down"] * 13
        script += ["click 320 421", "wait 40", "screen", "click 540 421", "wait 40", "screen",
                   "click 320 421", "wait 40", "click 405 118", "click 405 164",
                   "click 520 254", "click 520 281", "click 84 163", "click 344 253",
                   "click 344 95", "click 498 199", "click 498 325", "click 310 421",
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
    # The second card opens Wasteland. Advance the location card, the story, then the briefing.
    out = run(["key space", "wait 40", "menu 0", "wait 45", "click 410 150", "wait 30",
               "click 320 422", "wait 20", "screen", "click 320 220", "screen", "key space", "screen",
               "key Return", "wait 3", "screen"], args=[])
    assert [line.split()[1] for line in lines(out, "screen")] == ["16", "15", "8", "9"], out
    out = run(["wait 590", "screen", "wait 25", "screen", "wait 35", "screen"], args=["--campaign", "0"])
    assert [line.split()[1] for line in lines(out, "screen")] == ["16", "16", "15"], out
    for mission in (1, 2, 5, 6):
        out = run(["wait 5", "screen", "click 320 240", "screen", "key space", "screen"], args=["--campaign", str(mission)])
        assert [line.split()[1] for line in lines(out, "screen")] == ["16", "15", "8"], out


@test
def briefing_controls():
    for mission in (3, 4, 5):
        out = run(["wait 5", "key space", "key space", "click 540 430", "screen", "click 374 418", "screen"],
                  args=["--campaign", str(mission)])
        assert [line.split()[1] for line in lines(out, "screen")] == ["8", "1"], out
        assert "screen 8 items=2 first=Start" in out, out


@test
def widescreen_in_game():
    out = run(["wait 5", CAMERA, "drag 250 200 360 230", "shot /dev/null",
               "key F10", "click 320 210", "click 80 205", "click 320 168", "wait 30", "click 430 420", "wait 20", "click 430 359",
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
def rally_button_sends_new_scv():
    out = run(["wait 5", CAMERA, "click 320 150", "card", "press rally", "click 100 300", "key s", "wait 700", "hp 7"])
    assert "Set rally point" in lines(out, "card")[-1], out
    assert (1796, 380) in scv_positions(out), scv_positions(out)


@test
def scv_repairs_on_right_click():
    out = run(["wait 5", CAMERA, "damage 106", "wait 2", "hp 106", "click 344 216", "rclick 320 160", "wait 20", "orders", "wait 200", "hp 106"],
              env={"OPENBW_SOUND_LOG": "1"})
    hp = [int(l.split()[2].split("/")[0]) for l in lines(out, "hp type=106")]
    assert ":34 " in lines(out, "orders")[-1] + " ", lines(out, "orders")   # Orders::Repair
    assert hp[-1] > hp[0], hp


@test
def under_attack_voice_and_ping():
    out = run(["wait 5", CAMERA, "damage 106", "wait 3", "alert"], env={"OPENBW_SOUND_LOG": "1"})
    assert "sound 118" in out, out                     # Terran "base under attack"
    a = lines(out, "alert")[-1]
    assert "at 2016,240" in a and field(a, "frame") > 0, a


@test
def unit_ready_and_building_done_voices():
    # Operation CWAL keeps the construction short: SCV, then a Supply Depot.
    out = run(["wait 5", "chat show me the money", "chat operation cwal", CAMERA, "click 320 150", "key s", "wait 60",
               "click 344 216", "key b", "key s", "click 100 300", "wait 400", "hp 109"],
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
