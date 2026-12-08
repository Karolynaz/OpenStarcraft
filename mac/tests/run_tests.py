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
        e = dict(os.environ)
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
    # two tabs and the two chevrons; the chevron slides to episodes IV-VI.
    out = run(["wait 3", "key space", "wait 2", "screen", "titlepage", "menu 11", "wait 30", "titlepage",
               "menu 3", "wait 2", "screen", "key Escape", "wait 2", "menucmd 5", "wait 2", "screen"], args=[])
    s = lines(out, "screen")
    assert len(s) == 3, out
    assert s[0].startswith("screen 1 items=13 first=Terran"), s[0]
    p = lines(out, "titlepage")
    assert p[0].startswith("titlepage 0 pos=0.00"), p
    assert p[1].startswith("titlepage 1 pos=1.00"), p
    assert s[1].startswith("screen 2 "), s[1]          # Episode IV missions
    assert s[2].startswith("screen 5 "), s[2]          # Load Replay list (menu bar)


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
    out = run(["wait 200", "key Return", "wait 50", "drag 5 5 635 300", "rclick 600 100", "wait 3", "orders"],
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
    out = run(["wait 200", "key Return", "wait 50", "drag 5 5 635 300", "move 600 100", "activate 0 0 1", "wait 3", "orders",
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
