#!/usr/bin/env python3
"""Generate all game art as indexed PNGs in resources/gen/.

Everything here is original, procedurally drawn art. To hand-edit an image,
copy it from resources/gen/ to resources/manual/ and edit it there:
png2sms.py prefers the manual copy.
"""
import os
import random

from sms import (CELL_FLOOR, CELL_PLAYER, CELL_RIVAL, CELL_VOID, CELL_WALL, DIAMOND_HW,
                 FLOOR_STATES, FLOOR_TILES, floor_combo_valid,
                 FONT_CHARS, FONT_TILES, FRAME_CRASH, FRAME_PLAYER,
                 FRAME_RIVAL, GAME_TITLE, SHEET_COLS, SPRITE_ANCHOR,
                 SPRITE_FRAME, SPRITE_FRAMES, blank, blit, write_indexed_png)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "resources", "gen")

# ---------------------------------------------------------------- cycles ---
# Materials: (top, left face, right face) palette indices.
RAMPS = {
    "player": (8, 7, 6),
    "rival": (11, 10, 9),
    "wheel": (13, 13, 13),
    "hub": (5, 14, 14),
    "glass": (5, 4, 3),
    "glow_a": (5, 5, 4),
    "glow_b": (4, 4, 3),
}
OUTLINE = 1


def cycle_model(body, frame):
    """Voxel model. x: -4..4 along the bike (front = +x), y: -1..1, z: 0..4."""
    vox = {}
    glow = "glow_a" if frame == 0 else "glow_b"
    for cx in (-3, 3):  # two enclosed wheels
        for dx in (-1, 0, 1):
            for z in (0, 1, 2):
                if dx != 0 and z == 2:
                    continue  # round off the top corners
                for y in (-1, 0, 1):
                    vox[(cx + dx, y, z)] = "wheel"
        # spokes: a centre dot on one frame, two outer dots on the other
        for dx in ((0,) if frame == 0 else (-1, 1)):
            vox[(cx + dx, -1, 1)] = "hub"
            vox[(cx + dx, 1, 1)] = "hub"
    for x in range(-2, 3):  # body shell between the wheels, glowing shoulders
        for y in (-1, 0, 1):
            vox[(x, y, 1)] = body
            vox[(x, y, 2)] = glow if y != 0 else body
    for x in range(-3, 4):  # narrow spine over the top
        vox[(x, 0, 3)] = body
    for x in (0, 1):  # canopy, slightly forward
        vox[(x, 0, 4)] = "glass"
    vox[(4, 0, 2)] = "glow_a"  # headlight
    return vox


def render_cycle(body, heading, frame):
    """Project the model in 2:1 dimetric. heading: 0=SE 1=SW 2=NW 3=NE."""
    img = blank(SPRITE_FRAME, SPRITE_FRAME)
    ax, ay = SPRITE_ANCHOR
    world = {}
    for (mx, my, z), mat in cycle_model(body, frame).items():
        wx, wy = [(mx, my), (-my, mx), (-mx, -my), (my, -mx)][heading]
        world[(wx, wy, z)] = mat
    for (wx, wy, z) in sorted(world, key=lambda v: (v[0] + v[1] + v[2], v[2])):
        top, left, right = RAMPS[world[(wx, wy, z)]]
        sx = ax - 1 + wx - wy
        sy = ay - 1 + (wx + wy) // 2 - z
        for px, py, col in ((sx, sy, top), (sx + 1, sy, top),
                            (sx, sy + 1, left), (sx + 1, sy + 1, right)):
            if 0 <= px < SPRITE_FRAME and 0 <= py < SPRITE_FRAME:
                img[py][px] = col
    return outline(img)


def outline(img):
    h, w = len(img), len(img[0])
    out = [row[:] for row in img]
    for y in range(h):
        for x in range(w):
            if img[y][x] == 0 and any(
                    0 <= x + dx < w and 0 <= y + dy < h and img[y + dy][x + dx]
                    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                out[y][x] = OUTLINE
    return out


def render_crash(step):
    """Expanding burst, 4 steps."""
    rng = random.Random(1234 + step)
    img = blank(SPRITE_FRAME, SPRITE_FRAME)
    ax, ay = SPRITE_ANCHOR[0], SPRITE_ANCHOR[1] - 2
    radius = 2 + step * 2
    for y in range(SPRITE_FRAME):
        for x in range(SPRITE_FRAME):
            d = ((x - ax + 0.5) ** 2 + (y - ay + 0.5) ** 2) ** 0.5
            if d > radius + rng.random() * 1.5:
                continue
            hole = step >= 2 and d < radius - 3 + rng.random()
            if hole or rng.random() < step * 0.18:
                continue
            t = d / (radius + 0.01)
            img[y][x] = 5 if t < 0.35 else (11 if t < 0.6 else (10 if t < 0.85 else 15))
    return img


def sprite_sheet():
    rows = (SPRITE_FRAMES + SHEET_COLS - 1) // SHEET_COLS
    sheet = blank(SHEET_COLS * SPRITE_FRAME, rows * SPRITE_FRAME)
    frames = {}
    for base, body in ((FRAME_PLAYER, "player"), (FRAME_RIVAL, "rival")):
        for frame in range(2):
            for heading in range(4):
                frames[base + frame * 4 + heading] = render_cycle(body, heading, frame)
    for step in range(4):
        frames[FRAME_CRASH + step] = render_crash(step)
    for i, img in frames.items():
        blit(sheet, img, (i % SHEET_COLS) * SPRITE_FRAME, (i // SHEET_COLS) * SPRITE_FRAME)
    return sheet


# ----------------------------------------------------------------- floor ---
def cell_image(state):
    """16x8 diamond for one arena cell; None outside the diamond."""
    img = [[None] * 16 for _ in range(8)]
    fill, edge, low = {
        CELL_VOID: (0, 0, 0),
        CELL_FLOOR: (1, 2, 1),
        CELL_PLAYER: (7, 8, 6),
        CELL_RIVAL: (10, 11, 9),
        CELL_WALL: (13, 14, 1),
    }[state]
    for r in range(8):
        hw = DIAMOND_HW[r]
        for x in range(8 - hw, 8 + hw):
            col = fill
            if r < 4 and (x < 8 - hw + 2 or x >= 8 + hw - 2):
                col = edge  # upper edges: grid line / lit rim
            elif r >= 5 and state in (CELL_PLAYER, CELL_RIVAL, CELL_WALL):
                col = low   # shaded lower part gives the trail some body
            img[r][x] = col
    if state in (CELL_PLAYER, CELL_RIVAL):
        for x in range(6, 10):
            img[3][x] = 5  # hot core
    if state == CELL_WALL:
        for x in range(5, 11):
            img[2][x] = 5   # lit cap
            img[3][x] = 4   # cyan strip under it
    return img


CELLS = [cell_image(s) for s in range(FLOOR_STATES)]


def floor_tile(a, b, c):
    """8x8 tile for an EVEN screen column.

    a: cell whose right half fills the left of the tile
    b: cell above-right (its lower-left quarter shows in the top-right corner)
    c: cell below-right (its upper-left quarter shows in the bottom-right)
    Odd screen columns use the same tile flipped horizontally.
    """
    tile = blank(8, 8)
    for py in range(8):
        for px in range(8):
            if px < DIAMOND_HW[py]:
                tile[py][px] = CELLS[a][py][8 + px]
            elif py < 4:
                tile[py][px] = CELLS[b][py + 4][px]
            else:
                tile[py][px] = CELLS[c][py - 4][px]
    return tile


def floor_sheet():
    sheet = blank(16 * 8, FLOOR_TILES // 16 * 8)
    for a in range(FLOOR_STATES):
        for b in range(FLOOR_STATES):
            for c in range(FLOOR_STATES):
                if not floor_combo_valid(a, b, c):
                    continue  # never on screen; slot stays blank
                i = a * 25 + b * 5 + c
                blit(sheet, floor_tile(a, b, c), (i % 16) * 8, (i // 16) * 8)
    return sheet


def cell_state_fn_to_screen(state_at, cols, rows):
    """Render a cols x rows tile area from state_at(u, v) -> cell state.

    Cell (u, v) is the diamond whose bounding box starts at (8u-8, 4v);
    u = cx - cy, v = cx + cy. Mirrors the formula documented in gfx_ids.h.
    """
    img = blank(cols * 8, rows * 8)
    for ty in range(rows):
        for tx in range(cols):
            if tx % 2 == 0:
                a, bc_u = state_at(tx, 2 * ty), tx + 1
            else:
                a, bc_u = state_at(tx + 1, 2 * ty), tx
            b, c = state_at(bc_u, 2 * ty - 1), state_at(bc_u, 2 * ty + 1)
            tile = floor_tile(a, b, c)
            if tx % 2:
                tile = [row[::-1] for row in tile]
            blit(img, tile, tx * 8, ty * 8)
    return img


# ------------------------------------------------------------------ font ---
GLYPHS = {
    "0": "0E11131519110E", "1": "040C040404040E", "2": "0E11010204081F",
    "3": "1F02040201110E", "4": "02060A121F0202", "5": "1F101E0101110E",
    "6": "0608101E11110E", "7": "1F010204080808", "8": "0E11110E11110E",
    "9": "0E11110F01020C", "A": "0E1111111F1111", "B": "1E11111E11111E",
    "C": "0E11101010110E", "D": "1C12111111121C", "E": "1F10101E10101F",
    "F": "1F10101E101010", "G": "0E11101711110F", "H": "1111111F111111",
    "I": "0E04040404040E", "J": "0702020202120C", "K": "11121418141211",
    "L": "1010101010101F", "M": "111B1515111111", "N": "11111915131111",
    "O": "0E11111111110E", "P": "1E11111E101010", "Q": "0E11111115120D",
    "R": "1E11111E141211", "S": "0F10100E01011E", "T": "1F040404040404",
    "U": "1111111111110E", "V": "11111111110A04", "W": "1111111515150A",
    "X": "11110A040A1111", "Y": "1111110A040404", "Z": "1F01020408101F",
    ".": "00000000000C0C", ":": "000C0C000C0C00", "-": "0000001F000000",
    "!": "04040404040004", "?": "0E110102040004", "/": "00010204081000",
    "'": "04040800000000", " ": "00000000000000",
}


def glyph_bits(ch):
    rows = [int(GLYPHS[ch][i:i + 2], 16) for i in range(0, 14, 2)]
    return [[(r >> (4 - x)) & 1 for x in range(5)] for r in rows]


def font_sheet():
    sheet = blank(16 * 8, (FONT_TILES // 16) * 8)
    for i, ch in enumerate(FONT_CHARS):
        for y, row in enumerate(glyph_bits(ch)):
            for x, bit in enumerate(row):
                if bit:
                    sheet[(i // 16) * 8 + y][(i % 16) * 8 + 1 + x] = 5
    return sheet


def draw_text(img, text, tx, ty):
    for i, ch in enumerate(text):
        for y, row in enumerate(glyph_bits(ch)):
            for x, bit in enumerate(row):
                if bit:
                    img[ty * 8 + y][(tx + i) * 8 + 1 + x] = 5


# ------------------------------------------------------------------- hud ---
def hud_sheet():
    """corner (top-left), horizontal edge (top), vertical edge (left)."""
    sheet = blank(24, 8)
    for y in range(8):
        for x in range(8):
            if (y == 2 and x >= 2) or (x == 2 and y >= 2):
                sheet[y][x] = 4
            elif (y == 3 and x >= 3) or (x == 3 and y >= 3):
                sheet[y][x] = 3
    for x in range(8):
        sheet[2][8 + x], sheet[3][8 + x] = 4, 3
    for y in range(8):
        sheet[y][16 + 2], sheet[y][16 + 3] = 4, 3
    return sheet


# ----------------------------------------------------------------- title ---
def title_screen():
    img = blank(256, 192)
    # Logo: font scaled 3x with a vertical gradient and a drop shadow.
    scale = 3
    width = len(GAME_TITLE) * 6 * scale - scale
    x0 = ((256 - width) // 2) & ~7
    y0 = 32
    gradient = [5, 5, 4, 4, 8, 7, 7]
    for i, ch in enumerate(GAME_TITLE):
        for gy, row in enumerate(glyph_bits(ch)):
            for gx, bit in enumerate(row):
                if not bit:
                    continue
                for sy in range(scale):
                    for sx in range(scale):
                        px = x0 + (i * 6 + gx) * scale + sx
                        py = y0 + gy * scale + sy
                        if img[py + 2][px + 2] == 0:
                            img[py + 2][px + 2] = 6  # shadow
                        img[py][px] = gradient[gy]
    for x in range(x0, x0 + width):
        img[y0 + 7 * scale + 4][x] = 12
    # A strip of arena floor with two crossing trails.
    def state_at(u, v):
        cx, cy = (u + v) // 2, (v - u) // 2
        if not (4 <= v <= 11):
            return CELL_VOID
        if cy == -6 and cx <= 12:
            return CELL_PLAYER
        if cx == 14 and cy >= -9:
            return CELL_RIVAL
        return CELL_FLOOR
    blit(img, cell_state_fn_to_screen(state_at, 32, 8), 0, 80)
    draw_text(img, "PRESS START", 10, 19)
    return img


# ------------------------------------------------------------------ main ---
def main():
    os.makedirs(OUT, exist_ok=True)
    for name, img in (("sprites", sprite_sheet()), ("floor", floor_sheet()),
                      ("font", font_sheet()), ("hud", hud_sheet()),
                      ("title", title_screen())):
        write_indexed_png(os.path.join(OUT, name + ".png"), img)
        print(f"generated resources/gen/{name}.png  {len(img[0])}x{len(img)}")


if __name__ == "__main__":
    main()
