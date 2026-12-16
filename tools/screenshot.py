#!/usr/bin/env python3
"""Compose README pictures from the game's own art.

These are not emulator captures: the scene (level 6, Fortress, as the
scrolling camera would frame it) is laid out here by hand and drawn with the same tiles, sprites, font and palettes the
ROM uses. Writes resources/screenshot.png and resources/title.png.
"""
import os

import arenas
from png2sms import CYCLE_ART, MARKER, inks, recolour
from sms import (CYCLE_TYPES, PALETTE_BG, PALETTE_SPR, PALETTE_BG_RGB, PALETTE_SPR_RGB, RIVAL_INKS,
                 TYPE_COLOURS, SPRITE_ANCHOR,
                 SPRITE_FRAME, read_png_indexed, read_png_rgba, write_rgb_png)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "resources", "gen")
SCALE = 3

# The camera's top-left corner in the world, as the game would place it for
# the player below (player at the centre of the 248 visible pixels).
CAM = (124, 44)

# Each cycle: slot (0 player 1, then the rivals), type, heading, path of cells (the
# last one is where the cycle is), and which path cells still hold trail.
P1 = ([(x, 21) for x in range(1, 10)] + [(9, y) for y in range(20, 15, -1)] +
      [(x, 16) for x in range(10, 15)])
E1 = [(x, 26) for x in range(26, 17, -1)] + [(18, y) for y in range(25, 21, -1)]
E2 = [(26, y) for y in range(5, 9)] + [(27, 8)]
CYCLES = [
    (0, 0, 0, P1, lambda i, n: True),                    # striker: solid
    (1, 3, 3, E1, lambda i, n: i % 3 != 2 or i == n - 1),  # pulser: gaps
    (2, 4, 0, E2, lambda i, n: True),                    # shifter, off the screen
]


def compose(name, cycles, cam, size=(256, 192), blank=8):
    """A scene on a big arena as rows of (r, g, b). cycles: see CYCLES; cam: the
    world pixel at the top left. blank: width of the strip the game blanks."""
    width, height = size
    data = arenas.build()
    arena = next(a for a in data["arenas"]
                 if a["name"] == name and a["geo"] is arenas.BIG)
    geo = arena["geo"]
    bg, spr = list(PALETTE_BG), list(PALETTE_SPR)
    for slot, kind, *_ in cycles[1:]:     # as set_slot_colour() does
        bg[8 + slot] = TYPE_COLOURS[kind][1]
        for entry, tone in zip(RIVAL_INKS[slot - 1], TYPE_COLOURS[kind][1:3]):
            spr[entry] = tone
    bg, spr = ([tuple(v * 85 for v in c) for c in pal] for pal in (bg, spr))
    trail = {}
    for colour, _, _, path, keep in cycles:
        for i, cell in enumerate(path):
            assert arena["grid"][cell[1]][cell[0]] == arenas.FLOOR, cell
            if keep(i, len(path)):
                trail[cell] = arenas.TRAIL1 + colour
    world = arenas.render_arena(data, arena, lambda cx, cy: trail.get((cx, cy), arenas.FLOOR),
                                rivals=len(cycles) - 1)
    camx, camy = cam
    img = [row[camx:camx + width] for row in world[camy:camy + height]]
    for row in img:                       # the left column is blanked while scrolling
        row[:blank] = [0] * blank
    rgb = [[bg[c] for c in row] for row in img]

    sheet, _ = read_png_indexed(os.path.join(GEN, "sprites.png"), PALETTE_SPR_RGB)
    ax, ay = SPRITE_ANCHOR

    def plot(x, y, c):
        if c and blank <= x < width and 0 <= y < height:
            rgb[y][x] = spr[c]

    for colour, kind, heading, path, _ in sorted(cycles, key=lambda c: sum(c[3][-1])):
        cx, cy = path[-1]
        x = 8 * (cx - cy + geo.u0) - camx
        y = 4 * (cx + cy + geo.v0) + 4 - camy
        if not (blank <= x < width and 0 <= y - 4 < height):      # off the screen: edge marker
            mx, my = min(max(x, blank + 4), width - 6) - 3, min(max(y - 4, 4), height - 6) - 3
            for py, line in enumerate(MARKER):
                for px, ch in enumerate(line):
                    plot(mx + px, my + py, 0 if ch == "." else inks(colour).get(int(ch), int(ch)))
            continue
        group, ink = CYCLE_ART[colour + 2 if colour else 0]
        row = group * CYCLE_TYPES + kind
        for py in range(SPRITE_FRAME):
            for px in range(SPRITE_FRAME):
                plot(x - ax + px, y - ay + py,
                     ink.get(c := sheet[row * SPRITE_FRAME + py][heading * SPRITE_FRAME + px], c))

    return rgb


def main():
    def save(name, pixels):
        big = [[p for p in row for _ in range(SCALE)] for row in pixels for _ in range(SCALE)]
        path = os.path.join(ROOT, "resources", name)
        write_rgb_png(path, big)
        print("wrote", os.path.relpath(path, ROOT))

    save("screenshot.png", compose("FORTRESS", CYCLES, CAM))
    title = read_png_rgba(os.path.join(ROOT, "resources", "manual", "title.png"))
    save("title.png", [[c[:3] for c in row] for row in title])


if __name__ == "__main__":
    main()
