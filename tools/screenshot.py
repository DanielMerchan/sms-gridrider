#!/usr/bin/env python3
"""Compose README pictures from the game's own art.

These are not emulator captures: the scene (level 7, Fortress, as the
scrolling camera would frame it) is laid out here by hand and drawn with the same tiles, sprites, font and palettes the
ROM uses. Writes resources/screenshot.png and resources/title.png.
"""
import os

import arenas
from png2sms import MARKER
from sms import (CYCLE_TYPES, PALETTE_BG_RGB, PALETTE_SPR_RGB, SPRITE_ANCHOR,
                 SPRITE_FRAME, read_png_indexed, write_rgb_png)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "resources", "gen")
SCALE = 3

# The camera's top-left corner in the world, as the game would place it for
# the player below (player at the centre of the 248 visible pixels).
CAM = (124, 44)

# Each cycle: colour (0 blue, 1 orange), type, heading, path of cells (the
# last one is where the cycle is), and which path cells still hold trail.
P1 = ([(x, 21) for x in range(1, 10)] + [(9, y) for y in range(20, 15, -1)] +
      [(x, 16) for x in range(10, 15)])
E1 = [(x, 26) for x in range(26, 17, -1)] + [(18, y) for y in range(25, 21, -1)]
E2 = [(x, 11) for x in range(20, 14, -1)] + [(15, 12), (15, 13)]
E3 = [(26, y) for y in range(5, 9)] + [(27, 8)]
CYCLES = [
    (0, 0, 0, P1, lambda i, n: True),                    # striker: solid
    (1, 3, 3, E1, lambda i, n: i % 3 != 2 or i == n - 1),  # pulser: gaps
    (1, 2, 1, E2, lambda i, n: i >= n - 7),              # phantom: fading
    (1, 4, 0, E3, lambda i, n: True),                    # shifter, off the screen
]


def main():
    data = arenas.build()
    arena = next(a for a in data["arenas"]
                 if a["name"] == "FORTRESS" and a["geo"] is arenas.BIG)
    geo = arena["geo"]
    trail = {}
    for colour, _, _, path, keep in CYCLES:
        for i, cell in enumerate(path):
            assert arena["grid"][cell[1]][cell[0]] == arenas.FLOOR, cell
            if keep(i, len(path)):
                trail[cell] = arenas.TRAIL1 + colour
    world = arenas.render_arena(data, arena, lambda cx, cy: trail.get((cx, cy), arenas.FLOOR))
    camx, camy = CAM
    img = [row[camx:camx + 256] for row in world[camy:camy + 192]]
    for row in img:                       # the left column is blanked while scrolling
        row[:8] = [0] * 8
    rgb = [[PALETTE_BG_RGB[c] for c in row] for row in img]

    sheet, _ = read_png_indexed(os.path.join(GEN, "sprites.png"), PALETTE_SPR_RGB)
    ax, ay = SPRITE_ANCHOR

    def plot(x, y, c):
        if c and 8 <= x < 256 and 0 <= y < 192:
            rgb[y][x] = PALETTE_SPR_RGB[c]

    for colour, kind, heading, path, _ in sorted(CYCLES, key=lambda c: sum(c[3][-1])):
        cx, cy = path[-1]
        x = 8 * (cx - cy + geo.u0) - camx
        y = 4 * (cx + cy + geo.v0) + 4 - camy
        if not (8 <= x < 256 and 0 <= y - 4 < 192):      # off the screen: edge marker
            mx, my = min(max(x, 12), 250) - 3, min(max(y - 4, 4), 186) - 3
            for py, line in enumerate(MARKER):
                for px, ch in enumerate(line):
                    plot(mx + px, my + py, 0 if ch == "." else int(ch))
            continue
        row = colour * CYCLE_TYPES + kind
        for py in range(SPRITE_FRAME):
            for px in range(SPRITE_FRAME):
                plot(x - ax + px, y - ay + py,
                     sheet[row * SPRITE_FRAME + py][heading * SPRITE_FRAME + px])

    def save(name, pixels):
        big = [[p for p in row for _ in range(SCALE)] for row in pixels for _ in range(SCALE)]
        path = os.path.join(ROOT, "resources", name)
        write_rgb_png(path, big)
        print("wrote", os.path.relpath(path, ROOT))

    save("screenshot.png", rgb)
    title, _ = read_png_indexed(os.path.join(GEN, "title.png"))
    save("title.png", [[PALETTE_BG_RGB[c] for c in row] for row in title])


if __name__ == "__main__":
    main()
