#!/usr/bin/env python3
"""Generate all game art as indexed PNGs in resources/gen/.

Everything here is original, procedurally drawn art. To hand-edit an image,
copy it from resources/gen/ to resources/manual/ and edit it there:
png2sms.py prefers the manual copy.
"""
import os
import random

from sms import TITLE_CREDITS, TITLE_PROMPT_ROW
from sms import (CELL_FLOOR, CELL_PLAYER, CELL_RIVAL, CELL_VOID, CYCLE_TYPES,
                 DIAMOND_HW, FONT_CHARS, FONT_TILES, GAME_TITLE, SHEET_COLS,
                 PALETTE_SPR_RGB, SHEET_ROWS, SPRITE_ANCHOR, SPRITE_FRAME, blank,
                 blit, write_indexed_png)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "resources", "gen")

# ---------------------------------------------------------------- cycles ---
# Materials: (top, right face, left face) sprite-palette indices. Light comes
# from above and from the right of the screen.
RAMPS = {
    "player": (4, 3, 2),
    "player_hi": (5, 4, 3),
    "rival": (8, 7, 6),
    "rival_hi": (9, 8, 7),
    "tyre": (10, 1, 1),
    "tyre_hi": (11, 10, 10),
    "hub": (12, 12, 11),
    "glass": (12, 13, 3),
    "glow": (12, 13, 13),
    "tail": (14, 15, 15),
}
OUTLINE = 1


def cycle_model(body, frame, kind=0):
    """Voxel model of a light cycle: two big wheels in line with glowing rims,
    a slim arched body between them and a canopy hump for the rider.
    x: -5..5 along the bike (front = +x), y: -2..2 across, z: 0.. up.
    Kept bold on purpose: at 16x16 pixels fine detail turns to noise.

    kind: 0 striker (glass canopy), 1 sprinter (long nose, tail fin),
          2 phantom (glass body), 3 pulser (glowing wheels and hump),
          4 shifter (side wings).
    """
    vox = {}
    hi = body + "_hi"
    rim = "glow" if kind == 3 else hi
    shell = "glass" if kind == 2 else body
    spokes = ((-1, 2), (1, 2)) if frame == 0 else ((0, 1), (0, 3))
    for cx in (-3, 3):                       # thin wheels: lit rim, dark disc, hub
        for dx in range(-2, 3):
            for z in range(5):
                r2 = dx * dx + (z - 2) * (z - 2)
                if r2 > 5:
                    continue
                mat = rim if r2 >= 4 else "tyre"
                if (dx, z) == (0, 2):
                    mat = "hub"
                elif (dx, z) in spokes:
                    mat = "hub" if kind == 3 else "tyre_hi"
                vox[(cx + dx, 0, z)] = mat
    for x in range(-2, 3):                   # slim frame joining the wheels
        vox[(x, 0, 3)] = shell
        vox[(x, 0, 4)] = shell
    for x in (-1, 0, 1):                     # wider shoulders: the rider's fairing
        for y in (-1, 1):
            vox[(x, y, 4)] = shell
    for x in range(-3, 4):                   # spine
        vox[(x, 0, 5)] = hi
    hump = {0: "glass", 1: hi, 2: "glass", 3: "glow", 4: "glass"}[kind]
    if kind != 1:                            # rider canopy
        for x in (-1, 0, 1):
            vox[(x, 0, 6)] = hump
    if kind == 1:                            # low and long, with a tail fin
        for pos in ((-4, 0, 5), (-5, 0, 5), (-5, 0, 6), (-5, 0, 7), (-4, 0, 6), (4, 0, 5)):
            vox[pos] = hi
        vox[(1, 0, 6)] = "glass"
    if kind == 4:                            # stubby wings for the side-jump
        for y in (-2, 2):
            vox[(0, y, 4)] = hi
            vox[(-1, y, 4)] = "glow"
    vox[(5, 0, 3)] = "glow"                  # headlight
    vox[(-5, 0, 3)] = "tail"
    return vox


def enemy_model(body, frame, kind):
    """What the CPU rides: other machines than the player's light cycles, in
    the same voxels and materials. Same kinds (and behaviour) as the cycles.

    0 striker: a light cycle, the classic duel     1 sprinter: a low dart with twin fins
    2 phantom: a hovering saucer                   3 pulser: a tank
    4 shifter: a four-legged hopper
    """
    if kind == 0:
        return cycle_model(body, frame, 0)
    vox = {}
    hi = body + "_hi"

    def box(x0, x1, y0, y1, z0, z1, mat):
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                for z in range(z0, z1 + 1):
                    vox[(x, y, z)] = mat

    if kind == 1:
        box(-4, 1, -2, 2, 1, 1, body)            # a wedge: wide tail, pointed nose
        box(2, 3, -1, 1, 1, 1, body)
        box(4, 5, 0, 0, 1, 1, hi)
        box(-4, -1, -1, 1, 2, 2, hi)
        box(0, 1, 0, 0, 2, 2, "glass")
        for y in (-2, 2):                        # fins
            box(-4, -3, y, y, 2, 3, hi)
            vox[(-4, y, 4)] = hi
        for y in (-1, 1):                        # jets
            vox[(-5, y, 1)] = "glow" if frame else "tail"
    elif kind == 2:
        for x in range(-4, 5):
            for y in range(-4, 5):
                r2 = x * x + y * y
                if r2 <= 18:
                    vox[(x, y, 3)] = hi if r2 <= 10 else body
                if r2 <= 5:
                    vox[(x, y, 2)] = "glow"      # it floats on light
                if r2 <= 2:
                    vox[(x, y, 4)] = "glass"
        vox[(0, 0, 5)] = "glass"
        for k, (x, y) in enumerate(((4, 0), (0, 4), (-4, 0), (0, -4))):
            vox[(x, y, 3)] = "glow" if (k + frame) % 2 else "hub"
    elif kind == 3:
        for y in (-3, 3):                        # tracks
            box(-3, 3, y, y, 0, 2, "tyre")
            for x in range(-3, 4):
                if (x + frame) % 2:
                    vox[(x, y, 2)] = "tyre_hi"
                    vox[(x, y, 0)] = "tyre_hi"
        box(-3, 3, -2, 2, 1, 2, body)            # hull, turret, gun
        box(-2, 1, -1, 1, 3, 4, hi)
        vox[(-1, 0, 5)] = "glass"
        box(2, 5, 0, 0, 4, 4, "hub")
        vox[(-4, -1, 2)] = vox[(-4, 1, 2)] = "tail"
    else:
        for x, y in ((3, 3), (3, -3), (-3, 3), (-3, -3)):     # feet and legs
            up = int((x * y > 0) == bool(frame))              # two of them off the ground
            vox[(x, y, up)] = "hub"
            vox[(x, y, up + 1)] = "tyre_hi"
            vox[(x - (1 if x > 0 else -1), y - (1 if y > 0 else -1), 3)] = hi
            vox[(x, y, 3)] = hi
        box(-2, 2, -1, 1, 3, 4, body)
        box(-1, 1, -2, 2, 3, 3, body)
        box(-1, 1, -1, 1, 5, 5, hi)
        box(1, 2, 0, 0, 5, 5, "glass")
        vox[(3, 0, 4)] = "glow"
        vox[(-3, 0, 4)] = "tail"
    return vox


SUPERSAMPLE = 4


def render_cycle(body, heading, frame, kind=0, model=cycle_model):
    """Rasterise the voxel model in 2:1 dimetric with a depth buffer at
    SUPERSAMPLE x resolution, then reduce each pixel to its dominant colour.
    heading: 0=SE 1=SW 2=NW 3=NE.

    A point (x, y, z) projects to s = x - y, t = (x + y) / 2 - z.
    """
    ss = SUPERSAMPLE
    n = SPRITE_FRAME * ss
    ax, ay = SPRITE_ANCHOR
    world = {}
    for (mx, my, z), mat in model(body, frame, kind).items():
        wx, wy = [(mx, my), (-my, mx), (-mx, -my), (my, -mx)][heading]
        world[(wx, wy, z)] = mat
    depth = [[None] * n for _ in range(n)]
    colour = [[0] * n for _ in range(n)]

    def plot(face, X, Y, Z, col):
        # Cube spans [X-.5, X+.5] x [Y-.5, Y+.5] x [Z, Z+1].
        x0, y0 = X - 0.5, Y - 0.5
        corners = [(x0 + dx, y0 + dy, Z + dz) for dx in (0, 1) for dy in (0, 1) for dz in (0, 1)]
        ss_ = [c[0] - c[1] for c in corners]
        ts_ = [(c[0] + c[1]) / 2 - c[2] for c in corners]
        for j in range(max(0, int((ay + min(ts_)) * ss)), min(n, int((ay + max(ts_)) * ss) + 1)):
            tt = (j + 0.5) / ss - ay
            for i in range(max(0, int((ax + min(ss_)) * ss)), min(n, int((ax + max(ss_)) * ss) + 1)):
                s = (i + 0.5) / ss - ax
                if face == "top":
                    z = Z + 1
                    x, y = (2 * (tt + z) + s) / 2, (2 * (tt + z) - s) / 2
                elif face == "right":            # plane x = x0 + 1
                    x = x0 + 1
                    y = x - s
                    z = (x + y) / 2 - tt
                else:                            # plane y = y0 + 1
                    y = y0 + 1
                    x = s + y
                    z = (x + y) / 2 - tt
                if not (x0 <= x <= x0 + 1 and y0 <= y <= y0 + 1 and Z <= z <= Z + 1):
                    continue
                d = x + y + z
                if depth[j][i] is None or d > depth[j][i]:
                    depth[j][i] = d
                    colour[j][i] = col

    for (X, Y, Z), mat in world.items():
        top, right, left = RAMPS[mat]
        if (X, Y, Z + 1) not in world:
            plot("top", X, Y, Z, top)
        if (X + 1, Y, Z) not in world:
            plot("right", X, Y, Z, right)
        if (X, Y + 1, Z) not in world:
            plot("left", X, Y, Z, left)

    img = blank(SPRITE_FRAME, SPRITE_FRAME)
    for py in range(SPRITE_FRAME):
        for px in range(SPRITE_FRAME):
            counts = {}
            for j in range(ss):
                for i in range(ss):
                    c = colour[py * ss + j][px * ss + i]
                    if c:
                        counts[c] = counts.get(c, 0) + 1
            if sum(counts.values()) * 2 >= ss * ss:
                # Small bright details (lights, glass) win ties so they survive.
                img[py][px] = max(counts, key=lambda c: (counts[c] + (2 if c in (12, 13, 15) else 0), c))
    return outline(img)


SIDE_SCALE = 1.35     # side-view riders are drawn a little larger
SIDE_GROUND = 14      # pixel row of the ground line in a side-view frame


def render_side(body, frame, facing):
    """Pure side view of the striker for the title and menu screens.
    facing: +1 rides to the right, -1 to the left (sprites cannot be flipped
    on the Master System, so both are stored)."""
    ss = SUPERSAMPLE
    vox = cycle_model(body, frame, 0)
    img = blank(SPRITE_FRAME, SPRITE_FRAME)
    for py in range(SPRITE_FRAME):
        for px in range(SPRITE_FRAME):
            counts = {}
            for j in range(ss):
                for i in range(ss):
                    s, tt = px + (i + 0.5) / ss, py + (j + 0.5) / ss
                    mx = (s - SPRITE_FRAME / 2) / SIDE_SCALE * facing
                    mz = (SIDE_GROUND - tt) / SIDE_SCALE
                    X, Z = int(mx + 0.5 if mx >= 0 else mx - 0.5), int(mz)
                    if mz < 0:
                        continue
                    for y in (-2, -1, 0, 1, 2):          # nearest layer first
                        mat = vox.get((X, y, Z))
                        if mat:
                            top, right, _ = RAMPS[mat]
                            c = top if (X, y, Z + 1) not in vox else right
                            counts[c] = counts.get(c, 0) + 1
                            break
            if sum(counts.values()) * 2 >= ss * ss:
                img[py][px] = max(counts, key=lambda c: (counts[c] + (2 if c in (12, 13, 15) else 0), c))
    return outline(img)


def final_colours(img):
    """The renderer works with yellow as 14 and the blue highlight as 5 (its
    tie-breaks depend on the numbers); the palette has them the other way."""
    swap = {5: 14, 14: 5}
    return [[swap.get(c, c) for c in row] for row in img]


def title_sprite_sheet():
    """Riders for the title and menu: blue rides right, orange rides left,
    two animation frames each, then an 8x16 light-beam piece (solid, fading)
    per colour."""
    sheet = blank(4 * SPRITE_FRAME + 4 * 8, SPRITE_FRAME)
    for n, (body, facing) in enumerate((("player", 1), ("rival", -1))):
        for frame in range(2):
            blit(sheet, render_side(body, frame, facing), (n * 2 + frame) * SPRITE_FRAME, 0)
        light, mid = RAMPS[body + "_hi"][0], RAMPS[body][1]
        x0 = 4 * SPRITE_FRAME + n * 16
        for x in range(8):
            for row, col in ((10, light), (11, 12), (12, mid)):
                sheet[row][x0 + x] = col                  # solid piece
                fade = x if facing > 0 else 7 - x         # thins out away from the bike
                if (row == 11 and fade >= 2) or (fade >= 5) or (fade >= 3 and (x + row) % 2):
                    sheet[row][x0 + 8 + x] = col
    return final_colours(sheet)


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
            img[y][x] = 12 if t < 0.35 else (14 if t < 0.75 else 15)
    return img


def sprite_sheet():
    sheet = blank(SHEET_COLS * SPRITE_FRAME, SHEET_ROWS * SPRITE_FRAME)
    for group, (body, model) in enumerate((("player", cycle_model), ("rival", cycle_model),
                                           ("rival", enemy_model))):
        for kind in range(CYCLE_TYPES):
            row = group * CYCLE_TYPES + kind
            for frame in range(2):
                for heading in range(4):
                    blit(sheet, render_cycle(body, heading, frame, kind, model),
                         (frame * 4 + heading) * SPRITE_FRAME, row * SPRITE_FRAME)
    for step in range(4):
        blit(sheet, render_crash(step), step * SPRITE_FRAME, (SHEET_ROWS - 1) * SPRITE_FRAME)
    return final_colours(sheet)


# ----------------------------------------------------------------- floor ---
def cell_image(state):
    """16x8 diamond for one arena cell; None outside the diamond."""
    img = [[None] * 16 for _ in range(8)]
    fill, edge, low = {
        CELL_VOID: (0, 0, 0),
        CELL_FLOOR: (1, 2, 1),
        CELL_PLAYER: (7, 8, 6),
        CELL_RIVAL: (10, 11, 9),
    }[state]
    for r in range(8):
        hw = DIAMOND_HW[r]
        for x in range(8 - hw, 8 + hw):
            col = fill
            if r < 4 and (x < 8 - hw + 2 or x >= 8 + hw - 2):
                col = edge  # upper edges: grid line / lit rim
            elif r >= 5 and state in (CELL_PLAYER, CELL_RIVAL):
                col = low   # shaded lower part gives the trail some body
            img[r][x] = col
    if state in (CELL_PLAYER, CELL_RIVAL):
        for x in range(6, 10):
            img[3][x] = 5  # hot core
    elif state == CELL_FLOOR:
        img[0][7] = img[0][8] = 3  # glowing node where grid lines cross
    return img


CELLS = [cell_image(s) for s in range(4)]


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
    ">": "10080402040810", "<": "02040810080402",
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
    draw_text(img, "PRESS BUTTON 1", 9, TITLE_PROMPT_ROW)
    for row, text in enumerate(TITLE_CREDITS):
        draw_text(img, text, (32 - len(text)) // 2, TITLE_PROMPT_ROW + 2 + 2 * row)
    return img


# ------------------------------------------------------------------ main ---
def main():
    os.makedirs(OUT, exist_ok=True)
    for name, img in (("sprites", sprite_sheet()), ("title_sprites", title_sprite_sheet()),
                      ("font", font_sheet()), ("hud", hud_sheet()),
                      ("title", title_screen())):
        spr = name in ("sprites", "title_sprites")
        write_indexed_png(os.path.join(OUT, name + ".png"), img,
                          PALETTE_SPR_RGB if spr else None, transparent0=spr)
        print(f"generated resources/gen/{name}.png  {len(img[0])}x{len(img)}")


if __name__ == "__main__":
    main()
