# Garfield – PC port of the PS2 game (Version 0.5 Alpha / 0.5.0-alpha)

A native Windows reimplementation of the PlayStation 2 game *Garfield* (Europe, `SLES-52843`), written in C++20
with Direct3D 11 and XAudio2. It reads everything it shows and plays from **your own disc image**.

**This repository contains no game files.** No textures, models, sounds, texts or original code are included.
You need your own copy of the game.

This is a fan project. It is not affiliated with or endorsed by Paws, Inc., Hip Interactive or Sony.
*Garfield* is a trademark of its respective owner. File formats and game rules were worked out by analysing the
data on the disc and disassembling the PS2 executable; this is **not** a clean-room reverse engineering effort.

## Requirements

- Windows 10 or 11 with a Direct3D 11 graphics card
- Visual Studio 2022 or newer, or the Build Tools, with *Desktop development with C++* (includes CMake and Ninja)
- An image of your own European PS2 disc: `.iso`, or `.bin` + `.cue`

Only the European release has been tested.

## Build and play

```powershell
tools\build.cmd release
```

```powershell
.\Spielen.cmd
```

`Spielen.cmd` builds the game if needed and starts `build\release\apps\game\garfield.exe`.

On start, a two-tab PC launcher opens unless skipped in settings (press `F1` in-game to re-open it at any time):

- **Tab 1 – Game Data Setup:** if `extracted\` is missing, a file dialog titled
  *"Please select your original Garfield PS2 ISO file"* opens. The game data is extracted locally (about 530 MB,
  including the videos).
- **Tab 2 – Options & Enhancements:** one-click presets (*Original PS2-Pur* vs. *Komfort / Remaster*),
  graphics style, house timer, *Odie: Original PS2-Chaos vs. Entschärft* (tamed mode prevents Odie from bumping
  Garfield), live speedrun timer toggle, and a checkbox to skip the launcher on future starts.

## Languages

All languages found on the disc are offered: English, German, French, Spanish, Italian and Dutch. You can switch
at any time under *Options → Language*. Game texts and the menu font come from the disc. Speech comes from the
matching archive: the European disc has about 500 spoken lines in English, 57 each in German, French, Spanish and
Italian, and none in Dutch. Menu entries added by this port are translated by this project.

## Controls

Menus are operated with keyboard or gamepad.

| Action | Keyboard / mouse | Gamepad |
|---|---|---|
| Move | `W` `A` `S` `D` | Left stick |
| Run | `Shift` | Full stick, `LB` or `LT` |
| Camera | Drag with right mouse button, arrow keys, `Page Up/Down` | Right stick |
| Jump / confirm | `Space` | `A` / Cross |
| Use, talk, open | `E` | `X` / Square |
| Vacuum | `F` or left mouse button | `B` / Circle, `RB`, `RT` |
| First / third person | `T` | `Y` / Triangle |
| Task list | `Tab` | Back / Share |
| Pause menu, back | `Esc` | Start, `B` / Circle |
| Save / load | `F5` / `F9` | Pause menu |
| PC Launcher | `F1` | |
| Fullscreen | `F11` or `Alt+Enter` | |

Xbox-compatible pads use XInput. PlayStation and other pads that Windows exposes as joysticks are read through the
Windows joystick API; button layouts of unusual pads may differ.

## Options

- **House timer:** *Original* (default, 8.5 hours as in the executable), 60 minutes, 120 minutes or off. If it runs out,
  the game's losing film plays; when every tidy-up task is done, the winning film plays. The 60 and 120 minute
  values were chosen by this project.
- **Speedrun mode:** a timer with hundredths in the top right corner. It starts at `00:00.00` on *New Game* and
  stands still in menus, while loading and while the window is not focused. Splits and best times are recorded for
  all tasks, all 60 jigsaw pieces, the lasagna, and all three. Loading a save invalidates the run for best times.
- **Odie:** *Original PS2-Chaos* (bumps Garfield as in the executable) or *Entschärft* (tamed: follows at a polite
  distance without bumping).
- **Graphics:** *Original PS2*, *HD Remaster* (4x MSAA, soft real-time shadows, ambient occlusion) or
  *PS2 Retro CRT* (448 lines, dithering, soft scanlines).
- Music and sound volume.

Settings, the save game and best times are stored as `garfield.cfg`, `garfield.sav` and `garfield.best` in the
project folder.

## What matches the original, and what does not

Taken from the disc data or the executable: the house, collision, objects, doors, keys and locks, jigsaw piece
positions, tidy-up tasks, how the two lasagna ingredients are obtained (winning the race against Nermal and Odie,
and bringing Arlene her flowers), the race track and its rules, texts, fonts, speech and music.

Approximated or chosen by this project:

- Movement speeds, jump and camera
- Movement of the figures when walking is taken from the executable (units per millisecond); the jump, camera and
  the exact cone of the vacuum cleaner are not (its reach and suction ramp are)
- How spiders and wind-up toys move
- Odie's states are taken from the executable, but only the states for idle, walking, running, following, turning and
  being kicked; the bump cooldown is chosen by this project. Nermal's remarks are triggered by a rule of this project
- The race countdown; hurdles do not collide
- The jigsaw boards are cut from the disc's piece masks (48, 30 and 20 pieces) and are placed from a tray like in
  the original; the cut and the snap distance are this project's; partly solved boards are saved with the game
- Most sound effects are assigned from the executable's calls; footsteps are silent (the executable has no
  verifiable footstep call)
- The mini game (title menu, *Video game*) follows the rules found in the executable: a Columns-style falling-block
  game (5 x 16 well, stacks of three different cubes, three or more in a row clear, chain reactions, three levels,
  praise texts, sounds). The disc's models, texts and music are used. Chosen by this project: the high-score list
  size and name length (`garfield.arcade`), the fixed camera and background motion. The executable has no reward
  for a high score
- Sounds were inventoried against the executable's ~150 play calls and its sound list. Cupboard doors latch when
  they fall shut, drawers have separate open and close sounds, pushing crates makes the original scrape sound, and
  the vacuum cleaner uses its original start (`189`), suction loop (`190`), and stop (`188`) sounds (`191` is blowing,
  which is not implemented). Calls whose trigger does not exist in this port (e.g. `AI_PERCOLATOR` and `AI_COFFEEBEAN`
  pickups) stay silent
- Door openers, chest lids and balls move; swing angles and ball physics are chosen by this project
- Clock hands follow game time and plants sway a little; this is chosen by this project
- The wind-up roundup is "catch all toys"; the TV antenna is a single interaction
- Not implemented: Odie's sniffing/footprint/eating states (the bone and footprint objects they need are not on the
  disc), the unused `AI_ANIM` objects, and the original mini game rules

Details are in [WORLD_ARCHITECTURE.md](WORLD_ARCHITECTURE.md) and [ROADMAP.md](ROADMAP.md) (German).

## For developers

| Folder | Contents |
|---|---|
| `src/core`, `src/formats` | Byte reading, archive, model, texture, audio, font and ISO 9660 formats |
| `src/world` | Levels, collision, movement, doors, items, tasks, race |
| `src/game` | Game rules around the world: menus, settings, languages, timers, controls |
| `src/render` | Camera, drawable geometry and 2D overlay, without a graphics API |
| `apps/common` | Direct3D 11 renderer, XAudio2, camera and figures |
| `apps/game` | The game and its launcher |
| `apps/viewer` | Level viewer for development |
| `apps/inspect` | Plays through the world headlessly and reports what cannot be reached |
| `tests` | Unit tests; they only use data they generate themselves |

Compiler warnings are errors. Analysis tools (Python 3): `tools/extract_cd.py`, `tools/unpack_pak.py`,
`tools/disasm.py`.

```powershell
build\release\apps\inspect\garfield_inspect.exe extracted\DATA
```

The game can also test itself with scripted input, without a window and without touching your save game:

```powershell
Start-Process build\release\apps\game\garfield.exe -ArgumentList '--selftest','selftest.log' -Wait; Get-Content selftest.log
```
