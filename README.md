# GRIDRIDER

An isometric trail game for the **Sega Master System**, written in C with
[devkitSMS](https://github.com/sverx/devkitSMS) and SDCC.

Cycles race over a walled grid and each one leaves a trail behind it. Touch a
wall, a pit, a trail or another cycle and you crash. Outlast everyone else.

Gridrider is inspired by **Zona 0** (Topo Soft, 1991), my favourite game as a
child on the Amstrad CPC. It is a tribute written from scratch, not a port: see
[Credits](#credits).

![Level 7: Fortress, three CPU cycles; the diamond on the right edge marks one that is off the screen](resources/screenshot.png)

![Title screen](resources/title.png)

*Pictures composed by `tools/screenshot.py` from the game's own tiles,
sprites, font and palettes; the scene is laid out by hand, it is not an
emulator capture.*

## Game modes

| Mode | Players | What happens |
|------|---------|--------------|
| **Campaign** | 1 | 8 levels on big 32x32 arenas, about four screens in area: the view scrolls to follow your cycle. Each level sets the arena and the CPU cycles you face (1 to 3 of them, of different types). You pick your own cycle. 3 lives; crash and you replay the level. |
| **2P Versus** | 2 | Both players pick a cycle and one of the 16x16 arenas, which fit on one screen so both players are always in view. The survivor of each round scores; first to 5 wins. A double crash is a draw. |

Every cycle starts in front of a door in one of the two far walls (a lit pad
on top of the wall with a doorway below it) and rides out into the arena:
player 1 from the left wall, player 2 or the first CPU cycle from the right
wall, and any further CPU cycles from a second door on each.

In the campaign a CPU cycle that is off the screen is shown as a small orange
diamond on the screen edge, in its direction. The level, arena name and lives
are shown over the picture while the round is waiting to start (READY!) and
when the game ends, and are taken away during play.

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

The campaign uses the big version of each arena. Levels are a table at the
top of `game/common.h` (`Levels[]`), so they are easy to reorder or extend.

## Controls

| Input | In the menu | In the game |
|-------|-------------|-------------|
| D-pad up / down | move between rows | steer |
| D-pad left / right | change the value | steer |
| Button 1 | start | hold to speed up |
| Button 2 | start | Shifter only: hold it and press an arrow to side-jump to that side instead of turning |

The grid is drawn at 45 degrees, so a cycle always rides along a diagonal.
Each arrow is one fixed direction on the screen, whatever the cycle is doing:

| Arrow | Direction |
|-------|-----------|
| Up | up-left |
| Right | up-right |
| Down | down-right |
| Left | down-left |

The menu shows the same thing as a small diagram. A cycle cannot reverse into
its own trail, so the arrow opposite to its heading does nothing, and neither
does the arrow for the way it is already going. A turn pressed in the first
half of a cell applies at once; later than that it applies at the next cell.

Holding button 1 makes the cycle take two steps a frame instead of one, which
is nearly twice its speed. CPU cycles do not boost.

The menu lists only what applies to the chosen game: the campaign asks for
your cycle; versus also asks for player 2's cycle and the arena. The chosen
row is yellow and the line under the list explains it.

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
AUTOTEST=v3 ./game/build.sh run    # self-playing 2P versus on arena 3
AUTOTEST=menu ./game/build.sh run  # boot straight into the menu
AUTOTEST=menu3 ./game/build.sh run # the same, in versus with row 3 chosen
```

## Project layout

```
game/           the game and build.sh (output: game/gridrider.sms)
  main.c          includes the parts below and holds the main loop
  common.h        constants, types, tables and all game state
  sound.c         PSG sound effects and the music player
  screen.c        palette animation and text
  arena.c         trail painting and cycle positions
  scroll.c        tilemap streaming, camera, HUD
  cycles.c        rounds, steering, CPU cycles, movement, cycle sprites
  menus.c         title, menu, end of round / match
tools/          art pipeline (Python)
  sms.py          palette, shared constants, PNG reader/writer
  gen_art.py      draws sprites, font, HUD and title as PNGs in resources/gen/
  arenas.py       arena layouts and the 3D scenery renderer
  png2sms.py      converts everything to assets/*.bin and writes gfx_ids.h
  music.py        songs for the PSG music player, writes music_data.h
  screenshot.py   composes the README pictures in resources/
assets/         generated binaries, packed into ROM banks by assets2banks
resources/gen/  generated PNGs and previews (contact_sheet.png; arena_s_*.png
                are the small arenas, arena_b_*.png the big ones)
gfx_ids.h       generated: tile ids, sprite layout, arena tables
music_data.h    generated: note table and songs
lib/            devkitSMS headers and crt0
emulicious/     bundled emulator
```

## Art pipeline

All art is original and drawn procedurally by `tools/gen_art.py` and
`tools/arenas.py`. To hand-edit an image, copy it from `resources/gen/` to
`resources/manual/` and edit it there: `png2sms.py` prefers the manual copy.
Images must use the palettes in `tools/sms.py`: 16 colours for the
background (font, HUD, title, arenas) and a separate 16 for sprites.

The cycles are small voxel models rasterised with a depth buffer at 4x
resolution and reduced to 16x16 pixels, one set per cycle type and colour.

To add an arena, add an entry to `ARENAS` in `tools/arenas.py` and rebuild:
pick `SMALL` (16x16, one screen, offered in versus) or `BIG` (32x32,
scrolling, for campaign levels) and list the raised blocks and pits as
rectangles of cells. The start positions and their doors are set per size
(`SMALL` and `BIG` at the top of the file). The tool checks that every start
position has a clear runway and that the tile set still fits in VRAM.

## How the 3D arenas work

The Master System has one background layer of 8x8 tiles and 448 usable tiles,
so walls with real height cannot be composed at run time. Instead:

- `arenas.py` renders each arena's static scenery (walls, pylons, blocks,
  pits, the slab under the near edges) as raised prisms, back to front.
- Every 8x8 screen tile is then described as a **class**: its fixed scenery
  pixels plus the pixels of up to three floor cells that show through.
- A floor cell is floor, player-1 trail or CPU / player-2 trail, so a class
  with *k* live cells needs 3^k tiles. Classes and tiles are deduplicated
  across all arenas (currently 120 classes). Small and big arenas each load
  their own tile set, since only one size is on screen at a time (currently
  313 and 305 tiles of 315 available).
- At run time the game keeps, for every tile of the arena, its index into
  the table of tile pictures (`World[]` in `game/common.h`, `ArenaClassTiles`
  in `gfx_ids.h`). When a cell changes state, the 2 or 4 tiles that show it
  move by a fixed amount in that table, so drawing a trail costs a few
  additions per tile.

## Scrolling

A big arena is a world of 66x35 tiles (528x280 pixels); the screen shows
248x192 of it. The camera follows player 1, moves at most 4 pixels a frame
and stops at the world's edges.

The hardware tilemap is 32x28 tiles and wraps around, so it always holds the
part of the world around the camera. When the camera crosses a tile boundary,
the new column and / or row is looked up in `World[]` during the frame and
copied to the tilemap in the next vertical blank, at the same moment as the
new scroll position and the sprite positions. The leftmost 8 pixels of the
screen are blanked while scrolling (a standard Master System technique): the
tilemap is exactly as wide as the screen, and that strip hides the column
being replaced.

Arena data lives in banked ROM (`assets/arena_*.bin`): the starting tilemap,
the class of every tile and the cell grid. The ROM is 144 KB of a 256 KB image.

The CPU cycles plan their next move a few frames before they reach a cell,
each on a different frame, so that several of them never have to look around
on the same frame.

### Colour effects

Three palette entries are rewritten during VBlank (`animate_palette()` in
`game/screen.c`, tables generated from `tools/sms.py`): the neon strips on the
walls and pylons cycle through magenta and cyan, the floor grid breathes, and
the cycles' lights flicker. It costs no tiles and almost no CPU time.

Title and arena tile sets share the same VRAM slots and are loaded when their
screen is shown. Only the cycle sprites in use are loaded for each level.

## Sound and music

The game drives the SN76489 directly with a small player in `game/sound.c`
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
- Versus arenas are limited to one screen: there is one camera, so two
  players could not both stay in view on a scrolling arena.
- With three CPU cycles a frame now and then takes longer than 1/60 s (about
  1 frame in 100 in a self-playing test), which shows as a very brief hitch.
- With three or four cycles on screen the cycles lose their two-frame
  animation, because VRAM only has room for one frame each.
- Cycles are always drawn in front of walls and blocks, even when they are
  behind one.
- A crashed CPU cycle's trail stays on the grid.
- Wall heights are tuned to the tile budget: taller blocks or near walls
  overlap more floor cells and overflow VRAM.

## Download and follow

Made by **RetroCodeCats**: two cats and one unpaid programmer.

- **Download:** [retrocodecats.itch.io](https://retrocodecats.itch.io/)
- **Videos:** [YouTube](https://www.youtube.com/@retrocodecats)
- **Development diary:** [Instagram](https://www.instagram.com/retrocodecats/)
- **Everything else:** [RetroCats Universe](https://linktr.ee/retrocatsuniverse)

## Credits

- **Zona 0**, published by the Spanish studio Topo Soft in 1991 for the
  Amstrad CPC, ZX Spectrum, MSX and PC, is the game that inspired this one.
  The idea of light cycles duelling on an isometric grid comes from it, and
  all credit for that goes to Topo Soft and the team who made it. Gridrider
  uses none of its code, graphics or music.
- [devkitSMS / SMSlib](https://github.com/sverx/devkitSMS) by sverx
- [Emulicious](https://emulicious.net/) by Calindro

## Licence

The game's code, tools and art are by Daniel Merchan Garcia, under the
[MIT licence](LICENSE).

Bundled third-party files keep their own licences:

- `lib/SMSlib.h` and `lib/crt0_sms.rel` come from devkitSMS (SMSlib is public
  domain; crt0 is GPL 2 with a linking exception).
- `emulicious/` is Emulicious, freeware for non-commercial use (see
  `emulicious/License.txt`); it includes C-BIOS (`emulicious/MSX/cbios.txt`).
