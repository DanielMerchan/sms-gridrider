#!/usr/bin/env python3
"""Compose README pictures from the game's own art.

These are not emulator captures: the scene (level 7, Fortress) is laid out
here by hand and drawn with the same tiles, sprites, font and palettes the
ROM uses. Writes resources/screenshot.png and resources/title.png.
"""
import os

import arenas
from gen_art import draw_text
from sms import (CYCLE_TYPES, PALETTE_BG_RGB, PALETTE_SPR_RGB, SPRITE_ANCHOR,
                 SPRITE_FRAME, read_png_indexed, write_rgb_png)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "resources", "gen")
SCALE = 3

# Each cycle: colour (0 blue, 1 orange), type, heading, path of cells (the
# last one is where the cycle is), and which path cells still hold trail.
P1 = [(2, 13), (2, 12), (2, 11), (3, 11), (4, 11), (5, 11), (6, 11), (7, 11),
      (7, 10), (7, 9), (7, 8)]
E1 = [(13, 2), (13, 3), (13, 4), (12, 4), (11, 4), (10, 4), (9, 4), (8, 4),
      (8, 5), (8, 6)]
E2 = [(13, 13), (12, 13), (11, 13), (11, 12), (11, 11), (11, 10), (11, 9),
      (11, 8), (11, 7)]
E3 = [(2, 2), (3, 2), (4, 2), (5, 2), (6, 2), (6, 3), (5, 3), (4, 3), (4, 4),
      (4, 5), (4, 6), (4, 7)]
CYCLES = [
    (0, 0, 3, P1, lambda i, n: True),                    # striker: solid
    (1, 4, 1, E1, lambda i, n: True),                    # shifter
    (1, 3, 3, E2, lambda i, n: i % 3 != 2 or i == n - 1),  # pulser: gaps
    (1, 2, 1, E3, lambda i, n: i >= n - 7),              # phantom: fading
]


def main():
    data = arenas.build()
    arena = next(a for a in data["arenas"] if a["name"] == "FORTRESS")
    trail = {}
    for colour, _, _, path, keep in CYCLES:
        for i, cell in enumerate(path):
            assert arena["grid"][cell[1]][cell[0]] == arenas.FLOOR, cell
            if keep(i, len(path)):
                trail[cell] = arenas.TRAIL1 + colour
    img = arenas.render_arena(data, arena, lambda cx, cy: trail.get((cx, cy), arenas.FLOOR))

    draw_text(img, "LEVEL 7", 2, 1)
    draw_text(img, "FORTRESS", 12, 1)
    draw_text(img, "LIVES 3", 23, 1)
    for x in range(256):
        img[2 * 8 + 5][x], img[2 * 8 + 4][x] = 4, 3
        img[22 * 8 + 2][x], img[22 * 8 + 3][x] = 4, 3
    rgb = [[PALETTE_BG_RGB[c] for c in row] for row in img]

    sheet, _ = read_png_indexed(os.path.join(GEN, "sprites.png"), PALETTE_SPR_RGB)
    ax, ay = SPRITE_ANCHOR
    for colour, kind, heading, path, _ in sorted(CYCLES, key=lambda c: sum(c[3][-1])):
        cx, cy = path[-1]
        x = 8 * (cx - cy + arenas.U0) - ax
        y = 4 * (cx + cy + arenas.V0) + 4 - ay
        row = colour * CYCLE_TYPES + kind
        for py in range(SPRITE_FRAME):
            for px in range(SPRITE_FRAME):
                c = sheet[row * SPRITE_FRAME + py][heading * SPRITE_FRAME + px]
                if c:
                    rgb[y + py][x + px] = PALETTE_SPR_RGB[c]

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
