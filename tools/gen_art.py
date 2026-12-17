#!/usr/bin/env python3
"""Generate all game art as indexed PNGs in resources/gen/.

Everything here is original, procedurally drawn art. (The title screen is the
exception: it is a picture, resources/manual/title.png.) To hand-edit an image,
copy it from resources/gen/ to resources/manual/ and edit it there:
png2sms.py prefers the manual copy.
"""
import os
import random

from sms import (CYCLE_TYPES, FONT_CHARS, FONT_TILES, SHEET_COLS, PALETTE_SPR_RGB,
                 SHEET_ROWS, SPRITE_ANCHOR, SPRITE_FRAME, blank, blit, write_indexed_png)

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


def cycle_model(body, frame):
    """Voxel model of the striker, a light cycle: two big wheels in line with
    lit rims, a slim arched body between them and a glass canopy for the rider.
    x: -5..5 along the bike (front = +x), y: -2..2 across, z: 0.. up.
    Kept bold on purpose: at 16x16 pixels fine detail turns to noise.
    """
    vox = {}
    hi = body + "_hi"
    spokes = ((-1, 2), (1, 2)) if frame == 0 else ((0, 1), (0, 3))
    for cx in (-3, 3):                       # thin wheels: lit rim, dark disc, hub
        for dx in range(-2, 3):
            for z in range(5):
                r2 = dx * dx + (z - 2) * (z - 2)
                if r2 > 5:
                    continue
                mat = hi if r2 >= 4 else "tyre"
                if (dx, z) == (0, 2):
                    mat = "hub"
                elif (dx, z) in spokes:
                    mat = "tyre_hi"
                vox[(cx + dx, 0, z)] = mat
    for x in range(-2, 3):                   # slim frame joining the wheels
        vox[(x, 0, 3)] = body
        vox[(x, 0, 4)] = body
    for x in (-1, 0, 1):                     # wider shoulders: the rider's fairing
        for y in (-1, 1):
            vox[(x, y, 4)] = body
    for x in range(-3, 4):                   # spine
        vox[(x, 0, 5)] = hi
    for x in (-1, 0, 1):                     # canopy
        vox[(x, 0, 6)] = "glass"
    vox[(5, 0, 3)] = "glow"                  # headlight
    vox[(-5, 0, 3)] = "tail"
    return vox


def machine_model(body, frame, kind):
    """The five machines, for players and CPU alike, in the same voxels and
    materials.

    0 striker: a light cycle, the classic duel     1 sprinter: a low dart with twin fins
    2 phantom: a hovering saucer                   3 pulser: a tank
    4 shifter: a four-legged hopper
    """
    if kind == 0:
        return cycle_model(body, frame)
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


def render_machine(body, heading, frame, kind):
    """Rasterise the voxel model in 2:1 dimetric with a depth buffer at
    SUPERSAMPLE x resolution, then reduce each pixel to its dominant colour.
    heading: 0=SE 1=SW 2=NW 3=NE.

    A point (x, y, z) projects to s = x - y, t = (x + y) / 2 - z.
    """
    ss = SUPERSAMPLE
    n = SPRITE_FRAME * ss
    ax, ay = SPRITE_ANCHOR
    world = {}
    for (mx, my, z), mat in machine_model(body, frame, kind).items():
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


def final_colours(img):
    """The renderer works with yellow as 14 and the blue highlight as 5 (its
    tie-breaks depend on the numbers); the palette has them the other way."""
    swap = {5: 14, 14: 5}
    return [[swap.get(c, c) for c in row] for row in img]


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
    for group, body in enumerate(("player", "rival")):
        for kind in range(CYCLE_TYPES):
            row = group * CYCLE_TYPES + kind
            for frame in range(2):
                for heading in range(4):
                    blit(sheet, render_machine(body, heading, frame, kind),
                         (frame * 4 + heading) * SPRITE_FRAME, row * SPRITE_FRAME)
    for step in range(4):
        blit(sheet, render_crash(step), step * SPRITE_FRAME, (SHEET_ROWS - 1) * SPRITE_FRAME)
    return final_colours(sheet)


# ------------------------------------------------------------------ font ---
GLYPHS = {
    "0": "3E63676B73633E", "1": "0C1C0C0C0C0C3F", "2": "3E63031E30607F",
    "3": "3E63031E03633E", "4": "0E1E36667F0606", "5": "7E607E0303633E",
    "6": "3E60607E63633E", "7": "7F63060C181818", "8": "3E63633E63633E",
    "9": "3E63633F03033E", "A": "1C3663637F6363", "B": "7E63637E63637E",
    "C": "1E33606060331E", "D": "7C66636363667C", "E": "7F60607E60607F",
    "F": "7F60607E606060", "G": "1F30606763331F", "H": "6363637F636363",
    "I": "3F0C0C0C0C0C3F", "J": "0303030303633E", "K": "63666C787C6E67",
    "L": "6060606060607F", "M": "63777F7F6B6363", "N": "63737B7F6F6763",
    "O": "3E63636363633E", "P": "7E6363637E6060", "Q": "3E6363636F663D",
    "R": "7E6363677C6E67", "S": "3C66603E03633E", "T": "3F0C0C0C0C0C0C",
    "U": "6363636363633E", "V": "636363773E1C08", "W": "63636B7F7F7763",
    "X": "63773E1C3E7763", "Y": "6666663C181818", "Z": "7F070E1C38707F",
    ".": "00000000001818", ":": "00181800181800", "-": "0000003E000000",
    "!": "0E0E1C18100030", "?": "3E63030E0C000C", "/": "0306060C181830",
    "'": "0C0C1800000000", ">": "30383C3E3C3830", "<": "060E1E3E1E0E06",
    " ": "00000000000000",
}


def glyph_bits(ch):
    rows = [int(GLYPHS[ch][i:i + 2], 16) for i in range(0, 14, 2)]
    return [[(r >> (6 - x)) & 1 for x in range(7)] for r in rows]


def font_sheet():
    sheet = blank(16 * 8, (FONT_TILES // 16) * 8)
    for i, ch in enumerate(FONT_CHARS):
        for y, row in enumerate(glyph_bits(ch)):
            for x, bit in enumerate(row):
                if bit:
                    sheet[(i // 16) * 8 + y][(i % 16) * 8 + x] = 5
    return sheet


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


# ------------------------------------------------------------------ main ---
def main():
    os.makedirs(OUT, exist_ok=True)
    for name, img in (("sprites", sprite_sheet()),
                      ("font", font_sheet()), ("hud", hud_sheet())):
        spr = name == "sprites"
        write_indexed_png(os.path.join(OUT, name + ".png"), img,
                          PALETTE_SPR_RGB if spr else None, transparent0=spr)
        print(f"generated resources/gen/{name}.png  {len(img[0])}x{len(img)}")


if __name__ == "__main__":
    main()
