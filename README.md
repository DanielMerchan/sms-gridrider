# GRIDRIDER

An isometric trail game for the **Sega Master System**, written in C with
[devkitSMS](https://github.com/sverx/devkitSMS) and SDCC.

Riders race over a walled grid and each one leaves a trail behind it. Touch a
wall, a pit, a trail or another rider and you crash. Outlast everyone else: five
kinds of rival, each with its own machine, colour and temper, or a friend.

Gridrider is inspired by **Zona 0** (Topo Soft, 1991), my favourite game as a
child on the Amstrad CPC. It is a tribute written from scratch, not a port: see
[Credits](#credits).

**Version 1.0 is out.** Download it free from
[itch.io](https://retrocodecats.itch.io/gridrider) or from this repository's
[Releases](https://github.com/DanielMerchan/sms-gridrider/releases), and
watch the [trailer on YouTube](https://www.youtube.com/watch?v=5GurpgH-n3M).
The ROM runs on a Master System through a flashcart, or in any Master System
emulator.

![The Fortress arena, against a tank and a hopper; the diamond on the right edge marks the one that is off the screen](resources/screenshot.png)

![Title screen](resources/title.png)

*Pictures composed by `tools/screenshot.py` from the game's own tiles,
sprites, font and palettes; the scene is laid out by hand, it is not an
emulator capture.*

## Game modes

| Mode | Players | What happens |
|------|---------|--------------|
| **Campaign** | 1 | 12 levels on big 32x32 arenas, about four screens in area: the view scrolls to follow your cycle. Each level sets the arena and the rivals you face (1 to 3 of them, of different types). You pick your own machine and the level to start from. 3 lives; crash and you replay the level. |
| **VS CPU** | 1 | The versus game below against a CPU rival you choose. |
| **2P Versus** | 2 | Both players pick a machine and one of the 16x16 arenas, which fit on one screen so both players are always in view. The survivor of each round scores; first to 5 wins. A double crash is a draw. |

Every cycle starts at a wall and rides out into the arena; on the two far walls
there is a door behind it (a lit pad on top of the wall with a doorway below it).
In versus, player 1 comes from the left wall and player 2 from the right one. In
the campaign everybody has a side of the arena of their own, a quarter turn
apart, and the first rival starts opposite you.

In the campaign a CPU cycle that is off the screen is shown as a small
diamond of its colour on the screen edge, in its direction. The level, arena name and lives
are shown over the picture while the round is waiting to start (READY!) and
when the game ends, and are taken away during play.

### Machines

Five machines, for players and CPU alike. Player 1 is always blue; everybody else
wears the colour of the machine, the same for its trail.

| Type | Machine | Speed | Trail | Colour |
|------|---------|-------|-------|--------|
| STRIKER | light cycle | normal | solid | orange |
| SPRINTER | dart | fast | solid | red |
| PHANTOM | saucer | a little faster than normal | fades: only the last 28 cells stay | violet |
| PULSER | tank | a little faster than normal | dashed: every third cell is left open | green |
| SHIFTER | hopper | normal | solid, but it can side-jump: one cell forward and one sideways in a single move, keeping its heading | pink |

### CPU rivals

Each type has a temperament when the CPU rides it:

| Type | How it plays |
|------|--------------|
| STRIKER | comes straight for its prey |
| SPRINTER | heads for a point in front of its prey, and boosts to cut it off |
| PHANTOM | minds its own business until its prey is near, then cuts in |
| PULSER | never hunts: hugs walls and trails and waits for a mistake |
| SHIFTER | comes for its prey, jumping over what is in the way |

The prey is whoever is nearest, you or another rival: they are rivals of each
other too. They swerve rather than meet anybody head-on, and look for a way out
before they turn into a tight corner. Each level sets how keenly they hunt (`hunt`
in `Levels[]`).

### Boost

Holding button 1 nearly doubles your speed and burns the energy shown by the
meter at the bottom left: a full one lasts about a second and a half. Every
cell gives a little back, and about seven times as much with a wall or any
trail right beside you. Run it dry and it blinks until it has recovered.

### Campaign levels

| # | Arena | Rivals |
|---|-------|--------|
| 1 | Open | Striker |
| 2 | Pillars | Sprinter |
| 3 | Pits | Shifter, Striker |
| 4 | Cross | Sprinter, Striker |
| 5 | Windmill | Striker, Pulser |
| 6 | Gates | Shifter, Pulser |
| 7 | Arrows | Shifter, Striker |
| 8 | Fortress | Sprinter, Pulser |
| 9 | Islands | Sprinter, Striker, Shifter |
| 10 | Canals | Sprinter, Striker, Shifter |
| 11 | Bridges | Shifter, Pulser, Striker |
| 12 | Open | Sprinter, Striker, Phantom |

The campaign uses the big version of each arena. Levels are a table at the
top of `game/common.h` (`Levels[]`), so they are easy to reorder or extend.

## Controls

| Input | In the menu | In the game |
|-------|-------------|-------------|
| D-pad up / down | move between rows | steer |
| D-pad left / right | change the value | steer |
| Button 1 | start | hold to boost |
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

The console's Pause button stops and resumes the game.

The menu's top line chooses the game. The campaign then asks for your machine and
the level, any of the twelve; versus asks for both riders and the arena. What the pad is changing is
on a blue bar, between arrows.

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

A build takes about 40 seconds, most of it the compiler looking for a better use
of the processor's registers; `QUICK=1 ./game/build.sh` skips that and takes 11,
for a slightly slower game.

The linker prints "Conflicting sdcc options" warnings because `SMSlib.lib` was
built with an older SDCC; the script filters them out and checks that the ROM
was produced.

Test builds:

```sh
AUTOTEST=6 ./game/build.sh run     # self-playing campaign from level 7 (index is 0-based)
AUTOTEST=v3 ./game/build.sh run    # self-playing 2P versus on arena 3
AUTOTEST=menu ./game/build.sh run  # boot straight into the menu
AUTOTEST=menu3 ./game/build.sh run # the same, in versus (menu4: against the CPU)
EXTRA=-DFORCE_PAL ./game/build.sh run  # 50 Hz timing on any console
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
  intro.c         the opening: the cats, and four riders crossing the dark
  menus.c         title, demo, menu, end of round / match
tools/          art pipeline (Python)
  sms.py          palette, shared constants, PNG reader/writer
  gen_art.py      draws sprites, font and HUD as PNGs in resources/gen/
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
background (font, HUD, arenas), another 16 for the title screen and 16 for
sprites.

The machines are small voxel models rasterised with a depth
buffer at 4x resolution and reduced to 16x16 pixels (`cycle_model` and
`machine_model` in `gen_art.py`). Their colours are palette entries set when a
round starts (`TYPE_COLOURS` in `sms.py`).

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
- A floor cell is floor or somebody's trail. Against one rival that is 3
  states, so a class with *k* live cells needs 3^k tiles; with two or three
  rivals, each with its own trail colour, 4^k or 5^k. That many tiles only fit
  because each of those levels loads a tile set of its own
  (`STAGES` in `arenas.py`).
- In levels 4 to 7 even that is not enough (339 tiles of room), so the tool
  approximates the rarest pictures: where the trails of two *different rivals*
  touch, mostly right against a block or a pit, the seam between their colours
  is not exact. The build prints how many.
- At run time the game keeps, for every tile of the arena, its index into
  the table of tile pictures (`World[]` in `game/common.h`). When a cell changes
  state, the 2 or 4 tiles that show it move by a fixed amount in that table, so
  drawing a trail costs a few additions per tile.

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

Arena data lives in banked ROM: the class of every tile and the tables of tile
pictures (`assets/stage_*.bin`) and the cell grid (`assets/arena_*.bin`). The
game fills about 300 KB of a 512 KB ROM.

The CPU cycles plan their next move a few frames before they reach a cell,
each on a different frame, so that several of them never have to look around
on the same frame.

### Colour effects

Three palette entries are rewritten during VBlank (`animate_palette()` in
`game/screen.c`, tables generated from `tools/sms.py`): the neon strips on the
walls and pylons cycle through magenta and cyan, the floor grid breathes, and
the cycles' lights flicker. It costs no tiles and almost no CPU time.

Title and arena tile sets share the same VRAM slots and are loaded when their
screen is shown. Video memory holds only the frame each rider is showing: the next
one is copied during VBlank when it turns or its wheels move.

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

The opening (`game/intro.c`, any button skips it) shows the cats of the last
screen and then four riders whose trails are four tiles each, repeated. Left
alone for 15 seconds, the title gives way to a demo: the game plays a level by
itself, another one each time.

The title screen is a picture (`resources/manual/title.png`) with sixteen colours
of its own, loaded only while it is shown: 310 tiles, with the sky and the floor
made of a few that repeat. What moves costs only palette entries: the ears and
the grid pulse, and the giant cat blinks. The prompt blinks too.

Clearing level 12 brings up a last picture, RetroCodeCats' two cats
(`resources/manual/ending.png`), made like the title screen. `AUTOTEST=end` shows it.

The menu shows what you are choosing: a picture of the machine with its speed and a
sample of its trail, a small map of the arena and the rivals of the level; in
versus, both riders face to face. The pictures (`resources/manual/menu_riders.png`)
are background tiles drawn in blue. A tile can use either of the console's two
palettes, so the rival's side uses the second one, set to the same colours with
another hue: one picture serves every colour.

## Limits and known gaps

- The music is simple three-voice PSG with plucked envelopes and a noise
  drum track; sound effects briefly cut the third voice and the drums.
- Versus arenas are limited to one screen: there is one camera, so two
  players could not both stay in view on a scrolling arena.
- With three CPU cycles a frame now and then takes longer than 1/60 s (up
  to 2 in 100 in a self-playing test), which shows as a very brief hitch.
- Cycles are always drawn in front of walls and blocks, even when they are
  behind one.
- A crashed CPU cycle's trail stays on the grid.
- Wall heights are tuned to the tile budget: taller blocks or near walls
  overlap more floor cells and overflow VRAM.

## Releases

Every version has a tag (`v1.0`), a branch for fixes to it (`release/1.0`) and a
page in [Releases](https://github.com/DanielMerchan/sms-gridrider/releases) with
the zip to download. To build a released version: `git checkout v1.0`, then
`./game/build.sh`.

| Version | Date | What is in it | Download |
|---------|------|---------------|----------|
| 1.0 | 18 December 2026 | First release: a 12-level campaign against five kinds of rival, VS CPU and 2 player versus. Tested on a real Master System. | [v1.0](https://github.com/DanielMerchan/sms-gridrider/releases/tag/v1.0) |

## Download and follow

Made by **RetroCodeCats**: two cats and one unpaid programmer.

- **Download:** [Gridrider on itch.io](https://retrocodecats.itch.io/gridrider),
  or the zip in [Releases](https://github.com/DanielMerchan/sms-gridrider/releases)
- **Trailer:** [YouTube](https://www.youtube.com/watch?v=5GurpgH-n3M), and more
  videos on the [channel](https://www.youtube.com/@retrocodecats)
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

The game's code, tools and art are by RetroCodeCats, under the
[MIT licence](LICENSE).

Bundled third-party files keep their own licences:

- `lib/SMSlib.h` and `lib/crt0_sms.rel` come from devkitSMS (SMSlib is public
  domain; crt0 is GPL 2 with a linking exception).
- `emulicious/` is Emulicious, freeware for non-commercial use (see
  `emulicious/License.txt`); it includes C-BIOS (`emulicious/MSX/cbios.txt`).
