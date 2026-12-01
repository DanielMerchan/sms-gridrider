#!/usr/bin/env python3
"""Arena layouts and the 3D scenery renderer.

Each arena is a 16x16 cell grid: a wall ring plus optional blocks and pits
inside.
Walls are drawn as raised prisms (real height, painted back to front), so
they cannot be expressed per cell. Instead the whole static scenery is
rendered here, and every 8x8 screen tile is described as a *class*:

    fixed scenery pixels + the pixels of up to three floor cells (A, B, C)

A floor cell can be floor, player-1 trail or player-2 trail, so a class with
k live cells needs 3^k tiles. Classes and tiles are deduplicated across all
arenas; at run time the game looks up  class -> tile  for the current cell
states (see ArenaClassInfo / ArenaClassTiles in gfx_ids.h).

Run directly to write preview images to resources/gen/arena_<name>.png.
"""
import os

from sms import BG_NEON, BG_WALL_SHADE, DIAMOND_HW, PALETTE_BG_RGB, write_rgb_png

N = 16                 # cells per side, ring included
U0, V0 = 16, 10        # screen position of cell (0, 0); U0 + V0 must be even
ROW_TOP, ROWS = 3, 19  # tile rows the arena may touch

FLOOR, TRAIL1, TRAIL2, WALL = 0, 1, 2, 3   # run-time cell states

# Heading: 0=SE (+cx) 1=SW (+cy) 2=NW (-cx) 3=NE (-cy)
# Start cell and heading for up to four cycles: player 1 first, then the
# player 2 / first CPU corner, then the extra CPU corners.
STARTS = ((2, 13, 3), (13, 2, 1), (13, 13, 2), (2, 2, 0))

FORT = [(x, y, x, y) for x in range(5, 11) for y in range(5, 11)
        if (x in (5, 10) or y in (5, 10))
        and (x, y) not in ((7, 5), (8, 5), (7, 10), (8, 10),
                           (5, 7), (5, 8), (10, 7), (10, 8))]

# name, raised blocks, pits; both are lists of (cx0, cy0, cx1, cy1) inclusive
ARENAS = [
    ("OPEN", [], []),
    ("PILLARS", [(4, 4, 5, 5), (10, 4, 11, 5), (4, 10, 5, 11), (10, 10, 11, 11)], []),
    ("PITS", [], [(7, 7, 8, 8), (4, 4, 4, 4), (11, 4, 11, 4), (4, 11, 4, 11), (11, 11, 11, 11)]),
    ("CROSS", [(7, 3, 8, 5), (7, 10, 8, 12), (3, 7, 5, 8), (10, 7, 12, 8)], []),
    ("GATES", [(1, 5, 9, 5), (6, 10, 14, 10)], []),
    ("BRIDGES", [], [(1, 7, 2, 8), (5, 7, 10, 8), (13, 7, 14, 8)]),
    ("FORTRESS", FORT, []),
]

# ---- scenery colours (background palette indices)
C_TOP, C_TOP_EDGE = 14, 5
C_BLOCK_TOP, C_BLOCK_EDGE = 3, 4
C_PYLON_TOP, C_PYLON_CORE = 4, 5
C_LEFT, C_RIGHT = 13, BG_WALL_SHADE     # lit face / shaded face
C_BASE = 1
C_PIT_FACE = BG_WALL_SHADE              # same on both sides so tiles mirror

# Near walls are flat and blocks are 4 high: taller ones overlap more floor
# cells, which multiplies tiles past what fits in VRAM (see png2sms.py).
H_FAR, H_NEAR, H_PYLON, H_BLOCK = 9, 0, 14, 4
SLAB = 5               # visible thickness of the arena slab under near edges


def cell_image(state):
    """16x8 diamond for a live cell (same look as gen_art.cell_image)."""
    img = [[None] * 16 for _ in range(8)]
    fill, edge, low = {FLOOR: (1, 2, 1), TRAIL1: (7, 8, 6), TRAIL2: (10, 11, 9)}[state]
    for r in range(8):
        hw = DIAMOND_HW[r]
        for x in range(8 - hw, 8 + hw):
            col = fill
            if r < 4 and (x < 8 - hw + 2 or x >= 8 + hw - 2):
                col = edge
            elif r >= 5 and state != FLOOR:
                col = low
            img[r][x] = col
    if state != FLOOR:
        for x in range(6, 10):
            img[3][x] = 5
    else:
        img[0][7] = img[0][8] = 3       # glowing node where grid lines cross
    return img


CELLS = [cell_image(s) for s in range(3)]

# Rows of the diamond covered by each column: COL[x] = (ylo, yhi)
COL = []
for _x in range(16):
    _rows = [r for r in range(8) if 8 - DIAMOND_HW[r] <= _x < 8 + DIAMOND_HW[r]]
    COL.append((_rows[0], _rows[-1]) if _rows else None)  # columns 0 and 15 are empty


PIT = 4   # tool-side only: the game sees pits as CELL_WALL (blocked)


def grid_of(blocks, pits):
    g = [[FLOOR] * N for _ in range(N)]
    for i in range(N):
        g[0][i] = g[N - 1][i] = g[i][0] = g[i][N - 1] = WALL
    for rects, kind in ((blocks, WALL), (pits, PIT)):
        for x0, y0, x1, y1 in rects:
            for y in range(y0, y1 + 1):
                for x in range(x0, x1 + 1):
                    g[y][x] = kind
    dirs = ((1, 0), (0, 1), (-1, 0), (0, -1))
    for cx, cy, d in STARTS:
        for step in range(4):   # every cycle needs a clear runway
            assert g[cy + dirs[d][1] * step][cx + dirs[d][0] * step] == FLOOR, "start is blocked"
    return g


def prism_style(cx, cy):
    """(height, drop below the footprint, top, top edge) for a wall cell."""
    far = cx == 0 or cy == 0
    near = cx == N - 1 or cy == N - 1
    if (cx, cy) in ((0, 0), (0, N - 1), (N - 1, 0)):
        return H_PYLON, SLAB if near else 0, C_PYLON_TOP, C_PYLON_CORE
    if (cx, cy) == (N - 1, N - 1):
        return H_NEAR + 3, SLAB, C_PYLON_TOP, C_PYLON_CORE
    if near:
        return H_NEAR, SLAB, C_TOP, C_TOP_EDGE
    if far:
        return H_FAR, 0, C_TOP, C_TOP_EDGE
    return H_BLOCK, 0, C_BLOCK_TOP, C_BLOCK_EDGE


def render_static(grid):
    """256x192 canvas: palette index for scenery pixels, None elsewhere."""
    img = [[None] * 256 for _ in range(192)]
    # Pits: the slab's cut faces show along the two far edges of the hole.
    for cy in range(N):
        for cx in range(N):
            if grid[cy][cx] != PIT:
                continue
            bx, by = 8 * (cx - cy + U0) - 8, 4 * (cx + cy + V0)
            for x in range(16):
                if COL[x] is None:
                    continue
                ylo, yhi = COL[x]
                solid = grid[cy][cx - 1] if x < 8 else grid[cy - 1][cx]
                for y in range(ylo, yhi + 1):
                    cut = solid != PIT and y < ylo + SLAB
                    img[by + y][bx + x] = C_PIT_FACE if cut else 0
    walls = [(cx + cy, cx, cy) for cy in range(N) for cx in range(N) if grid[cy][cx] == WALL]
    for _, cx, cy in sorted(walls):                 # back to front
        h, drop, top, edge = prism_style(cx, cy)
        bx, by = 8 * (cx - cy + U0) - 8, 4 * (cx + cy + V0)
        ring = cx in (0, N - 1) or cy in (0, N - 1)
        for x in range(16):
            px = bx + x
            if COL[x] is None or not 0 <= px < 256:
                continue
            ylo, yhi = COL[x]
            total = h + drop
            for y in range(yhi - h + 1, yhi + drop + 1):          # side faces
                rel = y - (yhi - h + 1)
                lit = x < 8
                col = C_LEFT if lit else C_RIGHT
                if total >= 6:
                    if x in (1, 14):
                        col = C_RIGHT if lit else C_BASE          # panel seam
                    elif rel >= total - 2 and (px + y) % 2:
                        col = C_RIGHT if lit else C_BASE          # darker foot
                    if top == C_PYLON_TOP and rel in (2, 6, 10) and rel < total - 2:
                        col = BG_NEON                             # pylon bands
                    elif h == H_FAR and rel == 2:
                        col = BG_NEON                             # neon strip
                if y == yhi + drop and not ring:
                    col = C_BASE                                  # contact line
                if 0 <= by + y < 192:
                    img[by + y][px] = col
            for y in range(ylo - h, yhi - h + 1):                 # top face
                col = edge if y == ylo - h else top
                yd = y + h
                if top == C_TOP and 7 <= x <= 8 and yd in (3, 4):
                    col = C_LEFT                                  # rivet
                elif top == C_BLOCK_TOP and 5 <= x <= 10 and yd in (3, 4):
                    col = C_BLOCK_EDGE                            # light panel
                if 0 <= by + y < 192:
                    img[by + y][px] = col
        if top == C_PYLON_TOP:                                    # glowing core
            for x in range(6, 10):
                y = by + 3 - h
                if 0 <= y < 192 and 0 <= bx + x < 256:
                    img[y][bx + x] = C_PYLON_CORE
    return img


def cell_of(u, v):
    cx, cy = (u - U0 + v - V0) // 2, (v - V0 - (u - U0)) // 2
    return cx, cy


def tile_cells(tx, ty):
    """The three cells (A, B, C) as (u, v) that share screen tile (tx, ty)."""
    if tx % 2 == 0:
        return (tx, 2 * ty), (tx + 1, 2 * ty - 1), (tx + 1, 2 * ty + 1)
    return (tx + 1, 2 * ty), (tx, 2 * ty - 1), (tx, 2 * ty + 1)


def pixel_source(tx, px, py):
    """Which cell slot (0=A 1=B 2=C) owns pixel (px, py) of a tile in column
    tx, and the pixel's position inside that cell's 16x8 diamond."""
    if tx % 2 == 0:
        if px < DIAMOND_HW[py]:
            return 0, 8 + px, py
        return (1, px, py + 4) if py < 4 else (2, px, py - 4)
    if 7 - px < DIAMOND_HW[py]:
        return 0, px, py
    return (1, 8 + px, py + 4) if py < 4 else (2, 8 + px, py - 4)


# Sparse star tiles for the empty space around the arena: (x, y, colour)
STARS = [
    [(2, 5, 14)],
    [(5, 2, 13), (1, 6, 13)],
    [(4, 4, 5), (3, 4, 13), (5, 4, 13), (4, 3, 13), (4, 5, 13)],
    [(6, 1, BG_NEON)],
]


def star_template(tx, ty, seed):
    """A star tile for some of the tiles that are entirely outside the grid."""
    for u, v in tile_cells(tx, ty):
        cx, cy = cell_of(u, v)
        if -1 <= cx <= N and -1 <= cy <= N:
            return None
    h = (tx * 73 + ty * 151 + seed * 37) % 23
    if h >= len(STARS):
        return None
    flat = [0] * 64
    for x, y, c in STARS[h]:
        flat[y * 8 + x] = c
    return tuple(flat)


def tile_template(grid, static, tx, ty):
    """64 entries: a palette index, or (slot, dx, dy) for a live-cell pixel."""
    cells = tile_cells(tx, ty)
    out = []
    for py in range(8):
        for px in range(8):
            s = static[ty * 8 + py][tx * 8 + px]
            if s is not None:
                out.append(s)
                continue
            slot, dx, dy = pixel_source(tx, px, py)
            cx, cy = cell_of(*cells[slot])
            if 0 <= cx < N and 0 <= cy < N and grid[cy][cx] == FLOOR:
                out.append((slot, dx, dy))
            else:
                out.append(0)
    return tuple(out)


def template_tile(tpl, states):
    """Resolve a template to 8x8 palette indices for the given cell states."""
    flat = [e if isinstance(e, int) else CELLS[states[e[0]]][e[2]][e[1]] for e in tpl]
    return [flat[i:i + 8] for i in range(0, 64, 8)]


def build():
    """Returns dict with:
       classes: list of (template, (ma, mb, mc), offset)
       tiles:   list of 8x8 tiles in class order, NOT yet deduplicated;
                entry index = offset + a*ma + b*mb + c*mc
       arenas:  list of dict(name, grid, classmap[ROWS*32], starts)
    """
    classes, class_ids, entries, arenas = [], {}, [], []
    for name, blocks, pits in ARENAS:
        grid = grid_of(blocks, pits)
        static = render_static(grid)
        for y in list(range(0, ROW_TOP * 8)) + list(range((ROW_TOP + ROWS) * 8, 192)):
            assert all(p is None for p in static[y]), f"{name}: scenery leaves the arena rows"
        cmap = []
        for ty in range(ROW_TOP, ROW_TOP + ROWS):
            for tx in range(32):
                tpl = tile_template(grid, static, tx, ty)
                if not any(tpl):
                    tpl = star_template(tx, ty, len(arenas)) or tpl
                if tpl not in class_ids:
                    live = sorted({e[0] for e in tpl if not isinstance(e, int)})
                    mult, m = [0, 0, 0], 1
                    for slot in reversed(live):
                        mult[slot] = m
                        m *= 3
                    class_ids[tpl] = len(classes)
                    classes.append((tpl, tuple(mult), len(entries)))
                    for i in range(m):
                        states, rest = [0, 0, 0], i
                        for slot in live:
                            states[slot] = rest // mult[slot]
                            rest %= mult[slot]
                        entries.append(template_tile(tpl, states))
                cmap.append(class_ids[tpl])
        arenas.append(dict(name=name, grid=grid, classmap=cmap, static=static,
                           starts=STARTS))
    return dict(classes=classes, tiles=entries, arenas=arenas)


def render_arena(data, arena, state_at=lambda cx, cy: FLOOR):
    """Full 256x192 picture of an arena (palette indices), for previews."""
    img = [[0] * 256 for _ in range(192)]
    for n, cid in enumerate(arena["classmap"]):
        tx, ty = n % 32, ROW_TOP + n // 32
        tpl, mult, off = data["classes"][cid]
        states = []
        for u, v in tile_cells(tx, ty):
            cx, cy = cell_of(u, v)
            ok = 0 <= cx < N and 0 <= cy < N and arena["grid"][cy][cx] == FLOOR
            states.append(state_at(cx, cy) if ok else 0)
        tile = data["tiles"][off + sum(s * m for s, m in zip(states, mult))]
        for y in range(8):
            img[ty * 8 + y][tx * 8:tx * 8 + 8] = tile[y]
    return img


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    data = build()
    print(f"{len(data['classes'])} tile classes, {len(data['tiles'])} class tiles")
    for arena in data["arenas"]:
        def demo(cx, cy):
            if cy == 12 and 2 <= cx <= 9:
                return TRAIL1
            if cx == 12 and 3 <= cy <= 13:
                return TRAIL2
            return FLOOR
        img = render_arena(data, arena, demo)
        rgb = [[PALETTE_BG_RGB[c] for c in row for _ in range(3)] for row in img for _ in range(3)]
        path = os.path.join(root, "resources", "gen", f"arena_{arena['name'].lower()}.png")
        write_rgb_png(path, rgb)
        print("wrote", os.path.relpath(path, root))


if __name__ == "__main__":
    main()
