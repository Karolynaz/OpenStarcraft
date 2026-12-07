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
| Right click | Move, attack, gather, repair, load (context order); on a building it sets the rally point |
| Shift + right click or a targeted button | Queue the order after the current ones (waypoints) |
| Command card or its hotkey | Train, build, research, abilities; workers have Repair, Gather and Return Cargo, other units Patrol and Hold Position (hover shows the hotkey) |
| Esc / right click | Cancel targeting or building placement |
| Ctrl+0-9 / 0-9 (twice) | Assign / select (and centre on) one of ten control groups |
| Arrow keys, screen edge, minimap | Scroll the view |
| F10 or Esc | Game menu: save, load, options, objectives, end mission |

## Sound

Unit voices vary between their lines, and a unit clicked again and again
answers with its annoyed lines. Trying to build without enough minerals, gas
or supply plays the race advisor. Sounds that the prepared 3DS banks leave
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
- The main menu, the race selection and the Create Game screen follow the
  original layouts (`rez\\*.bin`) and panels. Their animated pictures are
  videos that are not in these MPQs, and the Create Game panels missing from
  them are drawn as plain frames. Other menus are simple lists.
- Command hotkeys come from `stat_txt.tbl` where a button text matches; the
  rest use the first free letter of the name.
- There is no multiplayer.
