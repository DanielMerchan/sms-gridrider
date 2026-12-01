# GRIDRIDER

An isometric trail game for the **Sega Master System**, written in C with
[devkitSMS](https://github.com/sverx/devkitSMS) and SDCC.

Cycles race over a walled grid and each one leaves a trail behind it. Touch a
wall, a pit, a trail or another cycle and you crash. Outlast everyone else.

![Level 7: Fortress, three CPU cycles](resources/screenshot.png)

![Title screen](resources/title.png)

*Pictures composed by `tools/screenshot.py` from the game's own tiles,
sprites, font and palettes; the scene is laid out by hand, it is not an
emulator capture.*

## Game modes

| Mode | Players | What happens |
|------|---------|--------------|
| **Campaign** | 1 | 8 levels. Each level sets the arena and the CPU cycles you face (1 to 3 of them, of different types). You pick your own cycle. 3 lives; crash and you replay the level. |
| **2P Versus** | 2 | Both players pick a cycle and an arena. The survivor of each round scores; first to 5 wins. A double crash is a draw. |

### Cycle types

| Cycle | Speed | Trail |
|-------|-------|-------|
| STRIKER | normal | solid |
| SPRINTER | fast | solid |
| PHANTOM | a little faster than normal | fades: only the last 20 cells stay |
| PULSER | a little faster than normal | dashed: every third cell is left open |
| SHIFTER | normal | solid, but it can side-jump: one cell forward and one sideways in a single move, keeping its heading |

### Campaign levels

| # | Arena | CPU cycles |
|---|-------|------------|
| 1 | Open | Striker |
| 2 | Pillars | Pulser |
| 3 | Pits | Striker, Shifter |
| 4 | Cross | Phantom, Striker |
| 5 | Gates | Sprinter, Pulser |
| 6 | Bridges | Shifter, Phantom |
| 7 | Fortress | Striker, Pulser, Shifter |
| 8 | Open | Sprinter, Phantom, Shifter |

Levels are a table at the top of `game/main.c` (`Levels[]`), so they are easy
to reorder or extend.

## Controls

| Input | In the menu | In the game |
|-------|-------------|-------------|
| D-pad up / down | move between rows | steer (see below) |
| D-pad left / right | change the value | steer (see below) |
| Button 1 | start | turn left, relative to the cycle (Shifter: side-jump left) |
| Button 2 | start | turn right, relative to the cycle (Shifter: side-jump right) |

There are two steering modes, chosen with **STEER** in the menu.

**TURN**: left and right turn the cycle 90 degrees relative to where it is
heading, like a steering wheel. Up and down do nothing.

**DIAGONAL** (default): the grid is drawn at 45 degrees, so a cycle always
rides along a diagonal and can only turn onto the other diagonal. Each arrow
picks the end of that diagonal on its side of the screen:

| Heading | Right | Left | Up | Down |
|---------|-------|------|----|------|
| down-right or up-left | up-right | down-left | up-right | down-left |
| down-left or up-right | down-right | up-left | up-left | down-right |

So pressing Right always takes the turn that goes right, whichever way the
cycle is heading, and there is never a "dead" arrow.

In both modes a cycle cannot reverse into its own trail. A turn pressed in
the first half of a cell applies at once; later than that it applies at the
next cell.

Player 1 uses controller 1, player 2 uses controller 2. In Emulicious the keys
are set under *Options > Input*.

## Building

You need:

- **SDCC 4.x** (`sdcc` on the `PATH`)
- **devkitSMS**: `assets2banks` and `makesms` on the `PATH`, and `SMSlib.lib`
  where SDCC looks for z80 libraries. `crt0_sms.rel` and the headers are
  already in `lib/`.
- **Python 3** (standard library only) for the art tools
- **Java** to run the bundled Emulicious emulator

```sh
./game/build.sh        # regenerates the art, builds game/gridrider.sms
./game/build.sh run    # same, then opens it in Emulicious
```

The linker prints "Conflicting sdcc options" warnings because `SMSlib.lib` was
built with an older SDCC; the script filters them out and checks that the ROM
was produced.

Test builds:

```sh
AUTOTEST=6 ./game/build.sh run     # self-playing campaign from level 7 (index is 0-based)
AUTOTEST=menu ./game/build.sh run  # boot straight into the menu
```

## Project layout

```
game/           the game: main.c and build.sh (output: game/gridrider.sms)
tools/          art pipeline (Python)
  sms.py          palette, shared constants, PNG reader/writer
  gen_art.py      draws sprites, font, HUD and title as PNGs in resources/gen/
  arenas.py       arena layouts and the 3D scenery renderer
  png2sms.py      converts everything to assets/*.bin and writes gfx_ids.h
  music.py        songs for the PSG music player, writes music_data.h
  screenshot.py   composes the README pictures in resources/
assets/         generated binaries, packed into ROM banks by assets2banks
resources/gen/  generated PNGs and previews (contact_sheet.png, arena_*.png)
gfx_ids.h       generated: tile ids, metasprites, arena tables
music_data.h    generated: note table and songs
lib/            devkitSMS headers and crt0
emulicious/     bundled emulator
*.h, main.c     an earlier engine skeleton in the project root (work in
                progress, does not build yet; the playable game is game/)
```

## Art pipeline

All art is original and drawn procedurally by `tools/gen_art.py` and
`tools/arenas.py`. To hand-edit an image, copy it from `resources/gen/` to
`resources/manual/` and edit it there: `png2sms.py` prefers the manual copy.
Images must use the palettes in `tools/sms.py`: 16 colours for the
background (font, HUD, title, arenas) and a separate 16 for sprites.

The cycles are small voxel models rasterised with a depth buffer at 4x
resolution and reduced to 16x16 pixels, one set per cycle type and colour.

To add an arena, add an entry to `ARENAS` in `tools/arenas.py` (raised blocks
and pits are rectangles of cells) and rebuild. The tool checks that every
start position has a clear runway and that the tile set still fits in VRAM.

## How the 3D arenas work

The Master System has one background layer of 8x8 tiles and 448 usable tiles,
so walls with real height cannot be composed at run time. Instead:

- `arenas.py` renders each arena's static scenery (walls, pylons, blocks,
  pits, the slab under the near edges) as raised prisms, back to front.
- Every 8x8 screen tile is then described as a **class**: its fixed scenery
  pixels plus the pixels of up to three floor cells that show through.
- A floor cell is floor, player-1 trail or CPU / player-2 trail, so a class
  with *k* live cells needs 3^k tiles. Classes and tiles are deduplicated
  across all arenas (currently 100 classes, 288 tiles of 317 available).
- At run time the game redraws the 2 or 4 tiles a cell touches by looking up
  `class -> tile` for the current cell states (`ArenaClassInfo`,
  `ArenaClassTiles` in `gfx_ids.h`).

### Colour effects

Three palette entries are rewritten during VBlank (`animate_palette()` in
`game/main.c`, tables generated from `tools/sms.py`): the neon strips on the
walls and pylons cycle through magenta and cyan, the floor grid breathes, and
the cycles' lights flicker. It costs no tiles and almost no CPU time.

Title and arena tile sets share the same VRAM slots and are loaded when their
screen is shown. Only the cycle sprites in use are loaded for each level.

## Sound and music

The game drives the SN76489 directly with a small player in `game/main.c`
(`music_frame()`): lead, bass and a third voice on the three tone channels,
hat and snare on the noise channel. There is a title theme, an in-game loop,
and jingles for round clear, crash, match win and game over.

Songs are written as text in `tools/music.py`, for example
`"A4:2 -:2 C5:2 E5:4"` (note:length in ticks, `-` is a rest), and are compiled
to `music_data.h` on every build. The chip cannot play below A2 (110 Hz); the
tool rejects notes outside the range and checks that looping tracks stay in
step.

## Title and menu

Two side-view light cycles streak across the top and bottom of the title and
menu screens, each dragging a beam of light, and the title prompt blinks.
The riders are extra sprites (`resources/gen/title_sprites.png`) loaded only
on those screens.

## Limits and known gaps

- The music is simple three-voice PSG with plucked envelopes and a noise
  drum track; sound effects briefly cut the third voice and the drums.
- With three or four cycles on screen the cycles lose their two-frame
  animation, because VRAM only has room for one frame each.
- Cycles are always drawn in front of walls and blocks, even when they are
  behind one.
- A crashed CPU cycle's trail stays on the grid.
- Wall heights are tuned to the tile budget: taller blocks or near walls
  overlap more floor cells and overflow VRAM.

## Credits

- [devkitSMS / SMSlib](https://github.com/sverx/devkitSMS) by sverx
- [Emulicious](https://emulicious.net/) by Calindro
