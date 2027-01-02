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

### Soundtrack

The Mac build imports the music from your own `StarCraft.mpq` and
`BroodWar.mpq` in the repository's `data files` directory. For another
location run `make -C mac music DISCS="/path/to/discs"`. The 23 distinct
recordings live in `mac/build/music`. Keep that directory beside the local
app or use `BUNDLE_DATA=1` for a personal copy. With no imported soundtrack,
the client falls back to the nine prepared race tracks.

The main menu uses `title`. Each race has its own `rdyroom`, `vict` and
`defeat` cues. Gameplay cycles tracks 1–3, using the longer first recording
for expansion campaigns and maps in `Original/BroodWar`. Type
`radio free zerg` in the in-game chat to play the bonus song once, then
continue with the next track. Run `python3 mac/tests/run_tests.py -k music`
from the repository root to check the music transitions.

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

**Save Game** shows ten numbered places, the empty ones in grey. Choose one and
press **Save** to name it: a used place starts with its old name, the × clears
the field, and leaving it blank uses the mission name. Older saves beyond ten
follow below. `saves/slots.txt` remembers which save stands where. A name
already used by another entry gets a numeric suffix.

The running match is also kept in `autosave.ob3` a second after it starts, every
three minutes, and when you leave it or quit. **Continue** on the title opens it.
Finishing the match removes it. Switching to another window pauses the battle.

### Language

**Options → Profile → Language** switches the whole interface, the stories, the
briefings and everything the characters say between English and Lithuanian. The
voices stay English, and so do the names of units, buildings and technologies.
Interface texts are in `nintendo3ds/include/lithuanian.h`, shared with the 3DS. The campaign texts are in
`campaign/lithuanian.txt` in the data folder, which is not part of the
repository; without that file those texts stay English.

## Controls

| Input | Action |
|---|---|
| Left click / drag | Select a unit / box-select |
| Double click or Cmd/Ctrl+click | Select all units of that type on screen |
| Shift+click / Shift+drag | Add a unit to the selection or remove it / add a box of units |
| Click / Shift+click a wireframe in the group panel | Focus that unit or return to the whole group / drop it from the group |
| Right click | Move, attack, gather, repair (SCV on a damaged Terran building or machine), load; on a building it sets the rally point. On open ground armed units attack-move: they stop to fight enemies they meet (the Move button still walks past them) |
| Set Rally Point button (R) | On buildings that train units: click the spot or unit new units go to |
| Shift + right click or a targeted button | Queue the order after the current ones (waypoints) |
| Command card or its hotkey | Train, build, research, abilities; workers have Repair, Gather and Return Cargo, other units Patrol and Hold Position (hover shows the hotkey) |
| Esc / right click | Cancel targeting or building placement |
| Cmd or Ctrl + 0–9 | Store the selection. Press the number to recall it, twice to centre on it |
| Shift + F2–F4 / F2–F4 | Store / recall a camera position |
| Handshake above minimap | Toggle each computer between Ally and Enemy in a custom skirmish |
| Arrow keys, screen edge, minimap | Scroll the view |
| Space | Centre on the last attack (red ping on the minimap) |
| Enter | Message line; the original single-player cheats work there (`show me the money`, `black sheep wall`, `operation cwal`, `power overwhelming`, `something for nothing`, `there is no cow level`, `game over man`) |
| +/- | Game speed |
| F5 | Cycle through idle workers |
| F6 / F7 | Toggle the clock / health bars |
| Click +N / F8 | Show more selected units / return to the first group page |
| Ctrl or Cmd + portrait / double-click portrait | Keep this unit type / select just this individual |
| F9 | Keep the first visible type in the current group |
| Ctrl or Cmd + minimap | Request help from nearby allied computer units |
| F10 or Esc | Game menu: save, load, options, objectives, end mission |

When a group fills the panel, the last slot shows how many additional units are
selected. Mixed groups share an action card. Stim, Siege and Cloak take priority,
and each command applies to eligible units. Use Tab to see the actions for a single type.

### Game controller

Any controller macOS knows works, also when connected during play.

| Input | Action |
|---|---|
| Left stick / right stick | Pointer / scroll the view |
| A | Select; hold and move to box-select; press a button under the pointer |
| X | Right click: move, attack, gather, rally |
| Y | Attack, then A on the target |
| B | Cancel targeting or placement, step back in the card and in menus |
| D-pad | Step over the command card, A uses the button; move the highlight in menus |
| LT + D-pad / RT + D-pad | Recall / store groups 1–4 |
| LB (hold) | Shift: queue orders, add to the selection |
| RB | Next idle worker |
| Left stick click / right stick click | Select the army / visit the last event |
| Back / Start | Next type in the group or minimap terrain / game menu |

### Options → Game

The six sections scroll together. Use the wheel, scrollbar, Page Up/Down,
Home or End. **Optional automation**, **Extra controls**, Grid hotkeys and
Rapid fire start disabled, including when opening an old profile.
Use **OK** to keep changes or **Cancel** to
restore the previous settings. Hiding a button leaves its keyboard shortcut available.

| Default input | Effect |
|---|---|
| F1 | Select the available army across the map, excluding workers and loaded units |
| Ctrl/Cmd + F5 | Select all idle workers. F5 alone visits the next one |
| Tab / Shift + Tab | Cycle through types in a mixed selection and back to the full group. Only the highlighted type receives orders |
| Ctrl/Cmd + Tab | Toggle minimap terrain. Tab alone also works with a single type |
| Shift + digit / Alt + digit | Add to a control group / replace that group and remove the selected units from other groups |
| Click a numbered group / double-click | Recall / centre the camera |
| Shift + train button or train shortcut | Order up to five units, subject to supply, queue space and resources |
| Click the production counter / Shift + click | Select idle production buildings / select busy buildings. Hover for a summary |
| Shift + right-click with a producer selected | Append a rally waypoint, up to eight points. Target the producer to clear its route |
| G at a Zerg base, then click | Set the blue Drone route. A right-click on resources also sets this route. The white route directs combat units |
| Shift + place buildings | Queue sites for SCVs or Probes. For Zerg, select enough Drones for the planned sites |
| Space / Backspace | Visit recent events / cycle through bases |
| Ctrl + Shift + F1–F8 / Alt + F1–F8 | Save / recall one of eight camera positions |
| Hold Alt | Temporarily show health bars regardless of the selected display mode |
| Ctrl + Shift + click | Toggle a type on the battlefield or remove that type via its portrait |
| Click a passenger | Unload that passenger. During movement the game retries for up to 96 simulation frames |

Click an alert to visit an attack, completed structure, research, upgrade,
low supply or a mineral field running low near a base. Space cycles through
the last eight events. The health control cycles through selected, damaged,
always and never. Spell previews show range and an estimated area of effect.

Grid hotkeys map the command card by position to QWE / ASD / ZXC.
Rapid fire casts a targeted spell under the pointer with the shortcut.
Holding the key uses keyboard repeat.

**Optional automation** has six switches. After enabling repair, automatic
abilities or repeated training, right-click the corresponding command to
toggle it for the selected units. A green bar marks an active command.
SCVs repair nearby mechanical targets when idle. Each caster can automate
one supported ability at a time (Defensive Matrix, Restoration, Lockdown,
Feedback, Parasite or Optical Flare). Normal energy and resource costs apply.
To repeat a Zerg unit, right-click its morph command on a Larva. Right-click
Select Larva at the parent base to stop. Manual queues take precedence.

Worker replacement queues replacements after combat losses. Drones used
for construction do not count. The other switches let Medics favour the
lowest remaining health percentage and place tanks behind the front line
on long squad attack moves. Tank positioning requires Improved or Modern movement.
**Target nearby threats**, **Avoid overkill** and **Balance workers** act in
Modern movement only.

**Extra controls** adds an idle army button and lets you drag one waiting
production slot onto another to swap them. The active first slot stays fixed.

Double-click a building to select similar buildings in view. Shift-click to
toggle individual buildings. A box containing only buildings also works.
Training goes to the shortest eligible queue. Use Tab to switch production
types or click one portrait for individual actions such as lifting off.
Right-click sets the rally for the active producers. A worker rallied to an
available mineral patch or refinery starts gathering. Select Larva works
across selected hatcheries, lairs and hives.

Smart casting sends each targeted spell to one eligible caster, favouring
available units near the target. **Movement** has three modes. Classic is the
original Brood War movement. Improved spreads long attack moves and lets
front-line units pass. Modern also predicts collisions, lets idle units step
aside and return, keeps passages clear and spreads aircraft and drops. Speed,
size, damage, range and sight never change. Compare the modes on the
**Movement Test** map, or run `make movement-test`. The placement grid, defensive range rings,
command keys and spell cooldowns each have a separate switch.

The worker display estimates staffing using two workers per nearby mineral
patch and three per refinery. Actual throughput depends on travel distance.
Hover over supply for the worker and army breakdown.

In **Options → Hotkeys**, scroll through the categories, click a binding and press the new key. Global shortcuts swap on conflict. For a specific unit, structure, research or upgrade, scroll to the corresponding category and choose a command key. Backspace restores Auto for that entry. Reserved orders have priority, then the first matching command on the card. Hover to check the effective shortcut. Press OK
to save to `mac-hotkeys.txt` in the Mac profile. These settings are independent
of the 3DS controls.

The menu bar has a Game menu (game menu, pause, save, load, watch replay,
speed, options) and a View menu (smooth, sharp or whole-multiple scaling,
mute). The scaling choice is also in Options.

## Custom matches and results

Type to filter map names. F1 stars the selected map, F2 toggles favourites,
F3 chooses from the filtered list and F4 restores the last setup. Use **Rules**
to set starting minerals, the starting location and computer strategy in a
standard match. Scenario maps keep their own rules.

On the results screen, press G or click the graph label to switch between
the table and the timeline for the current tab. The timeline samples every
120 frames and starts again when you load a saved game.

Run `make gameplay-test` in `mac/` for the eight-player restore check and
72 AI matches across two maps, both start orders and both difficulties.
Run `make tactics-test` to check scouting, spellcasting, island transports,
40-unit movement, expansion and response to enemy aircraft. These tests use
local game data. Match journals use a temporary directory.

## Replays

Choose **Save Replay** on the results screen to keep a match. To keep every
completed match, enable **Options → Profile → Auto-save replays** (off by default).
The temporary command journal closes with the game. Exports are stored in the
profile’s `replays/` directory, separately from save slots. Use **Watch Replays**
to play one back. P or Space pauses, +/- change the speed, Esc leaves.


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
`--campaign <index>` opens the mission introduction, `--load <save>` restores a save,
`--fullscreen`, `--mute`. Tests use `--screenshot <file.bmp> --frames N` (no
window) and `--script <file>` (one scripted input per frame; see `main.cpp`).

## Known differences from the original

- Menu text uses Orbitron and Avenir Next. Gameplay uses a pixel-edged Helvetica with the original shading and drop
  shadow: the FNT fonts in these MPQs use an encoded format the client does
  not decode.
- The title menu shows three campaign episodes at a time. Use the side
  arrows, Tab or Page Up/Down to switch pages. Options > Profile > Language
  switches between English and Lithuanian.
- In Play Custom, use All Maps or filter by exact player capacity across
  folders. Choose the game type and a map, then select Next. Players
  sets races, participant count and each computer's difficulty. Teams sets
  colors and Melee alliances. Local games support one human and up
  to seven computers. Saves with more than three players require the Mac
  client. Free For All
  fixes each player on a separate team. Use Map Settings follows the scenario.
- Load Game shows five saves at a time. Browse with the wheel, arrow keys
  or red scrollbar. Keep each `.ob3.mini` file next to its `.ob3` save
  when moving saves to retain the minimap preview. **Watch Replays** there opens the recordings.
- Options groups controls under Game, Speed, Sound, Graphics, Hotkeys and Profile. Set default keeps the player name. Cancel restores the settings from when
  you opened the dialog.
- The story rises line by line, then the mission's location is shown for ten
  seconds. Click or press a key to advance one screen at a time. Boot Camp
  opens directly in the briefing.
- Command hotkeys come from `stat_txt.tbl` where a button text matches; the
  rest use the first free letter of the name.
- There is no multiplayer.
- Units move about 24 times a second in the simulation; the frames in between
  show them part of the way. Text, lines and panels are drawn in the resolution
  of the window (`source/sharp.h`), the battlefield in its original pixels.
- Cheats that the engine does not model (`food for thought`, `the
  gathering`, `medieval man`, `modify the phase variance`, `staying alive`)
  are not available. `power overwhelming` restores your units every frame
  rather than blocking damage, so one huge hit can still kill.
- Saves and replays carry newer journal entries (attack-move on right-click
  or A, cheats); 3DS builds older than these changes cannot read them. The
  current 3DS build reads them and still reads older saves unchanged.

## Interface reference

Use the [UI style guide](../design%20style/index.html) for layout, colours, controls, animation, sound cues and screenshots. Update it with shared UI changes.
