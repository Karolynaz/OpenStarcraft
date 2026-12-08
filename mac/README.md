# OpenBW for macOS

A desktop client for the port engine in `nintendo3ds/` (campaigns, computer
opponents, save games). The game screen follows the original 640x480 PC
layout: the map view, the race console, the minimap, selection wireframes,
the unit portrait and the 3x3 command card. The window scales to any size and
keeps the 4:3 picture.

## Build

Requires Xcode command line tools and SDL2 (`brew install sdl2`).

```bash
make -C mac
```

```bash
make -C mac app
```

`make app` writes `mac/build/OpenBW.app`, with SDL bundled and an icon cut from
the title art in your own data. `make app BUNDLE_DATA=1` also copies the game
data into the app so it can be moved to another Mac.

Homebrew's SDL2 is Apple Silicon only. For an app that also runs on Intel
Macs, take `SDL2.framework` from the official SDL2 release disk image
(`SDL2-2.x.y.dmg` from github.com/libsdl-org/SDL) and run:

```bash
make -C mac universal SDL2_FRAMEWORK=/path/to/SDL2.framework
```

This writes `mac/build/OpenBW-universal.app` (tested with SDL2 2.32.10, on
Apple Silicon and under Rosetta).

`make -C mac 3ds-sounds` adds the voices this client plays (advisor,
ready, annoyed lines) to the 3DS shared bank `audio/effects-all.bin` from
your own MPQs, keeping the original as `effects-all.bin.orig`; copy the new
bank and its `.json` to the 3DS SD card.

`make -C mac figures` makes the title menu figurines at full size
(`ui/figures.bin` in the data folder) from the race videos on your discs: it
needs ffmpeg and the folder holding `StarCraft.mpq` and `BroodWar.mpq`
(`DISCS=...`, default `../data files`). Without it the menu uses the smaller
3DS copies in `ui/animations.bin`.

`make -C mac test` runs the headless gameplay checks in `tests/run_tests.py`
(selection, orders, rally, repair, alerts, voices, saves, replays, cheats).

## Game data

The client uses the same prepared data folder as the 3DS build
(`nintendo3ds/local-data/3ds/openbw`: `StarDat.mpq`, `BrooDat.mpq`,
`Patch_rt.mpq`, plus `campaign/`, `audio/`, `portraits/` and `maps/`). It looks
in this order:

1. `--data <folder>` or the `OPENBW_DATA` environment variable
2. `OpenBW.app/Contents/Resources/openbw` (with `BUNDLE_DATA=1`)
3. an `openbw` folder next to `OpenBW.app`
4. the repository's `nintendo3ds/local-data/3ds/openbw` (development builds)
5. `~/Library/Application Support/OpenBW/OpenBW/data`

Save games, campaign progress and settings are stored in
`~/Library/Application Support/OpenBW/OpenBW/`.

## Controls

| Input | Action |
|---|---|
| Left click / drag | Select a unit / box-select |
| Double click or Cmd/Ctrl+click | Select all units of that type on screen |
| Shift+click / Shift+drag | Add a unit to the selection or remove it / add a box of units |
| Click / Shift+click a wireframe in the group panel | Select only that unit / drop it from the group |
| Right click | Move, attack, gather, repair (SCV on a damaged Terran building or machine), load; on a building it sets the rally point. On open ground armed units attack-move: they stop to fight enemies they meet (the Move button still walks past them) |
| Set Rally Point button (R) | On buildings that train units: click the spot or unit new units go to |
| Shift + right click or a targeted button | Queue the order after the current ones (waypoints) |
| Command card or its hotkey | Train, build, research, abilities; workers have Repair, Gather and Return Cargo, other units Patrol and Hold Position (hover shows the hotkey) |
| Esc / right click | Cancel targeting or building placement |
| Ctrl+0-9 / 0-9 (twice) | Assign / select (and centre on) one of ten control groups |
| Arrow keys, screen edge, minimap | Scroll the view |
| Space | Centre on the last attack (red ping on the minimap) |
| Enter | Message line; the original single-player cheats work there (`show me the money`, `black sheep wall`, `operation cwal`, `power overwhelming`, `something for nothing`, `there is no cow level`, `game over man`) |
| +/- | Game speed |
| F10 or Esc | Game menu: save, load, options, objectives, end mission |

The menu bar has a Game menu (game menu, pause, save, load, watch replay,
speed, options) and a View menu (smooth, sharp or whole-multiple scaling,
mute). The scaling choice is also in Options.

## Replays

Every save and the recording of the last game (`session.ob3`) hold the match
from its start. Game > Watch Replay in the menu bar plays one back: P or Space pauses, +/- change the speed, Esc leaves.


## Sound

Unit voices vary between their lines, and a unit clicked again and again
answers with its annoyed lines. Trying to build without enough minerals, gas
or supply plays the race advisor. Finished units say their ready line, a
finished Terran building gets the SCV's construction-complete line (other
races' buildings their own sound), research and upgrades get the advisor,
and attacks on your units or buildings play the advisor's warning (at most
every ten seconds) with a ping on the minimap. Sounds that the prepared 3DS banks leave
out are read from the WAV files in the MPQs.

## Command-line options

`--map <file.scm>` and `--race t|z|p` start a custom game directly,
`--campaign <index>` opens a mission briefing, `--load <save>` restores a save,
`--fullscreen`, `--mute`. Tests use `--screenshot <file.bmp> --frames N` (no
window) and `--script <file>` (one scripted input per frame; see `main.cpp`).

## Known differences from the original

- Text uses a pixel-edged Helvetica with the original shading and drop
  shadow: the FNT fonts in these MPQs use an encoded format the client does
  not decode.
- The title menu is new and drawn by code (it adapts to the canvas size):
  Singleplayer/Multiplayer tabs, the six campaign episodes as the original
  animated race figures on pedestals (three at a time; the arrow at the side
  slides to the other three; arrow keys, Tab and Page Up/Down work too), and
  Load, Play Custom and Options. Options > Language switches it between
  English and Lithuanian; the rest of the game is still in English.
- The Create Game screen follows the original layout (`rez\\glucustm.bin`);
  its panels missing from these MPQs are drawn as plain frames. Other menus
  are simple lists.
- Command hotkeys come from `stat_txt.tbl` where a button text matches; the
  rest use the first free letter of the name.
- There is no multiplayer.
- Cheats that the engine does not model (`food for thought`, `the
  gathering`, `medieval man`, `modify the phase variance`, `staying alive`)
  are not available. `power overwhelming` restores your units every frame
  rather than blocking damage, so one huge hit can still kill.
- Saves and replays carry newer journal entries (attack-move on right-click
  or A, cheats); 3DS builds older than these changes cannot read them. The
  current 3DS build reads them and still reads older saves unchanged.
