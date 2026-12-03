# Gridrider

Isometric trail game for the Sega Master System: an 8-level campaign on
scrolling 32x32 arenas and a 2-player versus mode on one-screen 16x16 arenas.
Inspired by Zona 0 (Topo Soft, 1991); all code, art and music are original.
README.md is the full description (modes, controls, techniques, limits) and
must stay current.

## Commands

```sh
./game/build.sh                    # regenerate art + music, build game/gridrider.sms
./game/build.sh run                # build and open in the bundled Emulicious
AUTOTEST=6 ./game/build.sh run     # self-playing campaign from level index 6 (0-based)
AUTOTEST=v3 ./game/build.sh run    # self-playing versus on arena index 3
AUTOTEST=menu ./game/build.sh run  # boot into the menu (menu3 = versus, row 3)
```

`built game/gridrider.sms` is the success line. `python3 tools/screenshot.py`
recomposes the README pictures from the game's own tiles.

## Layout

`game/main.c` includes, in order: `common.h` (constants, tables, all state,
`Levels[]`), `sound.c`, `screen.c`, `arena.c`, `scroll.c`, `cycles.c`,
`menus.c`. One compilation unit; a part may only use what is above it.
`tools/`: `sms.py`, `gen_art.py`, `arenas.py`, `png2sms.py`, `music.py`.
`gfx_ids.h`, `music_data.h`, `assets/` and `resources/gen/` are generated.

## Things to know before changing it

- **Tile budget is nearly full**: small arenas use 313 and big arenas 305 of
  315 tiles. Taller walls or blocks overlap more floor cells and overflow.
  `tools/arenas.py` stops the build when a set does not fit; check its totals
  after any arena or scenery change.
- **Arenas** are entries in `ARENAS` in `tools/arenas.py`: `SMALL` (16x16,
  versus) or `BIG` (32x32, campaign), with raised blocks and pits as cell
  rectangles. The tool checks every start has a clear runway.
- **Campaign levels** are the `Levels[]` table at the top of `game/common.h`.
- **Trail drawing** works by tile classes: changing a cell adds a fixed
  offset to the 2 or 4 tiles that show it (`World[]`, `ArenaClassTiles`).
- **Frame time**: three CPU cycles already overrun about 1 frame in 100.
  After touching `cycles.c`, run `AUTOTEST=6` and compare `Overruns` /
  `PlayFrames` in Emulicious's memory viewer.
- **Steering** went through several schemes; the current one (each arrow is
  one fixed screen direction, one press is one turn, opposite arrow ignored)
  is deliberate. Do not change it without being asked.
- `original-games/` is local reference material and is git-ignored.
